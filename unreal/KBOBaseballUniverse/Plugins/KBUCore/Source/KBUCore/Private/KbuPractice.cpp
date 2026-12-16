#include "KbuPractice.h"

#include <algorithm>

using namespace kbu::match;
using kbu::domain::Position;

void FKbuPracticeScore::Add(const FKbuPracticeScore& O)
{
	Pitches += O.Pitches;
	Strikes += O.Strikes;
	Misses += O.Misses;
	Contacts += O.Contacts;
	Batters += O.Batters;
	Strikeouts += O.Strikeouts;
	Walks += O.Walks;
	Hits += O.Hits;
	Homers += O.Homers;
	BestKmh = FMath::Max(BestKmh, O.BestKmh);
}

GameSetup FKbuPractice::Setup(const FKbuCoreData& Data, uint64 Seed) const
{
	GameSetup S;
	S.seed = Seed;
	TeamSetup& Us = bBatting ? S.away : S.home;
	TeamSetup& Them = bBatting ? S.home : S.away;
	Us.team = Mine;
	Them.team = Rival;
	Us.rotationSlot = Them.rotationSlot = static_cast<int32>(Seed % 5);
	if (!bBatting)
	{
		Us.userStarter = Who;
		return S;
	}
	Them.userStarter = Against;
	if (!Who.IsValid())
	{
		return S;
	}
	// 고른 타자가 첫 타석에 나오도록 AI 타순을 돌린다. 자리가 없으면 지명타자로 넣는다
	const auto Hand = Against.IsValid() ? Data.Pack.GetPlayer(Against).throws : kbu::domain::Hand::Right;
	LineupData Line = BuildTeamPlan(Data.Pack, Mine, {}, Us.rotationSlot, true, Hand).lineup;
	if (std::find(Line.order.begin(), Line.order.end(), Who) == Line.order.end())
	{
		for (std::size_t I = 0; I < Line.order.size(); ++I)
		{
			if (Line.positions[I] == Position::DesignatedHitter)
			{
				Line.order[I] = Who;
			}
		}
	}
	const auto First = std::find(Line.order.begin(), Line.order.end(), Who) - Line.order.begin();
	std::rotate(Line.order.begin(), Line.order.begin() + First % 9, Line.order.end());
	std::rotate(Line.positions.begin(), Line.positions.begin() + First % 9, Line.positions.end());
	Us.userLineup = true;
	Us.userOrder = Line.order;
	Us.userPositions = Line.positions;
	return S;
}

ControlConfig FKbuPractice::Control() const
{
	ControlConfig C;
	(bBatting ? C.batting : C.pitching)[Side()] = true;
	C.pace = true;
	return C;
}

bool FKbuPractice::Over(const FKbuMatch& Match) const
{
	const bool bOne = bBatting && Who.IsValid();
	const auto& Log = Match.Replay().ShownEvents();
	return Match.Done() || std::any_of(Log.begin(), Log.end(), [bOne](const GameEvent& E)
		{ return E.type == EventType::InningEnd || (bOne && E.type == EventType::PlateAppearanceEnd); });
}

FKbuPracticeScore FKbuPractice::Count(const FKbuMatch& Match) const
{
	FKbuPracticeScore S;
	for (const GameEvent& E : Match.Replay().ShownEvents())
	{
		if (E.type == EventType::InningEnd || (bBatting && Who.IsValid() && S.Batters > 0))
		{
			break;
		}
		if (E.type == EventType::PitchResult)
		{
			const PitchCall Call = std::get<PitchResultData>(E.data).call;
			++S.Pitches;
			S.Strikes += Call != PitchCall::Ball && Call != PitchCall::HitByPitch ? 1 : 0;
			S.Misses += Call == PitchCall::SwingingStrike ? 1 : 0;
			S.Contacts += Call == PitchCall::Foul || Call == PitchCall::FoulTip || Call == PitchCall::FoulBunt || Call == PitchCall::InPlay ? 1 : 0;
		}
		else if (E.type == EventType::BattedBall)
		{
			S.BestKmh = FMath::Max(S.BestKmh, std::get<BattedBallData>(E.data).exitVeloKmh);
		}
		else if (E.type == EventType::PlateAppearanceEnd)
		{
			const PaResult R = std::get<PlateAppearanceEndData>(E.data).result;
			++S.Batters;
			S.Strikeouts += R == PaResult::Strikeout ? 1 : 0;
			S.Walks += R == PaResult::Walk || R == PaResult::IntentionalWalk || R == PaResult::HitByPitch ? 1 : 0;
			S.Hits += R == PaResult::Single || R == PaResult::Double || R == PaResult::Triple || R == PaResult::HomeRun ? 1 : 0;
			S.Homers += R == PaResult::HomeRun ? 1 : 0;
		}
	}
	return S;
}