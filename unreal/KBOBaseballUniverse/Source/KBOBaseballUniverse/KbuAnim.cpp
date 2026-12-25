#include "KbuAnim.h"

#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "TwoBoneIK.h"

namespace
{
struct FPoseKey
{
	double T;
	FKbuPose Pose;
};

FKbuPose Sample(TConstArrayView<FPoseKey> Keys, double T)
{
	if (T <= Keys[0].T)
	{
		return Keys[0].Pose;
	}
	for (int32 I = 1; I < Keys.Num(); ++I)
	{
		if (T < Keys[I].T)
		{
			const double K = (T - Keys[I - 1].T) / (Keys[I].T - Keys[I - 1].T);
			return FKbuPose::Mix(Keys[I - 1].Pose, Keys[I].Pose, K * K * (3.0 - 2.0 * K));
		}
	}
	return Keys.Last().Pose;
}

// 오른손 기준으로 만든 자세를 왼손잡이용으로 뒤집는다
FKbuPose Mirror(const FKbuPose& P)
{
	const FVector M(-1, 1, 1);
	FKbuPose Out = P;
	Out.Pelvis *= M;
	Out.Twist = -P.Twist;
	Out.Side = -P.Side;
	Out.BatDir *= M;
	for (int32 I = 0; I < 2; ++I)
	{
		Out.Hand[I] = P.Hand[1 - I] * M;
		Out.HandWeight[I] = P.HandWeight[1 - I];
		Out.Palm[I] = P.Palm[1 - I] * M;
		Out.PalmWeight[I] = P.PalmWeight[1 - I];
		Out.Fingers[I] = P.Fingers[1 - I] * M;
		Out.Foot[I] = P.Foot[1 - I] * M;
	}
	return Out;
}
} // namespace

FKbuPose FKbuPose::Mix(const FKbuPose& A, const FKbuPose& B, double K)
{
	FKbuPose Out;
	Out.Pelvis = FMath::Lerp(A.Pelvis, B.Pelvis, K);
	Out.Lean = FMath::Lerp(A.Lean, B.Lean, K);
	Out.Twist = FMath::Lerp(A.Twist, B.Twist, K);
	Out.Tilt = FMath::Lerp(A.Tilt, B.Tilt, K);
	Out.Side = FMath::Lerp(A.Side, B.Side, K);
	Out.BatDir = FMath::Lerp(A.BatDir, B.BatDir, K).GetSafeNormal(UE_SMALL_NUMBER, B.BatDir);
	for (int32 I = 0; I < 2; ++I)
	{
		Out.Hand[I] = FMath::Lerp(A.Hand[I], B.Hand[I], K);
		Out.HandWeight[I] = FMath::Lerp(A.HandWeight[I], B.HandWeight[I], K);
		Out.Palm[I] = FMath::Lerp(A.Palm[I].GetSafeNormal() * A.PalmWeight[I], B.Palm[I].GetSafeNormal() * B.PalmWeight[I], K); // 방향만 쓴다
		Out.PalmWeight[I] = FMath::Lerp(A.PalmWeight[I], B.PalmWeight[I], K);
		Out.Fingers[I] = FMath::Lerp(A.Fingers[I], B.Fingers[I], K);
		Out.Foot[I] = FMath::Lerp(A.Foot[I], B.Foot[I], K);
	}
	return Out;
}

FKbuPose FKbuPose::Pitching(double PitchClock, bool bLeftHanded, const FVector& Release, double ArmAngle)
{
	auto Make = [](const FVector& Throw, const FVector& Glove, const FVector& Pelvis, double Twist, double Lean, const FVector& LeadFoot, const FVector& RearFoot, double Weight = 1.0)
	{
		FKbuPose P;
		P.Hand[0] = Throw;
		P.Hand[1] = Glove;
		P.HandWeight[0] = P.HandWeight[1] = Weight;
		P.Pelvis = Pelvis;
		P.Twist = Twist;
		P.Lean = Lean;
		P.Foot[0] = RearFoot;
		P.Foot[1] = LeadFoot;
		return P;
	};
	const FVector Point = bLeftHanded ? Release * FVector(-1, 1, 1) : Release;
	const FVector Zero = FVector::ZeroVector;
	const double Low = FMath::Clamp((45.0 - ArmAngle) / 40.0, 0.0, 1.0);   // 1 = 사이드암
	const double Under = FMath::Clamp((-ArmAngle) / 35.0, 0.0, 1.0);       // 1 = 언더핸드
	const FVector Cock = FMath::Lerp(FMath::Lerp(FVector(-48, 18, 182), FVector(-74, -6, 128), Low), FVector(-70, -18, 84), Under);
	const double Bend = 24.0 + 6.0 * Low + 26.0 * Under;
	FPoseKey Keys[] = {
		{-1.40, Make(FVector(-4, 27, 125), FVector(5, 30, 125), Zero, 0, 0, Zero, Zero)},
		{-0.85, Make(FVector(-5, 25, 138), FVector(4, 29, 138), FVector(0, 0, -3), 38, 0, FVector(-12, 22, 75), Zero)},
		{-0.38, Make(FVector(-58, -40, 125), FVector(18, 68, 138), FVector(0, 40, -14), 58, 5, FVector(0, 95, 12), Zero)},
		{-0.10, Make(Cock, FVector(22, 85, 130), FVector(0, 66, -22), 20, 8, FVector(0, 125, 0), Zero)},
		{0.00, Make(Point, FVector(25, 70, 115), FVector(0, 76, -24 - 12 * Under), -14, Bend, FVector(0, 125, 0), FVector(0, 25, 12))},
		{0.22, Make(FVector(22, 125, 62), FVector(38, 60, 105), FVector(0, 88, -26), -48, 52, FVector(0, 125, 0), FVector(-10, 75, 30))},
		{0.75, Make(FVector(-22, 110, 95), FVector(24, 112, 95), FVector(0, 75, -16), 0, 18, FVector(0, 85, 0), FVector(0, 70, 0))},
		{1.50, Make(FVector(-25, 20, 90), FVector(25, 20, 90), Zero, 0, 0, Zero, Zero, 0.0)},
	};
	// 위로 던질수록 윗몸이 글러브 쪽으로, 옆·아래로 던질수록 던지는 팔 쪽으로 기운다
	const double Roll = FMath::Lerp(16.0, -8.0, Low) - 14.0 * Under;
	Keys[3].Pose.Side = Roll * 0.7;
	Keys[4].Pose.Side = Roll;
	Keys[5].Pose.Side = Roll * 0.5;
	const FKbuPose P = Sample(Keys, PitchClock);
	return bLeftHanded ? Mirror(P) : P;
}

FKbuPose FKbuPose::Throwing(double Clock, bool bLeftHanded, bool bTurn)
{
	auto Make = [](const FVector& Throw, const FVector& Glove, double Twist, double Lean, const FVector& LeadFoot, double Weight = 1.0)
	{
		FKbuPose P;
		P.Hand[0] = Throw;
		P.Hand[1] = Glove;
		P.HandWeight[0] = P.HandWeight[1] = Weight;
		P.Twist = Twist;
		P.Lean = Lean;
		P.Foot[1] = LeadFoot;
		P.Pelvis = FVector(0, LeadFoot.Y * 0.4, -LeadFoot.Y * 0.12);
		return P;
	};
	const FPoseKey Keys[] = {
		{-0.40, Make(FVector(-8, 28, 118), FVector(6, 30, 118), 15, 4, FVector::ZeroVector)},
		{-0.15, Make(FVector(-52, -30, 138), FVector(20, 62, 135), 48, 0, FVector(0, 32, 6))},
		{0.00, Make(FVector(-35, 45, 178), FVector(22, 45, 125), -8, 12, FVector(0, 45, 0))},
		{0.18, Make(FVector(15, 70, 85), FVector(32, 25, 110), -35, 28, FVector(0, 45, 0))},
		{0.60, Make(FVector(-25, 20, 90), FVector(25, 20, 90), 0, 0, FVector::ZeroVector, 0.0)},
	};
	FKbuPose P = Sample(Keys, Clock);
	if (bTurn) // 주자를 피해 뛰어오른다
	{
		const double Hop = 30.0 * FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((Clock + 0.2) / 0.5, 0.0, 1.0));
		P.Pelvis.Z += Hop;
		P.Foot[0] += FVector(0, -10, Hop * 1.3);
		P.Foot[1] += FVector(0, 0, Hop * 1.1);
	}
	return bLeftHanded ? Mirror(P) : P;
}

namespace
{
// 0 → 1 → 0: From 부터 In 까지 들어가고 Out 부터 To 까지 나온다
double Envelope(double T, double From, double In, double Out, double To)
{
	const double K = FMath::Min(FMath::Clamp((T - From) / (In - From), 0.0, 1.0), FMath::Clamp((To - T) / (To - Out), 0.0, 1.0));
	return K * K * (3.0 - 2.0 * K);
}
} // namespace

FKbuPose FKbuPose::Sliding(double Clock)
{
	FKbuPose P;
	P.Tilt = -78.0;
	P.Lean = 42.0; // 윗몸은 세운다
	P.Hand[0] = FVector(-62, -22, 118);
	P.Hand[1] = FVector(58, 18, 142);
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	P.Foot[0] = FVector(14, 12, 34); // 접은 다리
	P.Foot[1] = FVector(-4, 8, 0);   // 뻗은 다리
	return Mix(FKbuPose(), P, Envelope(Clock, -0.45, -0.18, 0.35, 0.9));
}

FKbuPose FKbuPose::Diving(double Clock, bool bLeftHanded)
{
	FKbuPose P;
	P.Tilt = 80.0;
	P.Lean = -14.0; // 가슴을 든다
	P.Hand[1] = FVector(12, 12, 212); // 글러브
	P.Hand[0] = FVector(-26, 16, 182);
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	P.Foot[0] = FVector(-10, -18, 6);
	P.Foot[1] = FVector(10, -6, 0);
	const FKbuPose Out = Mix(FKbuPose(), P, Envelope(Clock, -0.35, -0.04, 0.5, 1.1));
	return bLeftHanded ? Mirror(Out) : Out;
}

FKbuPose FKbuPose::Tagging(double Clock, bool bLeftHanded, const FVector& Runner)
{
	FKbuPose P;
	const double X = bLeftHanded ? -Runner.X : Runner.X;
	P.Hand[1] = FVector(FMath::Clamp(X, -30.0, 45.0), FMath::Clamp(Runner.Y, 35.0, 70.0), 38);
	P.Hand[0] = P.Hand[1] + FVector(-14, -6, 12);
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	P.Pelvis = FVector(0, -16, -40);
	P.Lean = 46.0;
	P.Foot[0] = FVector(-20, -10, 0);
	P.Foot[1] = FVector(16, 14, 0);
	const FKbuPose Out = Mix(FKbuPose(), P, Envelope(Clock, -0.35, -0.08, 0.15, 0.5));
	return bLeftHanded ? Mirror(Out) : Out;
}

FKbuPose FKbuPose::Stretching(double Clock, bool bLeftHanded, const FVector& Ball)
{
	FKbuPose P;
	const double X = bLeftHanded ? -Ball.X : Ball.X;
	P.Hand[1] = FVector(FMath::Clamp(X, -20.0, 35.0), 108, 118);
	P.Hand[0] = FVector(-34, 30, 112);
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	P.Pelvis = FVector(0, 38, -32);
	P.Lean = 22.0;
	P.Foot[1] = FVector(0, 82, 0);
	P.Foot[0] = FVector(0, -6, 4);
	const FKbuPose Out = Mix(FKbuPose(), P, Envelope(Clock, -0.5, -0.12, 0.02, 0.25));
	return bLeftHanded ? Mirror(Out) : Out;
}

FKbuPose FKbuPose::Jumping(double Clock, bool bLeftHanded, const FVector& Ball)
{
	FKbuPose P;
	const double X = bLeftHanded ? -Ball.X : Ball.X;
	const double Up = FMath::Clamp(Ball.Z - 195.0, 22.0, 65.0) * Envelope(Clock, -0.30, -0.02, 0.04, 0.36); // 발이 땅에서 뜨는 높이
	const double Crouch = 26.0 * (Envelope(Clock, -0.34, -0.26, -0.26, -0.16) + Envelope(Clock, 0.30, 0.38, 0.38, 0.5));
	const double Reach = Envelope(Clock, -0.28, -0.06, 0.12, 0.45);
	P.Pelvis = FVector(0, 0, Up - Crouch);
	P.Foot[0] = FVector(-4, -14.0 * Up / 40.0, Up * 1.1);
	P.Foot[1] = FVector(4, 4, Up * 0.95);
	P.Hand[1] = FVector(FMath::Clamp(X, -35.0, 45.0), FMath::Clamp(Ball.Y, 8.0, 40.0), FMath::Clamp(Ball.Z, 160.0, 212.0 + Up));
	P.Hand[0] = FVector(-42, 16, 128 + Up);
	P.HandWeight[1] = Reach;
	P.HandWeight[0] = Reach * 0.8;
	P.Side = -8.0 * Reach;
	return bLeftHanded ? Mirror(P) : P;
}

FKbuPose FKbuPose::Leading()
{
	FKbuPose P;
	P.Pelvis = FVector(0, -10, -20);
	P.Lean = 24.0;
	P.Foot[0] = FVector(-18, 0, 0);
	P.Foot[1] = FVector(18, 0, 0);
	P.HandWeight[0] = P.HandWeight[1] = 0.9;
	P.Hand[0] = FVector(-34, 34, 84);
	P.Hand[1] = FVector(34, 34, 84);
	return P;
}

FKbuPose FKbuPose::Bunting(bool bLeftHanded)
{
	// 투수 쪽으로 몸을 돌리고, 배트를 홈플레이트 위에 눕혀 두 손을 벌려 잡는다
	FKbuPose P;
	P.BatDir = FVector(0.12, 0.98, 0.16).GetSafeNormal();
	P.Hand[1] = FVector(16, 22, 106);
	P.Hand[0] = P.Hand[1] + P.BatDir * 20.0;
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	P.Twist = -30.0;
	P.Lean = 26.0;
	P.Pelvis = FVector(6, -4, -24);
	P.Foot[0] = FVector(-14, 6, 0);
	P.Foot[1] = FVector(16, -6, 0);
	return bLeftHanded ? Mirror(P) : P;
}

FKbuPose FKbuPose::Running(double Speed)
{
	FKbuPose P;
	P.Lean = 13.0 * FMath::Clamp((Speed - 250.0) / 450.0, 0.0, 1.0); // 빨리 달릴수록 숙인다
	return P;
}

FKbuPose FKbuPose::Batting(double SwingClock, bool bLeftHanded, const kbu::domain::PlayerLook& Look)
{
	// 오른손 타자: 홈플레이트(+Y)를 보고 서며 투수는 왼쪽(+X)
	struct FSwing
	{
		double T;
		FVector Grip;
		double Azimuth; // 배트 방향: 0 = 포수 쪽, 90 = 홈플레이트 쪽, 180 = 투수 쪽
		double Elevation;
		double Twist; // + = 포수 쪽으로 감기
		double Shift; // 투수 쪽으로 체중 이동
		double Step;
	};
	const FSwing Load{0.0, FVector(-30, 14, 142), -35, 58, 24, -8, 0};
	using kbu::domain::BatStance;
	const double Rest = 66.0 + (Look.batAngleDeg - 50.0) * 0.6; // 준비할 때 배트를 세운 정도
	const double Grip = (Look.batAngleDeg - 50.0) * 0.25;       // 세울수록 손도 높다
	const FSwing Keys[] = {
		{-0.35, FVector(-20, 20, 138 + Grip), -20, Rest, 10, 0, 0},
		Load,
		{0.09, FVector(-14, 38, 118), 25, 10, -10, 6, 22},
		{ContactSec, FVector(14, 48, 100), 92, -8, -45, 14, 25},
		{0.26, FVector(30, 40, 112), 185, 8, -68, 16, 25},
		{0.42, FVector(34, 6, 145), 285, 25, -78, 16, 25},
		{0.90, FVector(34, 6, 145), 285, 20, -78, 14, 25},
		{1.60, FVector(-20, 20, 138 + Grip), 340, Rest, 10, 0, 0},
	};
	FSwing S = Keys[0];
	for (int32 I = 1; I < UE_ARRAY_COUNT(Keys); ++I)
	{
		const FSwing& A = Keys[I - 1];
		const FSwing& B = Keys[I];
		if (SwingClock >= A.T)
		{
			const double K = FMath::Clamp((SwingClock - A.T) / (B.T - A.T), 0.0, 1.0);
			S.Grip = FMath::Lerp(A.Grip, B.Grip, K);
			S.Azimuth = FMath::Lerp(A.Azimuth, B.Azimuth, K);
			S.Elevation = FMath::Lerp(A.Elevation, B.Elevation, K);
			S.Twist = FMath::Lerp(A.Twist, B.Twist, K);
			S.Shift = FMath::Lerp(A.Shift, B.Shift, K);
			S.Step = FMath::Lerp(A.Step, B.Step, K);
		}
	}
	const double Az = FMath::DegreesToRadians(S.Azimuth);
	const double El = FMath::DegreesToRadians(S.Elevation);
	FKbuPose P;
	P.BatDir = FVector(-FMath::Cos(Az) * FMath::Cos(El), FMath::Sin(Az) * FMath::Cos(El), FMath::Sin(El));
	P.Hand[1] = S.Grip;                   // 아래 손
	P.Hand[0] = S.Grip + P.BatDir * 10.0; // 위 손
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	P.Twist = S.Twist;
	P.Lean = 14.0;
	P.Pelvis = FVector(S.Shift, -4, -13);
	P.Foot[0] = FVector(-18, 0, 0);
	P.Foot[1] = FVector(14 + S.Step, 0, 0);
	// 준비 자세의 개성은 스윙을 시작하면 사라진다
	const double Own = SwingClock < 0.0 ? 1.0 : FMath::Clamp(1.0 - SwingClock / 0.09, 0.0, 1.0) + FMath::Clamp((SwingClock - 0.9) / 0.7, 0.0, 1.0);
	switch (Look.stance)
	{
	case BatStance::Open: P.Foot[1].Y -= 20.0 * Own; P.Twist -= 12.0 * Own; break;
	case BatStance::Closed: P.Foot[1].Y += 14.0 * Own; P.Twist += 8.0 * Own; break;
	case BatStance::Crouch: P.Pelvis.Z -= 13.0 * Own; P.Lean += 9.0 * Own; P.Hand[0].Z -= 10.0 * Own; P.Hand[1].Z -= 10.0 * Own; break;
	case BatStance::LegKick:
	{
		const double Kick = Envelope(SwingClock, -0.42, -0.2, -0.08, 0.07); // 앞다리를 들었다 딛는다
		P.Foot[1] += FVector(-12, 10, 34) * Kick;
		P.Pelvis.X -= 5.0 * Kick;
		break;
	}
	default: break;
	}
	return bLeftHanded ? Mirror(P) : P;
}

void FKbuAnimProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimSingleNodeInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	Pose = CastChecked<UKbuAnim>(Instance)->Pose;
	Grip = CastChecked<UKbuAnim>(Instance)->Grip;
}

bool FKbuAnimProxy::Evaluate(FPoseContext& Output)
{
	const bool bOk = FAnimSingleNodeInstanceProxy::Evaluate(Output);
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	auto Find = [&Bones](const TCHAR* Name)
	{
		const int32 Index = Bones.GetReferenceSkeleton().FindBoneIndex(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	const FCompactPoseBoneIndex Pelvis = Find(TEXT("pelvis"));
	const FCompactPoseBoneIndex Spine = Find(TEXT("spine_02"));
	const TCHAR* Names[4][3] = {{TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}, {TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")},
		{TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")}, {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")}};
	FCompactPoseBoneIndex Limbs[4][3] = {{Pelvis, Pelvis, Pelvis}, {Pelvis, Pelvis, Pelvis}, {Pelvis, Pelvis, Pelvis}, {Pelvis, Pelvis, Pelvis}};
	bool bAll = Pelvis.IsValid() && Spine.IsValid();
	for (int32 L = 0; L < 4; ++L)
	{
		for (int32 B = 0; B < 3; ++B)
		{
			Limbs[L][B] = Find(Names[L][B]);
			bAll = bAll && Limbs[L][B].IsValid();
		}
	}
	if (!bAll)
	{
		return bOk;
	}

	FCSPose<FCompactPose> Space;
	Space.InitPose(Output.Pose);
	FTransform Feet[2] = {Space.GetComponentSpaceTransform(Limbs[0][2]), Space.GetComponentSpaceTransform(Limbs[1][2])};
	auto Set = [&Space](FCompactPoseBoneIndex Bone, const FTransform& T)
	{
		const FBoneTransform One(Bone, T);
		Space.SafeSetCSBoneTransforms(MakeArrayView(&One, 1));
	};
	const FVector Up(0, 0, 1);
	const FVector Side(1, 0, 0);
	FTransform Hip = Space.GetComponentSpaceTransform(Pelvis);
	Hip.AddToTranslation(Pose.Pelvis);
	Hip.SetRotation(FQuat(Up, FMath::DegreesToRadians(Pose.Twist * 0.4)) * Hip.GetRotation());
	Set(Pelvis, Hip);
	FTransform Back = Space.GetComponentSpaceTransform(Spine);
	Back.SetRotation(FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(Pose.Side)) * FQuat(Side, -FMath::DegreesToRadians(Pose.Lean)) * FQuat(Up, FMath::DegreesToRadians(Pose.Twist * 0.6)) * Back.GetRotation());
	Set(Spine, Back);

	for (int32 L = 0; L < 4; ++L)
	{
		const bool bLeg = L < 2;
		const int32 I = L % 2;
		const double Out = I == 0 ? -1.0 : 1.0;
		FTransform Root = Space.GetComponentSpaceTransform(Limbs[L][0]);
		FTransform Joint = Space.GetComponentSpaceTransform(Limbs[L][1]);
		FTransform End = Space.GetComponentSpaceTransform(Limbs[L][2]);
		FVector Target = Feet[I].GetLocation() + Pose.Foot[I];
		FVector Pole = (Root.GetLocation() + Target) * 0.5 + FVector(Out * 12.0, 80.0, 0.0);
		const bool bGrip = !bLeg && Grip.bValid;
		const bool bReach = !bLeg && Pose.HandWeight[I] > 0.01;
		const bool bTurn = !bLeg && Pose.PalmWeight[I] > 0.01 && !Pose.Palm[I].IsNearlyZero();
		if (!bLeg)
		{
			if (!bReach && !(bGrip && (bTurn || Grip.GloveHand == I)))
			{
				continue;
			}
			Target = FMath::Lerp(End.GetLocation(), Pose.Hand[I], FMath::Min(Pose.HandWeight[I], 1.0));
			const bool bUp = bGrip && bTurn && Pose.Fingers[I].Z > 0.0; // 손가락을 세울 땐 팔꿈치를 아래로
			Pole = (Root.GetLocation() + Target) * 0.5 + (bUp ? FVector(Out * 12.0, 10.0, -80.0) : FVector(Out * 55.0, -30.0, -35.0));
		}
		const FQuat Wrist = Joint.GetRotation().Inverse() * End.GetRotation(); // 손목은 팔뚝을 따라간다
		const FTransform Root0 = Root, Joint0 = Joint, End0 = End;
		FVector Aim = Target;
		for (int32 Pass = 0; Pass < (bGrip && bReach ? 4 : 1); ++Pass)
		{
			Root = Root0;
			Joint = Joint0;
			End = End0;
			if (bLeg || bReach)
			{
				AnimationCore::SolveTwoBoneIK(Root, Joint, End, Pole, Aim, false, 1.0, 1.0);
			}
			End.SetRotation(bLeg ? Feet[I].GetRotation() : Joint.GetRotation() * Wrist);
			if (!bGrip)
			{
				break;
			}
			if (bTurn) // 손바닥과 손가락을 원하는 쪽으로. 손목은 MaxBend 까지만 꺾는다
			{
				const FQuat Now = End.GetRotation();
				const FVector Palm = Pose.Palm[I].GetSafeNormal();
				const FVector From = Now.RotateVector(Grip.FingerInHand[I]);
				const FVector To = FVector::VectorPlaneProject(Pose.Fingers[I], Palm).GetSafeNormal(UE_SMALL_NUMBER, From);
				const FQuat Turn = FRotationMatrix::MakeFromXZ(To, Palm).ToQuat() * FRotationMatrix::MakeFromXZ(From, Now.RotateVector(Grip.PalmInHand[I])).ToQuat().Inverse();
				const FQuat Swing = FQuat::FindBetweenNormals(From, To);
				const FQuat Twist = Swing.Inverse() * Turn;
				const double Bend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(From | To, -1.0, 1.0)));
				const FQuat Limited = FQuat::Slerp(FQuat::Identity, Swing, FMath::Min(1.0, FKbuGrip::MaxBend / FMath::Max(Bend, 0.001))) * Twist;
				End.SetRotation(FQuat::Slerp(FQuat::Identity, Limited, FMath::Min(Pose.PalmWeight[I], 1.0)) * Now);
			}
			// 실제 손목이 팔뚝 끝에 붙어 있게 손 뼈를 옮긴다
			const FVector Seen = Joint.TransformPosition(Grip.WristInLower[I]);
			End.SetLocation(Seen - End.GetRotation().RotateVector(Grip.WristInHand[I]));
			if (bReach) // 손 가운데가 목표에 오게 다시 겨눈다
			{
				const double W = FMath::Min(Pose.HandWeight[I], 1.0); // 무게가 작으면 동작의 손 자리에 가깝게
				Aim += Target - FMath::Lerp(End.GetLocation(), End.TransformPosition(Grip.CenterInHand[I]), W);
			}
		}
		if (bGrip && Grip.GloveHand == I)
		{
			End.SetScale3D(FVector(FKbuGrip::GloveHandSize));
			End.SetLocation(Joint.TransformPosition(Grip.WristInLower[I]) - End.GetRotation().RotateVector(Grip.WristInHand[I]) * FKbuGrip::GloveHandSize);
		}
		Set(Limbs[L][0], Root);
		Set(Limbs[L][1], Joint);
		Set(Limbs[L][2], End);
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Space, Output.Pose);
	return bOk;
}
