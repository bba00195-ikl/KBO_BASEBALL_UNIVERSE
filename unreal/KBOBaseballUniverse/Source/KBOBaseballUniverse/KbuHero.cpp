#include "KbuHero.h"

#include "KbuAnim.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSingleNodeInstanceProxy.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TwoBoneIK.h"

namespace
{
TArray<FTransform> RestPose(const FReferenceSkeleton& Bones)
{
	TArray<FTransform> Out = Bones.GetRefBonePose();
	for (int32 I = 0; I < Out.Num(); ++I)
	{
		if (const int32 Parent = Bones.GetParentIndex(I); Parent != INDEX_NONE)
		{
			Out[I] = Out[I] * Out[Parent];
		}
	}
	return Out;
}

// 쉬는 자세에서 팔다리가 뻗은 방향이 두 몸에서 다르면 그만큼 돌려 맞춘다
const TCHAR* const Reach[][2] = {{TEXT("upperarm_r"), TEXT("lowerarm_r")}, {TEXT("lowerarm_r"), TEXT("hand_r")}, {TEXT("hand_r"), TEXT("middle_01_r")},
	{TEXT("upperarm_l"), TEXT("lowerarm_l")}, {TEXT("lowerarm_l"), TEXT("hand_l")}, {TEXT("hand_l"), TEXT("middle_01_l")},
	{TEXT("thigh_r"), TEXT("calf_r")}, {TEXT("calf_r"), TEXT("foot_r")}, {TEXT("thigh_l"), TEXT("calf_l")}, {TEXT("calf_l"), TEXT("foot_l")}};
const TCHAR* const Limbs[4][3] = {{TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}, {TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")},
	{TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")}, {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")}};

struct FKbuHeroProxy : public FAnimSingleNodeInstanceProxy
{
	using FAnimSingleNodeInstanceProxy::FAnimSingleNodeInstanceProxy;

	TArray<FTransform> Now;     // 마네킹의 지금 자세
	TArray<FTransform> From;    // 마네킹의 쉬는 자세
	TArray<FTransform> To;      // 이 몸의 쉬는 자세
	TArray<int32> Match;        // 이 몸의 뼈 -> 마네킹의 뼈
	TArray<FQuat> Align;
	const USkeletalMesh* Known[2] = {nullptr, nullptr};
	FVector Knob, BatDir;
	double Hold = 0.0;
	FKbuPose Body; // 투구처럼 온몸을 정한 자세. 관절 자리 대신 각도를 옮긴다 (팔다리 길이가 마네킹과 다르다)
	FKbuPalm Hands[2];
	int32 Mitt = -1;
	bool bLeft = false;
	bool bShaped = false; // 체형 애니메이션이 있다
	bool bEight = false;
	bool bFull = false;   // 비틀림 뼈와 보정 모프가 있는 몸 (등뼈 5개)
	TArray<TPair<FName, float>> Shapes; // 관절 각도로 정한 보정 모프

	// 옷 모프는 시뮬레이션한 자세(무릎 85도, 골반 68도, 팔 60도 등)에서 1이 되도록 만들었다
	template <typename TFind>
	void Correct(const TArray<FTransform, TMemStackAllocator<>>& Space, TFind&& Find, const FBoneContainer& Bones)
	{
		Shapes.Reset();
		auto Rest = [&](int32 I) { return To[Bones.MakeMeshPoseIndex(FCompactPoseBoneIndex(I)).GetInt()]; };
		auto Degrees = [](const FVector& A, const FVector& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal() | B.GetSafeNormal(), -1.0, 1.0))); };
		auto Turned = [&](int32 I) { return Space[I].GetRotation() * Rest(I).GetRotation().Inverse(); };
		const int32 Pelvis = Find(TEXT("pelvis")), Upper = Find(TEXT("spine_05")), Chest = Upper != INDEX_NONE ? Upper : Find(TEXT("spine_03")); // 받은 원본 몸은 등뼈가 셋이다
		if (Pelvis == INDEX_NONE || Chest == INDEX_NONE)
		{
			return;
		}
		const FQuat Hips = Turned(Pelvis), Ribs = Turned(Chest);
		for (int32 H = 0; H < 2; ++H)
		{
			const TCHAR* Side = H == 0 ? TEXT("R") : TEXT("L");
			auto Put = [&](const TCHAR* Name, double Value) { Shapes.Emplace(FName(*FString::Printf(TEXT("%s_%s"), Name, Side)), static_cast<float>(Value)); };
			const int32 A = Find(Limbs[H][0]), B = Find(Limbs[H][1]), C = Find(Limbs[H][2]), U = Find(Limbs[2 + H][0]), E = Find(Limbs[2 + H][1]), W = Find(Limbs[2 + H][2]);
			if (A == INDEX_NONE || B == INDEX_NONE || C == INDEX_NONE || U == INDEX_NONE || E == INDEX_NONE || W == INDEX_NONE)
			{
				continue;
			}
			auto Way = [&](int32 P, int32 Q) { return (Space[Q].GetLocation() - Space[P].GetLocation()).GetSafeNormal(); };
			auto Still = [&](int32 P, int32 Q) { return (Rest(Q).GetLocation() - Rest(P).GetLocation()).GetSafeNormal(); };
			const double Knee = FMath::Max(0.0, Degrees(Way(A, B), Way(B, C)) - Degrees(Still(A, B), Still(B, C)));
			const double Full = Knee < 85.0 ? FMath::Clamp((Knee - 38.0) / 47.0, 0.0, 1.0) : FMath::Min(Knee / 85.0, 1.15);
			Put(TEXT("Knee_Bend"), Full);
			Put(TEXT("Pants_Knee_Wrinkle"), Knee < 38.0 ? Knee / 38.0 : FMath::Clamp((85.0 - Knee) / 47.0, 0.0, 1.0));
			const FVector Thigh = Hips.UnrotateVector(Way(A, B)), Thigh0 = Still(A, B);
			const double Flex = FMath::RadiansToDegrees(FMath::Atan2(Thigh.Y, FMath::Max(-Thigh.Z, -0.2)) - FMath::Atan2(Thigh0.Y, -Thigh0.Z));
			Put(TEXT("Hip_Flex"), FMath::Clamp(Flex / 68.0, 0.0, bEight ? 1.0 : 1.25));
			Put(TEXT("Hip_Extend"), FMath::Clamp(-Flex / 35.0, 0.0, 1.2));
			// 위팔: 가슴에서 본 높이와 앞뒤
			const FVector Arm = Ribs.UnrotateVector(Way(U, E)), Arm0 = Still(U, E);
			const double Mirror = H == 0 ? -1.0 : 1.0;
			const double Up = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Arm.Z, -1.0, 1.0)) - FMath::Asin(FMath::Clamp(Arm0.Z, -1.0, 1.0)));
			const double Level = FMath::Sqrt(FMath::Max(0.0, 1.0 - Arm.Z * Arm.Z));
			const double Ahead = FMath::RadiansToDegrees(FMath::UnwindRadians(FMath::Atan2(Arm.Y, Arm.X * Mirror) - FMath::Atan2(Arm0.Y, Arm0.X * Mirror))) * FMath::SmoothStep(0.1, 0.7, Level);
			double Four[4] = {FMath::Clamp(Up / 60.0, 0.0, 1.15), FMath::Clamp(-Up / 48.0, 0.0, 1.15), FMath::Clamp(Ahead / 60.0, 0.0, 1.15), FMath::Clamp(-Ahead / 38.0, 0.0, 1.15)};
			const double Scale = 1.0 / FMath::Max(1.0, (Four[0] + Four[1] + Four[2] + Four[3]) / 1.15);
			Put(TEXT("Shoulder_Raise"), Four[0] * Scale * (bEight ? 0.64 : 1.0));
			Put(TEXT("Shoulder_Down"), Four[1] * Scale);
			Put(TEXT("Shoulder_Rotate"), Four[2] * Scale * (bEight ? 0.76 : 1.0));
			Put(TEXT("Shoulder_Back"), Four[3] * Scale);
			Put(TEXT("Elbow_Bend"), FMath::Clamp((Degrees(Way(U, E), Way(E, W)) - Degrees(Still(U, E), Still(E, W))) / 95.0, 0.0, 1.1));
		}
		// 몸통: 골반에서 본 가슴의 비틀림, 숙임, 기울임
		const FQuat Trunk = Hips.Inverse() * Ribs;
		const FVector Front = Trunk.RotateVector(FVector(0, 1, 0));
		const double Spin = FMath::Atan2(Front.X, Front.Y);
		const FVector Top = Trunk.RotateVector(FVector(0, 0, 1)), Facing(FMath::Sin(Spin * 0.5), FMath::Cos(Spin * 0.5), 0.0), Left(Facing.Y, -Facing.X, 0.0);
		const double Bow = FMath::RadiansToDegrees(FMath::Atan2(Top | Facing, Top.Z)), Lean = FMath::RadiansToDegrees(FMath::Atan2(Top | Left, Top.Z)), Turn = FMath::RadiansToDegrees(Spin);
		double Five[5] = {FMath::Clamp(Turn / 42.0, 0.0, 1.2), FMath::Clamp(-Turn / 42.0, 0.0, 1.2), FMath::Clamp(Bow / 50.0, 0.0, 1.1), FMath::Clamp(Lean / 28.0, 0.0, 1.1), FMath::Clamp(-Lean / 28.0, 0.0, 1.1)};
		const double Scale = 1.0 / FMath::Max(1.0, (Five[0] + Five[1] + Five[2] + Five[3] + Five[4]) / 1.2);
		const TCHAR* const Names[5] = {TEXT("Torso_Twist_L"), TEXT("Torso_Twist_R"), TEXT("Waist_Compression"), TEXT("Jersey_Stretch_L"), TEXT("Jersey_Stretch_R")};
		for (int32 K = 0; K < 5; ++K)
		{
			// 굽힘과 회전이 겹칠 때 배 중앙의 압축 주름이 과장되지 않도록 한다.
			static const bool bLegacy = FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7"));
			const double Gain = bEight ? (K == 2 ? 0.26 : K < 2 ? 0.42 : 0.64) : bLegacy ? 1.0 : K == 2 ? 0.56 : K < 2 ? 0.78 : 0.9;
			Shapes.Emplace(FName(Names[K]), static_cast<float>(Five[K] * Scale * Gain));
		}
	}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FAnimSingleNodeInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		const USkeletalMeshComponent* Source = CastChecked<UKbuHeroAnim>(Instance)->Source;
		const USkeletalMesh* A = Source ? Source->GetSkeletalMeshAsset() : nullptr;
		const USkeletalMesh* B = Instance->GetSkelMeshComponent()->GetSkeletalMeshAsset();
		bShaped = CastChecked<UKbuHeroAnim>(Instance)->GetCurrentAsset() != nullptr;
		Now.Reset();
		if (!A || !B)
		{
			return;
		}
		if (Known[0] != A || Known[1] != B)
		{
			Known[0] = A;
			Known[1] = B;
			bEight = (B->GetName() == TEXT("SKM_KBU_Show5") || B->GetName() == TEXT("SKM_KBU_Show9") || B->GetName() == TEXT("SKM_KBU_Show10") || B->GetName() == TEXT("SKM_KBU_Show11") || B->GetName() == TEXT("SKM_KBU_Show14") || B->GetName() == TEXT("SKM_KBU_Show16")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore8")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7"));
			const FReferenceSkeleton& Src = A->GetRefSkeleton();
			const FReferenceSkeleton& Dst = B->GetRefSkeleton();
			From = RestPose(Src);
			To = RestPose(Dst);
			bFull = Dst.FindBoneIndex(TEXT("spine_05")) != INDEX_NONE && Dst.FindBoneIndex(TEXT("upperarm_twist_02_l")) != INDEX_NONE;
			Hands[0] = FKbuPalm(Dst, false);
			Hands[1] = FKbuPalm(Dst, true);
			Match.Init(INDEX_NONE, Dst.GetNum());
			Align.Init(FQuat::Identity, Dst.GetNum());
			for (int32 I = 0; I < Dst.GetNum(); ++I)
			{
				const FString Name = Dst.GetBoneName(I).ToString();
				if (!Name.Contains(TEXT("twist")) && !Name.StartsWith(TEXT("root")) && !Name.StartsWith(TEXT("ik_")))
				{
					// 등뼈가 3개인 몸은 5개짜리 마네킹의 아래·가운데·위를 따라간다
					const bool bShort = Dst.FindBoneIndex(TEXT("spine_04")) == INDEX_NONE;
					Match[I] = Src.FindBoneIndex(!bShort ? Dst.GetBoneName(I) : Name == TEXT("spine_02") ? FName(TEXT("spine_03")) : Name == TEXT("spine_03") ? FName(TEXT("spine_05")) : Name == TEXT("head1") ? FName(TEXT("head")) : Dst.GetBoneName(I)); // head1: 받은 파일을 그대로 들여오면 머리 뼈 이름이 이렇게 된다
				}
			}
			for (const auto& Pair : Reach)
			{
				const int32 S0 = Src.FindBoneIndex(Pair[0]), S1 = Src.FindBoneIndex(Pair[1]), D0 = Dst.FindBoneIndex(Pair[0]), D1 = Dst.FindBoneIndex(Pair[1]);
				if (S0 != INDEX_NONE && S1 != INDEX_NONE && D0 != INDEX_NONE && D1 != INDEX_NONE)
				{
					Align[D0] = FQuat::FindBetweenVectors(To[D1].GetLocation() - To[D0].GetLocation(), From[S1].GetLocation() - From[S0].GetLocation());
				}
			}
			for (int32 I = 0; I < Dst.GetNum(); ++I) // 손가락은 손과 함께 돈다
			{
				const FString Name = Dst.GetBoneName(I).ToString();
				if (Match[I] != INDEX_NONE && (Name.StartsWith(TEXT("thumb")) || Name.StartsWith(TEXT("index")) || Name.StartsWith(TEXT("middle")) || Name.StartsWith(TEXT("ring")) || Name.StartsWith(TEXT("pinky"))))
				{
					Align[I] = Align[Dst.GetParentIndex(I)];
				}
			}
		}
		Now = Source->GetComponentSpaceTransforms();
		const auto* Hero = CastChecked<UKbuHeroAnim>(Instance);
		const auto* Lead = Cast<UKbuAnim>(Source->GetAnimInstance());
		Body = Lead && Hero->Weight <= 0.0 ? Lead->Pose : FKbuPose();
		if (Hero->Weight > 0.0 && Hero->Played.Num() == Now.Num())
		{
			for (int32 I = 0; I < Now.Num(); ++I)
			{
				Now[I].BlendWith(Hero->Played[I], Hero->Weight);
			}
		}
		Knob = Hero->Knob;
		BatDir = Hero->BatDir;
		Hold = Hero->Hold;
		bLeft = Hero->bLeft;
		Mitt = Hero->Mitt;
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		const bool bOk = bShaped ? FAnimSingleNodeInstanceProxy::Evaluate(Output) : true;
		if (!bShaped)
		{
			Output.ResetToRefPose();
		}
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		const FReferenceSkeleton& Dst = Bones.GetReferenceSkeleton();
		if (Now.Num() == 0 || Now.Num() != From.Num() || Dst.GetNum() != To.Num())
		{
			return bOk;
		}
		const int32 Num = Output.Pose.GetNumBones();
		auto Mesh = [&](int32 I) { return Bones.MakeMeshPoseIndex(FCompactPoseBoneIndex(I)).GetInt(); };
		auto Find = [&](const TCHAR* Name)
		{
			const int32 Index = Dst.FindBoneIndex(Name);
			return Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
		};
		TArray<FTransform, TMemStackAllocator<>> Space;
		Space.SetNum(Num);
		// 부모부터 차례로 몸 기준 자세를 만든다. Want 가 있으면 그 방향, 없으면 부모를 따라간다
		TArray<FQuat, TMemStackAllocator<>> Want;
		TBitArray<> Has(false, Num);
		Want.SetNum(Num);
		auto Build = [&]()
		{
			for (int32 I = 0; I < Num; ++I)
			{
				FTransform& Local = Output.Pose[FCompactPoseBoneIndex(I)];
				const int32 Parent = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(I)).GetInt();
				if (Has[I])
				{
					Local.SetRotation(Parent == INDEX_NONE ? Want[I] : (Space[Parent].GetRotation().Inverse() * Want[I]).GetNormalized());
				}
				Space[I] = Parent == INDEX_NONE ? Local : Local * Space[Parent];
			}
		};
		Build(); // 체형만 들어간 쉬는 자세
		const int32 Ankle = Find(TEXT("foot_r"));
		const double Lift = Ankle == INDEX_NONE ? 0.0 : To[Mesh(Ankle)].GetLocation().Z - Space[Ankle].GetLocation().Z; // 다리가 길어진 만큼 골반을 올린다
		for (int32 I = 0; I < Num; ++I)
		{
			const int32 M = Mesh(I);
			if (Match[M] != INDEX_NONE)
			{
				Want[I] = Now[Match[M]].GetRotation() * From[Match[M]].GetRotation().Inverse() * Align[M] * To[M].GetRotation();
				Has[I] = true;
			}
		}
		for (int32 H = 0; H < 2 && Body.Form <= 0.0 && Hold <= 0.0; ++H) // 투구가 아닌 자세에서 손끝과 손바닥이 향할 쪽을 정해 준 때
		{
			const TCHAR* Side = H == 0 ? TEXT("r") : TEXT("l");
			const int32 Hand = Find(*FString::Printf(TEXT("hand_%s"), Side));
			if (!Hands[H].bOk || Hand == INDEX_NONE || !Has[Hand] || Body.HandAim[H].IsNearlyZero(0.05) || Body.HandFace[H].IsNearlyZero(0.05))
			{
				continue;
			}
			const FQuat Goal = Hands[H].Facing(Body.HandAim[H].GetSafeNormal(), Body.HandFace[H].GetSafeNormal()) * To[Mesh(Hand)].GetRotation();
			const FQuat More = FQuat::Slerp(FQuat::Identity, Goal * Want[Hand].Inverse(), FMath::Min(1.0, Body.HandAim[H].Size()));
			Want[Hand] = More * Want[Hand];
			for (const TCHAR* Name : {TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")})
			{
				for (const TCHAR* Part : {TEXT("metacarpal"), TEXT("01"), TEXT("02"), TEXT("03")})
				{
					if (const int32 Bone = Find(*FString::Printf(TEXT("%s_%s_%s"), Name, Part, Side)); Bone != INDEX_NONE && Has[Bone])
					{
						Want[Bone] = More * Want[Bone];
					}
				}
			}
		}
		if (Mitt >= 0 && Hold <= 0.0)
		{
			for (const TCHAR* Name : {TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")})
			{
				if (const int32 Bone = Find(*FString::Printf(TEXT("%s_01_%s"), Name, Mitt == 0 ? TEXT("r") : TEXT("l"))); Bone != INDEX_NONE)
				{
					Output.Pose[FCompactPoseBoneIndex(Bone)].SetScale3D(FVector(0.05));
				}
			}
		}
		const int32 Pelvis = Find(TEXT("pelvis"));
		if (Pelvis != INDEX_NONE && Match[Mesh(Pelvis)] != INDEX_NONE)
		{
			const int32 S = Match[Mesh(Pelvis)];
			const FVector Place = Space[Pelvis].GetLocation() + Now[S].GetLocation() - From[S].GetLocation() + FVector(0, 0, Lift);
			const int32 Parent = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(Pelvis)).GetInt();
			Output.Pose[FCompactPoseBoneIndex(Pelvis)].SetTranslation(Parent == INDEX_NONE ? Place : Space[Parent].InverseTransformPosition(Place));
		}
		Build();
		const double Form = FMath::Clamp(Body.Form, 0.0, 1.0);
		double Leg = 1.0; // 마네킹보다 다리가 긴 정도
		if (Form > 0.0 && Pelvis != INDEX_NONE)
		{
			auto Reached = [&](const TArray<FTransform>& Pose, bool bOwn)
			{
				double Sum = 0.0;
				for (int32 K = 0; K < 2; ++K)
				{
					const int32 A = Find(Limbs[0][K]), B = Find(Limbs[0][K + 1]);
					Sum += A == INDEX_NONE || B == INDEX_NONE ? 1.0 : FVector::Dist(bOwn ? Space[A].GetLocation() : Pose[Match[Mesh(A)]].GetLocation(), bOwn ? Space[B].GetLocation() : Pose[Match[Mesh(B)]].GetLocation());
				}
				return Sum;
			};
			Leg = Reached(To, true) / Reached(From, false);
			const int32 Thigh[2] = {Find(TEXT("thigh_r")), Find(TEXT("thigh_l"))}, Neck = Find(TEXT("neck_01"));
			const int32 Back[3] = {Find(TEXT("spine_01")), Find(TEXT("spine_02")), bFull ? Find(TEXT("spine_03")) : Find(TEXT("spine_02"))}; // 등뼈가 5개면 아래 셋
			for (int32 Pass = 0; Pass < 2 && Neck != INDEX_NONE && Back[0] != INDEX_NONE && Back[1] != INDEX_NONE; ++Pass) // 등뼈 수가 달라 덜 숙인 만큼
			{
				const FQuat More = FQuat::FindBetweenVectors(Space[Neck].GetLocation() - (Space[Thigh[0]].GetLocation() + Space[Thigh[1]].GetLocation()) * 0.5, Body.Spine);
				for (int32 K = 0; K < (bFull ? 3 : 2); ++K)
				{
					const int32 B = Back[K];
					Want[B] = FQuat::Slerp(FQuat::Identity, More, Form) * Want[B];
				}
				Build();
			}
			const FVector Root(Body.Root.X * Leg, Body.Root.Y * Leg, 8.0 + (Body.Root.Z - 8.0) * Leg);
			const FVector Place = Space[Pelvis].GetLocation() + (Root - (Space[Thigh[0]].GetLocation() + Space[Thigh[1]].GetLocation()) * 0.5) * Form;
			const int32 Parent = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(Pelvis)).GetInt();
			Output.Pose[FCompactPoseBoneIndex(Pelvis)].SetTranslation(Parent == INDEX_NONE ? Place : Space[Parent].InverseTransformPosition(Place));
			Build();
		}
		// 다리: 같은 방향으로 자기 길이만큼 뻗는다. 디딘 발은 바닥 자리를 지키고 골반이 따라간다
		FVector Step[2] = {FVector::ZeroVector, FVector::ZeroVector}, Fold[2] = {FVector::ZeroVector, FVector::ZeroVector};
		if (const int32 T0 = Find(TEXT("thigh_r")), T1 = Find(TEXT("thigh_l")); Form > 0.0 && Pelvis != INDEX_NONE && T0 != INDEX_NONE && T1 != INDEX_NONE && Ankle != INDEX_NONE)
		{
			const FVector HipLine = Body.Hip.RotateVector(FVector(1, 0, 0)) * (FVector::Dist(Now[Match[Mesh(T0)]].GetLocation(), Now[Match[Mesh(T1)]].GetLocation()) * 0.5);
			FVector Shift = FVector::ZeroVector;
			double Sum = 0.0;
			double Weight[2];
			FVector Free[2], Fixed[2];
			for (int32 H = 0; H < 2; ++H)
			{
				const int32 A = Find(Limbs[H][0]), B = Find(Limbs[H][1]), C = Find(Limbs[H][2]);
				const FVector Hip = Body.Root + HipLine * (H == 0 ? -1.0 : 1.0);
				Fold[H] = Space[A].GetLocation() + (Body.Knee[H] - Hip).GetSafeNormal() * FVector::Dist(Space[A].GetLocation(), Space[B].GetLocation());
				Free[H] = Fold[H] + (Body.Ankle[H] - Body.Knee[H]).GetSafeNormal() * FVector::Dist(Space[B].GetLocation(), Space[C].GetLocation());
				Fixed[H] = FVector(Body.Ankle[H].X * Leg, Body.Ankle[H].Y * Leg, To[Mesh(C)].GetLocation().Z + (Body.Ankle[H].Z - 8.0) * Leg);
				Weight[H] = 1.0 - FMath::SmoothStep(9.0, 24.0, Body.Ankle[H].Z);
				Shift += (Fixed[H] - Free[H]) * Weight[H];
				Sum += Weight[H];
			}
			Shift *= Form / FMath::Max(Sum, 1.0);
			const FVector Place = Space[Pelvis].GetLocation() + Shift;
			const int32 Parent = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(Pelvis)).GetInt();
			Output.Pose[FCompactPoseBoneIndex(Pelvis)].SetTranslation(Parent == INDEX_NONE ? Place : Space[Parent].InverseTransformPosition(Place));
			Build();
			for (int32 H = 0; H < 2; ++H)
			{
				Step[H] = FMath::Lerp(Free[H] + Shift, Fixed[H], Weight[H]);
				Step[H].Z = FMath::Max(Step[H].Z, To[Mesh(Ankle)].GetLocation().Z);
				Fold[H] += Shift;
			}
		}
		// 배트 쥐기: 손마디 줄을 배트에 나란히 돌리고, 배트가 손바닥에 닿는 자리로 손을 옮긴다
		struct FGrip
		{
			int32 Hand = INDEX_NONE;
			int32 Finger[5][3];
			FVector Wrist, Center, Forward, Palm;
		};
		FGrip Grips[2];
		const TCHAR* const Fingers[5] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb")};
		constexpr double Radius = 1.35; // 손잡이 반지름
		for (int32 H = 0; H < 2 && Hold > 0.0; ++H)
		{
			FGrip& G = Grips[H];
			const TCHAR* Side = H == 0 ? TEXT("r") : TEXT("l");
			const int32 Hand = Find(*FString::Printf(TEXT("hand_%s"), Side));
			bool bAll = Hand != INDEX_NONE;
			for (int32 F = 0; F < 5; ++F)
			{
				for (int32 J = 0; J < 3; ++J)
				{
					G.Finger[F][J] = Find(*FString::Printf(TEXT("%s_0%d_%s"), Fingers[F], J + 1, Side));
					bAll = bAll && G.Finger[F][J] != INDEX_NONE;
				}
			}
			if (!bAll)
			{
				continue;
			}
			G.Hand = Hand;
			auto Rest = [&](int32 I) { return Space[Hand].GetRotation().RotateVector(To[Mesh(Hand)].GetRotation().UnrotateVector(To[Mesh(I)].GetLocation() - To[Mesh(Hand)].GetLocation())); };
			const FVector Row = (Rest(G.Finger[0][0]) - Rest(G.Finger[3][0])).GetSafeNormal();
			const FQuat Turn = FQuat::FindBetweenNormals(Row, BatDir);
			const FQuat Rolled = Turn * Want[Hand];
			const FVector Middle = Turn.RotateVector(Rest(G.Finger[1][0]));
			G.Forward = FVector::VectorPlaneProject(Middle, BatDir).GetSafeNormal();
			G.Palm = BatDir ^ G.Forward;
			if ((Turn.RotateVector(Rest(G.Finger[4][2])) | G.Palm) < 0.0)
			{
				G.Palm *= -1.0;
			}
			G.Center = Knob + BatDir * ((H == 1) == bLeft ? 19.2 : 10.4); // 오른손 타자는 오른손이 위
			const double Reaching = Middle | G.Forward;
			G.Wrist = G.Center - G.Palm * (2.3 + Radius) - G.Forward * (Reaching - 0.4) - BatDir * (Middle | BatDir);
			for (int32 I = 0; I < Num; ++I) // 손가락은 편 채로 손을 따라가게 한 뒤 아래에서 감는다
			{
				bool bPart = I == Hand;
				for (int32 P = I; !bPart && P > Hand; P = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(P)).GetInt())
				{
					bPart = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(P)).GetInt() == Hand;
				}
				if (bPart && Has[I])
				{
					Want[I] = FQuat::Slerp(Want[I], Rolled * To[Mesh(Hand)].GetRotation().Inverse() * To[Mesh(I)].GetRotation(), Hold);
				}
			}
		}
		FVector Reachy[2] = {FVector::ZeroVector, FVector::ZeroVector}, Bendy[2] = {FVector::ZeroVector, FVector::ZeroVector};
		for (int32 H = 0; H < 2 && Form > 0.0; ++H) // 팔: 어깨에서 같은 방향으로 뻗는다
		{
			const int32 A = Find(Limbs[2 + H][0]), B = Find(Limbs[2 + H][1]), C = Find(Limbs[2 + H][2]);
			if (A != INDEX_NONE && B != INDEX_NONE && C != INDEX_NONE)
			{
				Bendy[H] = Space[A].GetLocation() + (Body.Elbow[H] - Body.Shoulder[H]).GetSafeNormal() * FVector::Dist(Space[A].GetLocation(), Space[B].GetLocation());
				Reachy[H] = Bendy[H] + (Body.Hand[H] - Body.Elbow[H]).GetSafeNormal() * FVector::Dist(Space[B].GetLocation(), Space[C].GetLocation());
			}
		}
		FQuat Turned[2] = {FQuat::Identity, FQuat::Identity}; // 손을 쉬는 자세에서 돌린 만큼
		const bool bHands = Form > 0.0 && Hands[0].bOk && Hands[1].bOk && !Body.HandAim[0].IsNearlyZero() && !Body.HandAim[1].IsNearlyZero();
		for (int32 H = 0; H < 2 && bHands; ++H)
		{
			Turned[H] = Hands[H].Facing(Body.HandAim[H], Body.HandFace[H]);
		}
		if (bHands && Body.Joined > 0.0 && Body.Held >= 0) // 공이 글러브 주머니에 들어가 있게 두 손목 사이를 정한다
		{
			const int32 T = Body.Held, G = 1 - T;
			const FVector Pocket = Turned[G].RotateVector(Hands[G].Out * 11.4 + Hands[G].Row * 2.6 + Hands[G].Palm * 5.4);
			const FVector Apart = Pocket - Turned[T].RotateVector(Hands[T].Ball), Mine = Reachy[T];
			Reachy[G] = FMath::Lerp(Reachy[G], Mine - Apart, Body.Joined); // 던지는 손이 기준
		}
		// 팔이 짧아 배트에 못 닿는 만큼 골반과 윗몸이 따라간다
		for (int32 Pass = 0; Pass < 3 && Hold > 0.0 && Form <= 0.0 && Pelvis != INDEX_NONE; ++Pass)
		{
			FVector Short = FVector::ZeroVector;
			int32 Count = 0;
			for (int32 H = 0; H < 2; ++H)
			{
				const int32 A = Find(Limbs[2 + H][0]), B = Find(Limbs[2 + H][1]), C = Find(Limbs[2 + H][2]);
				if (Grips[H].Hand != INDEX_NONE && A != INDEX_NONE && B != INDEX_NONE && C != INDEX_NONE)
				{
					const FVector Way = Grips[H].Wrist - Space[A].GetLocation();
					const double Lack = Way.Size() - (FVector::Dist(Space[A].GetLocation(), Space[B].GetLocation()) + FVector::Dist(Space[B].GetLocation(), Space[C].GetLocation()) - 0.5);
					if (Lack > 0.0)
					{
						Short += Way.GetSafeNormal() * Lack * Hold;
						++Count;
					}
				}
			}
			const int32 Low = Find(TEXT("spine_01")), Neck = Find(TEXT("neck_01"));
			if (Count == 0 || Low == INDEX_NONE || Neck == INDEX_NONE)
			{
				break;
			}
			Short /= Count;
			const FVector Hips = Space[Pelvis].GetLocation() + FVector(Short.X, Short.Y, FMath::Min(Short.Z, 0.0)) * 0.4;
			const int32 Parent = Output.Pose.GetParentBoneIndex(FCompactPoseBoneIndex(Pelvis)).GetInt();
			Output.Pose[FCompactPoseBoneIndex(Pelvis)].SetTranslation(Parent == INDEX_NONE ? Hips : Space[Parent].InverseTransformPosition(Hips));
			const FVector Lever = Space[Neck].GetLocation() - Space[Low].GetLocation();
			const FQuat Bow = FQuat::FindBetweenVectors(Lever, Lever + Short * 0.6);
			for (const TCHAR* Name : {TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("clavicle_r"), TEXT("clavicle_l")})
			{
				if (const int32 Bone = Find(Name); Bone != INDEX_NONE)
				{
					Want[Bone] = Bow * Want[Bone];
				}
			}
			Build();
		}
		// 이 몸은 마네킹보다 가슴이 두껍고 팔이 짧다. 몸 앞을 가로지르는 팔은 어깨를 앞으로 내밀고 팔꿈치를 가슴 밖으로 돌린다
		const int32 Chest = Find(bFull ? TEXT("spine_05") : TEXT("spine_03"));
		const FVector Ahead = Chest == INDEX_NONE ? FVector(0, 1, 0) : (Want[Chest] * To[Mesh(Chest)].GetRotation().Inverse()).RotateVector(FVector(0, 1, 0)).GetSafeNormal();
		FVector Aside = FVector::ZeroVector; // 오른어깨에서 왼어깨 쪽
		if (const int32 A = Find(Limbs[2][0]), B = Find(Limbs[3][0]); Chest != INDEX_NONE && A != INDEX_NONE && B != INDEX_NONE && Form < 1.0)
		{
			Aside = (Space[B].GetLocation() - Space[A].GetLocation()).GetSafeNormal();
			for (int32 H = 0; H < 2; ++H)
			{
				const int32 Arm = H == 0 ? A : B, Collar = Find(H == 0 ? TEXT("clavicle_r") : TEXT("clavicle_l")), Hand = Find(Limbs[2 + H][2]);
				if (Collar == INDEX_NONE || Hand == INDEX_NONE || Match[Mesh(Hand)] == INDEX_NONE)
				{
					continue;
				}
				const FVector Goal = Grips[H].Hand != INDEX_NONE ? FMath::Lerp(Now[Match[Mesh(Hand)]].GetLocation(), Grips[H].Wrist, Hold) : Now[Match[Mesh(Hand)]].GetLocation();
				const double Across = (Goal - Space[Arm].GetLocation()).GetSafeNormal() | (H == 0 ? Aside : -Aside);
				const FVector Bone = Space[Arm].GetLocation() - Space[Collar].GetLocation();
				const double Push = 0.42 * FMath::SmoothStep(0.2, 0.9, Across) * (1.0 - Form);
				Want[Collar] = FQuat((Bone ^ Ahead).GetSafeNormal(), Push) * Want[Collar];
			}
			Build();
		}
		bool bBent = false;
		for (int32 L = 0; L < 4; ++L)
		{
			int32 B[3], S[3];
			bool bAll = true;
			for (int32 K = 0; K < 3; ++K)
			{
				B[K] = Find(Limbs[L][K]);
				S[K] = B[K] == INDEX_NONE ? INDEX_NONE : Match[Mesh(B[K])];
				bAll = bAll && S[K] != INDEX_NONE;
			}
			if (!bAll)
			{
				continue;
			}
			FVector Target = Now[S[2]].GetLocation();
			if (L < 2)
			{
				Target.Z += To[Mesh(B[2])].GetLocation().Z - From[S[2]].GetLocation().Z; // 발목 높이가 다르다
			}
			if (L >= 2 && Grips[L - 2].Hand != INDEX_NONE)
			{
				Target = FMath::Lerp(Target, Grips[L - 2].Wrist, Hold);
			}
			FVector Pole = Now[S[1]].GetLocation();
			if (Form > 0.0)
			{
				const int32 H = L % 2;
				Target = FMath::Lerp(Target, L < 2 ? Step[H] : Reachy[H], Form);
				Pole = FMath::Lerp(Pole, L < 2 ? Fold[H] : Bendy[H], Form);
			}
			FTransform Root = Space[B[0]], Joint = Space[B[1]], End = Space[B[2]];
			const FVector Old[3] = {Root.GetLocation(), Joint.GetLocation(), End.GetLocation()};
			AnimationCore::SolveTwoBoneIK(Root, Joint, End, Pole, Target, false, 1.0, 1.0);
			if (L >= 2 && !Aside.IsZero())
			{
				const FVector From0 = Joint.GetLocation() - Space[Chest].GetLocation();
				const double Inside = FMath::SmoothStep(0.0, 10.0, 20.0 - (From0 | Ahead)) * (1.0 - FMath::SmoothStep(12.0, 22.0, FMath::Abs(From0 | Aside))) * (1.0 - Form);
				const FVector Line = (End.GetLocation() - Root.GetLocation()).GetSafeNormal();
				const FVector Mid = Root.GetLocation() + Line * ((Joint.GetLocation() - Root.GetLocation()) | Line);
				const FVector Is = Joint.GetLocation() - Mid, Out = FVector::VectorPlaneProject(Ahead - FVector(0, 0, 0.7), Line).GetSafeNormal();
				if (Inside > 0.0 && Is.Size() > 0.5 && !Out.IsZero())
				{
					Joint.SetLocation(Mid + FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Is, Out), Inside).RotateVector(Is));
				}
			}
			Want[B[0]] = FQuat::FindBetweenVectors(Old[1] - Old[0], Joint.GetLocation() - Root.GetLocation()) * Want[B[0]];
			Want[B[1]] = FQuat::FindBetweenVectors(Old[2] - Old[1], End.GetLocation() - Joint.GetLocation()) * Want[B[1]];
			if (L >= 2 && !Aside.IsZero()) // 위팔이 어깨에서 비틀린 정도를 줄인다. 많이 비틀리면 소매가 꼬인다
			{
				const FQuat Trunk = Want[Chest] * To[Mesh(Chest)].GetRotation().Inverse(), RestArm = To[Mesh(B[0])].GetRotation();
				const FVector Along = (To[Mesh(B[1])].GetLocation() - To[Mesh(B[0])].GetLocation()).GetSafeNormal();
				FQuat Swing, Twist;
				(Trunk.Inverse() * Want[B[0]] * RestArm.Inverse()).ToSwingTwist(Along, Swing, Twist);
				const double Turn = FMath::UnwindRadians(2.0 * FMath::Atan2(FVector(Twist.X, Twist.Y, Twist.Z) | Along, Twist.W));
				constexpr double Most = 0.6;
				Want[B[0]] = FQuat::Slerp(Want[B[0]], Trunk * Swing * FQuat(Along, Most * FMath::Tanh(Turn / Most)) * RestArm,
					1.0 - Form + (bEight ? 0.52 * Form * (1.0 - FMath::SmoothStep(2.2, 3.1, FMath::Abs(Turn))) : 0.0));
			}
			bBent = true;
		}
		if (bBent)
		{
			Build();
		}
		for (int32 H = 0; H < 2 && bHands; ++H)
		{
			const TCHAR* Side = H == 0 ? TEXT("r") : TEXT("l");
			const int32 Hand = Find(Limbs[2 + H][2]), Fore = Find(Limbs[2 + H][1]), Roll = Find(*FString::Printf(TEXT("lowerarm_twist_01_%s"), Side));
			if (Hand == INDEX_NONE || Fore == INDEX_NONE)
			{
				continue;
			}
			// 손목이 돌아간 만큼 아래팔도 나눠 돈다
			const FQuat Carried = Want[Fore] * To[Mesh(Fore)].GetRotation().Inverse();
			const FVector Along = (Space[Hand].GetLocation() - Space[Fore].GetLocation()).GetSafeNormal();
			FQuat Swing, Twist;
			(Turned[H] * Carried.Inverse()).ToSwingTwist(Along, Swing, Twist);
			Twist = Twist.W < 0.0 ? FQuat(-Twist.X, -Twist.Y, -Twist.Z, -Twist.W) : Twist;
			Want[Fore] = FQuat::Slerp(FQuat::Identity, Twist, 0.3 * Form) * Want[Fore];
			if (Roll != INDEX_NONE)
			{
				Want[Roll] = FQuat::Slerp(FQuat::Identity, Twist, 0.7 * Form) * Carried * To[Mesh(Roll)].GetRotation();
				Has[Roll] = true;
			}
			auto Turn = [&](int32 Bone, const FQuat& More)
			{
				const FQuat New = More * Turned[H] * To[Mesh(Bone)].GetRotation();
				Want[Bone] = Has[Bone] ? FQuat::Slerp(Want[Bone], New, Form) : New;
				Has[Bone] = true;
			};
			Turn(Hand, FQuat::Identity);
			for (int32 F = 0; F < 4; ++F) // 손바닥 속 뼈
			{
				if (const int32 Bone = Find(*FString::Printf(TEXT("%s_metacarpal_%s"), Fingers[F], Side)); Bone != INDEX_NONE)
				{
					Turn(Bone, FQuat::Identity);
				}
			}
			const FVector Out = Turned[H].RotateVector(Hands[H].Out), Palm = Turned[H].RotateVector(Hands[H].Palm), Row = Turned[H].RotateVector(Hands[H].Row);
			const FVector Ball = Turned[H].RotateVector(Hands[H].Ball), Axis = Out ^ Palm;
			const bool bBall = H == Body.Held;
			constexpr double Size = 3.65; // 공 반지름
			for (int32 F = 0; F < 5; ++F)
			{
				int32 Bone[3];
				FVector P[4];
				bool bAll = true;
				for (int32 J = 0; J < 3; ++J)
				{
					Bone[J] = Find(*FString::Printf(TEXT("%s_0%d_%s"), Fingers[F], J + 1, Side));
					bAll = bAll && Bone[J] != INDEX_NONE;
					P[J] = bAll ? Turned[H].RotateVector(To[Mesh(Bone[J])].GetLocation() - Hands[H].Wrist.GetLocation()) : FVector::ZeroVector;
				}
				if (!bAll)
				{
					continue;
				}
				P[3] = P[2] + (P[2] - P[1]).GetSafeNormal() * (F == 4 ? 2.4 : 2.1);
				FQuat Bend[3] = {FQuat::Identity, FQuat::Identity, FQuat::Identity};
				auto Rotate = [&](int32 J, const FQuat& Q)
				{
					for (int32 K = J; K < 3; ++K)
					{
						Bend[K] = Q * Bend[K];
						P[K + 1] = P[J] + Q.RotateVector(P[K + 1] - P[J]);
					}
				};
				if (bBall && F < 2 && Body.FingerSpread != 0.0)
				{
					const FVector Across = FVector::VectorPlaneProject(Row, Out).GetSafeNormal();
					const double Spread = FMath::DegreesToRadians(Body.FingerSpread * (F == 0 ? 1.0 : -1.0));
					Rotate(0, FQuat((Out ^ Across).GetSafeNormal(), Spread));
				}
				if (F == 4 && bBall) // 엄지는 공 아래를 받친다
				{
					const FVector Goal = Ball + (Palm * 0.68 + Row * 0.55 - Out * 0.48).GetSafeNormal() * (Size + 0.8);
					for (int32 Pass = 0; Pass < 6; ++Pass)
					{
						for (int32 J = 2; J >= 0; --J)
						{
							FVector Way;
							double Angle;
							FQuat::FindBetweenVectors(P[3] - P[J], Goal - P[J]).ToAxisAndAngle(Way, Angle);
							Rotate(J, FQuat(Way, FMath::Min(Angle, J == 0 ? 0.25 : 0.12)));
						}
					}
				}
				else if (F < 4)
				{
					const double Loose[2][3] = {{14, 20, 12}, {38, 52, 34}}; // 빈손, 공 옆에 접은 약지·새끼
					const double Thick[3] = {1.05, 0.95, 0.8};
					for (int32 J = 0; J < 3; ++J)
					{
						double Angle = Loose[bBall ? 1 : 0][J] * (bBall && F == 3 ? 1.5 : 1.0);
						if (bBall && F < 3) // 마디 끝이 공에 닿을 때까지 굽힌다
						{
							for (double Try = -25.0; Try < (F < 2 ? 80.0 : Angle); Try += 1.0)
							{
								const FVector End = P[J] + FQuat(Axis, FMath::DegreesToRadians(Try)).RotateVector(P[J + 1] - P[J]);
								if (FVector::Dist(End, Ball) <= Size + Thick[J] || FVector::Dist((End + P[J]) * 0.5, Ball) <= Size + Thick[J] * 0.9)
								{
									Angle = Try;
									break;
								}
							}
						}
						Rotate(J, FQuat(Axis, FMath::DegreesToRadians(Angle)));
					}
				}
				for (int32 J = 0; J < 3; ++J)
				{
					Turn(Bone[J], Bend[J]);
				}
			}
		}
		if (bHands)
		{
			Build();
		}
		// 마디마다 배트 축에서 살 두께만큼 떨어진 자리로 굽힌다
		for (int32 J = 0; J < 3 && Hold > 0.0; ++J)
		{
			for (const FGrip& G : Grips)
			{
				for (int32 F = 0; F < 5 && G.Hand != INDEX_NONE; ++F)
				{
					const bool bThumb = F == 4;
					const int32 Bone = G.Finger[F][J];
					const FVector P = Space[Bone].GetLocation();
					const FVector Dir = J < 2 ? Space[G.Finger[F][J + 1]].GetLocation() - P : (P - Space[G.Finger[F][1]].GetLocation()).GetSafeNormal() * 2.3;
					const double Along = Dir.Size() * (bThumb ? 0.45 - 0.2 * J : 0.0);
					const double Length = FMath::Sqrt(FMath::Max(Dir.SizeSquared() - Along * Along, 0.01));
					const FVector Out = FVector::VectorPlaneProject(P - G.Center, BatDir);
					const double Far = FMath::Max(Out.Size(), 0.1);
					const double Thick[2][3] = {{1.75, 1.45, 0.85}, {2.3, 1.6, 1.1}};
					const double Near = FMath::Clamp(Radius + Thick[bThumb][J], FMath::Abs(Far - Length) + 0.01, Far + Length - 0.01);
					const double Angle = FMath::Acos(FMath::Clamp((Far * Far + Near * Near - Length * Length) / (2.0 * Far * Near), -1.0, 1.0));
					const FVector Axis = (-G.Palm ^ G.Forward).GetSafeNormal() * (bThumb ? -1.0 : 1.0); // 손등에서 손끝 쪽으로, 엄지는 반대로
					const FVector Next = G.Center + BatDir * (((P - G.Center) | BatDir) + Along) + FQuat(Axis, Angle).RotateVector(Out / Far) * Near;
					const FQuat Bend = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Dir, Next - P), Hold);
					for (int32 K = J; K < 3; ++K)
					{
						Want[G.Finger[F][K]] = Bend * Want[G.Finger[F][K]];
					}
				}
			}
			Build();
		}
		if (bFull) // 비틀림 뼈: 몸 쪽은 덜, 관절 끝 쪽은 다 돈다. 살과 소매가 사탕 봉지처럼 꼬이지 않는다
		{
			const int32 Hips = Pelvis, Ribs = Find(TEXT("spine_05"));
			auto Spun = [&](int32 I) { return Space[I].GetRotation() * To[Mesh(I)].GetRotation().Inverse(); };
			auto Along = [&](int32 I, int32 J) { return (To[Mesh(J)].GetLocation() - To[Mesh(I)].GetLocation()).GetSafeNormal(); };
			auto Split = [&](const FQuat& Q, const FVector& Axis, FQuat& Swing)
			{
				FQuat Twist;
				Q.ToSwingTwist(Axis, Swing, Twist);
				return FMath::UnwindRadians(2.0 * FMath::Atan2(FVector(Twist.X, Twist.Y, Twist.Z) | Axis, Twist.W));
			};
			for (int32 L = 0; L < 4; ++L)
			{
				const int32 A = Find(Limbs[L][0]), B = Find(Limbs[L][1]), C = Find(Limbs[L][2]), Base = L < 2 ? Hips : Ribs;
				if (A == INDEX_NONE || B == INDEX_NONE || C == INDEX_NONE || Base == INDEX_NONE)
				{
					continue;
				}
				const TCHAR* Side = L % 2 == 0 ? TEXT("r") : TEXT("l");
				const FQuat Trunk = Spun(Base), Upper = Spun(A), Lower = Spun(B), Tip = Spun(C);
				FQuat Swing;
				const FVector Axis = Along(A, B), Next = Along(B, C);
				const double Roll = Split(Trunk.Inverse() * Upper, Axis, Swing);
				FQuat Bent;
				const double Wrist = Split(Lower.Inverse() * Tip, Next, Bent);
				for (int32 K = 1; K <= 2; ++K)
				{
					const int32 T = Find(*FString::Printf(TEXT("%s_twist_0%d_%s"), L < 2 ? TEXT("thigh") : TEXT("upperarm"), K, Side)), D = Find(*FString::Printf(TEXT("%s_twist_0%d_%s"), L < 2 ? TEXT("calf") : TEXT("lowerarm"), K, Side));
					if (T != INDEX_NONE)
					{
						const double Part = ((To[Mesh(T)].GetLocation() - To[Mesh(A)].GetLocation()) | Axis) / FVector::Dist(To[Mesh(A)].GetLocation(), To[Mesh(B)].GetLocation()) < 0.42 ? 0.12 : 0.5;
						Want[T] = Trunk * Swing * FQuat(Axis, Roll * Part) * To[Mesh(T)].GetRotation();
						Has[T] = true;
					}
					if (D != INDEX_NONE)
					{
						const double Part = FMath::Clamp(((To[Mesh(D)].GetLocation() - To[Mesh(B)].GetLocation()) | Next) / FVector::Dist(To[Mesh(B)].GetLocation(), To[Mesh(C)].GetLocation()), 0.0, 1.0);
						Want[D] = Lower * FQuat(Next, Wrist * Part * (L < 2 ? 0.5 : 1.0)) * To[Mesh(D)].GetRotation();
						Has[D] = true;
					}
				}
			}
			Build();
		}
		Correct(Space, Find, Bones);
		return bOk;
	}
};
}

FKbuPalm::FKbuPalm(const FReferenceSkeleton& Bones, bool bLeft)
{
	auto Rest = [&](const TCHAR* Name)
	{
		const int32 Bone = Bones.FindBoneIndex(*FString::Printf(TEXT("%s_%s"), Name, bLeft ? TEXT("l") : TEXT("r")));
		bOk = bOk && Bone != INDEX_NONE;
		FTransform T = FTransform::Identity;
		for (int32 B = Bone; B != INDEX_NONE; B = Bones.GetParentIndex(B))
		{
			T = T * Bones.GetRefBonePose()[B];
		}
		return T;
	};
	bOk = true;
	Wrist = Rest(TEXT("hand"));
	const FVector Middle = Rest(TEXT("middle_01")).GetLocation(), Index = Rest(TEXT("index_01")).GetLocation();
	Out = (Middle - Wrist.GetLocation()).GetSafeNormal();
	Row = FVector::VectorPlaneProject(Index - Rest(TEXT("pinky_01")).GetLocation(), Out).GetSafeNormal();
	Palm = Row ^ Out;
	Palm *= ((Rest(TEXT("thumb_03")).GetLocation() - Middle) | Palm) < 0.0 ? -1.0 : 1.0;
	Ball = (Middle + Index) * 0.5 - Wrist.GetLocation() + Out * 2.6 + Palm * 4.6; // 검지와 중지 가운데 아래
}

FQuat FKbuPalm::Facing(const FVector& ToFingers, const FVector& ToPalm) const
{
	return FRotationMatrix::MakeFromXZ(ToFingers, ToPalm).ToQuat() * FRotationMatrix::MakeFromXZ(Out, Palm).ToQuat().Inverse();
}

void FKbuTake::Load(USkeletalMeshComponent& Player)
{
	const FReferenceSkeleton& Bones = Player.GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 Frames = FMath::FloorToInt(Player.GetSingleNodeInstance()->GetLength() * Rate + 0.01) + 1;
	for (int32 I = 0; I < Frames; ++I)
	{
		Player.SetPosition(I / Rate, false);
		Player.TickAnimation(0.0f, false);
		Player.RefreshBoneTransforms();
		Pose.Emplace(Player.GetComponentSpaceTransforms());
		auto Where = [&](const TCHAR* Name) { return Pose.Last()[Bones.FindBoneIndex(Name)].GetLocation(); };
		FVector Along = FVector::ZeroVector, Center = FVector::ZeroVector;
		for (const TCHAR* Side : {TEXT("r"), TEXT("l")})
		{
			auto Bone = [&](const TCHAR* Part) { return Where(*FString::Printf(TEXT("%s_%s"), Part, Side)); };
			const FVector Row = (Bone(TEXT("index_01")) - Bone(TEXT("pinky_01"))).GetSafeNormal(); // 새끼에서 검지로 가는 방향이 배트 머리 쪽이다
			FVector Palm = (Row ^ (Bone(TEXT("middle_01")) - Bone(TEXT("hand")))).GetSafeNormal();
			Palm *= ((Bone(TEXT("thumb_03")) - Bone(TEXT("middle_01"))) | Palm) < 0.0 ? -1.0 : 1.0;
			Along += Row;
			Center += (Bone(TEXT("index_01")) + Bone(TEXT("pinky_01"))) * 0.25 + Palm * 1.8;
		}
		Dir.Add(Along.GetSafeNormal());
		Knob.Add(Center);
	}
	for (int32 Pass = 0; Pass < 4; ++Pass) // 손가락 떨림이 배트 머리에서 커지지 않게
	{
		const TArray<FVector> D = Dir, C = Knob;
		for (int32 I = 1; I + 1 < Frames; ++I)
		{
			Dir[I] = (D[I - 1] + D[I] * 2.0 + D[I + 1]).GetSafeNormal();
			Knob[I] = (C[I - 1] + C[I] * 2.0 + C[I + 1]) * 0.25;
		}
	}
	for (int32 I = 0; I < Frames; ++I)
	{
		Knob[I] -= Dir[I] * 14.8;
	}
}

void FKbuTake::Move(const FTransform& Place)
{
	for (int32 I = 0; I < Pose.Num(); ++I)
	{
		for (FTransform& T : Pose[I])
		{
			T = T * Place;
		}
		Knob[I] = Place.TransformPosition(Knob[I]);
		Dir[I] = Place.TransformVectorNoScale(Dir[I]);
	}
}

void FKbuTake::Sample(double Time, TArray<FTransform>& Out, FVector& OutKnob, FVector& OutDir) const
{
	const double Frame = FMath::Clamp(Time * Rate, 0.0, Pose.Num() - 1.0);
	const int32 A = FMath::FloorToInt(Frame), B = FMath::Min(A + 1, Pose.Num() - 1);
	Out = Pose[A];
	for (int32 I = 0; I < Out.Num(); ++I)
	{
		Out[I].BlendWith(Pose[B][I], Frame - A);
	}
	OutKnob = FMath::Lerp(Knob[A], Knob[B], Frame - A);
	OutDir = FMath::Lerp(Dir[A], Dir[B], Frame - A).GetSafeNormal();
}

FVector FKbuTake::At(const USkeletalMeshComponent& Player, int32 Frame, const TCHAR* Bone) const
{
	return Pose[Frame][Player.GetSkeletalMeshAsset()->GetRefSkeleton().FindBoneIndex(Bone)].GetLocation();
}

void UKbuHeroAnim::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("KbuNoMorph")); // 화면 확인용: 보정 모프를 끄고 본다
	for (const TPair<FName, float>& Shape : GetProxyOnGameThread<FKbuHeroProxy>().Shapes)
	{
		GetSkelMeshComponent()->SetMorphTarget(Shape.Key, bOff ? 0.0f : Shape.Value);
	}
}

FAnimInstanceProxy* UKbuHeroAnim::CreateAnimInstanceProxy()
{
	return new FKbuHeroProxy(this);
}
