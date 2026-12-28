// 다이아몬드 클럽 4차례: 경기 고르기 · 경기 전 준비 · 결과와 보상 (docs/34 §4.11, docs/31 §7).
// KbuClubShop.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club_reward.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/cards/club_game.hpp"
#include "kbu/cards/club_league.hpp"
#include "kbu/random/rng.hpp"

namespace
{
FString ClubNumber(int64 N)
{
	return FText::AsNumber(N).ToString();
}

// 보상 한 칸의 이름: 카드면 "이름 OVR", 팩이면 팩 이름, 코인이면 "코인 500"
FString ClubPrizeKo(const kbu::cards::Prize& P)
{
	if (!P.card.empty())
	{
		const kbu::cards::Card* C = ClubRun().Cat->Find(P.card);
		return C ? FString::Printf(TEXT("%s %d"), *KbuToFString(C->nameKo), C->ovr) : KbuToFString(P.card);
	}
	if (!P.pack.empty())
	{
		return P.packCount > 1 ? FString::Printf(TEXT("%s %d개"), *ClubPackKo(KbuToFString(P.pack)), P.packCount) : ClubPackKo(KbuToFString(P.pack));
	}
	return TEXT("코인 ") + ClubNumber(P.coins);
}
} // namespace

namespace
{
// 난이도 한 줄 설명 (kbu::cards::DifficultyEase 와 맞춘다)
const TCHAR* const ClubLevelNote[] = {TEXT("타이밍·조준을 크게 봐 줍니다"), TEXT("조금 봐 줍니다"), TEXT("기본 판정"), TEXT("조금 엄격합니다"), TEXT("가장 엄격합니다")};

FString ClubTeamName(const FString& Org)
{
	for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
	{
		if (Org == ClubTeamIds[I])
		{
			return ClubTeamKo[I];
		}
	}
	return Org;
}

FString ClubRewardLine(const kbu::cards::GameReward& R)
{
	FString Out = R.coins > 0 ? FString::Printf(TEXT("코인 %s · XP %s"), *FText::AsNumber(R.coins).ToString(), *FText::AsNumber(R.xp).ToString()) : FString::Printf(TEXT("XP %s"), *FText::AsNumber(R.xp).ToString());
	if (!R.pack.empty())
	{
		Out += FString::Printf(TEXT(" · %s %d개"), *ClubPackKo(KbuToFString(R.pack)), R.packCount);
	}
	return Out;
}

// 0 인 것은 빼고 "일반 팩 3개 · XP 7,000 · 코인 500" (미니시즌 미션)
FString ClubGotLine(const kbu::cards::GameReward& R)
{
	TArray<FString> Parts;
	if (!R.pack.empty() && R.packCount > 0)
	{
		Parts.Add(FString::Printf(TEXT("%s %d개"), *ClubPackKo(KbuToFString(R.pack)), R.packCount));
	}
	if (R.xp > 0)
	{
		Parts.Add(TEXT("XP ") + FText::AsNumber(R.xp).ToString());
	}
	if (R.coins > 0)
	{
		Parts.Add(TEXT("코인 ") + FText::AsNumber(R.coins).ToString());
	}
	return Parts.IsEmpty() ? FString(TEXT("없음")) : FString::Join(Parts, TEXT(" · "));
}

FString ClubLeagueName(const kbu::cards::League& L, const kbu::cards::Club& Mine, int32 T)
{
	return T == 0 ? KbuToFString(Mine.name) : ClubTeamName(KbuToFString(L.teams[static_cast<size_t>(T)].org)) + TEXT(" 카드 팀");
}

// 포스트시즌 단계 이름 (시리즈 번호 0 와일드카드, 1 준플레이오프, 2 플레이오프, 3 한국시리즈)
const TCHAR* ClubStageName(int32 Series)
{
	switch (Series)
	{
	case 0: return TEXT("와일드카드 결정전");
	case 1: return TEXT("준플레이오프");
	case 2: return TEXT("플레이오프");
	default: return TEXT("한국시리즈");
	}
}

// 리그 3 / 7라운드 · 준플레이오프 2차전 · 한국시리즈 1차전
FString ClubLeagueTitle(const kbu::cards::League& L, const kbu::cards::LeagueMatch& M)
{
	if (!M.postseason)
	{
		return FString::Printf(TEXT("리그 %d / %d라운드"), L.round + 1, L.length);
	}
	return FString::Printf(TEXT("%s %d차전"), ClubStageName(M.series), M.game);
}

FString ClubCardName(const std::string& Id)
{
	const int32 I = ClubIndexOf(Id);
	return I != INDEX_NONE ? ClubAll()[I].Name : FString();
}

// 이벤트 상대 구단: 경기마다 돌고, 구단 이벤트면 내 구단과 다른 곳
FString ClubEventOpp(int32 Games, const FString& Avoid)
{
	const int32 N = UE_ARRAY_COUNT(ClubTeamIds);
	for (int32 K = 0; K < N; ++K)
	{
		const FString Org = ClubTeamIds[(Games * 7 + 3 + K) % N];
		if (Org != Avoid)
		{
			return Org;
		}
	}
	return ClubTeamIds[0];
}

// 승리 단계 보상 한 줄 (코인·XP·팩 중 있는 것만)
FString ClubStepLine(const kbu::cards::GameReward& G)
{
	TArray<FString> Parts;
	if (!G.pack.empty())
	{
		Parts.Add(FString::Printf(TEXT("%s %d개"), *ClubPackKo(KbuToFString(G.pack)), G.packCount));
	}
	if (G.coins > 0)
	{
		Parts.Add(FString::Printf(TEXT("코인 %s"), *FText::AsNumber(G.coins).ToString()));
	}
	if (G.xp > 0)
	{
		Parts.Add(FString::Printf(TEXT("XP %s"), *FText::AsNumber(G.xp).ToString()));
	}
	return FString::Join(Parts, TEXT(" · "));
}

// 다음에 받을 승리 단계 (다 받았으면 nullptr)
const kbu::cards::EventStep* ClubNextStep(int32 Wins)
{
	for (const kbu::cards::EventStep& S : kbu::cards::EventSteps())
	{
		if (S.wins > Wins)
		{
			return &S;
		}
	}
	return nullptr;
}
} // namespace

// 경기를 고르면 상대 덱을 만들고 경기 전 준비로
void SKbuUi::ClubPickGame(int32 Kind, const FString& Org, int32 Stage)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	ClubKind = Kind;
	ClubStage = Stage;
	ClubPath = Org;
	if (Kind == 2) // 리그: 상대는 리그 팀 편성 그대로
	{
		const auto M = kbu::cards::NextLeagueMatch(Mine.league);
		if (!M)
		{
			ClubPage = 12;
			bAnew = true;
			Session->Touch();
			return;
		}
		const kbu::cards::LeagueTeam& T = Mine.league.teams[static_cast<size_t>(M->home == 0 ? M->away : M->home)];
		ClubOppTeam = KbuToFString(T.org);
		ClubOpp = kbu::cards::Opponent{T.lineup, T.score};
		ClubPage = 6;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return;
	}
	if (Kind == 4) // 컨퀘스트 본거지: 그 구단 카드 팀, 빼앗은 본거지만큼 세게
	{
		const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
		ClubOppTeam = Org;
		const uint64 Seed = kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(Mine.games) * 100 + 91);
		ClubOpp = kbu::cards::MakeOpponent(*R.Cat, KbuToUtf8(Org), kbu::cards::ConquestTarget(Score, Mine.conquest), Seed);
		ClubPage = 6;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return;
	}
	if (Kind == 3) // 이벤트: 조건 편성, 상대는 같은 조건으로 이긴 수만큼 세게
	{
		const kbu::cards::EventDef* E = kbu::cards::FindEvent(KbuToUtf8(ClubEventId));
		if (!E)
		{
			ClubPage = 13;
			bAnew = true;
			Session->Touch();
			return;
		}
		const std::string MyOrg = kbu::cards::EventOrg(*E, Mine, KbuToUtf8(Org));
		const kbu::cards::EventLineup L = kbu::cards::MakeEventLineup(*R.Cat, Mine, *E, MyOrg);
		if (!L.ok)
		{
			TArray<FString> Lack;
			for (const std::string& M : L.missing)
			{
				Lack.Add(KbuToFString(M));
			}
			Session->Message = FString::Printf(TEXT("조건에 맞는 카드가 모자랍니다: %s 더 필요"), *FString::Join(Lack, TEXT(", ")));
			Session->Touch();
			return;
		}
		ClubEventLineup = L.lineup;
		ClubEventScore = L.score;
		const int32 Wins = kbu::cards::EventWins(Mine, *E);
		ClubOppTeam = ClubEventOpp(Mine.games, KbuToFString(MyOrg));
		const uint64 Seed = kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(Mine.games) * 100 + 77);
		ClubOpp = kbu::cards::MakeEventOpponent(*R.Cat, *E, KbuToUtf8(ClubOppTeam), kbu::cards::EventTarget(L.score, Wins), Seed);
		ClubStage = Wins;
		ClubPage = 6;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return;
	}
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	// 빠른 도전: 상대는 내 팀 점수에 맞추고 구단은 경기마다 돌아간다
	ClubOppTeam = Kind == 0 ? FString(ClubTeamIds[(Mine.games * 7 + 3) % UE_ARRAY_COUNT(ClubTeamIds)]) : Org;
	const double Aim = Kind == 0 ? FMath::RoundToDouble(Score) : kbu::cards::ChallengeTarget(Stage);
	const uint64 Seed = kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(Mine.games) * 100 + static_cast<uint64>(Stage) + 1);
	ClubOpp = kbu::cards::MakeOpponent(*R.Cat, KbuToUtf8(ClubOppTeam), Aim, Seed);
	ClubPage = 6;
	bAnew = true;
	Session->Message.Reset();
	Session->Touch();
}

// How: 0 직접 플레이, 1 관전, 2 자동 결과 (코인 50%)
void SKbuUi::ClubPlay(int32 How)
{
	FClubRun& R = ClubRun();
	kbu::cards::Club& Mine = *R.Mine;
	const TSharedPtr<FKbuCoreData> Core = Session->Data();
	const auto Issues = kbu::cards::CheckLineup(*R.Cat, Mine);
	if (!Core || !ClubOpp)
	{
		Session->Message = TEXT("경기 데이터를 읽지 못했습니다");
		Session->Touch();
		return;
	}
	const bool bEvent = ClubKind == 3;
	const bool bShow = ClubKind == 5;
	const kbu::cards::ShowdownDef* ShowDef = bShow ? kbu::cards::FindShowdown(Mine.showdown.id) : nullptr;
	if (bShow && (!ShowDef || !Mine.showdown.active))
	{
		Session->Message = TEXT("진행 중인 쇼다운이 없습니다");
		Session->Touch();
		return;
	}
	if (!Issues.empty() && !bEvent && !bShow) // 이벤트·쇼다운은 편성을 따로 쓴다
	{
		Session->Message = FString::Printf(TEXT("편성 문제를 먼저 고치세요: %s"), *KbuToFString(Issues.front()));
		Session->Touch();
		return;
	}
	const bool bLeague = ClubKind == 2;
	const auto LM = bLeague ? kbu::cards::NextLeagueMatch(Mine.league) : std::nullopt;
	if (bLeague && !LM)
	{
		Session->Message = TEXT("진행할 리그 경기가 없습니다");
		Session->Touch();
		return;
	}
	kbu::cards::CardSide Visitor{KbuToUtf8(ClubOppTeam), ClubOpp->lineup, Mine.games % 5};
	kbu::cards::CardSide Host{Mine.startTeam, bEvent ? ClubEventLineup : Mine.lineup, Mine.rotationSlot, Mine.name};
	Host.shortName = kbu::cards::AbbrOf(Mine);
	int32 SdStage = 0;
	int32 SdNeed = 0;
	int32 SdOuts = 0;
	if (bShow) // 드래프트 타선 + 혜택, 상대는 그 관문 보스가 선발 (치지 않으니 내 투수는 던지지 않는다)
	{
		Host.lineup = kbu::cards::ShowdownLineup(*R.Cat, Mine);
		Host.boost = Mine.showdown.perks;
		Host.rotationSlot = 0;
		while (Host.rotationSlot < 4 && Host.lineup.rotation[static_cast<size_t>(Host.rotationSlot)].empty())
		{
			++Host.rotationSlot;
		}
		Visitor.rotationSlot = 0;
		SdStage = FMath::Clamp(Mine.showdown.stage, 0, static_cast<int32>(ShowDef->stages.size()) - 1);
		SdNeed = kbu::cards::ShowdownNeed(Mine, *ShowDef);
		SdOuts = ShowDef->stages[static_cast<size_t>(SdStage)].outs;
	}
	uint64 Seed = kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(Mine.games) + 1000);
	std::string Stadium = Mine.stadium;
	if (bLeague) // 리그는 일정대로 홈·원정, 쉬는 불펜, 리그 시드
	{
		Visitor = kbu::cards::LeagueSide(Mine.league, Mine, LM->away);
		Host = kbu::cards::LeagueSide(Mine.league, Mine, LM->home);
		Seed = LM->seed;
		Stadium = kbu::cards::LeagueStadium(Mine, *LM);
	}
	const bool bMineHome = !bLeague || LM->home == 0;
	auto Game = kbu::cards::MakeClubGame(Core->Pack, *R.Cat, Visitor, Host, Stadium, Seed);
	if (!Game)
	{
		Session->Message = KbuToFString(Game.GetError().message);
		Session->Touch();
		return;
	}
	kbu::rules::RuleSet Rules = *Core->Rules;
	const bool bConquest = ClubKind == 4;
	if (ClubKind == 0 || bEvent || bConquest) // 빠른 도전·이벤트·컨퀘스트 3이닝
	{
		Rules.game.regulationInnings = 3;
		Rules.game.maxInnings = 5;
	}
	if (bLeague)
	{
		Rules = kbu::cards::LeagueRules(Mine.league, *Core->Rules, LM->postseason);
	}
	if (bShow) // 쇼다운: 말 공격만, 아웃 한도·목표 점수에 닿으면 끝
	{
		Rules.game.homeBatsOnly = true;
		Rules.game.outsLimit = SdOuts;
		Rules.game.runTarget = SdNeed;
		Rules.game.maxInnings = (SdOuts + 2) / 3;
		Rules.game.regulationInnings = FMath::Min(9, Rules.game.maxInnings);
		Rules.game.extraInningRunner = false;
	}
	const kbu::cards::GameKind Kind = bShow ? kbu::cards::GameKind::Showdown : bEvent ? kbu::cards::GameKind::Event : (ClubKind == 0 || bConquest) ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::Challenge;
	const FString EventId = ClubEventId;
	const kbu::cards::EventDef* EventDef = bEvent ? kbu::cards::FindEvent(KbuToUtf8(EventId)) : nullptr;
	const std::string Org = KbuToUtf8(ClubPath);
	const int32 Stage = ClubStage;
	const bool bAuto = How == 2;
	const FString Title = ShowDef ? FString::Printf(TEXT("%s · %s · %d아웃 안에 %d점"), *KbuToFString(ShowDef->nameKo), *KbuToFString(ShowDef->stages[static_cast<size_t>(SdStage)].nameKo), SdOuts, SdNeed)
		: bConquest ? FString::Printf(TEXT("컨퀘스트 · %s 본거지"), *ClubTeamName(ClubPath)) : EventDef ? FString::Printf(TEXT("이벤트 · %s%s · %d승째 도전"), *KbuToFString(EventDef->nameKo), EventDef->kind == kbu::cards::EventRule::PickTeam ? *(TEXT(" ") + ClubTeamName(ClubPath)) : TEXT(""), ClubStage + 1)
		: bLeague ? ClubLeagueTitle(Mine.league, *LM) : ClubKind == 0 ? FString(TEXT("빠른 도전")) : FString::Printf(TEXT("%s 도전 길 %d단계"), *ClubTeamName(ClubPath), Stage);
	const FString OppName = ShowDef ? ClubCardName(ShowDef->stages[static_cast<size_t>(SdStage)].boss) : ClubTeamName(ClubOppTeam);
	TOptional<kbu::match::GameSummary> Pre;
	TOptional<kbu::match::BoxScore> PreBox;
	TSharedPtr<FKbuMatch> Next;
	kbu::match::GameSetup Setup = Game.Value().setup;
	if (bAuto) // 경기를 바로 계산하고 기록지로 연다
	{
		kbu::match::StatisticalModel Model(Game.Value().pack, Core->Params);
		kbu::match::MatchEngine Engine(Game.Value().pack, Rules, Model, Core->Params);
		kbu::match::EventLog Log;
		auto Sum = Engine.Play(Setup, &Log);
		if (!Sum)
		{
			Session->Message = KbuToFString(Sum.GetError().message);
			Session->Touch();
			return;
		}
		Pre = Sum.Value();
		PreBox = kbu::match::BuildBoxScore(Log.events);
		Next = MakeShared<FKbuMatch>(Core.ToSharedRef(), std::move(Game.Value().pack), &Rules);
		FString Error;
		if (!Next->Open(std::move(Log.events), Setup.month, Error))
		{
			Session->Message = Error;
			Session->Touch();
			return;
		}
	}
	else
	{
		Next = MakeShared<FKbuMatch>(Core.ToSharedRef(), std::move(Game.Value().pack), &Rules);
	}
	const bool bDirect = How == 0; // 직접 플레이만 난이도 (입력 허용 폭·XP 배율)
	const FString Level = UTF8_TO_TCHAR(kbu::cards::DifficultyName(Mine.difficulty));
	auto Leave = [this, Kind, Org, Stage, bAuto, bDirect, Level, Pre, PreBox, Title, OppName, bLeague, bMineHome, Core, EventDef, EventId, ShowDef, SdNeed, SdOuts, bConquest](FKbuMatch& M)
	{
		Session->Ease = 1.0;
		kbu::match::GameSummary S;
		bool bOk = false;
		if (Pre)
		{
			S = *Pre;
			bOk = true;
		}
		else
		{
			M.Game().Wait(); // 중간에 나가면 남은 경기는 AI 가 이미 치르는 중
			auto Got = M.Game().Summary();
			bOk = Got.Ok();
			if (bOk)
			{
				S = Got.Value();
			}
		}
		FClubRun& Run = ClubRun();
		int32 MyRuns = bMineHome ? S.homeRuns : S.awayRuns;
		const int32 TheirRuns = bMineHome ? S.awayRuns : S.homeRuns;
		bool bWon = bOk && MyRuns > TheirRuns;
		FClubOutcome O;
		if (bLeague) // 순위·시리즈·같은 날 다른 경기·리그 끝 보상까지
		{
			const kbu::cards::LeagueSim Sim{Core->Pack, *Run.Cat, *Core->Rules, Core->Params};
			const kbu::match::BoxScore LBox = PreBox ? *PreBox : M.Replay().Today(); // 미니시즌 미션 기록 (안타·홈런·삼진…)
			auto Got = kbu::cards::FinishLeagueGame(*Run.Mine, Sim, S, bAuto, bDirect, bOk ? &LBox : nullptr);
			if (!Got)
			{
				Session->Message = KbuToFString(Got.GetError().message);
			}
			else
			{
				O.Reward = Got.Value().game;
				O.bLeagueEnd = Got.Value().finished;
				O.LeaguePlace = Got.Value().place;
				O.LeaguePrize = Got.Value().finish;
				for (const kbu::cards::MiniGot& G : Got.Value().missions)
				{
					O.LeagueMini.Add(G);
				}
			}
			O.bLeague = true;
			const kbu::cards::League& Lg = Run.Mine->league;
			if (O.bLeagueEnd)
			{
				O.LeagueNote = FString::Printf(TEXT("리그 끝 · 최종 %s"), *(O.LeaguePlace == 1 ? FString(TEXT("우승")) : O.LeaguePlace == 2 ? FString(TEXT("준우승")) : FString::Printf(TEXT("%d위"), O.LeaguePlace)));
			}
			else if (Lg.phase == 0)
			{
				const std::vector<int> St = kbu::cards::LeagueStanding(Lg);
				const int32 Rank = static_cast<int32>(std::find(St.begin(), St.end(), 0) - St.begin()) + 1;
				const kbu::cards::LeagueTeam& Me = Lg.teams[0];
				O.LeagueNote = FString::Printf(TEXT("정규시즌 %d / %d라운드 · %d승 %d패 %d무 · 지금 %d위"), Lg.round, Lg.length, Me.wins, Me.losses, Me.ties, Rank);
			}
			else
			{
				const auto Next = kbu::cards::NextLeagueMatch(Lg);
				if (Next)
				{
					const kbu::cards::LeagueSeries& Sr = Lg.series[static_cast<size_t>(Next->series)];
					const int32 W = Sr.high == 0 ? Sr.highWins : Sr.lowWins;
					const int32 Lo = Sr.high == 0 ? Sr.lowWins : Sr.highWins;
					O.LeagueNote = FString::Printf(TEXT("%s · 시리즈 %d승 %d패"), ClubStageName(Next->series), W, Lo);
				}
			}
		}
		else if (ShowDef) // 목표 점수를 냈는가, 관문 진행, 보스 보상
		{
			const int32 WonBefore = Run.Mine->showdown.won;
			int32 SdRuns = bOk ? MyRuns : 0;
			int32 ForceWin = 0; // 화면 확인용: -KbuSdForceWin=1 이면 쇼다운 경기를 목표 점수만큼 낸 것으로
			if (FParse::Value(FCommandLine::Get(), TEXT("KbuSdForceWin="), ForceWin) && ForceWin == 1)
			{
				SdRuns = FMath::Max(SdRuns, kbu::cards::ShowdownNeed(*Run.Mine, *ShowDef));
				MyRuns = SdRuns;
			}
			const kbu::cards::ShowdownOutcome Got = kbu::cards::FinishShowdownGame(*Run.Mine, *ShowDef, SdRuns, bAuto, bDirect);
			bWon = Got.won;
			O.Reward = Got.game;
			O.bShowdown = true;
			O.SdStage = Got.stage;
			O.SdNeed = SdNeed;
			O.SdOuts = SdOuts;
			O.bSdFinal = Got.final;
			O.SdWon = WonBefore | (Got.won ? 1 << Got.stage : 0);
			O.SdClear = Got.clear;
			O.SdCard = KbuToFString(Got.clearCard);
		}
		else if (bConquest) // 본거지 차지 또는 보낸 팬 절반 잃음, 목표 보상
		{
			const kbu::cards::ConquestOutcome Got = kbu::cards::FinishConquestBattle(*Run.Mine, bWon, bAuto, bDirect);
			O.Reward = Got.game;
			O.bConquest = true;
			O.CqNote = Got.captured ? FString::Printf(TEXT("%s 본거지를 빼앗았습니다 · 본거지 %d / 9"), *ClubTeamName(KbuToFString(Org)), kbu::cards::ConquestHomesTaken(Run.Mine->conquest))
				: FString::Printf(TEXT("본거지를 지켜냈습니다 · 보낸 팬 %d 잃음"), Got.lost);
			for (const int G : Got.goals)
			{
				O.CqNote += FString::Printf(TEXT(" · 목표 보상: %s"), *ClubRewardLine(kbu::cards::ConquestGoals()[static_cast<size_t>(G)].reward));
			}
		}
		else if (EventDef) // 이긴 수·승리 단계 보상
		{
			const kbu::cards::EventOutcome Got = kbu::cards::FinishEventGame(*Run.Mine, *EventDef, bWon, bAuto, bDirect);
			O.Reward = Got.game;
			O.bEvent = true;
			O.EventId = EventId;
			O.EventOrg = KbuToFString(Org);
			O.EventWins = Got.wins;
			O.EventLosses = Got.losses;
			O.EventBest = Got.best;
			O.bEventOver = Got.runOver;
			for (const kbu::cards::EventStep& St : Got.reached)
			{
				O.EventGot.Add(St);
			}
		}
		else
		{
			O.Reward = kbu::cards::FinishGame(*Run.Mine, Kind, Org, Stage, bWon, bAuto, bDirect);
		}
		O.bWon = bWon;
		O.bMineHome = bMineHome;
		{
			const kbu::match::BoxScore Bx = PreBox ? *PreBox : M.Replay().Today();
			int32 Sum[2] = {0, 0};
			for (int32 Side = 0; Side < 2; ++Side)
			{
				for (const int V : Bx.teams[Side].lineScore)
				{
					O.Line[Side].Add(V);
					Sum[Side] += V;
				}
				O.Hits[Side] = Bx.teams[Side].hits;
				O.Errs[Side] = Bx.teams[Side].errors;
			}
			O.bBox = bOk && Sum[0] == S.awayRuns && Sum[1] == S.homeRuns && O.Line[0].Num() > 0;
			for (const kbu::match::PitcherLine& P : Bx.pitchers)
			{
				const FString Name = KbuToFString(M.Pack().GetPlayer(P.player).nameKo);
				if (P.win) { O.WinP = Name; }
				if (P.loss) { O.LoseP = Name; }
				if (P.save) { O.SaveP = Name; }
			}
		}
		O.bTie = bOk && MyRuns == TheirRuns && !O.bShowdown;
		O.Mine = MyRuns;
		O.Their = TheirRuns;
		O.Innings = S.innings;
		O.bAuto = bAuto;
		O.Level = bDirect ? Level : FString();
		O.Title = Title;
		O.Opp = OppName;
		O.Stage = Stage;
		O.bChallenge = Kind == kbu::cards::GameKind::Challenge;
		if (const kbu::cards::Season* Season = ClubSeason()) // 프로그램 미션 점수
		{
			for (const kbu::cards::Gain& G : kbu::cards::RecordGame(*Run.Mine, *Run.Cat, *Season, bWon))
			{
				const kbu::cards::Track* T = Season->FindTrack(G.track);
				O.Gains.Add({T ? KbuToFString(T->nameKo) : KbuToFString(G.track), G.points});
			}
		}
		// 시장은 경기를 마칠 때마다 하루 간다: 걸어 둔 주문 중 그날 값이 닿은 것을 체결
		O.Filled = static_cast<int32>(kbu::cards::AdvanceMarket(*Run.Cat, *Run.Mine).size());
		ClubOutcome = O;
		ClubKeep();
		ClubPage = 7;
		bAnew = true;
	};
	Session->Ease = bDirect ? kbu::cards::DifficultyEase(Mine.difficulty) : 1.0;
	Session->StartClubMatch(Next.ToSharedRef(), How == 0 ? 1 : 2, bAuto ? nullptr : &Setup, Leave);
}

// 경기 고르기: 빠른 도전, 리그, 구단 도전 길 10개 (이벤트는 다음에)
TSharedRef<SWidget> SKbuUi::ClubGames()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const auto Data = Session->Data();
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	const kbu::cards::League& Lg = Mine.league;

	// 오른쪽 자세히 (고른 칸에 따라 바뀜): 머리 · 제목 · 설명 · 숫자 셋 · 덧붙임 · 누를 단추 안내
	auto Detail = [this](const FString& Title, const FString& Desc, const TArray<TPair<FString, FString>>& Stats, TSharedRef<SWidget> Extra, const FString& Go, bool bTable) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (const auto& [L, V] : Stats)
		{
			Row->AddSlot().AutoWidth().Padding(0, 0, 44, 0)[ClubStat(L, V)];
		}
		TSharedRef<SHorizontalBox> Keys = SNew(SHorizontalBox);
		if (!Go.IsEmpty())
		{
			Keys->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Cap(EKbuPad::Ok)];
			Keys->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 30, 0)[Text(Go, 19, KbuInk, true)];
		}
		if (bTable)
		{
			Keys->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Cap(EKbuPad::Y)];
			Keys->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("순위표"), 19, KbuInk, true)];
		}
		return SNew(SBox).MinDesiredHeight(510)[ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선택한 경기"), 15, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Title, 36, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Wrap(Desc, 18, Hex(0x3A4656))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Row]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Extra]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Keys], FMargin(36, 26), true)];
	};
	auto Gray = [](TSharedRef<SWidget> Inside) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(18, 14))[Inside];
	};
	auto Reward = [Gray](const FString& Head, const kbu::cards::GameReward& G, const FString& Note) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Head, 15, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(ClubRewardLine(G), 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Note.IsEmpty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Text(Note, 15, Hex(0x5B6878)))]];
		return Gray(Row);
	};

	auto LeagueLook = [this, Detail, Gray, Reward, Data, &Mine]() -> TSharedRef<SWidget>
	{
		const kbu::cards::League& L = ClubRun().Mine->league;
		if (!L.active)
		{
			return Detail(TEXT("다이아몬드 클럽 리그"), TEXT("나와 AI 9팀이 9경기(한 번씩)나 18경기(두 번씩)를 치릅니다. 상위 5팀이 KBO처럼 포스트시즌에 나가고, 안타·홈런·삼진 같은 기록과 순위로 미션 보상을 받습니다."),
				{{TEXT("팀"), TEXT("10")}, {TEXT("경기"), TEXT("9 · 18")}, {TEXT("이닝"), TEXT("3 · 9")}},
				Reward(TEXT("우승 보상"), kbu::cards::LeaguePrize(9, 1), TEXT("처음 우승하면 XP 10,000 · 코인 3,000 더")), TEXT("새 리그 만들기"), false);
		}
		const auto M = kbu::cards::NextLeagueMatch(L);
		FString Stage;
		FString Place;
		if (L.phase == 0)
		{
			const std::vector<int> St = kbu::cards::LeagueStanding(L);
			const int32 Rank = static_cast<int32>(std::find(St.begin(), St.end(), 0) - St.begin()) + 1;
			Stage = FString::Printf(TEXT("%d / %d라운드"), FMath::Min(L.round + 1, L.length), L.length);
			Place = FString::Printf(TEXT("%d위 · %d승 %d패"), Rank, L.teams[0].wins, L.teams[0].losses);
		}
		else
		{
			Stage = ClubStageName(L.phase - 1);
			Place = FString::Printf(TEXT("정규 %d승 %d패"), L.teams[0].wins, L.teams[0].losses);
		}
		TSharedRef<SWidget> Next = SNullWidget::NullWidget;
		if (M)
		{
			const int32 Opp = M->home == 0 ? M->away : M->home;
			const kbu::cards::LeagueTeam& O = L.teams[static_cast<size_t>(Opp)];
			const FString MyStarter = ClubCardName(Mine.lineup.rotation[static_cast<size_t>(FMath::Clamp(Mine.rotationSlot, 0, 4))]);
			const FString OppStarter = ClubCardName(O.lineup.rotation[static_cast<size_t>(FMath::Clamp(O.rotationSlot, 0, 4))]);
			Next = Gray(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(6)[Badge(ClubMarkOf(Data, KbuToFString(O.org)), 52)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(TEXT("다음 상대 ") + ClubLeagueName(L, Mine, Opp), 22, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("팀 점수 %.1f · %s · 선발 %s vs %s"), O.score, M->home == 0 ? TEXT("우리 홈") : TEXT("원정"), *MyStarter, *OppStarter), 15, Hex(0x5B6878), true)]]);
		}
		return Detail(TEXT("다이아몬드 클럽 리그"), FString::Printf(TEXT("나와 AI 9팀이 %d경기를 치릅니다. 상위 5팀이 포스트시즌에 나가고, 우승하면 %s."), L.length, *ClubGotLine(kbu::cards::LeaguePrize(L.length, 1))),
			{{TEXT("진행"), Stage}, {TEXT("순위"), Place}, {TEXT("이닝"), FString::Printf(TEXT("%d이닝"), L.innings)}}, Next, M ? TEXT("경기 준비") : TEXT("순위표 보기"), true);
	};
	auto PathLook = [this, Detail, Reward](const FString& Org) -> TSharedRef<SWidget>
	{
		const kbu::cards::Club& M = *ClubRun().Mine;
		const int32 Next = kbu::cards::NextStage(M, KbuToUtf8(Org));
		const auto It = M.cleared.find(KbuToUtf8(Org));
		const int32 Done = It == M.cleared.end() ? 0 : It->second;
		const FString Team = ClubTeamName(Org);
		const double T = kbu::cards::ChallengeTarget(Next);
		return Detail(FString::Printf(TEXT("%s 도전 길"), *Team), FString::Printf(TEXT("상대는 %s 카드를 먼저 쓰는 AI 팀입니다. 10단계로, 단계마다 상대 팀 점수가 올라갑니다."), *Team),
			{{TEXT("진행"), FString::Printf(TEXT("%d / 10단계"), Done)}, {TEXT("다음"), Done >= kbu::cards::kChallengeStages ? FString(TEXT("모두 이김")) : FString::Printf(TEXT("%d단계"), Next)}, {TEXT("상대 팀 점수"), FString::Printf(TEXT("%.0f"), T)}},
			Reward(Next > Done ? TEXT("이기면 · 이 단계 첫 승리") : TEXT("이기면"), kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, true, false, Next > Done, Next), FString::Printf(TEXT("지면 %s"), *ClubRewardLine(kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, false, false, false, Next)))),
			TEXT("도전 길 경기"), false);
	};
	auto QuickLook = [Detail, Reward, Score]() -> TSharedRef<SWidget>
	{
		return Detail(TEXT("빠른 도전"), TEXT("내 팀 점수에 맞춘 상대와 3이닝 한 판. 상대 구단은 경기마다 바뀝니다."),
			{{TEXT("상대 팀 점수"), FString::Printf(TEXT("%.0f"), FMath::RoundToDouble(Score))}, {TEXT("경기"), TEXT("3이닝")}, {TEXT("난이도"), TEXT("내 팀과 같음")}},
			Reward(TEXT("이기면"), kbu::cards::RewardFor(kbu::cards::GameKind::Quick, true, false, false, 0), FString::Printf(TEXT("지면 %s"), *ClubRewardLine(kbu::cards::RewardFor(kbu::cards::GameKind::Quick, false, false, false, 0)))),
			TEXT("빠른 도전 시작"), false);
	};
	auto EventLook = [this, Detail, Reward]() -> TSharedRef<SWidget>
	{
		const kbu::cards::Club& M = *ClubRun().Mine;
		int32 Best = 0;
		for (const kbu::cards::EventDef& E : kbu::cards::Events())
		{
			Best = FMath::Max(Best, kbu::cards::EventBest(M, E));
		}
		const kbu::cards::EventStep& Last = kbu::cards::EventSteps().back();
		return Detail(TEXT("이벤트"), TEXT("조건에 맞는 카드로만 3이닝 경기를 합니다. 한 판에 2번 지면 처음부터이고, 이길수록 상대가 강해집니다. 1·3·5·8·12승에 처음 닿으면 보상을 받습니다."),
			{{TEXT("이벤트"), FString::FromInt(static_cast<int32>(kbu::cards::Events().size()))}, {TEXT("경기"), TEXT("3이닝")}, {TEXT("최고 기록"), FString::Printf(TEXT("%d승"), Best)}},
			Reward(FString::Printf(TEXT("%d승 보상"), Last.wins), Last.reward, TEXT("한 판에 2패면 처음부터")), TEXT("이벤트 목록"), false);
	};

	auto ShowLook = [this, Detail, Reward]() -> TSharedRef<SWidget>
	{
		const kbu::cards::Club& M = *ClubRun().Mine;
		const kbu::cards::ShowdownDef& D = kbu::cards::Showdowns().front();
		const kbu::cards::ShowdownRun& Run = M.showdown;
		const FString Now = Run.active ? (Run.picks > 0 ? FString::Printf(TEXT("드래프트 %d번 남음"), Run.picks) : KbuToFString(D.stages[static_cast<size_t>(FMath::Clamp(Run.stage, 0, static_cast<int32>(D.stages.size()) - 1))].nameKo)) : FString(TEXT("새 판"));
		return Detail(KbuToFString(D.nameKo), TEXT("한 판 동안만 쓰는 타선을 드래프트로 꾸리고, 관문 넷과 마지막 보스를 칩니다. 내 팀만 공격하고, 아웃 수 안에 목표 점수를 내면 이깁니다. 상대 투수·수비는 라이브 에픽 이상."),
			{{TEXT("진행"), Now}, {TEXT("관문"), FString::Printf(TEXT("%d개 · 상대는 경기에서 공개"), static_cast<int32>(D.stages.size()))}, {TEXT("보스 이긴 횟수"), FString::FromInt(kbu::cards::ShowdownClears(M, D))}},
			Reward(TEXT("보스 첫 승리"), D.clear, FString::Printf(TEXT("+ 보상 카드 %s"), *ClubCardName(D.stages.back().boss))), TEXT("쇼다운"), false);
	};

	// 위 왼쪽: 경기 방식 다섯 칸
	const int32 Pill = FMath::Clamp(ClubGameTab, 0, 6);
	FString LeagueSub = TEXT("나와 AI 9팀 · 새 리그 만들기");
	if (Lg.active && Lg.phase == 0)
	{
		const std::vector<int> St = kbu::cards::LeagueStanding(Lg);
		LeagueSub = FString::Printf(TEXT("%d / %d라운드 · 지금 %d위"), FMath::Min(Lg.round + 1, Lg.length), Lg.length, static_cast<int32>(std::find(St.begin(), St.end(), 0) - St.begin()) + 1);
	}
	else if (Lg.active)
	{
		LeagueSub = FString(TEXT("포스트시즌 ")) + ClubStageName(Lg.phase - 1);
	}
	FString PathOrg = KbuToFString(Mine.startTeam);
	if (PathOrg.IsEmpty())
	{
		PathOrg = ClubTeamIds[0];
	}
	auto Tile = [](TSharedRef<SBorder> T, TFunction<TSharedRef<SWidget>()> Look) -> TSharedRef<SWidget>
	{
		T->GetMetaData<FKbuPick>()->Look = MoveTemp(Look);
		return T;
	};
	constexpr float TileTall = 238.0f;
	const TSharedRef<SWidget> Modes = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 14, 0)[Tile(ClubTile(TEXT("리그"), LeagueSub, SNew(SImage).Image(Picture(ClubHomeArt(Mine))), [this] { if (ClubRun().Mine->league.active) { ClubPickGame(2, FString(), 0); } else { ClubGoSub(1); } }, TEXT("club_mode_league"), false, TileTall, Pill <= 1, 34), LeagueLook)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Tile(ClubTile(TEXT("도전 길"), TEXT("10구단 · 단계마다 강해지는 상대"), ClubBestArt(PathOrg, false), [this] { ClubGoSub(2); }, TEXT("club_mode_path"), false, TileTall, false, 34), [PathLook, PathOrg] { return PathLook(PathOrg); })]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 14, 0)[Tile(ClubTile(TEXT("빠른 도전"), TEXT("내 팀 점수에 맞춘 3이닝 한 판"), ClubBestArt(FString(), true), [this] { ClubPickGame(0, FString(), 0); }, TEXT("club_mode_quick"), false, TileTall, Pill == 3, 34), QuickLook)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 14, 0)[Tile(ClubTile(TEXT("이벤트"), TEXT("조건 경기 · 연승할수록 강한 상대"), ClubBestArt(FString(), false), [this] { ClubGoSub(4); }, TEXT("club_mode_event"), false, TileTall, Pill == 4, 34), EventLook)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Tile(ClubTile(TEXT("쇼다운"), TEXT("드래프트 타선 · 에픽 보스"), ClubBestArt(TEXT("kbo:team_doosan"), false), [this] { ClubGoSub(6); }, TEXT("club_mode_showdown"), false, TileTall, Pill == 6, 34), ShowLook)]];

	// 아래: 도전 길 10구단
	TSharedRef<SHorizontalBox> Teams = SNew(SHorizontalBox);
	for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
	{
		const FString Org = ClubTeamIds[I];
		const auto It = Mine.cleared.find(KbuToUtf8(Org));
		const int32 Done = It == Mine.cleared.end() ? 0 : It->second;
		const int32 Next = kbu::cards::NextStage(Mine, KbuToUtf8(Org));
		TSharedRef<SHorizontalBox> Pips = SNew(SHorizontalBox);
		for (int32 S = 1; S <= kbu::cards::kChallengeStages; ++S)
		{
			Pips->AddSlot().FillWidth(1.0f).Padding(0, 0, S < kbu::cards::kChallengeStages ? 3 : 0, 0)[SNew(SBox).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(S <= Done ? Hex(KbuYellow) : Hex(0xD5DCE3))]];
		}
		const TSharedRef<SBorder> Cell = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(0, 12, 0, 0))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(6)[Badge(ClubMarkOf(Data, Org), 52)]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[Text(ClubTeamKo[I], 19, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 10)[Text(Done >= kbu::cards::kChallengeStages ? FString(TEXT("모두 이김")) : FString::Printf(TEXT("%d / 10"), Done), 15, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight()[Pips]];
		const TWeakPtr<SWidget> Self = Cell;
		Cell->SetCursor(EMouseCursor::Hand);
		const TFunction<void()> Run = [this, Org, Next] { ClubPickGame(1, Org, FMath::Min(Next, kbu::cards::kChallengeStages)); };
		Cell->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Cell, Run, TEXT("club_game_") + Org, Pill == 2 && Org == PathOrg);
		Cell->GetMetaData<FKbuPick>()->Look = [PathLook, Org] { return PathLook(Org); };
		Teams->AddSlot().FillWidth(1.0f).Padding(0, 0, I + 1 < UE_ARRAY_COUNT(ClubTeamIds) ? 10 : 0, 0)[SNew(SBorder).BorderImage(White()).Padding(3).BorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }))[Cell]];
	}
	const TSharedRef<SWidget> Path = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("도전 길"), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(16, 0, 0, 3)[Text(TEXT("구단마다 10단계 · 처음 이긴 단계마다 팩"), 16, Hex(0x5B6878), true)]]
		+ SVerticalBox::Slot().AutoHeight()[Teams], FMargin(26, 20));

	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Modes]
			+ SHorizontalBox::Slot().AutoWidth().Padding(40, 6, 0, 0)[SNew(SBox).WidthOverride(590)[SAssignNew(PeekBox, SBox).VAlign(VAlign_Top)]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Path],
		{{EKbuPad::Y, TEXT("순위표")}});
}

// 경기 전 준비: 왼쪽 내 팀, 오른쪽 상대, 아래 보상과 경기 방식
TSharedRef<SWidget> SKbuUi::ClubPrep()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const auto Data = Session->Data();
	if (!ClubOpp)
	{
		ClubPage = 5;
		return ClubGames();
	}
	const FLinearColor Dim = Hex(0x5B6878);
	const double MyScore = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	auto Team = [this, Data, Dim](const FString& Label, bool bMe, const FString& Name, const FString& Org, double Score, const kbu::cards::Lineup& L, int32 Slot) -> TSharedRef<SWidget>
	{
		const int32 Sp = ClubIndexOf(L.rotation[static_cast<size_t>(FMath::Clamp(Slot, 0, 4))]);
		TSharedRef<SVerticalBox> Nine = SNew(SVerticalBox);
		for (int32 K = 0; K < 9; ++K)
		{
			const int32 I = ClubIndexOf(L.order[K]);
			const FClubCard* C = I != INDEX_NONE ? &ClubAll()[I] : nullptr;
			Nine->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(40)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(30)[Text(FString::Printf(TEXT("%d"), K + 1), 17, Dim, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(96)[Text(ClubPosKo(KbuToFString(L.spot[K])), 15, Dim, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(C ? C->Name : FString(), 19, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(52).HAlign(HAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(C ? Hex(ClubTierColor[C->Tier]) : FLinearColor::Transparent).Padding(FMargin(8, 1))[Text(C ? FString::Printf(TEXT("%d"), C->Ovr) : FString(), 16, FLinearColor::White, true)]]]]];
			Nine->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDDE3EA))]];
		}
		return ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(76).HeightOverride(76)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).HAlign(HAlign_Center).VAlign(VAlign_Center)[Badge(ClubMarkOf(Data, Org), 58)]]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(18, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(Label, 15, Dim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(Name, 28, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("팀 점수"), 14, Dim, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, -4, 0, 0)[Text(FString::Printf(TEXT("%.1f"), Score), 44, KbuInk, true)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("선발 투수"), 15, Dim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Sp != INDEX_NONE ? ClubCard(Sp, 330) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(330 * kClubCardShape).HeightOverride(330))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(24, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[Text(TEXT("선발 라인업"), 15, Dim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Nine]]], FMargin(28, 22), bMe);
	};
	const bool bLeague = ClubKind == 2;
	const auto LM = bLeague ? kbu::cards::NextLeagueMatch(Mine.league) : std::nullopt;
	if (bLeague && !LM)
	{
		ClubPage = 12;
		return ClubLeague();
	}
	const bool bEvent = ClubKind == 3;
	const bool bQuick = ClubKind == 0 || bEvent || ClubKind == 4 || (bLeague && Mine.league.innings < 9);
	const auto It = Mine.cleared.find(KbuToUtf8(ClubPath));
	const bool bFirst = ClubKind == 1 && (It == Mine.cleared.end() || It->second < ClubStage);
	const kbu::cards::GameKind GK = bEvent ? kbu::cards::GameKind::Event : bQuick ? kbu::cards::GameKind::Quick : bLeague ? kbu::cards::GameKind::League : kbu::cards::GameKind::Challenge;
	const auto Win = kbu::cards::RewardFor(GK, true, false, bFirst, ClubStage);
	const auto Lose = kbu::cards::RewardFor(GK, false, false, false, ClubStage);
	const bool bHome = !bLeague || LM->home == 0;
	const int32 OppSlot = bLeague ? Mine.league.teams[static_cast<size_t>(LM->home == 0 ? LM->away : LM->home)].rotationSlot : Mine.games % 5;
	const FString OppName = bLeague ? ClubLeagueName(Mine.league, Mine, LM->home == 0 ? LM->away : LM->home) : FString::Printf(TEXT("%s 카드 팀"), *ClubTeamName(ClubOppTeam));
	const FString Where;

	TSharedRef<SHorizontalBox> Reward = SNew(SHorizontalBox);
	if (!Win.pack.empty())
	{
		Reward->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[ClubPackArt(KbuToFString(Win.pack), 96)];
	}
	Reward->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(bFirst ? TEXT("이기면 · 이 단계 첫 승리") : ClubKind == 4 ? TEXT("이기면 · 본거지 차지 (지면 보낸 팬 절반 잃음)") : bEvent ? *FString::Printf(TEXT("이기면 · 이벤트 %d승째"), ClubStage + 1) : TEXT("이기면"), 15, Dim, true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(ClubRewardLine(Win), 28, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("지면 %s · 자동 결과는 코인 절반"), *ClubRewardLine(Lose)), 15, Dim)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(FString::Printf(TEXT("직접 플레이 XP ×%.2f · %s"), kbu::cards::DifficultyXpMult(Mine.difficulty), ClubLevelNote[FMath::Clamp(Mine.difficulty, 0, 4)]), 15, Dim, true)]];
	TArray<FString> Levels;
	for (int32 I = 0; I < kbu::cards::kDifficulties; ++I)
	{
		Levels.Add(UTF8_TO_TCHAR(kbu::cards::DifficultyName(I)));
	}
	const TSharedRef<SWidget> Level = Spin(TEXT("난이도"), Levels, Mine.difficulty, [this](int32 I) { ClubRun().Mine->difficulty = I; ClubKeep(); Session->Touch(); }, false, 170);
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Top)[Team(bEvent ? TEXT("내 팀 · 이벤트 편성") : bHome ? TEXT("내 팀 · 홈") : TEXT("내 팀 · 원정"), true, KbuToFString(Mine.name), KbuToFString(Mine.startTeam), bEvent ? ClubEventScore : MyScore, bEvent ? ClubEventLineup : Mine.lineup, Mine.rotationSlot)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("VS"), 46, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(bLeague ? FString::Printf(TEXT("%d이닝"), Mine.league.innings) : bQuick ? FString(TEXT("3이닝")) : FString(TEXT("9이닝")), 16, Dim, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Where.IsEmpty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Text(Where, 14, Dim))]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Top)[Team(bHome ? TEXT("상대 · 원정 (AI)") : TEXT("상대 · 홈 (AI)"), false, OppName, ClubOppTeam, ClubOpp->score, ClubOpp->lineup, OppSlot)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ClubPanel(Reward, FMargin(26, 14))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 0, 0, 0)[Level]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 0, 12, 0)[ClubDeed(TEXT("직접 플레이"), [this] { ClubPlay(0); }, TEXT("club_play_0"), true, true, TEXT("직접 타격·투구"), 72.0f)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[ClubDeed(TEXT("관전"), [this] { ClubPlay(1); }, TEXT("club_play_1"), false, false, TEXT("AI끼리 3D로 진행"), 72.0f)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ClubDeed(TEXT("자동 결과"), [this] { ClubPlay(2); }, TEXT("club_play_2"), false, false, TEXT("바로 결과 보기 · 코인 절반"), 72.0f)]]);
}

// 결과·보상
TSharedRef<SWidget> SKbuUi::ClubResult()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const auto Data = Session->Data();
	if (!ClubOutcome)
	{
		ClubPage = 5;
		return ClubGames();
	}
	const FClubOutcome& O = *ClubOutcome;
	const FLinearColor Dim = Hex(0x5B6878);
	const FString OppOrg = ClubOppTeam;
	const FString Path = ClubPath;

	// 단추
	TSharedRef<SVerticalBox> Buttons = SNew(SVerticalBox);
	auto Add = [&Buttons](TSharedRef<SWidget> W) { Buttons->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[W]; };
	const int32 Next = O.bChallenge ? kbu::cards::NextStage(Mine, KbuToUtf8(Path)) : 0;
	if (O.bLeague)
	{
		if (Mine.league.active)
		{
			Add(ClubDeed(TEXT("다음 리그 경기"), [this] { ClubOutcome.Reset(); ClubPickGame(2, FString(), 0); }, TEXT("club_league_again"), true, true));
		}
		Add(ClubDeed(O.bLeagueEnd ? TEXT("리그 최종 결과") : TEXT("리그 순위표"), [this] { ClubPage = 12; ClubOutcome.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_to_league"), !Mine.league.active, !Mine.league.active));
	}
	else if (O.bShowdown)
	{
		const bool bPick = O.bWon && !O.bSdFinal;
		Add(ClubDeed(bPick ? FString(TEXT("보상 고르기")) : O.bSdFinal ? FString(TEXT("쇼다운으로")) : FString(TEXT("다음 관문")), [this] { ClubPage = 15; ClubOutcome.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_sd_next"), true, true));
	}
	else if (O.bEvent)
	{
		const FString Id = O.EventId;
		const FString EOrg = O.EventOrg;
		Add(ClubDeed(O.bEventOver ? FString(TEXT("새 판 시작 (0승부터)")) : FString::Printf(TEXT("다음 경기 (%d승째 도전)"), O.EventWins + 1), [this, Id, EOrg] { ClubOutcome.Reset(); ClubEventId = Id; ClubPickGame(3, EOrg, 0); }, TEXT("club_event_again"), true, true));
		Add(ClubDeed(TEXT("이벤트 목록"), [this] { ClubPage = 13; ClubOutcome.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_to_events"), false));
	}
	else if (O.bConquest)
	{
		Add(ClubDeed(TEXT("지도로"), [this] { ClubPage = 14; ClubCqFrom = -1; ClubOutcome.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_to_conquest"), true, true));
	}
	else if (O.bChallenge && O.bWon && Next > O.Stage)
	{
		Add(ClubDeed(FString::Printf(TEXT("다음 단계 (%d단계)"), Next), [this, Path, Next] { ClubPickGame(1, Path, Next); }, TEXT("club_next_stage"), true, true));
	}
	else
	{
		const int32 Kind = O.bChallenge ? 1 : 0;
		const int32 Again = O.Stage;
		Add(ClubDeed(TEXT("다시 하기"), [this, Kind, Path, Again] { ClubPickGame(Kind, Path, Again); }, TEXT("club_again"), true, true));
	}
	if (!O.bLeague && !O.bEvent && !O.bShowdown && !O.bConquest)
	{
		Add(ClubDeed(TEXT("경기 목록"), [this] { ClubPage = 5; ClubOutcome.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_to_games"), false));
	}

	// 이닝별 점수
	TSharedRef<SWidget> Lines = SNullWidget::NullWidget;
	if (O.bBox)
	{
		const int32 N = FMath::Max3(O.Line[0].Num(), O.Line[1].Num(), O.Innings);
		const FString Names[2] = {O.bMineHome ? O.Opp : KbuToFString(Mine.name), O.bMineHome ? KbuToFString(Mine.name) : O.Opp};
		const FString Orgs[2] = {O.bMineHome ? OppOrg : KbuToFString(Mine.startTeam), O.bMineHome ? KbuToFString(Mine.startTeam) : OppOrg};
		const int32 Runs[2] = {O.bMineHome ? O.Their : O.Mine, O.bMineHome ? O.Mine : O.Their};
		auto Cell = [](const FString& S, float W, const FLinearColor& C, bool bBold, int32 Size = 20) -> TSharedRef<SWidget>
		{
			return SNew(SBox).WidthOverride(W).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(S, Size, C, bBold)];
		};
		TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
		for (int32 Row = -1; Row < 2; ++Row)
		{
			TSharedRef<SHorizontalBox> Ln = SNew(SHorizontalBox);
			Ln->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Row < 0 ? StaticCastSharedRef<SWidget>(SNew(SBox)) : StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Badge(ClubMarkOf(Data, Orgs[Row]), 30)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(Names[Row], 18, KbuInk, true)])];
			for (int32 I = 0; I < N; ++I)
			{
				const bool bHas = Row >= 0 && I < O.Line[Row].Num();
				Ln->AddSlot().AutoWidth()[Cell(Row < 0 ? FString::FromInt(I + 1) : bHas ? FString::FromInt(O.Line[Row][I]) : FString(TEXT("-")), 44, Row < 0 ? Dim : KbuInk, Row >= 0 && bHas && O.Line[Row][I] > 0, Row < 0 ? 15 : 20)];
			}
			const FString Sums[3] = {Row < 0 ? FString(TEXT("R")) : FString::FromInt(Runs[Row]), Row < 0 ? FString(TEXT("H")) : FString::FromInt(O.Hits[Row]), Row < 0 ? FString(TEXT("E")) : FString::FromInt(O.Errs[Row])};
			for (int32 I = 0; I < 3; ++I)
			{
				Ln->AddSlot().AutoWidth()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(I == 0 && Row >= 0 ? Hex(KbuYellow, 0.55f) : FLinearColor::Transparent).Padding(0)[Cell(Sums[I], 54, Row < 0 ? Dim : KbuInk, Row >= 0, Row < 0 ? 15 : 21)]];
			}
			Grid->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(Row < 0 ? 30 : 46)[Ln]];
			Grid->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDDE3EA))]];
		}
		FString Decide;
		if (!O.WinP.IsEmpty())
		{
			Decide = TEXT("승 ") + O.WinP;
		}
		if (!O.LoseP.IsEmpty())
		{
			Decide += (Decide.IsEmpty() ? TEXT("") : TEXT("   ·   ")) + FString(TEXT("패 ")) + O.LoseP;
		}
		if (!O.SaveP.IsEmpty())
		{
			Decide += TEXT("   ·   세 ") + O.SaveP;
		}
		Lines = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Grid]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Decide.IsEmpty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Text(Decide, 16, Dim, true))];
	}

	// 진행 (리그·도전 길)
	TSharedRef<SWidget> Progress = SNullWidget::NullWidget;
	if (O.bLeague)
	{
		Progress = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(18, 12))[Text(O.LeagueNote, 19, KbuInk, true)];
	}
	else if (O.bShowdown)
	{
		const kbu::cards::ShowdownDef* Def = kbu::cards::FindShowdown("starter");
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		const int32 N = Def ? static_cast<int32>(Def->stages.size()) : 0;
		for (int32 S = 0; S < N; ++S)
		{
			const bool bWonS = (O.SdWon & (1 << S)) != 0;
			const bool bPast = S <= O.SdStage;
			Bar->AddSlot().FillWidth(1.0f).Padding(0, 0, S + 1 < N ? 6 : 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bWonS ? Hex(KbuYellow) : bPast ? Hex(0xAEB8C2) : Hex(0xE3E8EE)).Padding(FMargin(10, 6))
				[Text(KbuToFString(Def->stages[static_cast<size_t>(S)].nameKo) + (bWonS ? TEXT(" 성공") : bPast ? TEXT(" 실패") : TEXT("")), 15, KbuInk, true)]];
		}
		Progress = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(O.bSdFinal ? (O.bWon ? FString(TEXT("보스를 이겼습니다 · 이번 판 끝")) : FString(TEXT("보스에게 졌습니다 · 이번 판 끝 (새 판은 드래프트부터)")))
				: O.bWon ? FString(TEXT("관문 성공 · 드래프트 · 혜택 · 보너스 점수 가운데 하나를 고르세요")) : FString(TEXT("관문 실패 · 보상 없이 다음 관문으로")), 17, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Bar];
	}
	else if (O.bConquest)
	{
		Progress = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(18, 12))[Wrap(O.CqNote, 19, KbuInk, true)];
	}
	else if (O.bEvent)
	{
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		for (int32 S = 1; S <= kbu::cards::kEventGoal; ++S)
		{
			Bar->AddSlot().FillWidth(1.0f).Padding(0, 0, S < kbu::cards::kEventGoal ? 4 : 0, 0)[SNew(SBox).HeightOverride(12)[SNew(SImage).Image(White()).ColorAndOpacity(S <= O.EventWins ? Hex(KbuYellow) : Hex(0xD5DCE3))]];
		}
		const kbu::cards::EventStep* Up = ClubNextStep(O.EventBest);
		Progress = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("%s%s"), O.bEventOver ? *FString::Printf(TEXT("%d패로 이번 판 끝 · %d승"), O.EventLosses, O.EventWins) : *FString::Printf(TEXT("이번 판 %d승 %d패"), O.EventWins, O.EventLosses),
				Up ? *FString::Printf(TEXT(" · 다음 보상 %d승 %s"), Up->wins, *ClubStepLine(Up->reward)) : TEXT(" · 보상 모두 받음")), 17, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Bar];
	}
	else if (O.bChallenge)
	{
		const auto It = Mine.cleared.find(KbuToUtf8(Path));
		const int32 Done = It == Mine.cleared.end() ? 0 : It->second;
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		for (int32 S = 1; S <= kbu::cards::kChallengeStages; ++S)
		{
			Bar->AddSlot().FillWidth(1.0f).Padding(0, 0, S < kbu::cards::kChallengeStages ? 4 : 0, 0)[SNew(SBox).HeightOverride(12)[SNew(SImage).Image(White()).ColorAndOpacity(S <= Done ? Hex(KbuYellow) : Hex(0xD5DCE3))]];
		}
		Progress = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("%s 도전 길 %d / 10단계"), *ClubTeamName(Path), Done), 17, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Bar];
	}
	TSharedRef<SWrapBox> Points = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 6));
	for (const TPair<FString, int32>& G : O.Gains)
	{
		Points->AddSlot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE3E8EE)).Padding(FMargin(12, 5))[Text(FString::Printf(TEXT("%s +%d점"), *G.Key, G.Value), 15, KbuInk, true)]];
	}
	if (O.Filled > 0) // 하루가 가며 체결된 시장 주문
	{
		Points->AddSlot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow, 0.45f)).Padding(FMargin(12, 5))[Text(FString::Printf(TEXT("시장 주문 %d건 체결"), O.Filled), 15, KbuInk, true)]];
	}
	const bool bPoints = O.Gains.Num() > 0 || O.Filled > 0;

	// 쇼다운 결과 (더쇼 26 쇼다운 관문 결과처럼): 위 큰 판(상대 투수 공개 | 성공·점수 | 받은 것), 프로그램 점수, 관문 진행, 단추 하나
	if (O.bShowdown)
	{
		const kbu::cards::ShowdownDef& SD = kbu::cards::Showdowns().front();
		const int32 SN = static_cast<int32>(SD.stages.size());
		const int32 At = FMath::Clamp(O.SdStage, 0, SN - 1);
		const kbu::cards::ShowdownStage& SSt = SD.stages[static_cast<size_t>(At)];
		const FLinearColor Line = Hex(0xD5DBE2);
		const FLinearColor Accent = Hex(0xC98A00);
		const kbu::cards::Card* BossC = R.Cat->Find(SSt.boss);
		const int32 BossAt = ClubIndexOf(SSt.boss);
		// 왼쪽: 상대 투수 공개
		const TSharedRef<SWidget> Reveal = SNew(SBox).WidthOverride(300)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x141F33)).Padding(FMargin(24, 22, 24, 18))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("상대 투수 공개"), 15, FLinearColor::White, false)]
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[BossAt != INDEX_NONE ? ClubCard(BossAt, 222) : SNullWidget::NullWidget]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(BossC ? FString::Printf(TEXT("%s · %s · %s"), *ClubCardName(SSt.boss), *ClubTeamName(KbuToFString(BossC->orgTeamId)), BossC->throws == "L" ? TEXT("좌투") : TEXT("우투")) : O.Opp, 16, FLinearColor::White, false)]]];
		// 가운데: 성공·점수·한 줄
		const FString How = O.bAuto ? FString(TEXT("자동 결과")) : O.Level.IsEmpty() ? FString(TEXT("관전")) : FString::Printf(TEXT("직접 플레이 · %s"), *O.Level);
		FString Say;
		FString Then;
		if (SSt.final)
		{
			const FString BossName = ClubCardName(SSt.boss);
			Say = O.bWon ? FString::Printf(TEXT(" 에픽 투수 %s을 이겼습니다."), *BossName) : FString::Printf(TEXT(" 에픽 투수 %s을 상대로 %d점에 그쳤습니다."), *BossName, O.Mine);
			Then = !O.bWon ? FString(TEXT("이번 판이 끝났습니다. 새 판은 드래프트부터 시작합니다."))
				: !O.SdCard.IsEmpty() ? FString::Printf(TEXT("라이브 %s 카드와 %s %d개를 받았습니다. 이번 판이 끝났습니다."), *BossName, *ClubPackKo(KbuToFString(O.SdClear.pack)), O.SdClear.packCount)
				: FString(TEXT("이번 판이 끝났습니다."));
		}
		else
		{
			Say = O.bWon ? FString::Printf(TEXT(" 에픽 투수를 상대로 %d이닝 만에 %d점을 냈습니다."), O.Innings, O.Mine) : FString::Printf(TEXT(" 에픽 투수를 상대로 %d점에 그쳤습니다."), O.Mine);
			Then = O.bWon ? FString() : FString(TEXT("보상 없이 다음 관문으로 갑니다."));
		}
		const TSharedRef<SWidget> Middle = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(50, 48, 40, 24))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("쇼다운 vs %s · %s · %d이닝"), *KbuToFString(SSt.nameKo), *How, O.Innings), 16, Dim, false)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 34, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(6).HeightOverride(78)[SNew(SImage).Image(White()).ColorAndOpacity(O.bWon ? Hex(KbuYellow) : Hex(0xC9D1D9))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(24, 0, 0, 0)[Text(O.bWon ? TEXT("성공") : TEXT("실패"), 64, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(76, 0, 0, 0)[SNew(SBox).WidthOverride(1).HeightOverride(92)[SNew(SImage).Image(White()).ColorAndOpacity(Line)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(70, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("%d점"), O.Mine), 50, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(FString::Printf(TEXT("목표 %d점 · %d아웃 안에"), O.SdNeed, O.SdOuts), 15, Dim, false)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 40, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("라이브 시리즈"), 19, Accent, true)]
				+ SHorizontalBox::Slot().AutoWidth()[Text(Say, 19, KbuInk, false)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Then.IsEmpty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Text(Then, 16, Dim, false))]];
		// 오른쪽: 받은 것
		const bool bBossPrize = SSt.final && O.bWon;
		const float Gap = bBossPrize ? 12.0f : 22.0f;
		TSharedRef<SVerticalBox> Got2 = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("받은 것"), 20, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, Gap, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(20).HeightOverride(20)[SNew(SImage).Image(Picture(TEXT("club/icon_coin.png")))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("+") + FText::AsNumber(O.Reward.coins).ToString(), 27, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(64, 0, 12, 0)[Text(TEXT("XP"), 16, Hex(0x4A6FA5), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("+") + FText::AsNumber(O.Reward.xp).ToString(), 27, KbuInk, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, bBossPrize ? 6 : 14, 0, 0)[Text(O.bAuto ? TEXT("자동 결과라 코인은 절반입니다") : FString::Printf(TEXT("지금 코인 %s"), *FText::AsNumber(Mine.coins).ToString()), 15, Dim, false)];
		if (SSt.final && O.bWon) // 보스 승리 보상 (첫 승리는 보스 카드)
		{
			const int32 CardAt = O.SdCard.IsEmpty() ? INDEX_NONE : ClubIndexOf(KbuToUtf8(O.SdCard));
			Got2->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow, 0.30f)).Padding(FMargin(12, 6))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[CardAt != INDEX_NONE ? ClubCard(CardAt, 62) : SNullWidget::NullWidget]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[O.SdClear.pack.empty() ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(O.SdClear.pack), 54)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(CardAt != INDEX_NONE ? TEXT("최종 보스 첫 승리") : TEXT("최종 보스 승리"), 13, Dim, false)]
					+ SVerticalBox::Slot().AutoHeight()[Wrap((CardAt != INDEX_NONE ? ClubCardName(KbuToUtf8(O.SdCard)) + TEXT(" 카드 · ") : FString()) + ClubStepLine(O.SdClear), 15, KbuInk, false)]]]];
		}
		if (const kbu::cards::Season* Season = ClubSeason())
		{
			if (const kbu::cards::Track* T = Season->FindTrack("xp1"))
			{
				int32 Step = INDEX_NONE;
				for (int32 S = 0; S < static_cast<int32>(T->steps.size()); ++S)
				{
					if (!kbu::cards::StepClaimed(Mine, *T, S))
					{
						Step = S;
						break;
					}
				}
				if (Step != INDEX_NONE)
				{
					const int64 Have = Mine.xp;
					const int64 Need = T->steps[static_cast<size_t>(Step)].need;
					const int64 From = Step > 0 ? T->steps[static_cast<size_t>(Step - 1)].need : 0;
					const float Fill = Need > From ? FMath::Clamp(static_cast<float>(Have - From) / static_cast<float>(Need - From), 0.0f, 1.0f) : 1.0f;
					Got2->AddSlot().AutoHeight().Padding(0, Gap, 0, Gap)[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xC3CBD4))]];
					Got2->AddSlot().AutoHeight()[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("XP 보상 길"), 17, KbuInk, false)]
						+ SHorizontalBox::Slot().AutoWidth()[Text(FString::Printf(TEXT("%s / %s"), *FText::AsNumber(Have).ToString(), *FText::AsNumber(Need).ToString()), 16, KbuInk, false)]];
					Got2->AddSlot().AutoHeight().Padding(0, bBossPrize ? 10 : 14, 0, 0)[SNew(SBox).HeightOverride(5)[SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xCFD6DE))]
						+ SOverlay::Slot()[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(FMath::Max(Fill, 0.001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]
							+ SHorizontalBox::Slot().FillWidth(FMath::Max(1.0f - Fill, 0.001f))]]];
					Got2->AddSlot().AutoHeight().Padding(0, bBossPrize ? 10 : 16, 0, 0)[Text(Have >= Need ? FString::Printf(TEXT("받을 수 있음 · %s"), *ClubPrizeKo(T->steps[static_cast<size_t>(Step)].prize)) : FString::Printf(TEXT("다음 보상 %s"), *ClubPrizeKo(T->steps[static_cast<size_t>(Step)].prize)), 15, Dim, false)];
				}
			}
		}
		const TSharedRef<SWidget> Top = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(bBossPrize ? 380 : 348)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Line).Padding(FMargin(0, 0, 1, 1))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Reveal]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Middle]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(500)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE8ECF1)).Padding(FMargin(40, bBossPrize ? 26 : 40, 40, 12))[Got2]]]]]];
		// 프로그램 점수 (얇은 칩)
		TSharedRef<SHorizontalBox> Chips = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 26, 0)[Text(TEXT("프로그램 점수"), 18, KbuInk, true)];
		for (const TPair<FString, int32>& G : O.Gains)
		{
			Chips->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Line).Padding(1)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(18, 9))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Text(G.Key, 15, KbuInk, false)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(18, 0, 0, 0)[Text(FString::Printf(TEXT("+%d점"), G.Value), 15, KbuInk, true)]]]];
		}
		if (O.Filled > 0)
		{
			Chips->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow, 0.45f)).Padding(FMargin(18, 9))[Text(FString::Printf(TEXT("시장 주문 %d건 체결"), O.Filled), 15, KbuInk, false)]];
		}
		// 관문 진행 (관문 그림 칸, 이긴 칸은 노란 체크)
		TSharedRef<SHorizontalBox> Gates = SNew(SHorizontalBox);
		for (int32 S = 0; S < SN; ++S)
		{
			if (S > 0)
			{
				Gates->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Center)[Text(TEXT("›"), 40, Hex(0x2A3342), false)];
			}
			const bool bWonS = (O.SdWon & (1 << S)) != 0;
			const bool bPast = S <= O.SdStage;
			const bool bFinalS = SD.stages[static_cast<size_t>(S)].final;
			const FString Pic = FString(bFinalS ? TEXT("club/sd_boss") : TEXT("club/sd_gate")) + (bWonS ? TEXT(".png") : bPast ? TEXT("_fail.png") : TEXT("_lock.png"));
			const FString Name = KbuToFString(SD.stages[static_cast<size_t>(S)].nameKo) + (bWonS ? TEXT(" 성공") : bPast ? TEXT(" 실패") : TEXT(""));
			const float Sz = 204.0f;
			const TSharedRef<SWidget> Face = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBox).WidthOverride(Sz).HeightOverride(Sz)[SNew(SImage).Image(Picture(Pic))]]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 10, 10, 0)[bWonS ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(32).HeightOverride(32)[SNew(SImage).Image(Picture(TEXT("club/sd_check.png")))]) : SNullWidget::NullWidget]
				+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(32)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x0B0E13, 0.80f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[Text(Name, 15, bWonS ? Hex(KbuYellow) : bPast ? Hex(0xE8A0A0) : FLinearColor::White, false)]]];
			Gates->AddSlot().AutoWidth()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bWonS && S == O.SdStage ? Hex(KbuYellow) : FLinearColor::Transparent).Padding(2)[Face]];
		}
		// 단추 하나 (얇은 테두리, 커서가 오면 노란 바탕)
		const bool bPick = O.bWon && !O.bSdFinal;
		const TFunction<void()> Go = [this] { ClubPage = 15; ClubOutcome.Reset(); bAnew = true; Session->Touch(); };
		const TSharedRef<STextBlock> BtnLabel = SNew(STextBlock).Text(FText::FromString(bPick ? TEXT("보상 고르기") : O.bSdFinal ? TEXT("쇼다운으로") : TEXT("다음 관문"))).Font(Font(18, true)).ColorAndOpacity(KbuInk);
		const TSharedRef<SBorder> Btn = SNew(SBorder).BorderImage(White()).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)[BtnLabel];
		const TWeakPtr<SWidget> BtnSelf = Btn;
		Btn->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([BtnSelf] { return FSlateColor(Hot(BtnSelf) ? Hex(KbuYellow) : FLinearColor::White); }));
		Btn->SetCursor(EMouseCursor::Hand);
		Btn->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Go](const FGeometry&, const FPointerEvent&) { Go(); return FReply::Handled(); }));
		Pickable(Btn, Go, TEXT("club_sd_next"), true);
		Pane = 0.0f;
		Mist = 0.9f;
		return Full(SNew(SBox).Padding(FMargin(54, 0))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Top]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 0)[O.Gains.Num() > 0 || O.Filled > 0 ? StaticCastSharedRef<SWidget>(Chips) : SNullWidget::NullWidget]
			+ SVerticalBox::Slot().AutoHeight().Padding(136, 34, 136, 0)[Gates]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 34, 0, 0)[SNew(SBox).WidthOverride(540).HeightOverride(52)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2A3342)).Padding(1)[Btn]]]]);
	}

	auto Logo = [this, Data](const FString& Org) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(96).HeightOverride(96)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).HAlign(HAlign_Center).VAlign(VAlign_Center)[Badge(ClubMarkOf(Data, Org), 74)]];
	};
	const TSharedRef<SWidget> Left = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(O.Title + (O.bAuto ? TEXT(" · 자동 결과") : TEXT("")) + FString::Printf(TEXT(" · %d이닝"), O.Innings), 17, Dim, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(8).HeightOverride(86)[SNew(SImage).Image(White()).ColorAndOpacity(O.bWon ? Hex(KbuYellow) : Hex(0xC9D1D9))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18, 0, 0, 0)[Text(O.bShowdown ? (O.bWon ? TEXT("성공") : TEXT("실패")) : O.bWon ? TEXT("승리") : O.bTie ? TEXT("무승부") : TEXT("패배"), 76, KbuInk, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Logo(KbuToFString(Mine.startTeam))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(28, 0)[O.bShowdown ? StaticCastSharedRef<SWidget>(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("%d점"), O.Mine), 72, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("목표 %d점"), O.SdNeed), 18, Dim, true)])
				: StaticCastSharedRef<SWidget>(Text(FString::Printf(TEXT("%d : %d"), O.Mine, O.Their), 72, KbuInk, true))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Logo(OppOrg)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(O.bShowdown ? FString::Printf(TEXT("%s  vs  %s %s · 라이브 에픽 수비"), *KbuToFString(Mine.name),
			*KbuToFString(kbu::cards::Showdowns().front().stages[static_cast<size_t>(FMath::Clamp(O.SdStage, 0, static_cast<int32>(kbu::cards::Showdowns().front().stages.size()) - 1))].nameKo), *O.Opp) : FString::Printf(TEXT("%s  vs  %s 카드 팀"), *KbuToFString(Mine.name), *O.Opp), 17, Dim, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, O.bBox ? 22 : 0, 0, 0)[Lines]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, bPoints ? 20 : 0, 0, 0)[bPoints ? StaticCastSharedRef<SWidget>(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("프로그램 점수"), 15, Dim, true)]
			+ SVerticalBox::Slot().AutoHeight()[Points]) : SNullWidget::NullWidget]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0)[Progress], FMargin(36, 28));

	// 오른쪽: 받은 것, XP 보상 길, 단추
	TSharedRef<SVerticalBox> Got = SNew(SVerticalBox);
	Got->AddSlot().AutoHeight()[Text(TEXT("받은 것"), 26, KbuInk, true)];
	Got->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[ClubStat(TEXT("코인"), TEXT("+") + FText::AsNumber(O.Reward.coins).ToString(), 42)]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[ClubStat(O.Reward.difficultyXp > 0 ? FString::Printf(TEXT("XP · %s +%s"), *O.Level, *FText::AsNumber(O.Reward.difficultyXp).ToString()) : FString(TEXT("XP")), TEXT("+") + FText::AsNumber(O.Reward.xp).ToString(), 42)]];
	if (!O.Reward.pack.empty())
	{
		Got->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(16, 10))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[ClubPackArt(KbuToFString(O.Reward.pack), 96)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("첫 승리 보상"), 15, Dim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s %d개"), *ClubPackKo(KbuToFString(O.Reward.pack)), O.Reward.packCount), 22, KbuInk, true)]]]];
	}
	for (const kbu::cards::EventStep& St : O.EventGot) // 이번 승리로 받은 승리 단계 보상
	{
		Got->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow, 0.45f)).Padding(FMargin(16, 10))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[St.reward.pack.empty() ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(St.reward.pack), 96)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("이벤트 %d승 보상"), St.wins), 15, Dim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(ClubStepLine(St.reward), 20, KbuInk, true)]]]];
	}
	if (O.bShowdown && O.bSdFinal && O.bWon) // 보스 승리 보상 (첫 승리는 보스 카드)
	{
		const int32 CardAt = O.SdCard.IsEmpty() ? INDEX_NONE : ClubIndexOf(KbuToUtf8(O.SdCard));
		Got->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow, 0.45f)).Padding(FMargin(16, 10))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[CardAt != INDEX_NONE ? ClubCard(CardAt, 120) : SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[O.SdClear.pack.empty() ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(O.SdClear.pack), 96)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(CardAt != INDEX_NONE ? TEXT("보스 첫 승리 · 보스 카드") : TEXT("보스 승리 보상"), 15, Dim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap((CardAt != INDEX_NONE ? ClubCardName(KbuToUtf8(O.SdCard)) + TEXT(" · ") : FString()) + ClubStepLine(O.SdClear), 20, KbuInk, true)]]]];
	}
	for (const kbu::cards::MiniGot& G : O.LeagueMini) // 미니시즌 미션 보상 (포스트시즌·우승 포함)
	{
		const kbu::cards::MiniMission& Ms = kbu::cards::MiniMissions()[static_cast<size_t>(G.mission)];
		kbu::cards::GameReward MR = Ms.reward;
		MR.xp *= G.times;
		MR.coins *= G.times;
		MR.packCount *= G.times;
		const bool bFirst = Ms.kind == kbu::cards::MiniKind::First;
		Got->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bFirst ? Hex(KbuYellow, 0.45f) : Hex(0xECEFF3)).Padding(FMargin(16, 10))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, MR.pack.empty() ? 0 : 16, 0)[MR.pack.empty() ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(MR.pack), 96)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(FString(TEXT("미니시즌 미션 · ")) + UTF8_TO_TCHAR(kbu::cards::MiniMissionName(Ms).c_str()), 15, Dim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(ClubGotLine(MR), 20, KbuInk, true)]]]];
	}
	Got->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Text(O.bAuto ? TEXT("자동 결과라 코인은 절반입니다") : FString::Printf(TEXT("지금 코인 %s · %d경기 %d승"), *FText::AsNumber(Mine.coins).ToString(), Mine.games, Mine.wins), 15, Dim)];
	if (const kbu::cards::Season* Season = ClubSeason())
	{
		if (const kbu::cards::Track* T = Season->FindTrack("xp1"))
		{
			int32 Step = INDEX_NONE;
			for (int32 S = 0; S < static_cast<int32>(T->steps.size()); ++S)
			{
				if (!kbu::cards::StepClaimed(Mine, *T, S))
				{
					Step = S;
					break;
				}
			}
			if (Step != INDEX_NONE)
			{
				const int64 Have = Mine.xp;
				const int64 Need = T->steps[static_cast<size_t>(Step)].need;
				const int64 From = Step > 0 ? T->steps[static_cast<size_t>(Step - 1)].need : 0;
				const float Fill = Need > From ? FMath::Clamp(static_cast<float>(Have - From) / static_cast<float>(Need - From), 0.0f, 1.0f) : 1.0f;
				Got->AddSlot().AutoHeight().Padding(0, 22, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("XP 보상 길"), 17, KbuInk, true)]
						+ SHorizontalBox::Slot().AutoWidth()[Text(FString::Printf(TEXT("%s / %s"), *FText::AsNumber(Have).ToString(), *FText::AsNumber(Need).ToString()), 17, KbuInk, true)]]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SBox).HeightOverride(14)[SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xD5DCE3))]
						+ SOverlay::Slot()[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(FMath::Max(Fill, 0.001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]
							+ SHorizontalBox::Slot().FillWidth(FMath::Max(1.0f - Fill, 0.001f))]]]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Text(Have >= Need ? FString::Printf(TEXT("받을 수 있음 · %s"), *ClubPrizeKo(T->steps[static_cast<size_t>(Step)].prize)) : FString::Printf(TEXT("다음 보상 %s"), *ClubPrizeKo(T->steps[static_cast<size_t>(Step)].prize)), 15, Dim, true)]];
			}
		}
	}
	const TSharedRef<SWidget> Right = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Got]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[Buttons], FMargin(34, 28), true);
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Left]
		+ SHorizontalBox::Slot().AutoWidth().Padding(40, 0, 0, 0)[SNew(SBox).WidthOverride(600)[Right]]);
}

// 화면 확인용: -KbuClubPick=0 빠른 도전, 1~10 그 구단 도전 길 다음 단계의 준비 화면. -KbuClubAuto=1 이면 자동 결과까지 치고 결과 화면, 2 면 바로 관전. -KbuClubOld 는 과거 선수 카드 편성
void SKbuUi::ClubGameTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	int32 Pick = -1;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubPick="), Pick) || Pick < 0 || Pick > 10)
	{
		return;
	}
	const FString Org = Pick == 0 ? FString() : FString(ClubTeamIds[Pick - 1]);
	if (FParse::Param(FCommandLine::Get(), TEXT("KbuClubOld"))) // 과거 선수 카드로 편성 (저장하지 않는 시험 구단에서만 쓴다)
	{
		FClubRun& Run = ClubRun();
		for (const kbu::cards::Card& C : Run.Cat->Cards())
		{
			if (C.series != "live27" && C.series != "newuniform27" && C.series != "weekly27" && C.series != "spotlight27")
			{
				Run.Mine->owned[C.id] = 1;
			}
		}
		Run.Mine->lineup = kbu::cards::AutoLineup(*Run.Cat, *Run.Mine);
	}
	ClubPickGame(Pick == 0 ? 0 : 1, Org, Pick == 0 ? 0 : kbu::cards::NextStage(*ClubRun().Mine, KbuToUtf8(Org)));
	int32 Auto = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubAuto="), Auto) && Auto == 1)
	{
		ClubPlay(2);
		Session->LeaveMatch();
	}
	else if (Auto == 2) // 관전으로 경기 화면까지
	{
		ClubPlay(1);
		Session->EndIntro();
	}
}
