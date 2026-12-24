// 다이아몬드 클럽 이벤트 목록 (docs/31 §7, core club_event.hpp): 위 왼쪽 조건 이벤트 다섯, 오른쪽 고른 이벤트 소개,
// 아래 구단 대항전 10구단. 이길수록 상대가 세지고 1·3·5·8·12승마다 보상 (더쇼 이벤트처럼).
// KbuUi.cpp 끝에서 포함한다 (ClubRewardLine 같은 경기 도움 함수 뒤)


TSharedRef<SWidget> SKbuUi::ClubEvents()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const auto Data = Session->Data();
	const FLinearColor Dim = Hex(0x5B6878);

	// 단계 막대: 12칸, 보상 단계는 진하게
	auto Pips = [](int32 Wins, float Tall) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		for (int32 S = 1; S <= kbu::cards::kEventGoal; ++S)
		{
			const bool bStep = std::any_of(kbu::cards::EventSteps().begin(), kbu::cards::EventSteps().end(), [S](const kbu::cards::EventStep& E) { return E.wins == S; });
			Bar->AddSlot().FillWidth(1.0f).Padding(0, 0, S < kbu::cards::kEventGoal ? 3 : 0, 0)[SNew(SBox).HeightOverride(bStep ? Tall + 4 : Tall).VAlign(VAlign_Bottom)[SNew(SImage).Image(White()).ColorAndOpacity(S <= Wins ? Hex(KbuYellow) : bStep ? Hex(0xBCC6D0) : Hex(0xD5DCE3))]];
		}
		return Bar;
	};

	// 오른쪽 소개: 조건, 진행, 다음 상대, 승리 단계 보상
	auto Detail = [this, &Mine, Dim, Pips](const kbu::cards::EventDef* E, const FString& Org) -> TSharedRef<SWidget>
	{
		FClubRun& Run = ClubRun();
		const int32 Wins = kbu::cards::EventWins(Mine, *E);
		const int32 Lost = kbu::cards::EventLosses(Mine, *E);
		const int32 Best = kbu::cards::EventBest(Mine, *E);
		const kbu::cards::EventLineup L = kbu::cards::MakeEventLineup(*Run.Cat, Mine, *E, KbuToUtf8(Org));
		const FString Title = E->kind == kbu::cards::EventRule::PickTeam ? FString::Printf(TEXT("%s · %s"), *KbuToFString(E->nameKo), *ClubTeamName(Org)) : KbuToFString(E->nameKo);
		const FString Rule = E->kind == kbu::cards::EventRule::PickTeam ? FString::Printf(TEXT("%s 카드만"), *ClubTeamName(Org))
			: E->kind == kbu::cards::EventRule::StartTeam ? FString::Printf(TEXT("시작한 구단(%s) 카드만"), *ClubTeamName(Org)) : KbuToFString(E->rule);
		TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
		for (const kbu::cards::EventStep& S : kbu::cards::EventSteps())
		{
			const bool bGot = Best >= S.wins;
			Steps->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bGot ? Hex(KbuYellow, 0.30f) : Hex(0xECEFF3)).Padding(FMargin(14, 0))[SNew(SBox).HeightOverride(42)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(70)[Text(FString::Printf(TEXT("%d승"), S.wins), 20, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[S.reward.pack.empty() ? SNullWidget::NullWidget : ClubPackArt(KbuToFString(S.reward.pack), 36)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(ClubStepLine(S.reward), 18, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bGot ? TEXT("받음") : TEXT(""), 15, Hex(0x8A6100), true)]]]];
		}
		const FString Me = L.ok ? FString::Printf(TEXT("%.1f"), L.score) : FString(TEXT("카드 모자람"));
		const FString Opp = L.ok ? FString::Printf(TEXT("%.0f"), kbu::cards::EventTarget(L.score, Wins)) : FString(TEXT("-"));
		FString Note;
		if (!L.ok)
		{
			TArray<FString> Lack;
			for (const std::string& M : L.missing)
			{
				Lack.Add(KbuToFString(M));
			}
			Note = FString::Printf(TEXT("조건에 맞는 카드가 모자랍니다: %s 더 필요"), *FString::Join(Lack, TEXT(", ")));
		}
		else
		{
			Note = Best >= kbu::cards::kEventGoal ? FString(TEXT("보상을 모두 받았습니다 · 계속하면 경기 보상만 받습니다"))
				: FString::Printf(TEXT("%d번 지면 처음부터 · 이길수록 상대가 강해지고, 경기 보상도 커집니다"), kbu::cards::kEventLosses);
		}
		return SNew(SBox)[ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("이벤트 · 3이닝"), 15, Dim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Title, 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(Rule, 18, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 40, 0)[ClubStat(TEXT("이번 판"), FString::Printf(TEXT("%d승 %d패"), Wins, Lost))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 40, 0)[ClubStat(TEXT("최고"), FString::Printf(TEXT("%d승"), Best))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 40, 0)[ClubStat(TEXT("내 편성"), Me)]
				+ SHorizontalBox::Slot().AutoWidth()[ClubStat(TEXT("다음 상대"), Opp)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Pips(Wins, 10)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 8)[Text(TEXT("승리 단계 보상"), 15, Dim, true)]
			+ SVerticalBox::Slot().AutoHeight()[Steps]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(Note, 16, L.ok ? Dim : Hex(ClubFitColor[2]), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Cap(EKbuPad::Ok)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(L.ok ? TEXT("경기 준비") : TEXT("내 카드 보기"), 19, KbuInk, true)]], FMargin(34, 24), true)];
	};

	// 고르면 경기 준비로, 카드가 모자라면 알림
	auto Go = [this](const FString& Id, const FString& Org) { return TFunction<void()>([this, Id, Org] { ClubEventId = Id; ClubPickGame(3, Org, 0); }); };
	auto Cell = [](TSharedRef<SWidget> Inside, TFunction<void()> Run, const FString& Key, bool bStart, TFunction<TSharedRef<SWidget>()> Look, float Side = 22.0f) -> TSharedRef<SWidget>
	{
		const TSharedRef<SBorder> Body = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.96f)).Padding(FMargin(Side, 10))[Inside];
		const TWeakPtr<SWidget> Self = Body;
		Body->SetCursor(EMouseCursor::Hand);
		Body->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Body, Run, Key, bStart);
		Body->GetMetaData<FKbuPick>()->Look = MoveTemp(Look);
		return SNew(SBorder).BorderImage(White()).Padding(3).BorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }))[Body];
	};

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	bool bFirst = true;
	for (const kbu::cards::EventDef& E : kbu::cards::Events())
	{
		if (E.kind == kbu::cards::EventRule::PickTeam)
		{
			continue;
		}
		const FString Id = KbuToFString(E.id);
		const FString Org = KbuToFString(kbu::cards::EventOrg(E, Mine, ""));
		const int32 Wins = kbu::cards::EventWins(Mine, E);
		const int32 Lost = kbu::cards::EventLosses(Mine, E);
		const kbu::cards::EventStep* Next = ClubNextStep(kbu::cards::EventBest(Mine, E));
		const kbu::cards::EventLineup L = kbu::cards::MakeEventLineup(*R.Cat, Mine, E, KbuToUtf8(Org));
		const FString Rule = E.kind == kbu::cards::EventRule::StartTeam ? FString::Printf(TEXT("%s 카드만"), *ClubTeamName(Org)) : KbuToFString(E.rule);
		const TSharedRef<SWidget> Inside = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(E.nameKo), 24, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(Rule + (L.ok ? FString() : FString(TEXT(" · 카드 모자람"))), 16, L.ok ? Dim : Hex(ClubFitColor[2]), true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[SNew(SBox).WidthOverride(380)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cut(Next ? FString::Printf(TEXT("%d승 · %s"), Next->wins, *ClubStepLine(Next->reward)) : FString(TEXT("모든 보상 받음")), 15, Dim, true)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)[Text(Lost > 0 ? FString::Printf(TEXT("%d승 %d패"), Wins, Lost) : FString::Printf(TEXT("%d승"), Wins), 18, Lost > 0 ? Hex(ClubFitColor[2]) : KbuInk, true)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Pips(Wins, 8)]]];
		const kbu::cards::EventDef* EP = &E;
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Cell(Inside, Go(Id, Org), TEXT("club_event_") + Id, bFirst, [Detail, EP, Org] { return Detail(EP, Org); })];
		bFirst = false;
	}

	// 아래: 구단 대항전 (10구단 중 하나를 골라 그 구단 카드만)
	const kbu::cards::EventDef* Versus = kbu::cards::FindEvent("team_vs");
	TSharedRef<SHorizontalBox> Teams = SNew(SHorizontalBox);
	if (Versus)
	{
		const int32 Wins = kbu::cards::EventWins(Mine, *Versus);
		const int32 Lost = kbu::cards::EventLosses(Mine, *Versus);
		for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
		{
			const FString Org = ClubTeamIds[I];
			const kbu::cards::EventLineup L = kbu::cards::MakeEventLineup(*R.Cat, Mine, *Versus, KbuToUtf8(Org));
			const TSharedRef<SWidget> Inside = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(6)[Badge(ClubMarkOf(Data, Org), 40)]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)[Text(ClubTeamKo[I], 18, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)[Text(L.ok ? FString::Printf(TEXT("%.1f"), L.score) : FString(TEXT("부족")), 14, L.ok ? Dim : Hex(ClubFitColor[2]), true)];
			Teams->AddSlot().FillWidth(1.0f).Padding(0, 0, I + 1 < UE_ARRAY_COUNT(ClubTeamIds) ? 8 : 0, 0)[Cell(Inside, Go(TEXT("team_vs"), Org), TEXT("club_event_vs_") + Org, false, [Detail, Versus, Org] { return Detail(Versus, Org); }, 4.0f)];
		}
		const TSharedRef<SWidget> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(KbuToFString(Versus->nameKo), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(16, 0, 0, 3)[Text(TEXT("한 구단 카드로만 · 상대도 한 구단 카드 팀"), 16, Dim, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 0, 3)[Text(FString::Printf(TEXT("이번 판 %d승 %d패"), Wins, Lost), 18, KbuInk, true)];
		Teams = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f)[ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Head]
			+ SVerticalBox::Slot().AutoHeight()[Teams], FMargin(26, 18))];
	}

	Pane = 0.0f;
	ClubFoot = TEXT("한 판에 2패면 처음부터 · 1·3·5·8·12승 보상");
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[List]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Teams]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(36, 0, 0, 0)[SNew(SBox).WidthOverride(620)[SAssignNew(PeekBox, SBox).VAlign(VAlign_Top)]]]);
}

// 화면 확인용: -KbuClubEvent=<id> [-KbuClubEventOrg=kbo:team_lg 구단 대항전 구단] [-KbuClubEventPlay=n 자동 결과로 n경기, 판이 끝나면 거기서 멈춤, 끝나면 결과 화면]
void SKbuUi::ClubEventTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	FString Id;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubEvent="), Id))
	{
		return;
	}
	FString Org;
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubEventOrg="), Org);
	int32 Play = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuClubEventPlay="), Play);
	ClubEventId = Id;
	ClubPage = 13;
	for (int32 I = 0; I < Play; ++I)
	{
		ClubEventId = Id;
		ClubPickGame(3, Org, 0);
		if (ClubPage != 6)
		{
			break;
		}
		ClubPlay(2);
		Session->LeaveMatch();
		if (ClubOutcome && ClubOutcome->bEventOver) // 판이 끝나면 그 결과 화면에서 멈춘다
		{
			break;
		}
	}
}
