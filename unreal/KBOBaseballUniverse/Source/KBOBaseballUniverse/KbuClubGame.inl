// 다이아몬드 클럽 4차례: 경기 고르기 · 경기 전 준비 · 결과와 보상 (docs/34 §4.11, docs/31 §7).
// KbuClubShop.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club_game.hpp"
#include "kbu/random/rng.hpp"

namespace
{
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
	FString Out = FString::Printf(TEXT("코인 %s · XP %s"), *FText::AsNumber(R.coins).ToString(), *FText::AsNumber(R.xp).ToString());
	if (!R.pack.empty())
	{
		Out += FString::Printf(TEXT(" · %s %d개"), *ClubPackKo(KbuToFString(R.pack)), R.packCount);
	}
	return Out;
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
	if (!Issues.empty())
	{
		Session->Message = FString::Printf(TEXT("편성 문제를 먼저 고치세요: %s"), *KbuToFString(Issues.front()));
		Session->Touch();
		return;
	}
	kbu::cards::CardSide Visitor{KbuToUtf8(ClubOppTeam), ClubOpp->lineup, Mine.games % 5};
	kbu::cards::CardSide Host{Mine.startTeam, Mine.lineup, Mine.rotationSlot, Mine.name};
	const uint64 Seed = kbu::random::DeriveSeed(Mine.seed, static_cast<uint64>(Mine.games) + 1000);
	auto Game = kbu::cards::MakeClubGame(Core->Pack, *R.Cat, Visitor, Host, Mine.stadium, Seed);
	if (!Game)
	{
		Session->Message = KbuToFString(Game.GetError().message);
		Session->Touch();
		return;
	}
	kbu::rules::RuleSet Rules = *Core->Rules;
	if (ClubKind == 0) // 빠른 도전 3이닝
	{
		Rules.game.regulationInnings = 3;
		Rules.game.maxInnings = 5;
	}
	const kbu::cards::GameKind Kind = ClubKind == 0 ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::Challenge;
	const std::string Org = KbuToUtf8(ClubPath);
	const int32 Stage = ClubStage;
	const bool bAuto = How == 2;
	const FString Title = ClubKind == 0 ? FString(TEXT("빠른 도전")) : FString::Printf(TEXT("%s 도전 길 %d단계"), *ClubTeamName(ClubPath), Stage);
	const FString OppName = ClubTeamName(ClubOppTeam);
	TOptional<kbu::match::GameSummary> Pre;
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
	auto Leave = [this, Kind, Org, Stage, bAuto, Pre, Title, OppName](FKbuMatch& M)
	{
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
		const bool bWon = bOk && S.homeRuns > S.awayRuns;
		FClubOutcome O;
		O.Reward = kbu::cards::FinishGame(*Run.Mine, Kind, Org, Stage, bWon, bAuto);
		O.bWon = bWon;
		O.bTie = bOk && S.homeRuns == S.awayRuns;
		O.Mine = S.homeRuns;
		O.Their = S.awayRuns;
		O.Innings = S.innings;
		O.bAuto = bAuto;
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
	Session->StartClubMatch(Next.ToSharedRef(), How == 0 ? 1 : 2, bAuto ? nullptr : &Setup, Leave);
}

// 경기 고르기: 빠른 도전과 구단 도전 길 10개 (리그·이벤트는 다음에)
TSharedRef<SWidget> SKbuUi::ClubGames()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const auto Data = Session->Data();
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	bool bFirst = true;
	auto Head = [](const FString& Name, const FString& Note)
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy, 0.94f)).Padding(FMargin(14, 6))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Text(Name, 17, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(14, 2, 0, 0)[Text(Note, 13, Hex(0xC9D3DD))]];
	};
	// 오른쪽 자세히: 색 띠 머리 · 숫자 셋 · 이기면/지면 보상 · (도전 길) 10단계
	auto Banner = [this, Data](uint32 Color, const FString& Org, const FString& Name, const FString& Sub) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(Color)).Padding(FMargin(26, 0))[SNew(SBox).HeightOverride(132)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Org.IsEmpty() ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(92).HeightOverride(92)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(TEXT("3회"), 30, KbuInk, true)]])
				: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(10, 8))[Badge(ClubMarkOf(Data, Org), 72)])]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(24, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Name, 34, FLinearColor::White, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(Sub, 16, Hex(0xE3E8EE))]]]];
	};
	auto Three = [](const FString& A, const FString& AV, const FLinearColor& AC, const FString& B, const FString& BV, const FString& C, const FString& CV) -> TSharedRef<SWidget>
	{
		auto One = [](const FString& L, const FString& V, const FLinearColor& Col)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(L, 15, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, -2, 0, 0)[Text(V, 40, Col, true)];
		};
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[One(A, AV, AC)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[One(B, BV, KbuInk)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[One(C, CV, KbuInk)];
	};
	auto Prize = [](const FString& Label, const kbu::cards::GameReward& G, bool bGood) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(90)[Text(Label, 18, bGood ? Hex(0x2E8B57) : KbuDim, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 30, 0)[Text(TEXT("코인 ") + FText::AsNumber(G.coins).ToString(), 30, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 30, 0)[Text(TEXT("XP ") + FText::AsNumber(G.xp).ToString(), 30, KbuInk, true)];
		if (!G.pack.empty())
		{
			Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(TEXT("+ ") + ClubPackKo(KbuToFString(G.pack)), 20, KbuInk, true)];
		}
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE3E8ED)).Padding(FMargin(20, 0))[SNew(SBox).HeightOverride(72).VAlign(VAlign_Center)[Row]];
	};
	auto PathLook = [this, Banner, Three, Prize](const FString& Org) -> TSharedRef<SWidget>
	{
		const kbu::cards::Club& M = *ClubRun().Mine;
		const int32 Next = kbu::cards::NextStage(M, KbuToUtf8(Org));
		const auto It = M.cleared.find(KbuToUtf8(Org));
		const int32 Done = It == M.cleared.end() ? 0 : It->second;
		const double T = kbu::cards::ChallengeTarget(Next);
		TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
		for (int32 S = 1; S <= kbu::cards::kChallengeStages; ++S)
		{
			const bool bDone = S <= Done;
			const bool bNow = S == Next && !bDone;
			const auto First = kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, true, false, true, S);
			const double ST = kbu::cards::ChallengeTarget(S);
			Steps->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bNow ? Hex(KbuYellow, 0.9f) : bDone ? Hex(0xDCEFE2) : Hex(0xEDF1F5)).Padding(FMargin(14, 4))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80)[Text(FString::Printf(TEXT("%d단계"), S), 16, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170)[Text(FString::Printf(TEXT("상대 팀 점수 %.0f"), ST), 15, Hex(ClubScoreColor(ST)), true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("첫 승리 %s"), *ClubPackKo(KbuToFString(First.pack))), 15, KbuDim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bDone ? TEXT("✓ 이김") : bNow ? TEXT("다음") : TEXT(""), 15, bDone ? Hex(0x2E8B57) : KbuInk, true)]]];
		}
		return Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Banner(ClubTeamColor(Org), Org, FString::Printf(TEXT("%s 도전 길"), *ClubTeamName(Org)), FString::Printf(TEXT("상대는 %s 카드를 먼저 쓰는 AI 팀"), *ClubTeamName(Org)))]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 18, 26, 0)[Three(TEXT("상대 팀 점수"), FString::Printf(TEXT("%.0f"), T), Hex(ClubScoreColor(T)), TEXT("경기"), TEXT("9이닝"), TEXT("진행"), FString::Printf(TEXT("%d / 10"), Done))]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 16, 26, 0)[Prize(TEXT("이기면"), kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, true, false, Next > Done, Next), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 6, 26, 0)[Prize(TEXT("지면"), kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, false, false, false, Next), false)]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 16, 26, 22)[Steps], Hex(0xF7F8FA), FMargin(0));
	};
	auto QuickLook = [Score, Banner, Three, Prize]() -> TSharedRef<SWidget>
	{
		return Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Banner(KbuNavy, FString(), TEXT("빠른 도전"), TEXT("짧게 한 판 · 상대 구단은 경기마다 바뀝니다"))]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(270).Clipping(EWidgetClipping::ClipToBounds)[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(TEXT("new_jamsil_day.jpg")))]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 18, 26, 0)[Three(TEXT("상대 팀 점수"), FString::Printf(TEXT("%.0f"), FMath::RoundToDouble(Score)), Hex(ClubScoreColor(Score)), TEXT("경기"), TEXT("3이닝"), TEXT("난이도"), TEXT("내 팀과 같음"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 16, 26, 0)[Prize(TEXT("이기면"), kbu::cards::RewardFor(kbu::cards::GameKind::Quick, true, false, false, 0), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 6, 26, 24)[Prize(TEXT("지면"), kbu::cards::RewardFor(kbu::cards::GameKind::Quick, false, false, false, 0), false)], Hex(0xF7F8FA), FMargin(0));
	};
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Head(TEXT("짧게"), TEXT("3이닝"))];
	{
		const TSharedRef<SWidget> Inside = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 14, 0)[SNew(SBox).WidthOverride(52).HeightOverride(52)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(TEXT("3회"), 17, FLinearColor::White, true)]]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("빠른 도전"), 23, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("내 팀 점수에 맞춘 상대 · 3이닝"), 15, KbuDim)]];
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Band(Inside, 84, 0, [this] { ClubPickGame(0, FString(), 0); }, TEXT("club_game_quick"), QuickLook, bFirst)];
		bFirst = false;
	}
	List->AddSlot().AutoHeight().Padding(0, 14, 0, 6)[Head(TEXT("도전 길"), TEXT("구단마다 10단계 · 상대 팀 점수 55 → 85"))];
	for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
	{
		const FString Org = ClubTeamIds[I];
		const auto It = Mine.cleared.find(KbuToUtf8(Org));
		const int32 Done = It == Mine.cleared.end() ? 0 : It->second;
		const int32 Next = kbu::cards::NextStage(Mine, KbuToUtf8(Org));
		TSharedRef<SHorizontalBox> Pips = SNew(SHorizontalBox);
		for (int32 S = 1; S <= kbu::cards::kChallengeStages; ++S)
		{
			Pips->AddSlot().AutoWidth().Padding(0, 0, 3, 0)[SNew(SBox).WidthOverride(14).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(S <= Done ? Hex(ClubTeamColor(Org)) : Hex(0xCBD3DB))]];
		}
		const TSharedRef<SWidget> Inside = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 14, 0)[SNew(SBox).WidthOverride(56).HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, Org), 44)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s 도전 길"), ClubTeamKo[I]), 21, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)[Pips]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 20, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Done >= kbu::cards::kChallengeStages ? FString(TEXT("모두 이김")) : FString::Printf(TEXT("%d단계"), Next), 19, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(FString::Printf(TEXT("상대 %.0f"), kbu::cards::ChallengeTarget(Next)), 14, Hex(ClubScoreColor(kbu::cards::ChallengeTarget(Next))), true)]];
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Band(Inside, 76, 0, [this, Org, Next] { ClubPickGame(1, Org, Next); }, TEXT("club_game_") + Org, [PathLook, Org] { return PathLook(Org); })];
	}
	List->AddSlot().AutoHeight().Padding(0, 14, 0, 6)[Head(TEXT("곧 열림"), TEXT("리그 · 이벤트"))];

	TSharedRef<SWidget> Right = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 경기"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(KbuToFString(Mine.name), 16, KbuDim)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 10, 7)[Text(TEXT("내 팀 점수"), 16, KbuDim, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%.1f"), Score), 36, Hex(ClubScoreColor(Score)), true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 18)[Text(FString::Printf(TEXT("지금까지 %d경기 %d승 · 코인 %s"), Mine.games, Mine.wins, *FText::AsNumber(Mine.coins).ToString()), 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(620)[SNew(SScrollBox) + SScrollBox::Slot()[List]]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0)[Right]]);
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
	const double MyScore = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	auto Team = [this, Data](const FString& Label, uint32 Strip, const FString& Name, const FString& Org, double Score, const kbu::cards::Lineup& L, int32 Slot) -> TSharedRef<SWidget>
	{
		const int32 Sp = ClubIndexOf(L.rotation[static_cast<size_t>(FMath::Clamp(Slot, 0, 4))]);
		TSharedRef<SVerticalBox> Nine = SNew(SVerticalBox);
		for (int32 K = 0; K < 9; ++K)
		{
			const int32 I = ClubIndexOf(L.order[K]);
			const FClubCard* C = I != INDEX_NONE ? &ClubAll()[I] : nullptr;
			Nine->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(39)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(28)[Text(FString::Printf(TEXT("%d"), K + 1), 16, KbuDim, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(100)[Text(ClubPosKo(KbuToFString(L.spot[K])), 15, KbuDim)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(C ? C->Name : FString(), 18, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(C ? FString::Printf(TEXT("%d"), C->Ovr) : FString(), 18, C ? Hex(ClubTierColor[C->Tier]) : KbuInk, true)]]];
			Nine->AddSlot().AutoHeight()[Rule(Hex(0xDDE2E8))];
		}
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA)).Padding(0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(4)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(Strip))]]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 14, 24, 0)[Text(Label, 15, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 2, 24, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(ClubMarkOf(Data, Org), 50)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Cut(Name, 26, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("팀 점수"), 13, KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, -4, 0, 0)[Text(FString::Printf(TEXT("%.1f"), Score), 40, Hex(ClubScoreColor(Score)), true)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 12, 24, 20)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("선발 투수"), 14, KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Sp != INDEX_NONE ? ClubCard(Sp, 320) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(240).HeightOverride(320))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(22, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[Text(TEXT("선발 라인업"), 14, KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Nine]]]];
	};
	const bool bQuick = ClubKind == 0;
	const auto It = Mine.cleared.find(KbuToUtf8(ClubPath));
	const bool bFirst = !bQuick && (It == Mine.cleared.end() || It->second < ClubStage);
	const auto Win = kbu::cards::RewardFor(bQuick ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::Challenge, true, false, bFirst, ClubStage);
	const FString Title = bQuick ? FString(TEXT("빠른 도전 · 3이닝")) : FString::Printf(TEXT("%s 도전 길 · %d단계 · 9이닝"), *ClubTeamName(ClubPath), ClubStage);
	auto Button = [this](const FString& Name, const FString& Sub, const FString& Key, TFunction<void()> Run, bool bStart)
	{
		const TSharedRef<SBorder> B = SNew(SBorder).BorderImage(White()).Padding(0)[SNew(SBox).WidthOverride(220).HeightOverride(94).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Name, 23, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Sub, 14, KbuDim)]]];
		const TWeakPtr<SWidget> Self = B;
		B->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xDCE1E6)); }));
		B->SetCursor(EMouseCursor::Hand);
		B->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(B, Run, Key, bStart);
		return B;
	};
	TSharedRef<SHorizontalBox> Reward = SNew(SHorizontalBox);
	if (!Win.pack.empty())
	{
		Reward->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[ClubPackArt(KbuToFString(Win.pack), 90)];
	}
	Reward->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(bFirst ? TEXT("이기면 · 이 단계 첫 승리") : TEXT("이기면"), 15, Hex(0x2E8B57), true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("코인 %s · XP %s"), *FText::AsNumber(Win.coins).ToString(), *FText::AsNumber(Win.xp).ToString()), 28, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(Win.pack.empty() ? FString(TEXT("자동 결과는 코인 50%")) : FString::Printf(TEXT("+ %s %d개 · 자동 결과는 코인 50%%"), *ClubPackKo(KbuToFString(Win.pack)), Win.packCount), 15, KbuDim)]];
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("경기 전 준비"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(Title, 18, KbuDim, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Team(TEXT("내 팀 · 홈"), 0x3A8DDE, KbuToFString(Mine.name), KbuToFString(Mine.startTeam), MyScore, Mine.lineup, Mine.rotationSlot)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20, 0)[Text(TEXT("VS"), 34, KbuDim, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Team(TEXT("상대 · 원정 (AI)"), 0x687583, FString::Printf(TEXT("%s 카드 팀"), *ClubTeamName(ClubOppTeam)), ClubOppTeam, ClubOpp->score, ClubOpp->lineup, Mine.games % 5)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Reward]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("직접 플레이"), TEXT("치고 던지기"), TEXT("club_play_0"), [this] { ClubPlay(0); }, true)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("관전"), TEXT("AI 끼리 3D 로"), TEXT("club_play_1"), [this] { ClubPlay(1); }, false)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("자동 결과"), TEXT("바로 끝내기 · 코인 50%"), TEXT("club_play_2"), [this] { ClubPlay(2); }, false)]]);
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
	const FLinearColor Tone = O.bWon ? Hex(0x2E8B57) : O.bTie ? KbuDim : Hex(ClubFitColor[2]);
	auto Gain = [](const FString& Label, const FString& Value) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Label, 16, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Value, 48, KbuInk, true)];
	};
	TSharedRef<SHorizontalBox> Gains = SNew(SHorizontalBox);
	Gains->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Gain(TEXT("코인"), TEXT("+") + FText::AsNumber(O.Reward.coins).ToString())];
	Gains->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Gain(TEXT("XP"), TEXT("+") + FText::AsNumber(O.Reward.xp).ToString())];
	Gains->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[O.Reward.pack.empty()
		? StaticCastSharedRef<SWidget>(Gain(TEXT("팩"), TEXT("-")))
		: StaticCastSharedRef<SWidget>(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ClubPackArt(KbuToFString(O.Reward.pack), 145)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(FString::Printf(TEXT("%s %d개 · 첫 승리"), *ClubPackKo(KbuToFString(O.Reward.pack)), O.Reward.packCount), 17, KbuInk, true)])];
	auto Button = [this](const FString& Name, const FString& Key, TFunction<void()> Run, bool bStart)
	{
		const TSharedRef<SBorder> B = SNew(SBorder).BorderImage(White()).Padding(0)[SNew(SBox).MinDesiredWidth(240).HeightOverride(70).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(30, 0))[Text(Name, 22, KbuInk, true)]];
		const TWeakPtr<SWidget> Self = B;
		B->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xDCE1E6)); }));
		B->SetCursor(EMouseCursor::Hand);
		B->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(B, Run, Key, bStart);
		return B;
	};
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	const FString Path = ClubPath;
	const int32 Next = O.bChallenge ? kbu::cards::NextStage(Mine, KbuToUtf8(Path)) : 0;
	if (O.bChallenge && O.bWon && Next > O.Stage)
	{
		Buttons->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[Button(FString::Printf(TEXT("다음 단계 (%d단계)"), Next), TEXT("club_next_stage"), [this, Path, Next] { ClubPickGame(1, Path, Next); }, true)];
	}
	else
	{
		const int32 Kind = O.bChallenge ? 1 : 0;
		const int32 Again = O.Stage;
		Buttons->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[Button(TEXT("다시 하기"), TEXT("club_again"), [this, Kind, Path, Again] { ClubPickGame(Kind, Path, Again); }, true)];
	}
	Buttons->AddSlot().AutoWidth()[Button(TEXT("경기 목록"), TEXT("club_to_games"), [this] { ClubPage = 5; ClubOutcome.Reset(); bAnew = true; Session->Touch(); }, false)];
	TSharedRef<SWidget> Progress = SNullWidget::NullWidget;
	if (O.bChallenge)
	{
		const auto It = Mine.cleared.find(KbuToUtf8(Path));
		const int32 Done = It == Mine.cleared.end() ? 0 : It->second;
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		for (int32 S = 1; S <= kbu::cards::kChallengeStages; ++S)
		{
			Bar->AddSlot().FillWidth(1.0f).Padding(0, 0, S < kbu::cards::kChallengeStages ? 4 : 0, 0)[SNew(SBox).HeightOverride(14)[SNew(SImage).Image(White()).ColorAndOpacity(S <= Done ? Hex(0x3A8DDE) : Hex(0xDDE2E8))]];
		}
		Progress = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("%s 도전 길 %d / 10단계"), *ClubTeamName(Path), Done), 16, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Bar];
	}
	TSharedRef<SWrapBox> Points = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 6));
	for (const TPair<FString, int32>& G : O.Gains)
	{
		Points->AddSlot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE8F0FA)).Padding(FMargin(12, 5))[Text(FString::Printf(TEXT("%s +%d점"), *G.Key, G.Value), 15, Hex(0x2B6CB0), true)]];
	}
	if (O.Filled > 0) // 하루가 가며 체결된 시장 주문
	{
		Points->AddSlot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFBE9B7)).Padding(FMargin(12, 5))[Text(FString::Printf(TEXT("시장 주문 %d건 체결"), O.Filled), 15, Hex(0x8A6100), true)]];
	}
	const FString OppOrg = ClubOppTeam;
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(1160)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFAFBFC)).Padding(0)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(O.bWon ? Hex(0xEAF5EF) : O.bTie ? Hex(0xEEF1F4) : Hex(0xF8ECEC)).Padding(FMargin(48, 24))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(O.Title + (O.bAuto ? TEXT(" · 자동 결과") : TEXT("")) + FString::Printf(TEXT(" · %d이닝"), O.Innings), 17, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(230)[Text(O.bWon ? TEXT("승리") : O.bTie ? TEXT("무승부") : TEXT("패배"), 66, Tone, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, KbuToFString(Mine.startTeam)), 56)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(KbuToFString(Mine.name), 16, KbuInk, true)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(30, 0)[Text(FString::Printf(TEXT("%d : %d"), O.Mine, O.Their), 64, KbuInk, true)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, OppOrg), 56)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(O.Opp + TEXT(" 카드 팀"), 16, KbuDim, true)]]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(230)]]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(48, 24, 48, 0)[Text(TEXT("받은 것"), 18, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(48, 10, 48, 0)[Gains]
		+ SVerticalBox::Slot().AutoHeight().Padding(48, 8, 48, 0)[Text(O.bAuto ? TEXT("자동 결과라 코인은 절반입니다") : FString::Printf(TEXT("지금 코인 %s · %d경기 %d승"), *FText::AsNumber(Mine.coins).ToString(), Mine.games, Mine.wins), 15, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight().Padding(48, O.Gains.Num() > 0 || O.Filled > 0 ? 14 : 0, 48, 0)[Points]
		+ SVerticalBox::Slot().AutoHeight().Padding(48, 20, 48, 0)[Progress]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(48, 26, 48, 34)[Buttons]]]]);
}

// 화면 확인용: -KbuClubPick=0 빠른 도전, 1~10 그 구단 도전 길 다음 단계의 준비 화면. -KbuClubAuto=1 이면 자동 결과까지 치고 결과 화면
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
	}
}
