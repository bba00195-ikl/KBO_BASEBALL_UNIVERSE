// 다이아몬드 클럽 홈 (시안 01_홈): 왼쪽 큰 제목과 숫자 셋, 오른쪽 보상, 아래 새로 열림 네 칸.
// 작은 탭(추천·리그·도전 길·빠른 도전·이벤트)이 가운데 소개를 바꾼다.
// KbuUi.cpp 끝에서 포함한다 (ClubPackKo 같은 상점 도움 함수 뒤)

namespace
{
// 홈 소개 하나
struct FClubFeature
{
	int32 Mode = 0; // 1 리그, 2 도전 길, 3 빠른 도전, 4 이벤트
	FString Title;
	FString Facts;
	FString Desc;
	TArray<TPair<FString, FString>> Stats;
	FString Go;           // 큰 단추 (비면 단추 없음)
	TFunction<void()> Run;
	FString Head;         // 오른쪽 위
	FString Sub;
	FString Pack;         // 오른쪽 그림 팩 (비면 Picture)
	FString Picture_;
	FString Prize;
	TArray<FString> Chips; // 첫 칸이 노란 칸
	FString Under;
	FString UnderValue;
};

FString ClubPrizeLine(const kbu::cards::GameReward& G)
{
	FString S;
	if (!G.pack.empty())
	{
		S = ClubPackKo(KbuToFString(G.pack)) + (G.packCount > 1 ? FString::Printf(TEXT(" %d개"), G.packCount) : FString(TEXT(" 1개")));
	}
	if (G.coins > 0)
	{
		S += (S.IsEmpty() ? TEXT("") : TEXT(" · ")) + FString::Printf(TEXT("코인 %s"), *FText::AsNumber(G.coins).ToString());
	}
	if (G.xp > 0)
	{
		S += (S.IsEmpty() ? TEXT("") : TEXT(" · ")) + FString::Printf(TEXT("XP %s"), *FText::AsNumber(G.xp).ToString());
	}
	return S;
}
} // namespace

TSharedRef<SWidget> SKbuUi::ClubHome()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	const kbu::cards::League& Lg = Mine.league;
	
	// 도전 길: 시작 구단부터 아직 다 못 이긴 첫 구단
	FString PathOrg = KbuToFString(Mine.startTeam);
	{
		auto DoneOf = [&Mine](const FString& Org) { const auto It = Mine.cleared.find(KbuToUtf8(Org)); return It == Mine.cleared.end() ? 0 : It->second; };
		if (PathOrg.IsEmpty() || DoneOf(PathOrg) >= kbu::cards::kChallengeStages)
		{
			for (const TCHAR* Org : ClubTeamIds)
			{
				if (DoneOf(Org) < kbu::cards::kChallengeStages)
				{
					PathOrg = Org;
					break;
				}
			}
		}
	}
	const auto PathIt = Mine.cleared.find(KbuToUtf8(PathOrg));
	const int32 PathDone = PathIt == Mine.cleared.end() ? 0 : PathIt->second;
	const int32 PathNext = kbu::cards::NextStage(Mine, KbuToUtf8(PathOrg));

	auto LeagueStatus = [&Lg]() -> FString
	{
		if (Lg.active && Lg.phase == 0)
		{
			const std::vector<int> St = kbu::cards::LeagueStanding(Lg);
			const int32 Rank = static_cast<int32>(std::find(St.begin(), St.end(), 0) - St.begin()) + 1;
			return FString::Printf(TEXT("%d / %d라운드 · %d위"), FMath::Min(Lg.round + 1, Lg.length), Lg.length, Rank);
		}
		if (Lg.active)
		{
			return FString(TEXT("포스트시즌 ")) + ClubStageName(Lg.phase - 1);
		}
		return Lg.finished ? (Lg.place == 1 ? FString(TEXT("지난 리그 우승")) : FString::Printf(TEXT("지난 리그 %d위"), Lg.place)) : FString(TEXT("새 리그 열기"));
	};

	auto MakeLeague = [&]() -> FClubFeature
	{
		FClubFeature F;
		F.Mode = 1;
		F.Title = TEXT("다이아몬드 클럽 리그");
		const int32 Len = Lg.active || Lg.finished ? Lg.length : 7;
		F.Facts = Lg.active ? FString::Printf(TEXT("%d경기 · %d이닝 · 상위 5팀 포스트시즌"), Lg.length, Lg.innings) : FString(TEXT("7·18경기 · 3·9이닝 · 상위 5팀 포스트시즌"));
		F.Desc = TEXT("나와 AI 9팀이 겨룹니다. 순위에 따라 리그가 끝나면 팩과 XP를 받습니다.");
		if (Lg.active && Lg.phase == 0)
		{
			const std::vector<int> St = kbu::cards::LeagueStanding(Lg);
			const int32 Rank = static_cast<int32>(std::find(St.begin(), St.end(), 0) - St.begin()) + 1;
			F.Stats.Add({TEXT("진행"), FString::Printf(TEXT("%d / %d라운드"), FMath::Min(Lg.round + 1, Lg.length), Lg.length)});
			F.Stats.Add({TEXT("지금 순위"), FString::Printf(TEXT("%d위 · %d승 %d패"), Rank, Lg.teams[0].wins, Lg.teams[0].losses)});
		}
		else if (Lg.active)
		{
			F.Stats.Add({TEXT("진행"), ClubStageName(Lg.phase - 1)});
			F.Stats.Add({TEXT("정규시즌"), FString::Printf(TEXT("%d승 %d패"), Lg.teams[0].wins, Lg.teams[0].losses)});
		}
		else
		{
			F.Stats.Add({TEXT("팀"), TEXT("나 + AI 9팀")});
			F.Stats.Add({TEXT("경기"), TEXT("7 · 18경기")});
		}
		if (const auto M = Lg.active ? kbu::cards::NextLeagueMatch(Lg) : std::nullopt)
		{
			const kbu::cards::LeagueTeam& T = Lg.teams[static_cast<size_t>(M->home == 0 ? M->away : M->home)];
			F.Stats.Add({TEXT("다음 상대"), FString::Printf(TEXT("%s %.1f"), *KbuToFString(T.nameKo), T.score)});
			F.Go = TEXT("다음 리그 경기");
			F.Run = [this] { ClubPickGame(2, FString(), 0); };
		}
		else
		{
			F.Stats.Add({TEXT("우승 보상"), ClubPackKo(KbuToFString(kbu::cards::LeaguePrize(7, 1).pack))});
			F.Go = TEXT("새 리그 열기");
			F.Run = [this] { ClubGoSub(1); };
		}
		const kbu::cards::GameReward Win = kbu::cards::LeaguePrize(Len, 1);
		F.Head = TEXT("우승 보상");
		F.Sub = FString::Printf(TEXT("다이아몬드 클럽 리그 · %d경기"), Len);
		F.Pack = KbuToFString(Win.pack);
		F.Prize = ClubPrizeLine(Win);
		auto Short = [Len](int32 Place) { const kbu::cards::GameReward G = kbu::cards::LeaguePrize(Len, Place); return G.pack.empty() ? FString::Printf(TEXT("XP %s"), *FText::AsNumber(G.xp).ToString()) : ClubPackKo(KbuToFString(G.pack)) + (G.packCount > 1 ? FString::Printf(TEXT(" %d"), G.packCount) : FString()); };
		F.Chips = {TEXT("우승"), TEXT("준우승 ") + Short(2), TEXT("3~5위 ") + Short(3), TEXT("6위 이하 ") + Short(6)};
		const kbu::cards::GameReward Game = kbu::cards::RewardFor(Lg.active && Lg.innings < 9 ? kbu::cards::GameKind::Quick : kbu::cards::GameKind::League, true, false, false, 0);
		F.Under = TEXT("경기 보상 (이기면)");
		F.UnderValue = ClubPrizeLine(Game);
		return F;
	};
	auto MakePath = [&]() -> FClubFeature
	{
		FClubFeature F;
		F.Mode = 2;
		const FString Team = ClubTeamName(PathOrg);
		F.Title = FString::Printf(TEXT("%s 도전 길"), *Team);
		F.Facts = TEXT("구단마다 10단계 · 9이닝 · 단계마다 강해지는 상대");
		F.Desc = FString::Printf(TEXT("상대는 %s 카드를 먼저 쓰는 AI 팀입니다. 단계를 처음 이기면 팩을 받습니다."), *Team);
		const double T = kbu::cards::ChallengeTarget(PathNext);
		F.Stats.Add({TEXT("진행"), FString::Printf(TEXT("%d / 10단계"), PathDone)});
		F.Stats.Add({TEXT("다음 단계"), PathDone >= kbu::cards::kChallengeStages ? FString(TEXT("모두 이김")) : FString::Printf(TEXT("%d단계"), PathNext)});
		F.Stats.Add({TEXT("상대 팀 점수"), FString::Printf(TEXT("%.0f"), T)});
		F.Go = TEXT("도전 길 경기");
		const FString Org = PathOrg;
		const int32 Next = PathNext;
		F.Run = [this, Org, Next] { ClubPickGame(1, Org, Next); };
		const kbu::cards::GameReward First = kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, true, false, PathNext > PathDone, PathNext);
		F.Head = TEXT("다음 단계 보상");
		F.Sub = FString::Printf(TEXT("%s 도전 길 · %d단계 첫 승리"), *Team, PathNext);
		F.Pack = KbuToFString(First.pack);
		F.Picture_ = TEXT("new_jamsil_night.jpg");
		F.Prize = ClubPrizeLine(First);
		F.Under = TEXT("다시 이기면");
		F.UnderValue = ClubPrizeLine(kbu::cards::RewardFor(kbu::cards::GameKind::Challenge, true, false, false, PathNext));
		return F;
	};
	auto MakeQuick = [&]() -> FClubFeature
	{
		FClubFeature F;
		F.Mode = 3;
		F.Title = TEXT("빠른 도전");
		F.Facts = TEXT("3이닝 · 내 팀 점수에 맞춘 상대");
		F.Desc = TEXT("짧게 한 판 합니다. 상대 구단은 경기마다 바뀝니다.");
		F.Stats.Add({TEXT("상대 팀 점수"), FString::Printf(TEXT("%.0f"), FMath::RoundToDouble(Score))});
		F.Stats.Add({TEXT("경기"), TEXT("3이닝")});
		F.Stats.Add({TEXT("지금까지"), FString::Printf(TEXT("%d경기 %d승"), Mine.games, Mine.wins)});
		F.Go = TEXT("빠른 도전 시작");
		F.Run = [this] { ClubPickGame(0, FString(), 0); };
		const kbu::cards::GameReward Win = kbu::cards::RewardFor(kbu::cards::GameKind::Quick, true, false, false, 0);
		F.Head = TEXT("이기면");
		F.Sub = TEXT("빠른 도전 · 3이닝");
		F.Pack = KbuToFString(Win.pack);
		F.Picture_ = TEXT("new_jamsil_day.jpg");
		F.Prize = ClubPrizeLine(Win);
		F.Under = TEXT("지면");
		F.UnderValue = ClubPrizeLine(kbu::cards::RewardFor(kbu::cards::GameKind::Quick, false, false, false, 0));
		return F;
	};
	auto MakeEvent = [&]() -> FClubFeature
	{
		FClubFeature F;
		F.Mode = 4;
		F.Title = TEXT("이벤트");
		F.Facts = FString::Printf(TEXT("조건 경기 %d개 · 3이닝 · 한 판에 2패면 처음부터"), static_cast<int32>(kbu::cards::Events().size()));
		F.Desc = TEXT("조건에 맞는 카드로만 겨룹니다. 연승할수록 상대가 강해지고, 한 판에서 1·3·5·8·12승에 처음 닿으면 팩과 코인을 받습니다.");
		int32 Best = 0;
		int32 Done = 0;
		for (const kbu::cards::EventDef& E : kbu::cards::Events())
		{
			const int32 W = kbu::cards::EventBest(Mine, E);
			Best = FMath::Max(Best, W);
			Done += W >= kbu::cards::kEventGoal ? 1 : 0;
		}
		F.Stats.Add({TEXT("최고 기록"), FString::Printf(TEXT("%d / %d승"), FMath::Min(Best, kbu::cards::kEventGoal), kbu::cards::kEventGoal)});
		F.Stats.Add({TEXT("모두 받은 이벤트"), FString::Printf(TEXT("%d개"), Done)});
		F.Go = TEXT("이벤트 목록");
		F.Run = [this] { ClubGoBig(1); ClubGoSub(4); };
		const kbu::cards::EventStep& Last = kbu::cards::EventSteps().back();
		F.Head = FString::Printf(TEXT("%d승 보상"), Last.wins);
		F.Sub = TEXT("이벤트마다 한 번");
		F.Pack = KbuToFString(Last.reward.pack);
		F.Prize = ClubPrizeLine(Last.reward);
		for (const kbu::cards::EventStep& S : kbu::cards::EventSteps())
		{
			F.Chips.Add(FString::Printf(TEXT("%d승"), S.wins));
		}
		const kbu::cards::GameReward Game = kbu::cards::RewardFor(kbu::cards::GameKind::Event, true, false, false, 0);
		F.Under = TEXT("경기 보상 (이기면, 첫 승)");
		F.UnderValue = ClubPrizeLine(Game);
		return F;
	};
	ClubHomeTab = FMath::Clamp(ClubHomeTab, 0, 4);
	const FClubFeature F = ClubHomeTab == 1 ? MakeLeague() : ClubHomeTab == 2 ? MakePath() : ClubHomeTab == 3 ? MakeQuick() : ClubHomeTab == 4 ? MakeEvent()
		: Lg.active ? MakeLeague() : MakePath();

	// 왼쪽
	TSharedRef<SHorizontalBox> Stats = SNew(SHorizontalBox);
	for (const auto& [Label, Value] : F.Stats)
	{
		Stats->AddSlot().AutoWidth().Padding(0, 0, 64, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Label, 17, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Value, 28, KbuInk, true)]];
	}
	TSharedRef<SWidget> Go = F.Go.IsEmpty() ? SNullWidget::NullWidget : ClubDeed(F.Go, F.Run, TEXT("club_home_go"), true, true, FString(), 72.0f);
	const auto Issues = kbu::cards::CheckLineup(*R.Cat, Mine);
	const TSharedRef<SWidget> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[SNew(SBox).WidthOverride(640).HAlign(HAlign_Left)[Wrap(F.Title, 76, KbuInk, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(6).HeightOverride(30)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(F.Facts, 21, KbuInk, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[SNew(SBox).WidthOverride(760).HAlign(HAlign_Left)[Wrap(F.Desc, 22, Hex(0x3A4656))]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 36, 0, 0)[Stats]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 34, 0, 0).HAlign(HAlign_Left)[Go]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Issues.empty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Text(FString::Printf(TEXT("편성 문제 %d개 · 내 팀에서 고치세요"), static_cast<int32>(Issues.size())), 17, Hex(ClubFitColor[2]), true))];

	// 오른쪽: 보상
	TSharedRef<SWidget> Art_ = !F.Pack.IsEmpty() ? ClubPackArt(F.Pack, 200)
		: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(400).HeightOverride(200).Clipping(EWidgetClipping::ClipToBounds)[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Picture(F.Picture_.IsEmpty() ? FString(TEXT("new_jamsil_day.jpg")) : F.Picture_))]]);
	TSharedRef<SHorizontalBox> Chips = SNew(SHorizontalBox);
	for (int32 I = 0; I < F.Chips.Num(); ++I)
	{
		Chips->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(I == 0 ? Hex(KbuYellow) : Hex(0xE3E8EE)).Padding(FMargin(14, 6))[Text(F.Chips[I], 15, I == 0 ? KbuInk : Hex(0x3A4656), true)]];
	}
	TSharedRef<SVerticalBox> Inside = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 34, 0, 0)[Text(F.Head, 34, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Text(F.Sub, 18, Hex(0x5B6878))]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 24, 0, 0)[Art_]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 24, 0, 0)[Text(F.Prize.IsEmpty() ? FString(TEXT("곧 열림")) : F.Prize, 23, KbuInk, true)];
	if (!F.Chips.IsEmpty())
	{
		Inside->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 18, 0, 0)[Chips];
	}
	if (!F.Under.IsEmpty())
	{
		Inside->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 22, 0, 0)[Text(F.Under, 18, Hex(0x5B6878), true)];
		Inside->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 26)[Text(F.UnderValue, 26, KbuInk, true)];
	}
	else
	{
		Inside->AddSlot().AutoHeight().Padding(0, 0, 0, 30);
	}
	const TSharedRef<SWidget> Right = SNew(SBox).WidthOverride(600)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.96f)).Padding(FMargin(20, 0))[Inside]]];

	// 아래: 새로 열림 네 칸
	auto Tile = [](const FString& Name, const FString& Sub, TSharedRef<SWidget> Art, TFunction<void()> Run, const FString& Key, bool bSoon) -> TSharedRef<SWidget> { return ClubTile(Name, Sub, Art, Run, Key, bSoon, 164.0f); };
	auto CardArt = [this](const FString& Org, bool bMine) { return ClubBestArt(Org, bMine); };
	TSharedRef<SHorizontalBox> Tiles = SNew(SHorizontalBox);
	const FString PathTeam = ClubTeamName(PathOrg);
	Tiles->AddSlot().FillWidth(1.0f).Padding(0, 0, 12, 0)[Tile(TEXT("리그"), LeagueStatus(), SNew(SImage).Image(Picture(ClubHomeArt(Mine))), [this] { ClubGoSub(1); }, TEXT("club_home_t1"), false)];
	Tiles->AddSlot().FillWidth(1.0f).Padding(0, 0, 12, 0)[Tile(FString::Printf(TEXT("%s 도전 길"), *PathTeam), FString::Printf(TEXT("%d / 10단계 · 상대 %.0f"), PathDone, kbu::cards::ChallengeTarget(PathNext)), CardArt(PathOrg, false), [this] { ClubGoBig(1); ClubGoSub(2); }, TEXT("club_home_t2"), false)];
	Tiles->AddSlot().FillWidth(1.0f).Padding(0, 0, 12, 0)[Tile(TEXT("빠른 도전"), TEXT("내 팀 점수에 맞춘 3이닝"), CardArt(FString(), true), [this] { ClubPickGame(0, FString(), 0); }, TEXT("club_home_t3"), false)];
	Tiles->AddSlot().FillWidth(1.0f)[Tile(TEXT("이벤트"), TEXT("조건 경기 · 이길수록 강해지는 상대"), CardArt(FString(), false), [this] { ClubGoBig(1); ClubGoSub(4); }, TEXT("club_home_t4"), false)];

	int32 Packs = 0;
	for (const auto& [Id, N] : Mine.packs)
	{
		Packs += N;
	}
	const kbu::cards::Season* Season = ClubSeason();
	const int32 Ready = Season ? kbu::cards::ReadyCount(Mine, *Season) : 0;
	ClubFoot = FString::Printf(TEXT("내 팀 %.1f   ·   받을 보상 %d   ·   팩 %d"), Score, Ready, Packs);
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Left]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 10, 0, 0)[Right]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("새로 열림"), 20, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Tiles],
		{{EKbuPad::Y, TEXT("순위표")}, {EKbuPad::Menu, TEXT("설정")}});
}
