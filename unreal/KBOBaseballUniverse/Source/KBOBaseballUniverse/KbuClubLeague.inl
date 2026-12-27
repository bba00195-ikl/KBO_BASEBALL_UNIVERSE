// 다이아몬드 클럽 리그 (docs/34 §4.11, 2026-12-22): 리그 만들기 · 순위표 · 다음 경기 · 포스트시즌 대진 · 최종 결과.
// 경기 자체는 KbuClubGame.inl 의 준비·경기·결과 화면을 ClubKind 2 로 쓴다. KbuClubGame.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club_league.hpp"


void SKbuUi::ClubLeagueQuit()
{
	if (!bClubLeagueQuit)
	{
		bClubLeagueQuit = true;
		Session->Message = TEXT("한 번 더 누르면 리그를 그만둡니다 · 보상 없이 끝납니다");
	}
	else
	{
		kbu::cards::QuitLeague(*ClubRun().Mine);
		ClubKeep();
		bClubLeagueQuit = false;
		Session->Message = TEXT("리그를 그만뒀습니다");
		bAnew = true;
	}
	Session->Touch();
}

TSharedRef<SWidget> SKbuUi::ClubLeague()
{
	FClubRun& R = ClubRun();
	kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::League& L = Mine.league;
	const auto Data = Session->Data();
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	auto PrizeLine = [](const kbu::cards::GameReward& P)
	{
		return ClubGotLine(P);
	};
	auto Box = [](TSharedRef<SWidget> Inside) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(18, 14))[Inside];
	};
	auto Line = []() -> TSharedRef<SWidget> { return SNew(SBox).HeightOverride(1)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDDE3EA))]; };

	// 리그 만들기: 경기 수·이닝, 진행 방식, 순위 보상
	if (!L.active && !L.finished)
	{
		const int32 Len = ClubLeagueLen == 1 ? 18 : 9;
		const int32 Inn = ClubLeagueInn == 0 ? 3 : 9;
		const auto Win = kbu::cards::RewardFor(Inn < 9 ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::League, true, false, false, 0);
		const auto Lose = kbu::cards::RewardFor(Inn < 9 ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::League, false, false, false, 0);
		TSharedRef<SVerticalBox> Rules = SNew(SVerticalBox);
		for (const FString& Rule_ : {
				 FString::Printf(TEXT("나와 AI 9팀, 10팀 리그입니다. AI 팀 점수는 내 팀(%.1f)의 -4 ~ +4 에 맞춥니다."), Score),
				 FString(TEXT("정규시즌 상위 5팀이 KBO처럼 사다리로 올라갑니다. 와일드카드는 4위가 1승을 안고 시작해 4위는 1승, 5위는 2승이 필요합니다.")),
				 FString(TEXT("준플레이오프(3위)와 플레이오프(2위)는 3판 2선승, 한국시리즈(1위)는 5판 3선승입니다.")),
				 FString(TEXT("선발은 5명이 돌아가고, 불펜은 많이 던지면 다음 경기를 쉽니다.")),
				 FString(TEXT("미니시즌 미션: 5승마다 일반 팩, 시즌 안타 45개마다 레어 팩 같은 기록 보상과 처음 7승·처음 우승 같은 한 번 보상을 경기 결과에서 바로 받습니다.")),
				 FString::Printf(TEXT("경기마다 이기면 코인 %s · XP %s, 지면 코인 %s · XP %s (자동 결과는 코인 절반)."), *FText::AsNumber(Win.coins).ToString(), *FText::AsNumber(Win.xp).ToString(), *FText::AsNumber(Lose.coins).ToString(), *FText::AsNumber(Lose.xp).ToString()),
				 FString(TEXT("경기와 경기 사이에 저장되어, 게임을 꺼도 이어서 합니다."))})
		{
			Rules->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 9, 12, 0)[SNew(SBox).WidthOverride(7).HeightOverride(7)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Wrap(Rule_, 18, Hex(0x3A4656))]];
		}
		TSharedRef<SVerticalBox> Prizes = SNew(SVerticalBox);
		const TPair<int32, const TCHAR*> PlaceRows[] = {{1, TEXT("우승")}, {2, TEXT("준우승")}, {3, TEXT("3~5위")}, {6, TEXT("6위 이하")}};
		for (const auto& [Place, Label] : PlaceRows)
		{
			const auto P = kbu::cards::LeaguePrize(Len, Place);
			Prizes->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Place == 1 ? Hex(KbuYellow, 0.35f) : Hex(0xECEFF3)).Padding(FMargin(18, 0))[SNew(SBox).HeightOverride(96)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120)[Text(Label, 22, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[P.packCount <= 0 ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(78)) : ClubPackArt(KbuToFString(P.pack), 78)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(PrizeLine(P), 20, KbuInk, true)]]]];
		}
		const TFunction<void()> Start = [this, Len, Inn]
		{
			FClubRun& Run = ClubRun();
			const auto Issues = kbu::cards::CheckLineup(*Run.Cat, *Run.Mine);
			if (!Issues.empty())
			{
				Session->Message = FString::Printf(TEXT("편성 문제를 먼저 고치세요: %s"), *KbuToFString(Issues.front()));
			}
			else if (auto S = kbu::cards::StartLeague(*Run.Mine, *Run.Cat, Len, Inn); !S)
			{
				Session->Message = KbuToFString(S.GetError().message);
			}
			else
			{
				ClubKeep();
				Session->Message.Reset();
				bAnew = true;
			}
			Session->Touch();
		};
		const TSharedRef<SWidget> Left = ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("새 리그"), 30, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)[Text(TEXT("경기 수와 이닝을 고르고 시작합니다"), 17, Hex(0x5B6878))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Spin(TEXT("경기 수 (팀당 정규시즌)"), {TEXT("9경기"), TEXT("18경기")}, ClubLeagueLen, [this](int32 I) { ClubLeagueLen = I; Session->Touch(); }, true, 260, nullptr, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 24)[Spin(TEXT("이닝"), {TEXT("3이닝"), TEXT("9이닝")}, ClubLeagueInn, [this](int32 I) { ClubLeagueInn = I; Session->Touch(); }, true, 260)]
			+ SVerticalBox::Slot().AutoHeight()[Rules]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ClubDeed(TEXT("리그 시작"), Start, TEXT("club_league_start"), true, false, FString::Printf(TEXT("%d경기 · %d이닝"), Len, Inn), 70.0f)]);
		const TSharedRef<SWidget> Right = ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("최종 순위 보상"), 28, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 20)[Text(TEXT("포스트시즌·한국시리즈·우승이 정해지면 바로 받습니다. 처음 진출·처음 우승은 XP와 코인을 더 줍니다"), 16, Hex(0x5B6878))]
			+ SVerticalBox::Slot().AutoHeight()[Prizes], FMargin(36, 30), true);
		return Full(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Left]
			+ SHorizontalBox::Slot().AutoWidth().Padding(48, 0, 0, 0)[SNew(SBox).WidthOverride(680)[Right]]);
	}

	// 순위표 (포스트시즌부터는 정규시즌 최종 순위)
	const std::vector<int> Ranked = L.phase == 0 ? kbu::cards::LeagueStanding(L) : L.standing;
	auto Col = [](const FString& S, float W, const FLinearColor& C, bool bBold, int32 Size = 19) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(W).HAlign(HAlign_Right)[Text(S, Size, C, bBold)];
	};
	const FLinearColor Dim = Hex(0x5B6878);
	TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
	Table->AddSlot().AutoHeight().Padding(10, 0, 10, 8)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(56)[Text(TEXT("순위"), 15, Dim, true)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(52, 0, 0, 0)[Text(TEXT("팀"), 15, Dim, true)]
		+ SHorizontalBox::Slot().AutoWidth()[Col(TEXT("팀 점수"), 90, Dim, true, 15)]
		+ SHorizontalBox::Slot().AutoWidth()[Col(TEXT("승"), 66, Dim, true, 15)]
		+ SHorizontalBox::Slot().AutoWidth()[Col(TEXT("패"), 66, Dim, true, 15)]
		+ SHorizontalBox::Slot().AutoWidth()[Col(TEXT("무"), 56, Dim, true, 15)]
		+ SHorizontalBox::Slot().AutoWidth()[Col(TEXT("승률"), 116, Dim, true, 15)]
		+ SHorizontalBox::Slot().AutoWidth()[Col(TEXT("득실"), 96, Dim, true, 15)]];
	Table->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xC9D1D9))]];
	for (int32 K = 0; K < static_cast<int32>(Ranked.size()); ++K)
	{
		const int32 T = Ranked[static_cast<size_t>(K)];
		const kbu::cards::LeagueTeam& X = L.teams[static_cast<size_t>(T)];
		const bool bMe = T == 0;
		const int32 Dec = X.wins + X.losses;
		const int32 Diff = X.runsFor - X.runsAgainst;
		const double TS = bMe ? Score : X.score;
		Table->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMe ? Hex(KbuYellow) : FLinearColor::Transparent).Padding(3)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA)).Padding(FMargin(7, 0))[SNew(SBox).HeightOverride(46)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(56)[Text(FString::Printf(TEXT("%d"), K + 1), 20, KbuInk, bMe)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(38).HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, KbuToFString(X.org)), 34)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubLeagueName(L, Mine, T), 20, KbuInk, bMe)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%.1f"), TS), 90, KbuInk, bMe)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.wins), 66, KbuInk, bMe)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.losses), 66, KbuInk, bMe)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.ties), 56, Dim, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(Dec > 0 ? FString::Printf(TEXT("%.3f"), static_cast<double>(X.wins) / Dec) : FString(TEXT("-")), 116, KbuInk, bMe)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%+d"), Diff), 96, KbuInk, bMe)]]]]];
		Table->AddSlot().AutoHeight()[Line()];
		if (K == kbu::cards::kLeaguePlayoffTeams - 1) // 포스트시즌 선
		{
			TSharedRef<SHorizontalBox> Dash = SNew(SHorizontalBox);
			for (int32 D = 0; D < 60; ++D)
			{
				Dash->AddSlot().FillWidth(1.0f).Padding(0, 0, 6, 0)[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]];
			}
			Table->AddSlot().AutoHeight().Padding(0, 6, 0, 6)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 10, 2)[Text(TEXT("포스트시즌 진출선"), 14, Hex(0x8A6100), true)]
				+ SVerticalBox::Slot().AutoHeight()[Dash]];
		}
	}
	const FString Sub = L.finished ? FString::Printf(TEXT("%d경기 · %d이닝 · 끝"), L.length, L.innings)
		: L.phase == 0 ? FString::Printf(TEXT("%d / %d라운드 · %d이닝 · 상위 5팀 포스트시즌"), FMath::Min(L.round + 1, L.length), L.length, L.innings)
		: FString::Printf(TEXT("%d경기 · %d이닝 · 포스트시즌 %s"), L.length, L.innings, ClubStageName(L.phase - 1));
	const TSharedRef<SWidget> Left = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(L.phase == 0 ? TEXT("정규시즌 순위") : TEXT("정규시즌 최종 순위"), 26, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(16, 0, 0, 3)[Text(Sub, 17, Dim, true)]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot()[Table]]);

	// 오른쪽 위: 다음 경기 또는 최종 결과
	TSharedRef<SWidget> Top = SNullWidget::NullWidget;
	const auto M = kbu::cards::NextLeagueMatch(L);
	if (M)
	{
		const int32 Opp = M->home == 0 ? M->away : M->home;
		const kbu::cards::LeagueTeam& O = L.teams[static_cast<size_t>(Opp)];
		const FString MyStarter = ClubCardName(Mine.lineup.rotation[static_cast<size_t>(FMath::Clamp(Mine.rotationSlot, 0, 4))]);
		const FString OppStarter = ClubCardName(O.lineup.rotation[static_cast<size_t>(FMath::Clamp(O.rotationSlot, 0, 4))]);
		const kbu::cards::CardSide MySide = kbu::cards::LeagueSide(L, Mine, 0);
		FString Tired;
		for (const std::string& Id : MySide.resting)
		{
			Tired += (Tired.IsEmpty() ? TEXT("") : TEXT(", ")) + ClubCardName(Id);
		}
		FString Series;
		if (M->postseason)
		{
			const kbu::cards::LeagueSeries& S = L.series[static_cast<size_t>(M->series)];
			const int32 MyW = S.high == 0 ? S.highWins : S.lowWins;
			Series = FString::Printf(TEXT("시리즈 %d승 %d패 · %d승 더 하면 %s"), MyW, S.high == 0 ? S.lowWins : S.highWins, FMath::Max(1, S.need - MyW), M->series >= 3 ? TEXT("우승") : TEXT("다음 단계 진출"));
		}
		auto Logo = [this, Data](const FString& Org) -> TSharedRef<SWidget>
		{
			return SNew(SBox).WidthOverride(90).HeightOverride(90)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).HAlign(HAlign_Center).VAlign(VAlign_Center)[Badge(ClubMarkOf(Data, Org), 70)]];
		};
		auto Starter = [Box](const TCHAR* Label, const FString& Name, const FString& Note) -> TSharedRef<SWidget>
		{
			return Box(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Label, 15, Hex(0x5B6878), true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Cut(Name, 24, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Cut(Note, 14, Hex(0x5B6878))]);
		};
		Top = ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("다음 경기 · ") + ClubLeagueTitle(L, *M), 16, Dim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Logo(KbuToFString(Mine.startTeam))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(22, 0)[Text(TEXT("VS"), 34, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Logo(KbuToFString(O.org))]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(20, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(ClubLeagueName(L, Mine, Opp), 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s · 팀 점수 %.1f"), M->home == 0 ? TEXT("우리 홈") : TEXT("원정"), O.score), 17, Dim, true)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 14, 0)[Starter(TEXT("우리 선발"), MyStarter, Tired.IsEmpty() ? FString(TEXT("쉬는 투수 없음")) : TEXT("쉬는 불펜: ") + Tired)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Starter(TEXT("상대 선발"), OppStarter, TEXT("AI"))]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, Series.IsEmpty() ? 0 : 12, 0, 0)[Series.IsEmpty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Text(Series, 18, KbuInk, true))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Left)[ClubDeed(TEXT("경기 준비"), [this] { ClubPickGame(2, FString(), 0); }, TEXT("club_league_next"), true, true)], FMargin(34, 26), true);
	}
	else if (L.finished)
	{
		const auto P = kbu::cards::LeaguePrize(L.length, L.place);
		const FString PlaceKo = L.place == 1 ? FString(TEXT("우승")) : L.place == 2 ? FString(TEXT("준우승")) : FString::Printf(TEXT("%d위"), L.place);
		Top = ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("리그 최종 순위"), 16, Dim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(PlaceKo, 60, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(30, 0, 16, 0)[P.packCount <= 0 ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(P.pack), 110)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("받은 보상"), 15, Dim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Wrap(PrizeLine(P), 21, KbuInk, true)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Left)[ClubDeed(TEXT("새 리그 만들기"), [this]
				{
					ClubRun().Mine->league = kbu::cards::League{};
					ClubKeep();
					bAnew = true;
					Session->Touch();
				}, TEXT("club_league_new"), true, true)], FMargin(34, 26), true);
	}

	// 오른쪽 아래: 포스트시즌 대진 또는 지난 라운드 결과
	TSharedRef<SVerticalBox> Below = SNew(SVerticalBox);
	auto RankOf = [&L](int32 T) { return static_cast<int32>(std::find(L.standing.begin(), L.standing.end(), T) - L.standing.begin()) + 1; };
	if (L.phase >= 1)
	{
		Below->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Text(TEXT("포스트시즌"), 24, KbuInk, true)];
		for (int32 I = 0; I < static_cast<int32>(L.series.size()); ++I)
		{
			const kbu::cards::LeagueSeries& S = L.series[static_cast<size_t>(I)];
			auto Side_ = [&](int32 T, int32 W, bool bWin) -> TSharedRef<SWidget>
			{
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(48)[Text(FString::Printf(TEXT("%d위"), RankOf(T)), 15, Dim, true)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Badge(ClubMarkOf(Data, KbuToFString(L.teams[static_cast<size_t>(T)].org)), 30)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubLeagueName(L, Mine, T), 18, KbuInk, bWin || T == 0)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d"), W), 24, bWin ? KbuInk : Dim, true)];
			};
			const bool bDone = S.Done();
			const bool bMine = S.high == 0 || S.low == 0;
			Below->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMine ? Hex(KbuYellow) : FLinearColor::Transparent).Padding(3)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xECEFF3)).Padding(FMargin(16, 8))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(FString::Printf(TEXT("%s · %s%s"), ClubStageName(I), S.bonus > 0 ? TEXT("4위 1승 안고 시작") : S.need >= 3 ? TEXT("5판 3선승") : TEXT("3판 2선승"), bDone ? TEXT(" · 끝") : TEXT("")), 14, Dim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Side_(S.high, S.highWins, bDone && S.Winner() == S.high)]
				+ SVerticalBox::Slot().AutoHeight()[Side_(S.low, S.lowWins, bDone && S.Winner() == S.low)]]]];
		}
	}
	else if (L.round > 0)
	{
		Below->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Text(FString::Printf(TEXT("%d라운드 결과"), L.round), 24, KbuInk, true)];
		for (const kbu::cards::LeagueGame& G : L.schedule)
		{
			if (G.round != L.round - 1 || !G.played)
			{
				continue;
			}
			const bool bMine = G.away == 0 || G.home == 0;
			Below->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMine ? Hex(KbuYellow) : FLinearColor::Transparent).Padding(3)[SNew(SBox).HeightOverride(44)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Cut(ClubLeagueName(L, Mine, G.away), 19, KbuInk, bMine || G.awayRuns > G.homeRuns)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[Text(FString::Printf(TEXT("%d : %d"), G.awayRuns, G.homeRuns), 20, KbuInk, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Right).Padding(0, 0, 8, 0)[Cut(ClubLeagueName(L, Mine, G.home), 19, KbuInk, bMine || G.homeRuns > G.awayRuns)]]]];
			Below->AddSlot().AutoHeight()[Line()];
		}
	}
	else
	{
		Below->AddSlot().AutoHeight()[Text(TEXT("첫 라운드를 치르면 결과가 여기 나옵니다"), 18, Dim)];
	}
	const TSharedRef<SWidget> Right = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Top]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 20, 0, 0)[ClubPanel(SNew(SScrollBox) + SScrollBox::Slot()[Below], FMargin(30, 24))];
	return Full(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Left]
			+ SHorizontalBox::Slot().AutoWidth().Padding(48, 0, 0, 0)[SNew(SBox).WidthOverride(680)[Right]],
		L.active ? TArray<TPair<EKbuPad, FString>>{{EKbuPad::X, bClubLeagueQuit ? TEXT("한 번 더: 리그 그만두기") : TEXT("리그 그만두기")}} : TArray<TPair<EKbuPad, FString>>());
}

// 화면 확인용: -KbuClubLeague=7|18 [-KbuClubLeagueInn=3|9] [-KbuClubLeaguePlay=n 자동 결과로 n경기] [-KbuClubLeagueView=1 리그 화면으로] [-KbuClubLeaguePrep=1 다음 경기 준비]
void SKbuUi::ClubLeagueTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	int32 Len = 0;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubLeague="), Len) || (Len != 9 && Len != 18))
	{
		return;
	}
	int32 Inn = 9;
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubLeagueInn="), Inn);
	FClubRun& R = ClubRun();
	if (!R.Mine->league.active)
	{
		if (auto S = kbu::cards::StartLeague(*R.Mine, *R.Cat, Len, Inn == 3 ? 3 : 9); !S)
		{
			Session->Message = KbuToFString(S.GetError().message);
			return;
		}
		ClubKeep();
	}
	int32 Play = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubLeaguePlay="), Play);
	for (int32 I = 0; I < Play && ClubRun().Mine->league.active; ++I)
	{
		ClubPickGame(2, FString(), 0);
		ClubPlay(2);
		Session->LeaveMatch();
	}
	int32 View = 0;
	int32 Prep = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubLeaguePrep="), Prep) && Prep == 1 && ClubRun().Mine->league.active) // 다음 경기 준비 화면
	{
		ClubOutcome.Reset();
		ClubPickGame(2, FString(), 0);
	}
	else if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubLeagueView="), View) && View > 0) // 1 리그 화면, 그 밖의 수는 그 쪽 (5 경기 목록)
	{
		ClubPage = View == 1 ? 12 : View;
		ClubOutcome.Reset();
	}
	else if (Play == 0)
	{
		ClubPage = 12;
	}
}
