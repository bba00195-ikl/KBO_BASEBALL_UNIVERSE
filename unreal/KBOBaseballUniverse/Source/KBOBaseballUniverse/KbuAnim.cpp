#include "KbuAnim.h"
#include "Misc/CommandLine.h"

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
	auto Flip = [](const FQuat& Q) { return FQuat(Q.X, -Q.Y, -Q.Z, Q.W); };
	Out.Root *= M;
	Out.Spine *= M;
	Out.Held = P.Held < 0 ? -1 : 1 - P.Held;
	Out.Joined = P.Joined;
	Out.Hip = Flip(P.Hip);
	Out.Chest = Flip(P.Chest);
	Out.Look = Flip(P.Look);
	for (int32 I = 0; I < 2; ++I)
	{
		Out.Hand[I] = P.Hand[1 - I] * M;
		Out.HandWeight[I] = P.HandWeight[1 - I];
		Out.Palm[I] = P.Palm[1 - I] * M;
		Out.PalmWeight[I] = P.PalmWeight[1 - I];
		Out.Fingers[I] = P.Fingers[1 - I] * M;
		Out.Foot[I] = P.Foot[1 - I] * M;
		Out.Shoulder[I] = P.Shoulder[1 - I] * M;
		Out.Elbow[I] = P.Elbow[1 - I] * M;
		Out.Knee[I] = P.Knee[1 - I] * M;
		Out.Ankle[I] = P.Ankle[1 - I] * M;
		Out.HandAim[I] = P.HandAim[1 - I] * M;
		Out.HandFace[I] = P.HandFace[1 - I] * M;
		Out.Sole[I] = Flip(P.Sole[1 - I]);
	}
	return Out;
}
} // namespace

FKbuPose FKbuPose::Mix(const FKbuPose& A, const FKbuPose& B, double K)
{
	FKbuPose Out = B.Form > 0.0 ? B : A; // 온몸 자세는 한쪽에만 있어도 세기로 섞인다
	Out.Form = FMath::Lerp(A.Form, B.Form, K);
	if (A.Form > 0.0 && B.Form > 0.0)
	{
		Out.Root = FMath::Lerp(A.Root, B.Root, K);
		Out.Spine = FMath::Lerp(A.Spine, B.Spine, K).GetSafeNormal();
		Out.Hip = FQuat::Slerp(A.Hip, B.Hip, K);
		Out.Chest = FQuat::Slerp(A.Chest, B.Chest, K);
		Out.Look = FQuat::Slerp(A.Look, B.Look, K);
		for (int32 I = 0; I < 2; ++I)
		{
			Out.Shoulder[I] = FMath::Lerp(A.Shoulder[I], B.Shoulder[I], K);
			Out.Elbow[I] = FMath::Lerp(A.Elbow[I], B.Elbow[I], K);
			Out.Knee[I] = FMath::Lerp(A.Knee[I], B.Knee[I], K);
			Out.Ankle[I] = FMath::Lerp(A.Ankle[I], B.Ankle[I], K);
			Out.HandAim[I] = FMath::Lerp(A.HandAim[I], B.HandAim[I], K);
			Out.HandFace[I] = FMath::Lerp(A.HandFace[I], B.HandFace[I], K);
			Out.Sole[I] = FQuat::Slerp(A.Sole[I], B.Sole[I], K);
		}
	}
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

namespace
{
#include "KbuPitchForm.inl"

enum EFormJoint { FP, FhL, FhR, FN, FsL, FsR, FH, FeL, FeR, FwL, FwR, FkL, FkR, FaL, FaR, FtL, FtR, FoL, FoR, FpL, FpR };

// 관절 자리를 시간에 맞춰 부드럽게 잇는다 (이웃한 자세에서 구한 속도로 3차 곡선)
double SampleForm(double T, FVector (&Out)[FormJoints])
{
	const int32 Num = UE_ARRAY_COUNT(FormKeys);
	T = FMath::Clamp(T, FormKeys[0].T, FormKeys[Num - 1].T);
	int32 B = 1;
	while (B < Num - 1 && T >= FormKeys[B].T)
	{
		++B;
	}
	const int32 A = B - 1;
	auto At = [](int32 K, int32 J) { return FVector(FormKeys[K].At[J][0], FormKeys[K].At[J][1], FormKeys[K].At[J][2]) * 0.1; };
	auto Speed = [&](int32 K, int32 J) -> FVector
	{
		if (K == 0 || K == Num - 1)
		{
			return FVector::ZeroVector;
		}
		const double H0 = FormKeys[K].T - FormKeys[K - 1].T, H1 = FormKeys[K + 1].T - FormKeys[K].T;
		const FVector V0 = (At(K, J) - At(K - 1, J)) / H0, V1 = (At(K + 1, J) - At(K, J)) / H1;
		FVector V = (V0 * H1 + V1 * H0) / (H0 + H1);
		for (int32 C = 0; C < 3; ++C) // 디딘 발이 미끄러지거나 지나치지 않게
		{
			V[C] = V0[C] * V1[C] <= 0.0 ? 0.0 : FMath::Sign(V[C]) * FMath::Min(FMath::Abs(V[C]), 3.0 * FMath::Min(FMath::Abs(V0[C]), FMath::Abs(V1[C])));
		}
		return V;
	};
	const double H = FormKeys[B].T - FormKeys[A].T, K = (T - FormKeys[A].T) / H;
	for (int32 J = 0; J < FormJoints; ++J)
	{
		Out[J] = FMath::CubicInterp(At(A, J), Speed(A, J) * H, At(B, J), Speed(B, J) * H, K);
	}
	return FMath::Lerp(FormKeys[A].Look, FormKeys[B].Look, K * K * (3.0 - 2.0 * K));
}

// 오른손 기준에서 고친 다음 왼손 투수는 기존 반전 경로를 따른다.
void RefineDelivery(double T, FVector (&J)[FormJoints])
{
	if (T <= -0.18 || T >= 0.68) return;
	auto Window = [T](double A, double B, double C, double D)
	{
		return FMath::SmoothStep(A, B, T) * (1.0 - FMath::SmoothStep(C, D, T));
	};
	// 뒷발을 밀지 않고 고관절과 발목을 잇는 축 둘레로 무릎만 연다.
	const FVector Axis = (J[FaR] - J[FhR]).GetSafeNormal();
	static const bool bEight = !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore8"));
	static const bool bNine = bEight && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore9"));
	static const bool bTen = bNine && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore10"));
	static const bool bEleven = bTen && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore11"));
	static const bool bPrior = FParse::Param(FCommandLine::Get(), TEXT("KbuBefore15"));
	const bool bRecent = bEleven && !bPrior;
	const double Open = Window(-0.18, -0.055, 0.015, 0.15) * (bEight ? 0.23 : 1.0);
	J[FkR] = J[FhR] + (J[FkR] - J[FhR]).RotateAngleAxis(-19.0 * Open, Axis);

	// 앞쪽으로 숙인다. 손목 목표는 유지하고 팔꿈치를 두 뼈가 만나는 원 위에 놓는다.
	const double Bow = Window(-0.135, -0.015, 0.035, 0.21);
	if (Bow > 0.0)
	{
		const double Upper = FVector::Dist(J[FsR], J[FeR]), Lower = FVector::Dist(J[FeR], J[FwR]);
		// 몸통을 글러브 쪽으로 기울이고 가슴은 골반보다 늦게 열리도록 한다.
		const double Side = bEight ? Window(-0.13, -0.032, 0.026, 0.19) : 0.0;
		const double Delay = bEight ? Window(-0.135, -0.075, -0.054, 0.025) : 0.0;
		const FQuat Tilt = FQuat(FVector::RightVector, FMath::DegreesToRadians((bRecent ? 13.0 : 10.5) * Side))
			* FQuat(FVector::ForwardVector, FMath::DegreesToRadians((bRecent ? -9.0 : -7.0) * Bow))
			* FQuat(FVector::UpVector, FMath::DegreesToRadians(13.0 * Delay));
		if (bEight)
		{
			// 공을 쥔 손이 몸 바깥으로 먼저 빠지지 않도록 어깨가 열리기 전까지 모은다.
			const double Lag = Window(-0.115, -0.062, -0.049, 0.0);
			J[FwR] += FVector(13.0, 0.0, 3.5) * Lag;
			if (bEleven) J[FwR] += FVector(12.0, 0.0, 0.0) * Window(-0.074, -0.039, -0.027, 0.0);
		}
		for (EFormJoint K : {FN, FH, FsL, FsR, FeL, FwL})
			J[K] = J[FP] + Tilt.RotateVector(J[K] - J[FP]);
		// 기준 몸과 보이는 몸의 어깨 이동량 차이를 놓는 순간에만 보정한다(cm).
		J[FwR] += FVector(-0.1, 1.55, -0.25) * Window(-0.065, -0.006, 0.006, 0.075);
		const FVector Aim = (J[FwR] - J[FsR]).GetSafeNormal();
		const double D = FMath::Clamp(FVector::Dist(J[FwR], J[FsR]), FMath::Abs(Upper - Lower) + 0.001, Upper + Lower - 0.001);
		const double Along = (Upper * Upper - Lower * Lower + D * D) / (2.0 * D);
		const FVector Pole = FVector::VectorPlaneProject(J[FeR] - J[FsR], Aim).GetSafeNormal();
		J[FeR] = J[FsR] + Aim * Along + Pole * FMath::Sqrt(FMath::Max(0.0, Upper * Upper - Along * Along));
		J[FwR] = J[FsR] + Aim * D;
	}
	// 공중에 있는 뒷정강이와 신발을 같은 회전으로 들어 올린다.
	if (bEight)
	{
		// 뒷발은 지면을 떠난 뒤에만 이동한다. 홈 방향으로 끌린 뒤 바깥쪽으로 돈다.
		const double Drag = Window(-0.155, -0.035, 0.01, 0.21) * FMath::SmoothStep(10.0, 16.0, J[FaR].Z);
		const FVector Arc((bTen ? 16.5 : bNine ? 10.0 : 16.0) * Drag, 0, 0);
		J[FaR] += Arc;
		J[FtR] += Arc;
		J[FkR] += Arc * (bTen ? 0.32 : bNine ? 0.18 : 0.54);
	}
	if (bNine)
	{
		// 글러브를 가슴 기준으로 접는다. 어깨가 돌아가도 손이 엉덩이 뒤로 넘어가지 않게 한다.
		const FVector Up = (J[FN] - J[FP]).GetSafeNormal();
		const FVector Front = FVector::CrossProduct(Up, J[FsL] - J[FsR]).GetSafeNormal();
		const FVector Left = FVector::CrossProduct(Front, Up).GetSafeNormal();
		const double Tuck = Window(-0.168, -0.044, 0.355, 0.655);
		const double Ease = FMath::SmoothStep(0.08, 0.36, T);
		FVector Arm = (Left * 0.24 - Up - Front * (0.28 + Ease * 0.35)).GetSafeNormal();
		FVector Forearm = (Front * 0.90 - Left * 0.39 + Up * (0.48 - Ease * 0.57)).GetSafeNormal();
		if (bTen && !bEleven)
		{
			// 가슴이 옆으로 돌아가는 동안에는 팔꿈치를 옆구리 밖으로 빼고 손은 팔꿈치 뒤에 따라오게 한다.
			const double TurnOut = FMath::SmoothStep(0.095, 0.248, T);
			const double Trail = FMath::SmoothStep(0.135, 0.342, T);
			Arm = FMath::Lerp(FVector(0.45,-0.32,-1.0), FVector(-0.81,-0.68,0.16), TurnOut).GetSafeNormal();
			Forearm = FMath::Lerp(FVector(0.05,0.96,0.32), FVector(-0.40,-0.12,0.94), Trail).GetSafeNormal();
		}
		if (bEleven)
		{
			const double Outward = FMath::SmoothStep(0.096, 0.240, T);
			const double Back = FMath::SmoothStep(0.134, 0.285, T);
			const double Upward = FMath::SmoothStep(0.201, 0.368, T);
			Arm = FMath::Lerp(FVector(0.34,-0.19,-1.0), FVector(-1.0,-0.56,-0.47 + 0.69 * Upward), Outward).GetSafeNormal();
			Forearm = FMath::Lerp(FVector(-0.15,1.0,-0.12), FVector(-0.72,-0.12,0.83), Back).GetSafeNormal();
		}
		const FVector OldFore = J[FwL] - J[FeL];
		const FVector OldArm = J[FeL] - J[FsL];
		auto Guide = [Tuck](const FVector& V, const FVector& Goal)
		{
			return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(V.GetSafeNormal(), Goal), Tuck).RotateVector(V);
		};
		J[FeL] = J[FsL] + Guide(OldArm, Arm);
		J[FwL] = J[FeL] + Guide(OldFore, Forearm);
		// 공이 손을 떠난 다음 팔꿈치가 먼저 내려오고 손이 몸을 가로지른다.
		const double Sweep = bTen ? Window(0.032, 0.073, 0.079, 0.166) : Window(0.008, 0.064, 0.084, 0.165);
		const FVector Lower = J[FwR] - J[FeR];
		J[FeR] = J[FsR] + (J[FeR] - J[FsR]).RotateAngleAxis((bTen ? 51.0 : 27.0) * Sweep, FVector::UpVector);
		J[FwR] = J[FeR] + Lower.RotateAngleAxis((bTen ? 65.0 : 16.0) * Sweep, FVector::UpVector);
		if (bEleven && Sweep > 0.0)
		{
			const FVector LowerNow = J[FwR] - J[FeR];
			const FVector Follow = FVector(-0.32, 0.60, -0.74).GetSafeNormal();
			const double Weight = 0.84 * Window(0.040, 0.069, 0.077, 0.112);
			J[FwR] = J[FeR] + FMath::Lerp(LowerNow.GetSafeNormal(), Follow, Weight).GetSafeNormal() * LowerNow.Size();
		}
	}
	const double Finish = Window(0.15, 0.34, 0.43, 0.68);
	if (Finish <= 0.0) return;
	const FVector Shin = J[FaR] - J[FkR];
	const FVector Lift = FVector::CrossProduct(Shin, FVector::UpVector).GetSafeNormal();
	const double ExtraLift = (bTen ? 48.0 : bNine ? 39.0 : bEight ? 55.0 : 48.0) * Finish * FMath::SmoothStep(24.0, 45.0, J[FaR].Z);
	// 이미 깊게 접힌 무릎은 남은 가동 각도만 쓴다. 신발과 발목은 한 축으로 돌린다.
	const FVector Thigh = (J[FkR] - J[FhR]).GetSafeNormal();
	const double Flex = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Thigh | Shin.GetSafeNormal(), -1.0, 1.0)));
	// 기준 동작에서 발목이 무릎보다 높아지되 발바닥이 어깨를 향하지 않도록 정강이의 고도도 제한한다.
	const double Elevation = FMath::RadiansToDegrees(FMath::Atan2(Shin.Z, Shin.Size2D()));
	const double Room = FMath::Max(0.0, FMath::Min(133.0 - Flex, 39.0 - Elevation));
	const double Bend = bPrior || !bEleven ? ExtraLift : FMath::Min(ExtraLift * 0.56, Room);
	for (EFormJoint K : {FaR, FtR})
		J[K] = J[FkR] + (J[K] - J[FkR]).RotateAngleAxis(Bend, Lift);
	if (bNine) return;
	const FVector Drop = FVector::CrossProduct(J[FwL] - J[FsL], -FVector::UpVector).GetSafeNormal();
	for (EFormJoint K : {FeL, FwL})
		J[K] = J[FsL] + (J[K] - J[FsL]).RotateAngleAxis((bEight ? 19.0 : 28.0) * Finish, Drop);
	for (EFormJoint K : {FoL, FpL})
		J[K] = J[K].RotateAngleAxis((bEight ? 19.0 : 28.0) * Finish, Drop);
}

FQuat Facing(const FVector& Left, const FVector& Up) { return FRotationMatrix::MakeFromXZ(Left, Up).ToQuat(); } // 좌우 기울기를 지킨다

FQuat Shoe(const FVector& Knee, const FVector& Ankle, const FVector& Toe)
{
	auto Basis = [](const FVector& F, const FVector& U) { return FRotationMatrix::MakeFromXZ(F, U).ToQuat(); };
	const FVector F = (Toe - Ankle).GetSafeNormal();
	const double Flat = FMath::Clamp(1.0 - (FMath::Abs(F.Z + 0.44) - 0.15) / 0.4, 0.0, 1.0); // 디딘 발은 바닥에 붙고, 들린 발은 정강이를 따라간다
	return Basis(F, FMath::Lerp((Knee - Ankle).GetSafeNormal(), FVector(0, 0, 1), Flat)) * Basis(FVector(0, 0.9, -0.44), FVector(0, 0, 1)).Inverse();
}
} // namespace

double FKbuPose::PitchKey(int32 I) { return FormKeys[FMath::Clamp(I, 0, static_cast<int32>(UE_ARRAY_COUNT(FormKeys)) - 1)].T; }

// 관절 자리는 KbuPitchForm.inl. 팔이 낮은 투수는 윗몸과 던지는 팔만 어깨를 축으로 낮춘다
static double SampleDelivery14(double PitchClock, FVector (&J)[FormJoints])
{
	const double Turn = SampleForm(PitchClock, J);
	static const bool bLegacy = FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7"));
	if (!bLegacy) RefineDelivery(PitchClock, J);
	// 글러브가 접힐 때와 공이 떠난 뒤에만 앞뒤 시각의 팔 방향을 섞는다.
	// 손을 놓는 순간과 디딘 발은 건드리지 않는다. 재생 속도와 무관한 시간 기준이다.
	static const bool bSmoothArms = !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore10"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore9")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore8"));
	if (!bLegacy && bSmoothArms && PitchClock > -0.24 && PitchClock < 0.66)
	{
		FVector Earlier[FormJoints], Later[FormJoints];
		constexpr double Span = 0.028;
		SampleForm(PitchClock - Span, Earlier);
		SampleForm(PitchClock + Span, Later);
		RefineDelivery(PitchClock - Span, Earlier);
		RefineDelivery(PitchClock + Span, Later);
		auto Fair = [&](int32 A, int32 B, int32 C, double Mix)
		{
			auto Segment = [&](int32 P, int32 Q)
			{
				const FVector Current = J[Q] - J[P];
				const FVector Mean = ((Earlier[Q] - Earlier[P]).GetSafeNormal() + (Later[Q] - Later[P]).GetSafeNormal()) * 0.5;
				return FMath::Lerp(Current.GetSafeNormal(), Mean, Mix).GetSafeNormal() * Current.Size();
			};
			const FVector Upper = Segment(A, B), Lower = Segment(B, C);
			J[B] = J[A] + Upper;
			J[C] = J[B] + Lower;
		};
		Fair(FsL, FeL, FwL, 0.48 * FMath::SmoothStep(-0.24, -0.18, PitchClock) * (1.0 - FMath::SmoothStep(0.55, 0.66, PitchClock)));
		// 어깨선이 카메라 축과 나란해지는 구간에서 글러브가 갈비뼈 안으로 들어가지 않게 한다.
		// 어깨에서 바깥쪽으로 뻗는 성분을 먼저 확보하고 길이는 원래대로 보존한다.
		static const bool bClear = !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore11")) &&
			!FParse::Param(FCommandLine::Get(), TEXT("KbuBefore12"));
		static const bool bArc = !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore13"));
		const double Begin = bArc ? 0.004 : 0.058;
		if (bClear && PitchClock > Begin && PitchClock < 0.345)
		{
			const double Fade = FMath::SmoothStep(Begin, bArc ? 0.164 : 0.146, PitchClock) * (1.0 - FMath::SmoothStep(0.234, 0.345, PitchClock));
			const FVector Side = (J[FsL] - J[FsR]).GetSafeNormal();
			const FVector Upper = J[FeL] - J[FsL], Lower = J[FwL] - J[FeL];
			auto Clear = [&](FVector V, double Minimum)
			{
				const double Dot = V | Side;
				if (Dot >= Minimum) return V;
				if (Side.IsNearlyZero()) return V;
				FVector Tangent = V - Side * Dot;
				if (!Tangent.Normalize())
				{
					// 팔과 어깨선이 정반대로 평행하면 수직 기저에서 회전 방향을 고른다.
					const FVector Basis = FMath::Abs(Side.X) < 0.9 ? FVector::ForwardVector : FVector::RightVector;
					Tangent = FVector::VectorPlaneProject(Basis, Side).GetSafeNormal();
				}
				return Side * Minimum + Tangent * FMath::Sqrt(1.0 - Minimum * Minimum);
			};
			const double Lift = FMath::SmoothStep(0.160, 0.295, PitchClock);
			const FVector Arm = Clear(FVector(-0.54,-1.0,-0.64 + 0.70 * Lift).GetSafeNormal(), 0.68);
			const FVector Fore = Clear(FVector(-1.0,-0.10,-0.29 + 1.06 * Lift).GetSafeNormal(), 0.04);
			auto Arc = [&](const FVector& From, const FVector& Goal)
			{
				const FVector Start = From.GetSafeNormal();
				if (!bArc) return FMath::Lerp(Start, Goal, Fade).GetSafeNormal() * From.Size();
				const FQuat BendToGoal = FQuat::FindBetweenNormals(Start, Goal);
				return FQuat::Slerp(FQuat::Identity, BendToGoal, Fade).RotateVector(From);
			};
			J[FeL] = J[FsL] + Arc(Upper, Arm);
			J[FwL] = J[FeL] + Arc(Lower, Fore);
		}
		if (PitchClock > 0.012 && PitchClock < 0.22)
		{
			Fair(FsR, FeR, FwR, 0.42 * FMath::SmoothStep(0.012, 0.048, PitchClock) * (1.0 - FMath::SmoothStep(0.14, 0.22, PitchClock)));
		}
	}
	return Turn;
}

FKbuPose FKbuPose::Pitching(double PitchClock, bool bLeftHanded, const FVector& Release, double ArmAngle)
{
	FVector J[FormJoints];
	const double Turn = SampleDelivery14(PitchClock, J);
	static const bool bSmooth = !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore14")) &&
		!FParse::Param(FCommandLine::Get(), TEXT("KbuBefore13")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore12")) &&
		!FParse::Param(FCommandLine::Get(), TEXT("KbuBefore11")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore10")) &&
		!FParse::Param(FCommandLine::Get(), TEXT("KbuBefore9")) && !FParse::Param(FCommandLine::Get(), TEXT("KbuBefore8")) &&
		!FParse::Param(FCommandLine::Get(), TEXT("KbuLegacy7"));
	if (bSmooth && PitchClock > -0.26 && PitchClock < 0.38)
	{
		// 어깨에 상대적인 방향만 대칭 5점으로 섞는다. 길이, 공을 놓는 손, 하체는 원래대로 유지한다.
		const double Strength = 0.80 * FMath::SmoothStep(-0.26, -0.18, PitchClock) * (1.0 - FMath::SmoothStep(0.27, 0.38, PitchClock));
		const FVector Upper = J[FeL] - J[FsL], Lower = J[FwL] - J[FeL];
		FVector U = Upper.GetSafeNormal() * (1.0 - Strength * 0.625);
		FVector V = Lower.GetSafeNormal() * (1.0 - Strength * 0.625);
		for (const int32 Offset : {-2, -1, 1, 2})
		{
			FVector Adjacent[FormJoints];
			SampleDelivery14(PitchClock + Offset / 30.0, Adjacent);
			const double Weight = Strength * (FMath::Abs(Offset) == 1 ? 0.25 : 0.0625);
			U += (Adjacent[FeL] - Adjacent[FsL]).GetSafeNormal() * Weight;
			V += (Adjacent[FwL] - Adjacent[FeL]).GetSafeNormal() * Weight;
		}
		J[FeL] = J[FsL] + (U.Normalize() ? U * Upper.Size() : Upper);
		J[FwL] = J[FeL] + (V.Normalize() ? V * Lower.Size() : Lower);
	}
	const double Low = FMath::Clamp(25.0 - ArmAngle, 0.0, 75.0) * FMath::SmoothStep(-0.34, -0.10, PitchClock) * (1.0 - FMath::SmoothStep(0.06, 0.30, PitchClock));
	if (Low > 0.0)
	{
		auto Swing = [&J](const FQuat& Q, const FVector& Center, std::initializer_list<EFormJoint> Which) { for (EFormJoint W : Which) { J[W] = Center + Q.RotateVector(J[W] - Center); } };
		const FVector Ahead(0, 1, 0);
		Swing(FQuat(Ahead, -FMath::DegreesToRadians(Low * 0.45)), J[FP], {FN, FH, FsL, FsR, FeL, FeR, FwL, FwR});
		Swing(FQuat(Ahead, -FMath::DegreesToRadians(Low * 0.55)), J[FsR], {FeR, FwR});
		Swing(FQuat(Ahead, -FMath::DegreesToRadians(Low)), FVector::ZeroVector, {FoR, FpR});
	}
	FKbuPose P;
	P.Form = 1.0;
	P.Root = (J[FhL] + J[FhR]) * 0.5;
	P.HandWeight[0] = P.HandWeight[1] = 1.0;
	const EFormJoint Side[2][7] = {{FsR, FeR, FwR, FkR, FaR, FtR, FhR}, {FsL, FeL, FwL, FkL, FaL, FtL, FhL}};
	for (int32 I = 0; I < 2; ++I)
	{
		const EFormJoint* S = Side[I];
		P.Shoulder[I] = J[S[0]];
		P.Elbow[I] = J[S[0]] + (J[S[1]] - J[S[0]]).GetSafeNormal() * 27.8;
		P.Hand[I] = P.Elbow[I] + (J[S[2]] - J[S[1]]).GetSafeNormal() * 27.4;
		P.HandAim[I] = ((J[S[2]] - J[S[1]]).GetSafeNormal() + J[I == 0 ? FoR : FoL] * 0.01).GetSafeNormal(); // 표에는 아래팔에서 꺾인 만큼 적혀 있다
		P.HandFace[I] = J[I == 0 ? FpR : FpL].GetSafeNormal();
		P.Knee[I] = J[S[3]];
		P.Ankle[I] = J[S[4]];
		P.Sole[I] = Shoe(J[S[3]], J[S[4]], J[S[5]]);
	}
	const FVector Spine = (J[FN] - P.Root).GetSafeNormal();
	P.Spine = Spine;
	P.Held = PitchClock < 0.0 ? 0 : -1;
	P.Joined = 1.0 - FMath::SmoothStep(-0.57, -0.47, PitchClock) + FMath::SmoothStep(2.9, 3.35, PitchClock); // 던진 뒤에는 다시 세트 자세로 기다린다
	P.Hip = Facing(J[FhL] - J[FhR], FMath::Lerp(FVector(0, 0, 1), Spine, 0.45 * (1.0 - 0.7 * FMath::SmoothStep(-0.16, -0.08, PitchClock) * (1.0 - FMath::SmoothStep(0.10, 0.23, PitchClock)))));
	P.Chest = Facing(J[FsL] - J[FsR], Spine);
	const double Yaw = FMath::DegreesToRadians(Turn);
	P.Look = Facing(FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0), FMath::Lerp(FVector(0, 0, 1), Spine, 0.45));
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
	const double Form = FMath::Clamp(Pose.Form, 0.0, 1.0);
	const TCHAR* const Column[] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head")};
	auto Straight = [&Bones](FCompactPoseBoneIndex Bone) // 똑바로 선 자세의 방향 (서 있는 동작은 골반이 비딱하다)
	{
		FTransform T = FTransform::Identity;
		for (; Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone))
		{
			T = T * Bones.GetRefPoseTransform(Bone);
		}
		return T.GetRotation();
	};
	FQuat Stood[UE_ARRAY_COUNT(Column)];
	for (int32 I = 0; I < UE_ARRAY_COUNT(Column); ++I)
	{
		const FCompactPoseBoneIndex Bone = Find(Column[I]);
		Stood[I] = Straight(Bone);
	}
	FTransform Hip = Space.GetComponentSpaceTransform(Pelvis);
	Hip.AddToTranslation(Pose.Pelvis);
	Hip.SetRotation(FQuat(Up, FMath::DegreesToRadians(Pose.Twist * 0.4)) * Hip.GetRotation());
	Set(Pelvis, Hip);
	FTransform Back = Space.GetComponentSpaceTransform(Spine);
	Back.SetRotation(FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(Pose.Side)) * FQuat(Side, -FMath::DegreesToRadians(Pose.Lean)) * FQuat(Up, FMath::DegreesToRadians(Pose.Twist * 0.6)) * Back.GetRotation());
	Set(Spine, Back);
	if (Form > 0.0)
	{
		const double Share[] = {0.0, 0.15, 0.35, 0.6, 0.85, 1.0};
		FQuat More = FQuat::Identity; // 등뼈가 나눠 도느라 덜 숙인 만큼 더 숙인다
		for (int32 I = 0, Pass = 0; I < UE_ARRAY_COUNT(Column); ++I)
		{
			const FCompactPoseBoneIndex Bone = Find(Column[I]);
			if (I == 7 && Pass < 2)
			{
				const FVector Middle = (Space.GetComponentSpaceTransform(Limbs[0][0]).GetTranslation() + Space.GetComponentSpaceTransform(Limbs[1][0]).GetTranslation()) * 0.5;
				More = FQuat::FindBetweenVectors(Space.GetComponentSpaceTransform(Find(Column[6])).GetTranslation() - Middle, Pose.Spine) * More;
				++Pass;
				I = 0;
				continue;
			}
			if (!Bone.IsValid())
			{
				continue;
			}
			const FQuat Turn = I < 6 ? FQuat::Slerp(Pose.Hip, Pose.Chest, Share[I]) : FQuat::Slerp(Pose.Chest, Pose.Look, (I - 5) / 3.0);
			FTransform T = Space.GetComponentSpaceTransform(Bone);
			T.SetRotation(FQuat::Slerp(T.GetRotation(), (I > 0 && I < 5 ? More * Turn : Turn) * Stood[I], Form));
			if (I == 0)
			{
				T.SetTranslation(FMath::Lerp(T.GetTranslation(), Pose.Root + Pose.Hip.RotateVector(FVector(0, 0, 2.4)), Form));
			}
			Set(Bone, T);
		}
		for (int32 I = 0; I < 2; ++I) // 어깨뼈가 팔 뿌리를 따라간다
		{
			const FCompactPoseBoneIndex Bone = Find(I == 0 ? TEXT("clavicle_r") : TEXT("clavicle_l"));
			if (Bone.IsValid())
			{
				FTransform T = Space.GetComponentSpaceTransform(Bone);
				const FQuat Aim = FQuat::FindBetweenVectors(Space.GetComponentSpaceTransform(Limbs[2 + I][0]).GetTranslation() - T.GetTranslation(), Pose.Shoulder[I] - T.GetTranslation());
				T.SetRotation(FQuat::Slerp(FQuat::Identity, Aim, FMath::Min(1.0, 0.5 / FMath::Max(Aim.GetAngle(), 0.01)) * Form) * T.GetRotation());
				Set(Bone, T);
			}
		}
	}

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
		if (Form > 0.0)
		{
			Target = FMath::Lerp(Target, bLeg ? Pose.Ankle[I] : Pose.Hand[I], Form);
			Pole = FMath::Lerp(Pole, bLeg ? Pose.Knee[I] : Pose.Elbow[I], Form);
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
			End.SetRotation(bLeg ? FQuat::Slerp(Feet[I].GetRotation(), Pose.Sole[I] * Straight(Limbs[L][2]), Form) : Joint.GetRotation() * Wrist);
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
