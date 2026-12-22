// 다이아몬드 클럽 리그 (docs/34 §4.11, 2026-12-22): 리그 만들기 · 순위표 · 다음 경기 · 포스트시즌 대진 · 최종 결과.
// 경기 자체는 KbuClubGame.inl 의 준비·경기·결과 화면을 ClubKind 2 로 쓴다. KbuClubGame.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club_league.hpp"


TSharedRef<SWidget> SKbuUi::ClubLeague()
{
	FClubRun& R = ClubRun();
	kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::League& L = Mine.league;
	const auto Data = Session->Data();
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	auto Button = [this](const FString& Name, const FString& Sub, const FString& Key, TFunction<void()> Run, bool bStart, float Wide = 260.0f)
	{
		const TSharedRef<SBorder> B = SNew(SBorder).BorderImage(White()).Padding(0)[SNew(SBox).WidthOverride(Wide).HeightOverride(Sub.IsEmpty() ? 64 : 84).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Name, 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Sub.IsEmpty() ? SNullWidget::NullWidget : Text(Sub, 14, KbuDim)]]];
		const TWeakPtr<SWidget> Self = B;
		B->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xDCE1E6)); }));
		B->SetCursor(EMouseCursor::Hand);
		B->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(B, Run, Key, bStart);
		return B;
	};
	auto PrizeLine = [](const kbu::cards::GameReward& P)
	{
		return FString::Printf(TEXT("%s %d개 · XP %s"), *ClubPackKo(KbuToFString(P.pack)), P.packCount, *FText::AsNumber(P.xp).ToString());
	};
	auto Head = [&Mine, Score](const FString& Sub) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 리그"), 32, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(Sub, 17, KbuDim, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 10, 7)[Text(TEXT("내 팀 점수"), 16, KbuDim, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%.1f"), Score), 36, Hex(ClubScoreColor(Score)), true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 18)[Text(FString::Printf(TEXT("%s · 코인 %s · XP %s"), *KbuToFString(Mine.name), *FText::AsNumber(Mine.coins).ToString(), *FText::AsNumber(Mine.xp).ToString()), 15, KbuDim)];
	};
	Pane = 0.0f;
	Mist = 0.9f;

	// 리그 만들기: 경기 수·이닝, 진행 방식, 순위 보상
	if (!L.active && !L.finished)
	{
		const int32 Len = ClubLeagueLen == 1 ? 18 : 7;
		const int32 Inn = ClubLeagueInn == 0 ? 3 : 9;
		const auto Win = kbu::cards::RewardFor(Inn < 9 ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::League, true, false, false, 0);
		const auto Lose = kbu::cards::RewardFor(Inn < 9 ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::League, false, false, false, 0);
		TSharedRef<SVerticalBox> Rules = SNew(SVerticalBox);
		for (const FString& Line : {
				 FString(TEXT("나와 AI 9팀, 10팀 리그입니다. AI 팀은 9개 구단 카드로 만들고")),
				 FString::Printf(TEXT("팀 점수는 내 팀(%.1f)의 -4 ~ +4 에 맞춥니다."), Score),
				 FString(TEXT("정규시즌 상위 4팀이 포스트시즌에 나갑니다.")),
				 FString(TEXT("준결승은 1위-4위, 2위-3위 3판 2선승, 결승은 5판 3선승입니다.")),
				 FString(TEXT("선발은 5명이 돌아가고, 불펜은 많이 던지면 다음 경기를 쉽니다.")),
				 FString::Printf(TEXT("경기마다 이기면 코인 %s · XP %s, 지면 코인 %s · XP %s (자동 결과는 코인 절반)."), *FText::AsNumber(Win.coins).ToString(), *FText::AsNumber(Win.xp).ToString(), *FText::AsNumber(Lose.coins).ToString(), *FText::AsNumber(Lose.xp).ToString()),
				 FString(TEXT("경기와 경기 사이에 저장되어, 게임을 꺼도 이어서 합니다."))})
		{
			Rules->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("·  ") + Line, 17, KbuInk)];
		}
		TSharedRef<SVerticalBox> Prizes = SNew(SVerticalBox);
		const TPair<int32, const TCHAR*> PlaceRows[] = {{1, TEXT("우승")}, {2, TEXT("준우승")}, {3, TEXT("4강")}, {5, TEXT("5위 이하")}};
		for (const auto& [Place, Label] : PlaceRows)
		{
			const auto P = kbu::cards::LeaguePrize(Len, Place);
			Prizes->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Place == 1 ? Hex(KbuYellow, 0.45f) : Hex(0xE8ECF0)).Padding(FMargin(18, 0))[SNew(SBox).HeightOverride(86)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120)[Text(Label, 22, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[ClubPackArt(KbuToFString(P.pack), 70)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(PrizeLine(P), 20, KbuInk, true)]]]];
		}
		const TSharedRef<SWidget> Left = Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Text(TEXT("새 리그"), 26, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Spin(TEXT("경기 수 (팀당 정규시즌)"), {TEXT("7경기"), TEXT("18경기")}, ClubLeagueLen, [this](int32 I) { ClubLeagueLen = I; Session->Touch(); }, true, 260, nullptr, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)[Spin(TEXT("이닝"), {TEXT("3이닝"), TEXT("9이닝")}, ClubLeagueInn, [this](int32 I) { ClubLeagueInn = I; Session->Touch(); }, true, 260)]
			+ SVerticalBox::Slot().AutoHeight()[Rules]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Button(TEXT("리그 시작"), FString::Printf(TEXT("%d경기 · %d이닝"), Len, Inn), TEXT("club_league_start"), [this, Len, Inn]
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
				}, false, 320)], Hex(0xF7F8FA), FMargin(30, 26));
		const TSharedRef<SWidget> Right = Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("최종 순위 보상"), 26, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Text(Len == 18 ? TEXT("18경기 리그는 팩 수와 XP 가 7경기의 두 배") : TEXT("리그가 끝나면 바로 받습니다"), 15, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight()[Prizes], Hex(0xF7F8FA), FMargin(30, 26));
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Head(TEXT("리그 만들기"))]
			+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.15f)[SNew(SBox).VAlign(VAlign_Top)[Left]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SNew(SBox).VAlign(VAlign_Top)[Right]]]);
	}

	// 순위표 (포스트시즌부터는 정규시즌 최종 순위)
	const std::vector<int> Ranked = L.phase == 0 ? kbu::cards::LeagueStanding(L) : L.standing;
	auto Col = [](const FString& S, float W, const FLinearColor& C, bool bBold, int32 Size = 18) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(W).HAlign(HAlign_Right)[Text(S, Size, C, bBold)];
	};
	TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
	Table->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy, 0.94f)).Padding(FMargin(14, 0))[SNew(SBox).HeightOverride(40)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(44)[Text(TEXT("순위"), 14, FLinearColor::White, true)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(52, 0, 0, 0)[Text(TEXT("팀"), 14, FLinearColor::White, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("팀 점수"), 76, FLinearColor::White, true, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("경기"), 56, FLinearColor::White, true, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("승"), 46, FLinearColor::White, true, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("패"), 46, FLinearColor::White, true, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("무"), 46, FLinearColor::White, true, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("승률"), 80, FLinearColor::White, true, 14)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(TEXT("득실"), 70, FLinearColor::White, true, 14)]]]];
	for (int32 K = 0; K < static_cast<int32>(Ranked.size()); ++K)
	{
		const int32 T = Ranked[static_cast<size_t>(K)];
		const kbu::cards::LeagueTeam& X = L.teams[static_cast<size_t>(T)];
		const bool bMe = T == 0;
		const int32 Dec = X.wins + X.losses;
		const int32 Diff = X.runsFor - X.runsAgainst;
		const double TS = bMe ? Score : X.score;
		Table->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMe ? Hex(KbuYellow, 0.42f) : K % 2 ? Hex(0xEEF1F4) : Hex(0xF8F9FB)).Padding(FMargin(14, 0))[SNew(SBox).HeightOverride(56)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(44)[Text(FString::Printf(TEXT("%d"), K + 1), 21, KbuInk, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(40).HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, KbuToFString(X.org)), 38)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubLeagueName(L, Mine, T), 19, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%.1f"), TS), 76, Hex(ClubScoreColor(TS)), true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.wins + X.losses + X.ties), 56, KbuDim, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.wins), 46, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.losses), 46, KbuInk, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%d"), X.ties), 46, KbuDim, false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(Dec > 0 ? FString::Printf(TEXT("%.3f"), static_cast<double>(X.wins) / Dec) : FString(TEXT("-")), 80, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Col(FString::Printf(TEXT("%+d"), Diff), 70, Diff > 0 ? Hex(0x2E8B57) : Diff < 0 ? Hex(ClubFitColor[2]) : KbuDim, false)]]]];
		if (K == kbu::cards::kLeaguePlayoffTeams - 1) // 포스트시즌 선
		{
			Table->AddSlot().AutoHeight().Padding(0, 3)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0)[Text(TEXT("포스트시즌"), 13, Hex(0x8A6100), true)]];
		}
	}

	// 오른쪽: 다음 경기 또는 최종 결과
	TSharedRef<SVerticalBox> SidePanel = SNew(SVerticalBox);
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
			const int32 MyWins = S.high == 0 ? S.highWins : S.lowWins;
			const int32 TheirWins = S.high == 0 ? S.lowWins : S.highWins;
			Series = FString::Printf(TEXT("시리즈 %d승 %d패 · %d승 먼저"), MyWins, TheirWins, S.need);
		}
		SidePanel->AddSlot().AutoHeight()[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(ClubTeamColor(KbuToFString(O.org)))).Padding(FMargin(24, 0))[SNew(SBox).HeightOverride(118)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(8, 6))[Badge(ClubMarkOf(Data, KbuToFString(O.org)), 66)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(20, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("다음 경기 · ") + ClubLeagueTitle(L, *M), 16, Hex(0xE3E8EE), true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s  %s"), M->home == 0 ? TEXT("vs") : TEXT("@"), *ClubLeagueName(L, Mine, Opp)), 28, FLinearColor::White, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s · %d이닝 · 상대 팀 점수 %.1f"), M->home == 0 ? TEXT("우리 홈") : TEXT("원정"), L.innings, O.score), 15, Hex(0xE3E8EE))]]]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 16, 24, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("내 선발"), 14, KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(MyStarter, 22, KbuInk, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("상대 선발"), 14, KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(OppStarter, 22, KbuInk, true)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 10, 24, 0)[Text(Tired.IsEmpty() ? FString(TEXT("쉬는 불펜 없음")) : TEXT("쉬는 불펜: ") + Tired, 15, Tired.IsEmpty() ? KbuDim : Hex(0x8A6100), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, Series.IsEmpty() ? 0 : 6, 24, 0)[Series.IsEmpty() ? SNullWidget::NullWidget : Text(Series, 17, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 16, 24, 22)[Button(TEXT("경기 준비"), TEXT("라인업 확인 · 경기 방식 고르기"), TEXT("club_league_next"), [this] { ClubPickGame(2, FString(), 0); }, true, 440)], Hex(0xF7F8FA), FMargin(0))];
	}
	else if (L.finished)
	{
		const auto P = kbu::cards::LeaguePrize(L.length, L.place);
		const FString PlaceKo = L.place == 1 ? FString(TEXT("우승")) : L.place == 2 ? FString(TEXT("준우승")) : FString::Printf(TEXT("%d위"), L.place);
		SidePanel->AddSlot().AutoHeight()[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(L.place == 1 ? Hex(KbuYellow) : Hex(0xE3E8ED)).Padding(FMargin(26, 14))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("리그 최종 순위"), 15, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(PlaceKo, 54, KbuInk, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(30, 0, 0, 0)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[ClubPackArt(KbuToFString(P.pack), 80)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("받은 보상"), 14, Hex(0x2E8B57), true)]
						+ SVerticalBox::Slot().AutoHeight()[Text(PrizeLine(P), 21, KbuInk, true)]]]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(26, 14, 26, 16)[Button(TEXT("새 리그 만들기"), FString(), TEXT("club_league_new"), [this]
				{
					ClubRun().Mine->league = kbu::cards::League{};
					ClubKeep();
					bAnew = true;
					Session->Touch();
				}, true, 440)], Hex(0xF7F8FA), FMargin(0))];
	}

	// 포스트시즌 대진 또는 지난 라운드 결과
	TSharedRef<SVerticalBox> Below = SNew(SVerticalBox);
	auto RankOf = [&L](int32 T) { return static_cast<int32>(std::find(L.standing.begin(), L.standing.end(), T) - L.standing.begin()) + 1; };
	if (L.phase >= 1)
	{
		Below->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("포스트시즌"), 20, KbuInk, true)];
		for (int32 I = 0; I < static_cast<int32>(L.series.size()); ++I)
		{
			const kbu::cards::LeagueSeries& S = L.series[static_cast<size_t>(I)];
			auto Side_ = [&](int32 T, int32 W, bool bWin) -> TSharedRef<SWidget>
			{
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(44)[Text(FString::Printf(TEXT("%d위"), RankOf(T)), 14, KbuDim, true)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Badge(ClubMarkOf(Data, KbuToFString(L.teams[static_cast<size_t>(T)].org)), 28)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubLeagueName(L, Mine, T), 17, T == 0 ? Hex(0x2B6CB0) : KbuInk, bWin || T == 0)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d"), W), 24, bWin ? KbuInk : KbuDim, true)];
			};
			const bool bDone = S.Done();
			Below->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF2F4F7)).Padding(FMargin(16, 6))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(FString::Printf(TEXT("%s · %d승 먼저%s"), I < 2 ? TEXT("준결승") : TEXT("결승"), S.need, bDone ? TEXT(" · 끝") : TEXT("")), 13, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Side_(S.high, S.highWins, bDone && S.Winner() == S.high)]
				+ SVerticalBox::Slot().AutoHeight()[Side_(S.low, S.lowWins, bDone && S.Winner() == S.low)]]];
		}
	}
	else if (L.round > 0)
	{
		Below->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(FString::Printf(TEXT("%d라운드 결과"), L.round), 20, KbuInk, true)];
		for (const kbu::cards::LeagueGame& G : L.schedule)
		{
			if (G.round != L.round - 1 || !G.played)
			{
				continue;
			}
			const bool bMine = G.away == 0 || G.home == 0;
			Below->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bMine ? Hex(KbuYellow, 0.3f) : Hex(0xF2F4F7)).Padding(FMargin(14, 0))[SNew(SBox).HeightOverride(40)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubLeagueName(L, Mine, G.away), 16, KbuInk, G.awayRuns > G.homeRuns)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[Text(FString::Printf(TEXT("%d : %d"), G.awayRuns, G.homeRuns), 18, KbuInk, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Right)[Cut(ClubLeagueName(L, Mine, G.home), 16, KbuInk, G.homeRuns > G.awayRuns)]]]];
		}
	}
	if (L.active)
	{
		Below->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 12, 0, 0)[Button(bClubLeagueQuit ? TEXT("한 번 더: 리그 그만두기") : TEXT("리그 그만두기"), bClubLeagueQuit ? TEXT("보상 없이 끝납니다") : FString(), TEXT("club_league_quit"), [this]
			{
				if (!bClubLeagueQuit)
				{
					bClubLeagueQuit = true;
				}
				else
				{
					kbu::cards::QuitLeague(*ClubRun().Mine);
					ClubKeep();
					bClubLeagueQuit = false;
					bAnew = true;
				}
				Session->Touch();
			}, false, 240)];
	}

	const FString Sub = L.finished ? FString::Printf(TEXT("%d경기 · %d이닝 · 끝"), L.length, L.innings)
		: L.phase == 0 ? FString::Printf(TEXT("%d경기 · %d이닝 · 정규시즌 %d / %d라운드"), L.length, L.innings, FMath::Min(L.round + 1, L.length), L.length)
		: FString::Printf(TEXT("%d경기 · %d이닝 · 포스트시즌 %s"), L.length, L.innings, L.phase == 1 ? TEXT("준결승") : TEXT("결승"));
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Head(Sub)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.25f)[SNew(SScrollBox) + SScrollBox::Slot()[Table]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SNew(SScrollBox)
				+ SScrollBox::Slot()[SidePanel]
				+ SScrollBox::Slot().Padding(0, 18, 0, 0)[Below]]]);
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
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubLeague="), Len) || (Len != 7 && Len != 18))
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
