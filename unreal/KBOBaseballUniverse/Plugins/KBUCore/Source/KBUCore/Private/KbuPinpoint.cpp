#include "KbuPinpoint.h"

namespace
{
struct FShape
{
	const TCHAR* Code;
	double Start;    // 가운데에서 곧게 나가는 방향
	double Turns[3]; // 이어서 도는 각도. 0 이면 끝. 모두 꼭대기에서 끝난다
};

// 오른손 투수 기준. 왼손 투수는 좌우를 뒤집는다.
// 위 열은 더쇼 24~26 화면에서 본 모양(커브는 더쇼 22 공략의 설명과 21 화면), 아래 일곱은 자료를 못 찾아 정한 모양이다.
const FShape KbuShapes[] = {
	{TEXT("FF"), 180, {0, 0, 0}},     // 아래로, 다시 위로 곧게
	{TEXT("TC"), 180, {-180, 0, 0}},
	{TEXT("SL"), 270, {-270, 0, 0}},
	{TEXT("SW"), 225, {135, 0, 0}},
	{TEXT("FC"), 270, {90, 0, 0}},
	{TEXT("CC"), 0, {-360, 0, 0}},
	{TEXT("SI"), 90, {90, -180, 0}},
	{TEXT("FS"), 270, {180, -90, 0}},
	{TEXT("KC"), 135, {-135, 0, 0}},
	{TEXT("CU"), 225, {-225, 0, 0}},

	{TEXT("CH"), 0, {360, 0, 0}},
	{TEXT("FT"), 90, {-90, 0, 0}},
	{TEXT("SV"), 315, {-315, 0, 0}},
	{TEXT("FO"), 90, {-180, 90, 0}},
	{TEXT("SC"), 180, {180, 0, 0}},
	{TEXT("KN"), 180, {90, -270, 0}},
	{TEXT("VC"), 90, {270, 0, 0}},
};

constexpr double ArcDegPerSec = 400.0;
constexpr double DemoTop = 0.9;   // 시범이 꼭대기에서 쉬는 시간
constexpr double DemoPull = 0.2;
constexpr double DemoBottom = 0.7;
constexpr double DemoBack = 0.3;
constexpr double GiveUp = 0.6;    // 놓을 때를 이만큼 넘기면 그냥 던진 것

FVector2D OnRim(double Deg)
{
	const double R = FMath::DegreesToRadians(Deg);
	return FVector2D(FMath::Sin(R), FMath::Cos(R));
}

double Drop(double Off, double Free, double Zero) // Free 까지는 1, Zero 에서 0
{
	return FMath::Clamp(1.0 - (Off - Free) / (Zero - Free), 0.0, 1.0);
}

int32 Grade(double Off, double Good, double Fair)
{
	return Off <= Good ? 0 : Off <= Fair ? 1 : 2;
}

double PullDeg(const FVector2D& To, const FVector2D& Aim) // 꼭대기에서 To 로 그은 선이 Aim 쪽에서 벗어난 각도
{
	const FVector2D Top(0.0, 1.0);
	auto Deg = [&Top](const FVector2D& P) { const FVector2D D = P - Top; return FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Y)); };
	return Deg(To) - Deg(Aim);
}
} // namespace

FVector2D FKbuPinpoint::FLeg::At(double T) const
{
	return bArc ? OnRim(From + Turn * T) : FMath::Lerp(A, B, T);
}

void FKbuPinpoint::Open(const FString& PitchCode, bool bLefty, double Rush)
{
	Close();
	const FShape* Shape = &KbuShapes[0];
	for (const FShape& S : KbuShapes)
	{
		Shape = PitchCode == S.Code ? &S : Shape;
	}
	const double Side = bLefty ? -1.0 : 1.0;
	double At = Shape->Start * Side;
	auto Line = [this, Rush](const FVector2D& A, const FVector2D& B, double Sec)
	{
		FLeg L;
		L.A = A;
		L.B = B;
		L.Len = (B - A).Size();
		L.Sec = Sec * Rush;
		Legs.Add(L);
	};
	Line(FVector2D::ZeroVector, OnRim(At), 0.3);
	if (Shape->Turns[0] == 0.0)
	{
		Line(OnRim(At), OnRim(0.0), 0.45);
	}
	for (const double Turn : Shape->Turns)
	{
		if (Turn != 0.0)
		{
			FLeg L;
			L.bArc = true;
			L.From = At;
			L.Turn = Turn * Side;
			L.Len = FMath::DegreesToRadians(FMath::Abs(Turn));
			L.Sec = FMath::Abs(Turn) / ArcDegPerSec * Rush;
			Legs.Add(L);
			At += L.Turn;
		}
	}
	Total = 0.0;
	for (const FLeg& L : Legs)
	{
		Total += L.Sec;
		const int32 Steps = L.bArc ? FMath::CeilToInt(L.Len / 0.08) : 1;
		for (int32 I = Outline.IsEmpty() ? 0 : 1; I <= Steps; ++I)
		{
			Outline.Add(FVector2f(L.At(static_cast<double>(I) / Steps)));
		}
	}
	Wait = 0.7 * Rush;
	Now = EKbuPin::Demo;
}

void FKbuPinpoint::Close()
{
	Now = EKbuPin::Off;
	Legs.Reset();
	Outline.Reset();
	Dots.Reset();
	Pull.Reset();
	Last = FVector2D::ZeroVector;
	Clock = U = Passed = Took = OffSum = OffSec = 0.0;
	Leg = 0;
	bCrossed = false;
}

FVector2D FKbuPinpoint::ReleaseAt() const
{
	return OnRim(180.0 - LeanDeg);
}

FVector2D FKbuPinpoint::ShapeAt(double Sec) const
{
	Sec = FMath::Max(Sec, 0.0);
	for (const FLeg& L : Legs)
	{
		if (Sec < L.Sec)
		{
			return L.At(Sec / L.Sec);
		}
		Sec -= L.Sec;
	}
	return FVector2D(0.0, 1.0);
}

double FKbuPinpoint::TopRing() const
{
	return Now == EKbuPin::Trace ? FMath::Max(0.0, 1.0 - Clock / Total) : -1.0;
}

double FKbuPinpoint::BottomRing() const
{
	return Now == EKbuPin::Hold ? FMath::Max(0.0, 1.0 - Clock / Wait) : -1.0;
}

FVector2D FKbuPinpoint::Demo(double BackSec) const
{
	const double Loop = Total + DemoTop + DemoPull + DemoBottom + DemoBack;
	double T = Clock - BackSec;
	if (T < 0.0)
	{
		return FVector2D::ZeroVector;
	}
	T = FMath::Fmod(T, Loop);
	if (T < Total + DemoTop)
	{
		return ShapeAt(T);
	}
	T -= Total + DemoTop;
	if (T < DemoPull)
	{
		return FMath::Lerp(FVector2D(0.0, 1.0), ReleaseAt(), T / DemoPull);
	}
	T -= DemoPull + DemoBottom;
	return FMath::Lerp(ReleaseAt(), FVector2D::ZeroVector, FMath::Clamp(T / DemoBack, 0.0, 1.0));
}

FVector2D FKbuPinpoint::Guide(double AheadSec) const
{
	switch (Now)
	{
	case EKbuPin::Demo: return Legs[0].At(0.34);
	case EKbuPin::Trace: return ShapeAt(Clock + AheadSec);
	case EKbuPin::Hold: return Clock + AheadSec * 0.5 >= Wait ? ReleaseAt() : FVector2D(0.0, 1.0);
	default: return FVector2D::ZeroVector;
	}
}

// 손의 자리 하나를 길에 맞춰 본다: 지금 토막의 바로 앞쪽에서 가장 가까운 자리로 나아가고, 벗어난 만큼 적는다
void FKbuPinpoint::Follow(const FVector2D& P, double Sec)
{
	auto Near = [&P](const FLeg& L, double Start, double& At)
	{
		double Least = MAX_dbl;
		for (int32 I = 0; I <= 15; ++I)
		{
			const double Try = FMath::Min(1.0, Start + 0.6 / L.Len * I / 15.0);
			const double Off = (L.At(Try) - P).Size();
			if (Off < Least - 1e-9)
			{
				Least = Off;
				At = Try;
			}
		}
		return Least;
	};
	double BestU = U;
	double Best = Near(Legs[Leg], U, BestU);
	if (Leg + 1 < Legs.Num() && U > 0.4) // 모서리를 둥글게 돌았다: 다음 토막으로 넘어가고 건너뛴 만큼 조금 깎는다
	{
		double NextU = 0.0;
		const double Next = Near(Legs[Leg + 1], 0.0, NextU);
		if (Next < 0.3 && Next < Best - 0.06)
		{
			OffSum += (1.0 - U) * Legs[Leg].Len * 0.08;
			Passed += Legs[Leg].Sec;
			++Leg;
			Best = Next;
			BestU = U = NextU;
		}
	}
	const FLeg& L = Legs[Leg];
	if (Best < 0.5)
	{
		U = BestU;
	}
	if (Leg > 0 && U < 0.2 / Legs[Leg].Len) // 꺾이는 곳: 앞 토막의 끝부분을 지나는 중이면 벗어난 것이 아니다
	{
		double Unused = 0.0;
		Best = FMath::Min(Best, Near(Legs[Leg - 1], FMath::Max(0.0, 1.0 - 0.4 / Legs[Leg - 1].Len), Unused));
	}
	OffSum += Best * Sec;
	OffSec += Sec;
	const double Behind = Clock - (Passed + U * L.Sec); // 알맞은 때보다 늦은 만큼
	const int32 G = FMath::Max(Grade(Best, 0.2, 0.45), FMath::Abs(Behind) > 0.25 + 0.15 * Total ? 1 : 0);
	Dots.Add({FVector2f(P), static_cast<uint8>(G)});
	const bool bTurnBack = Leg + 1 < Legs.Num() && L.bArc == Legs[Leg + 1].bArc; // 같은 길을 되돌아간다: 끝까지 간 뒤에 넘어간다
	const double Close = bTurnBack ? 0.1 : 0.35;
	if ((1.0 - U) * L.Len < Close && (L.At(1.0) - P).Size() < Close)
	{
		if (Leg + 1 < Legs.Num())
		{
			Passed += L.Sec;
			U = 0.0;
			++Leg;
		}
		else // 꼭대기 바로 앞에서 끝난 것으로 보므로 남은 거리의 시간을 더한다
		{
			Took = Clock + (1.0 - U) * L.Sec;
			Now = EKbuPin::Hold;
			Clock = 0.0;
		}
	}
}

bool FKbuPinpoint::Tick(double Sec, const FVector2D& Stick)
{
	if (Now == EKbuPin::Off)
	{
		return false;
	}
	const FVector2D To = Stick.SizeSquared() > 1.0 ? Stick.GetSafeNormal() : Stick;
	const FVector2D From = Last;
	Last = To;
	if (Now == EKbuPin::Result)
	{
		Clock += Sec;
		if (Clock > ResultSec)
		{
			Close();
		}
		return false;
	}
	if (Now == EKbuPin::Demo)
	{
		Clock += Sec;
		if (To.Size() < 0.3)
		{
			return false;
		}
		Now = EKbuPin::Trace;
		Clock = Legs[0].Sec * FMath::Min(To.Size(), 0.35); // 가운데를 떠난 때부터 잰다
		const int32 Steps = FMath::CeilToInt(To.Size() / 0.08);
		for (int32 I = 1; I <= Steps; ++I)
		{
			Follow(To * I / Steps, 0.0);
		}
		return false;
	}
	if (Now == EKbuPin::Trace)
	{
		if (Leg == 0 && To.Size() < 0.15) // 시작하자마자 손을 뗐다: 다시 그린다
		{
			Now = EKbuPin::Demo;
			Clock = U = OffSum = OffSec = 0.0;
			Dots.Reset();
			return false;
		}
		const int32 Steps = FMath::Max(1, FMath::CeilToInt((To - From).Size() / 0.08));
		for (int32 I = 1; I <= Steps && Now == EKbuPin::Trace; ++I)
		{
			Clock += Sec / Steps;
			Follow(FMath::Lerp(From, To, static_cast<double>(I) / Steps), Sec / Steps);
		}
		if (Now == EKbuPin::Trace && Clock > Total * 2.0 + 1.0) // 끝까지 못 그렸다
		{
			Took = Clock;
			OffSum = OffSec = 1.0;
			Finish(GiveUp, 0.0);
			return true;
		}
		return false;
	}

	const double Before = Clock;
	Clock += Sec;
	const FVector2D Aim = ReleaseAt();
	if (!bCrossed && From.Y > 0.0 && To.Y < -0.05)
	{
		const double Cut = From.Y / (From.Y - To.Y);
		const FVector2D Mid = FMath::Lerp(From, To, Cut);
		CrossLate = Before + Sec * Cut - Wait;
		CrossDeg = PullDeg(Mid, Aim);
		bCrossed = true;
	}
	else if (!bCrossed && From.Y <= 0.0 && To.Y < -0.3) // 손을 뗐다가 아래로만 당겼다
	{
		CrossLate = Clock - Wait;
		CrossDeg = PullDeg(To, Aim);
		bCrossed = true;
	}
	if (To.Y < 0.9)
	{
		Pull.Add(FVector2f(To));
	}
	if (bCrossed && (To.Y < -0.7 || Clock - Wait > CrossLate + 0.1))
	{
		Finish(CrossLate, To.Y < -0.3 ? 0.5 * (CrossDeg + PullDeg(To, Aim)) : CrossDeg);
		return true;
	}
	if (!bCrossed && Clock > Wait + GiveUp)
	{
		Finish(GiveUp, 0.0);
		return true;
	}
	return false;
}

void FKbuPinpoint::Finish(double LateSec, double AngleDeg)
{
	Result = FKbuPinScore();
	const double Shape = Drop(OffSec > 0.0 ? OffSum / OffSec : 0.0, 0.08, 0.5);
	const double Rate = Drop(FMath::Abs(Took - Total), 0.08 + 0.12 * Total, Took < Total ? 0.85 * Total : 0.3 + 0.8 * Total);
	Result.Accuracy = Shape * Rate;
	Result.Pace = Rate < Shape && Rate < 0.8 ? (Took < Total ? -1 : 1) : 0;
	Result.LateSec = LateSec;
	Result.AngleDeg = AngleDeg;
	Result.Grades[0] = Grade(1.0 - Result.Accuracy, 0.2, 0.5);
	Result.Grades[1] = Grade(FMath::Abs(LateSec), 0.05, 0.15);
	Result.Grades[2] = Grade(FMath::Abs(AngleDeg), 6.0, 15.0);
	Result.bPerfect = Result.Grades[0] + Result.Grades[1] + Result.Grades[2] == 0;
	Result.Quality = 0.5 * Result.Accuracy + 0.3 * Drop(FMath::Abs(LateSec), 0.05, 0.35) + 0.2 * Drop(FMath::Abs(AngleDeg), 6.0, 40.0);
	Now = EKbuPin::Result;
	Clock = 0.0;
}
