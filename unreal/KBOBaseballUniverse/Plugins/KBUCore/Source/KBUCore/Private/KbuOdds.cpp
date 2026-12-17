#include "KbuOdds.h"

#include <array>

using namespace kbu::match;

namespace
{
constexpr int32 MostRuns = 16; // 한 이닝 점수. 그 이상은 마지막 칸에 모은다
constexpr int32 MostLead = 24;
using FRuns = std::array<double, MostRuns>;

// 한 타석의 결과 (리그 평균)
constexpr double PWalk = 0.098;
constexpr double PSingle = 0.160;
constexpr double PDouble = 0.044;
constexpr double PTriple = 0.004;
constexpr double PHomer = 0.023;
constexpr double PStrikeout = 0.185;
constexpr double PInPlayOut = 1.0 - PWalk - PSingle - PDouble - PTriple - PHomer - PStrikeout;

// 한 타석 뒤로 갈 곳을 모두 부른다: Go(확률, 주자, 아웃, 점수)
template <typename F>
void Step(int32 Bases, int32 Outs, F&& Go)
{
	const bool B1 = (Bases & 1) != 0;
	const bool B2 = (Bases & 2) != 0;
	const bool B3 = (Bases & 4) != 0;
	const int32 On = B1 + B2 + B3;
	// 볼넷: 밀려나는 주자만 움직인다
	Go(PWalk, !B1 ? Bases | 1 : !B2 ? Bases | 3 : 7, Outs, B1 && B2 && B3 ? 1 : 0);
	// 안타: 3루 주자는 들어오고, 2루와 1루 주자는 한 베이스 더 갈 때가 있다
	for (const bool bFar2 : {false, true})
	{
		for (const bool bFar1 : {false, true})
		{
			const double P = (B2 ? (bFar2 ? 0.60 : 0.40) : (bFar2 ? 0.0 : 1.0)) * (B1 ? (bFar1 ? 0.28 : 0.72) : (bFar1 ? 0.0 : 1.0));
			const bool bThird = B2 && !bFar2; // 앞 주자가 3루에 서면 1루 주자는 2루까지
			Go(PSingle * P, 1 | (B1 ? (bFar1 && !bThird ? 4 : 2) : 0) | (bThird ? 4 : 0), Outs, (B3 ? 1 : 0) + (B2 && bFar2 ? 1 : 0));
		}
	}
	Go(PDouble * 0.42, 2, Outs, On);
	Go(PDouble * 0.58, 2 | (B1 ? 4 : 0), Outs, On - (B1 ? 1 : 0));
	Go(PTriple, 4, Outs, On);
	Go(PHomer, 0, Outs, On + 1);
	Go(PStrikeout, Bases, Outs + 1, 0);
	if (Outs == 2)
	{
		Go(PInPlayOut, 0, 3, 0);
		return;
	}
	const double Twin = B1 ? 0.22 : 0.0;       // 병살
	const double Score = B3 ? 0.42 : 0.0;      // 3루 주자가 들어온다
	const double Push = B2 && !B3 ? 0.35 : 0.0; // 2루 주자가 3루로
	Go(PInPlayOut * Twin, (B2 ? 4 : 0), Outs + 2, Outs == 0 && B3 ? 1 : 0);
	const double Left = PInPlayOut * (1.0 - Twin);
	Go(Left * Score, (Bases & 3), Outs + 1, 1);
	Go(Left * Push, (Bases & 1) | 4, Outs + 1, 0);
	Go(Left * (1.0 - Score - Push), Bases, Outs + 1, 0);
}

// 이닝이 끝날 때까지 나올 점수의 분포
const FRuns& Frame(int32 Bases, int32 Outs)
{
	static const auto Table = []
	{
		std::array<std::array<FRuns, 3>, 8> All{};
		for (int32 B = 0; B < 8; ++B)
		{
			for (int32 O = 0; O < 3; ++O)
			{
				std::array<std::array<FRuns, 3>, 8> Now{};
				Now[B][O][0] = 1.0;
				for (int32 Turn = 0; Turn < 60; ++Turn)
				{
					std::array<std::array<FRuns, 3>, 8> Next{};
					for (int32 X = 0; X < 8; ++X)
					{
						for (int32 Y = 0; Y < 3; ++Y)
						{
							Step(X, Y, [&](double P, int32 ToBases, int32 ToOuts, int32 Runs)
								{
									for (int32 R = 0; P > 0.0 && R < MostRuns; ++R)
									{
										const double Part = Now[X][Y][R] * P;
										const int32 To = FMath::Min(R + Runs, MostRuns - 1);
										(ToOuts >= 3 ? All[B][O][To] : Next[ToBases][ToOuts][To]) += Part;
									}
								});
						}
					}
					Now = Next;
				}
			}
		}
		return All;
	}();
	return Table[Bases & 7][FMath::Clamp(Outs, 0, 2)];
}
} // namespace

int32 KbuClutchLevel(const GameState& S)
{
	return !IsClutch(S) ? 0 : S.bases[0] && S.bases[1] && S.bases[2] ? 3 : S.bases[1] || S.bases[2] ? 2 : 1;
}

double KbuRunsToCome(int32 Bases, int32 Outs)
{
	double Sum = 0.0;
	for (int32 R = 0; R < MostRuns; ++R)
	{
		Sum += R * Frame(Bases, Outs)[R];
	}
	return Sum;
}

FKbuOdds KbuWinOdds(const GameState& S, int32 Team, int32 Regulation, int32 MaxInnings)
{
	// Home[차이]: 그 시점에 홈팀이 이길 확률, Even: 비길 확률. 차이는 홈 - 원정
	struct FLine
	{
		std::array<double, MostLead * 2 + 1> Home{};
		std::array<double, MostLead * 2 + 1> Even{};
	};
	auto At = [](int32 Lead) { return static_cast<std::size_t>(FMath::Clamp(Lead, -MostLead, MostLead) + MostLead); };
	const int32 Last = FMath::Max(MaxInnings, S.inning);
	FLine After; // 다음 이닝 초가 시작될 때
	for (int32 D = -MostLead; D <= MostLead; ++D)
	{
		After.Home[At(D)] = D > 0 ? 1.0 : 0.0;
		After.Even[At(D)] = D == 0 ? 1.0 : 0.0;
	}
	auto Play = [&At](const FLine& Then, int32 Lead, int32 Bases, int32 Outs, int32 Sign)
	{
		FKbuOdds Out; // Win = 홈팀
		for (int32 R = 0; R < MostRuns; ++R)
		{
			const double P = Frame(Bases, Outs)[R];
			Out.Win += P * Then.Home[At(Lead + Sign * R)];
			Out.Tie += P * Then.Even[At(Lead + Sign * R)];
		}
		return Out;
	};
	int32 Mask = 0;
	for (int32 B = 0; B < 3; ++B)
	{
		Mask |= S.bases[B] ? 1 << B : 0;
	}
	const int32 Now = S.Lead(kHome);
	FKbuOdds Out;
	for (int32 Inning = Last; Inning >= S.inning; --Inning)
	{
		const bool bEnds = Inning >= Regulation;
		FLine Over = After; // 이 이닝 말이 끝났을 때
		for (int32 D = -MostLead; bEnds && D <= MostLead; ++D)
		{
			if (D != 0)
			{
				Over.Home[At(D)] = D > 0 ? 1.0 : 0.0;
				Over.Even[At(D)] = 0.0;
			}
		}
		if (Inning == S.inning && S.half == Half::Bottom)
		{
			Out = Play(Over, Now, Mask, S.outs, 1);
			break;
		}
		FLine Middle; // 이 이닝 말이 시작될 때
		for (int32 D = -MostLead; D <= MostLead; ++D)
		{
			const FKbuOdds O = bEnds && D > 0 ? FKbuOdds{1.0, 0.0} : Play(Over, D, 0, 0, 1);
			Middle.Home[At(D)] = O.Win;
			Middle.Even[At(D)] = O.Tie;
		}
		if (Inning == S.inning)
		{
			Out = Play(Middle, Now, Mask, S.outs, -1);
			break;
		}
		for (int32 D = -MostLead; D <= MostLead; ++D)
		{
			const FKbuOdds O = Play(Middle, D, 0, 0, -1);
			After.Home[At(D)] = O.Win;
			After.Even[At(D)] = O.Tie;
		}
	}
	Out.Win = Team == kHome ? Out.Win : FMath::Max(0.0, 1.0 - Out.Win - Out.Tie);
	return Out;
}
