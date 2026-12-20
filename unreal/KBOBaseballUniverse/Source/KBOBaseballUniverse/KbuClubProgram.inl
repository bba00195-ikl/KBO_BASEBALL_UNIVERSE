// 다이아몬드 클럽 5차례: 프로그램·컬렉션 (docs/34 §4.7·§4.8, docs/31 §7.1·§7.2·§17). KbuClubGame.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club_reward.hpp"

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

FString ClubSeriesKo(const std::string& Series)
{
	return Series == "original82" ? FString(TEXT("원년 1982")) : Series == "newuniform27" ? FString(TEXT("새 유니폼")) : Series == "captain" ? FString(TEXT("CAPTAIN"))
		: Series == "collection" ? FString(TEXT("컬렉션 보상")) : FString(TEXT("라이브"));
}
} // namespace

// 위쪽 탭 줄 (LB/RB 로 넘김)
static TSharedRef<SWidget> ClubTabRow(const TArray<FString>& Names, int32 Now)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(8, 3))[Text(TEXT("LB"), 13, FLinearColor::White, true)]];
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		const bool bOn = I == Now;
		Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bOn ? Hex(KbuYellow) : Hex(0xDDE2E8)).Padding(FMargin(22, 9))[Text(Names[I], 18, KbuInk, bOn)]];
	}
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(8, 3))[Text(TEXT("RB"), 13, FLinearColor::White, true)]];
	return Row;
}

// 점수 띠: 칸 표시가 있는 가로 막대
static TSharedRef<SWidget> ClubMeterBar(double Now, double Max, const TArray<int32>& Marks, uint32 Fill, float Tall = 16.0f)
{
	const float Rate = Max > 0 ? static_cast<float>(FMath::Clamp(Now / Max, 0.0, 1.0)) : 0.0f;
	TSharedRef<SOverlay> Bar = SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDDE2E8))]
		+ SOverlay::Slot()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(Rate, 0.0001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(Fill))]
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(1.0f - Rate, 0.0001f))];
	for (int32 M : Marks)
	{
		const float At = Max > 0 ? static_cast<float>(M / Max) : 0.0f;
		Bar->AddSlot()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(At, 0.0001f))
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xFFFFFF, 0.9f))]]
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(1.0f - At, 0.0001f))];
	}
	return SNew(SBox).HeightOverride(Tall)[Bar];
}

// 받은 카드 한 장을 팩 열기처럼 뒤집어 보여 준다 (docs/34 §4.7 "팩 열기와 같은 연출, 한 장")
void SKbuUi::ClubReveal(const std::string& CardId, int32 BackTo)
{
	const kbu::cards::Card* C = ClubRun().Cat->Find(CardId);
	FClubOpened& O = ClubOpened();
	O.Pack.Reset();
	O.Cards.clear();
	kbu::cards::PulledCard P;
	P.id = CardId;
	P.tier = C ? C->tier : kbu::cards::Tier::Base;
	P.fresh = true;
	O.Cards.push_back(P);
	O.RevealAt.Init(ClubNotYet, 1);
	O.Sold = -1;
	ClubBackTo = BackTo;
	ClubPage = 4;
	bAnew = true;
	Session->Touch();
}

// 보상 받기: 카드면 뒤집어 보여 주고, 팩·코인이면 알림 한 줄
void SKbuUi::ClubClaim(const FString& TrackId, int32 Step, const FString& Choice)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Season* Season = ClubSeason();
	const kbu::cards::Track* T = Season ? Season->FindTrack(KbuToUtf8(TrackId)) : nullptr;
	if (!T)
	{
		return;
	}
	auto Got = kbu::cards::ClaimStep(*R.Mine, *T, Step, KbuToUtf8(Choice));
	if (!Got)
	{
		Session->Message = kbu::cards::StepClaimed(*R.Mine, *T, Step) ? FString(TEXT("이미 받은 보상입니다")) : FString::Printf(TEXT("%s 까지 모으면 받을 수 있습니다"), *ClubNumber(T->steps[Step].need));
		Session->Touch();
		return;
	}
	kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	ClubKeep();
	if (!Got.Value().empty())
	{
		ClubReveal(Got.Value(), 8);
		return;
	}
	Session->Message = ClubPrizeKo(T->steps[Step].prize) + TEXT(" 받음");
	bAnew = true;
	Session->Touch();
}

void SKbuUi::ClubClaimTier(const FString& CollectionId, int32 Tier)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Season* Season = ClubSeason();
	const kbu::cards::Collection* C = Season ? Season->FindCollection(KbuToUtf8(CollectionId)) : nullptr;
	if (!C)
	{
		return;
	}
	auto Got = kbu::cards::ClaimTier(*R.Mine, *Season, *C, Tier);
	if (!Got)
	{
		Session->Message = kbu::cards::TierClaimed(*R.Mine, *C, Tier) ? FString(TEXT("이미 받은 보상입니다")) : FString::Printf(TEXT("%d / %d · 다 모으면 받을 수 있습니다"), kbu::cards::CollectionHave(*R.Mine, *Season, *C), C->tiers[Tier].need);
		Session->Touch();
		return;
	}
	kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	ClubKeep();
	ClubReveal(Got.Value(), 9);
}

// 보상 칸 하나: 왼쪽 필요 점수, 가운데 보상, 오른쪽 상태 (받음 / 받기 / 남은 양)
static TSharedRef<SWidget> ClubStepInside(const FString& Need, const FString& Name, const FString& Sub, int32 State, const FString& Left)
{
	// State: 0 아직, 1 받기, 2 받음
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[SNew(SBox).WidthOverride(150)[Text(Need, 17, State == 0 ? KbuDim : KbuInk, true)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Cut(Name, 21, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Sub, 14, KbuDim)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 16, 0)[State == 1
			? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2E8B57)).Padding(FMargin(14, 4))[Text(TEXT("받기"), 16, FLinearColor::White, true)])
			: StaticCastSharedRef<SWidget>(Text(State == 2 ? FString(TEXT("✓ 받음")) : Left, 15, State == 2 ? Hex(0x2E8B57) : KbuDim, true))];
}

// 오른쪽 자세히: 보상 카드 큰 그림 (카드가 아니면 팩 그림이나 코인)
TSharedRef<SWidget> SKbuUi::ClubPrizeLook(const kbu::cards::Prize& P, const FString& Head, const FString& Note, int32 State)
{
	TSharedRef<SWidget> Art_ = SNullWidget::NullWidget;
	FString Name = ClubPrizeKo(P);
	FString Sub;
	if (!P.card.empty())
	{
		const int32 Index = ClubIndexOf(P.card);
		Art_ = Index != INDEX_NONE ? ClubCard(Index, 470) : SNullWidget::NullWidget;
		if (const kbu::cards::Card* C = ClubRun().Cat->Find(P.card))
		{
			Name = KbuToFString(C->nameKo);
			Sub = FString::Printf(TEXT("%s %s · OVR %d · %s"), *ClubSeriesKo(C->series), ClubTierKo[static_cast<int32>(C->tier)], C->ovr, *ClubPosKo(KbuToFString(C->primaryPosition)));
		}
	}
	else if (!P.pack.empty())
	{
		Art_ = ClubPackArt(KbuToFString(P.pack), 330);
		if (const kbu::cards::PackKind* K = kbu::cards::FindPack(P.pack))
		{
			Sub = KbuToFString(K->note);
		}
	}
	else
	{
		Art_ = SNew(SBox).WidthOverride(260).HeightOverride(260).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(ClubNumber(P.coins), 64, KbuInk, true)];
		Sub = TEXT("코인");
	}
	return Card(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[Art_]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 6, 0, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Head, 16, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Cut(Name, 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Sub, 16, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0)[Wrap(Note, 17, KbuInk)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0)[State == 1
				? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(FMargin(20, 10))[Text(TEXT("Enter  받기"), 22, KbuInk, true)])
				: StaticCastSharedRef<SWidget>(Text(State == 2 ? TEXT("✓ 이미 받았습니다") : TEXT("아직 받을 수 없습니다"), 18, State == 2 ? Hex(0x2E8B57) : KbuDim, true))]], Hex(0xF7F8FA), FMargin(28, 26));
}

// 프로그램: 1회 XP 보상 길 / 시리즈 프로그램 / 구단 프로그램 (docs/34 §4.7)
TSharedRef<SWidget> SKbuUi::ClubPrograms()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Season* Season = ClubSeason();
	if (!Season)
	{
		return Full(Paper(Wrap(TEXT("시즌 보상표를 읽지 못했습니다: ") + R.Error, 18, KbuInk)));
	}
	const auto Data = Session->Data();
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	bool bFirst = true;
	auto Head = [](const FString& Name, const FString& Note)
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy, 0.94f)).Padding(FMargin(14, 6))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Text(Name, 17, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(14, 2, 0, 0)[Text(Note, 13, Hex(0xC9D3DD))]];
	};
	auto StepRows = [&](const kbu::cards::Track& T, bool bXp)
	{
		const int64 Pts = kbu::cards::TrackPoints(Mine, T);
		for (int32 S = 0; S < static_cast<int32>(T.steps.size()); ++S)
		{
			const kbu::cards::RewardStep& Step = T.steps[S];
			const int32 State = kbu::cards::StepClaimed(Mine, T, S) ? 2 : kbu::cards::StepReady(Mine, T, S) ? 1 : 0;
			const FString Need = bXp ? ClubNumber(Step.need) + TEXT(" XP") : FString::Printf(TEXT("%d점"), Step.need);
			const FString Left = bXp ? FString::Printf(TEXT("%s XP 남음"), *ClubNumber(Step.need - Pts)) : FString::Printf(TEXT("%d점 남음"), static_cast<int32>(Step.need - Pts));
			const FString TrackId = KbuToFString(T.id);
			if (!Step.choice.empty()) // 보스: 둘 중 하나
			{
				const bool bTaken = State == 2;
				for (const std::string& Pick : Step.choice)
				{
					kbu::cards::Prize P;
					P.card = Pick;
					const FString PickId = KbuToFString(Pick);
					const TSharedRef<SWidget> Inside = ClubStepInside(Need, TEXT("보스 · ") + ClubPrizeKo(P), TEXT("둘 중 하나만 고릅니다"), State, Left);
					List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(Inside, 66, 0, [this, TrackId, S, PickId] { ClubClaim(TrackId, S, PickId); }, TEXT("club_step_") + TrackId + FString::Printf(TEXT("_%d_"), S) + PickId,
						[this, P, State, bTaken] { return ClubPrizeLook(P, TEXT("50만 XP 보스 (택 1)"), TEXT("이만수와 벡 가운데 한 장만 받습니다. 둘 다 가지면 2회 보상 길 XP 쿠폰."), bTaken ? 2 : State); }, bFirst)];
					bFirst = false;
				}
				continue;
			}
			FString Sub;
			if (!Step.prize.card.empty())
			{
				if (const kbu::cards::Card* C = R.Cat->Find(Step.prize.card))
				{
					Sub = FString::Printf(TEXT("%s %s 카드"), *ClubSeriesKo(C->series), ClubTierKo[static_cast<int32>(C->tier)]);
				}
			}
			else
			{
				Sub = Step.prize.pack.empty() ? FString(TEXT("코인")) : FString(TEXT("팩"));
			}
			const kbu::cards::Prize P = Step.prize;
			const FString Note = bXp ? TEXT("경기를 하면 XP 가 쌓입니다 (도전 길 승리 200, 빠른 도전 승리 100).") : FString::Printf(TEXT("%s 점수 %d점이 되면 받습니다."), *KbuToFString(T.nameKo), Step.need);
			const FString HeadKo = bXp ? FString::Printf(TEXT("1회 XP 보상 길 · %s XP"), *ClubNumber(Step.need)) : FString::Printf(TEXT("%s · %d점"), *KbuToFString(T.nameKo), Step.need);
			const TSharedRef<SWidget> Inside = ClubStepInside(Need, ClubPrizeKo(P), Sub, State, Left);
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(Inside, 66, 0, [this, TrackId, S] { ClubClaim(TrackId, S, FString()); }, TEXT("club_step_") + TrackId + FString::Printf(TEXT("_%d"), S),
				[this, P, HeadKo, Note, State] { return ClubPrizeLook(P, HeadKo, Note, State); }, bFirst)];
			bFirst = false;
		}
	};
	FString Title_;
	TSharedRef<SWidget> Top = SNullWidget::NullWidget;
	if (ClubProgTab == 0)
	{
		const kbu::cards::Track& T = *Season->FindTrack("xp1");
		TArray<int32> Marks;
		for (const auto& S : T.steps)
		{
			Marks.Add(S.need);
		}
		Top = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(ClubNumber(Mine.xp), 40, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10, 0, 0, 7)[Text(TEXT("/ 500,000 XP"), 18, KbuDim, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ClubMeterBar(static_cast<double>(Mine.xp), T.maxPoints, Marks, 0x3A8DDE)];
		StepRows(T, true);
	}
	else if (ClubProgTab == 1)
	{
		for (const kbu::cards::Track& T : Season->tracks)
		{
			if (T.kind != "series")
			{
				continue;
			}
			const int64 Pts = kbu::cards::TrackPoints(Mine, T);
			List->AddSlot().AutoHeight().Padding(0, bFirst ? 0 : 14, 0, 6)[Head(KbuToFString(T.nameKo), FString::Printf(TEXT("%d / %d점"), static_cast<int32>(Pts), T.maxPoints))];
			StepRows(T, false);
		}
		// 미션 표는 위에 (두 프로그램을 나란히)
		TSharedRef<SHorizontalBox> Both = SNew(SHorizontalBox);
		for (const kbu::cards::Track& T : Season->tracks)
		{
			if (T.kind != "series")
			{
				continue;
			}
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			const int64 Pts = kbu::cards::TrackPoints(Mine, T);
			TArray<int32> Marks;
			for (const auto& S : T.steps)
			{
				Marks.Add(S.need);
			}
			Box->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(18, 0))[SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(KbuToFString(T.nameKo), 19, FLinearColor::White, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d / 100점"), static_cast<int32>(Pts)), 19, Hex(KbuYellow), true)]]]];
			Box->AddSlot().AutoHeight()[ClubMeterBar(static_cast<double>(Pts), T.maxPoints, Marks, 0x3A8DDE, 10)];
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			for (const kbu::cards::Mission& M : T.missions)
			{
				const int32 Done = kbu::cards::MissionDone(Mine, T, M);
				const bool bFull = Done >= M.times;
				Rows->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bFull ? Hex(0xEAF5EF) : FLinearColor::Transparent).Padding(FMargin(8, 0))[SNew(SBox).HeightOverride(36).VAlign(VAlign_Center)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(KbuToFString(M.textKo), 16, KbuInk)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Text(FString::Printf(TEXT("%d점 · %d/%d"), M.points, FMath::Min(Done, M.times), M.times), 15, bFull ? Hex(0x2E8B57) : KbuDim, true)]]]];
				Rows->AddSlot().AutoHeight()[Rule(Hex(0xDDE2E8))];
			}
			Box->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA)).Padding(FMargin(10, 6))[Rows]];
			Both->AddSlot().FillWidth(1.0f).Padding(0, 0, 24, 0)[Box];
		}
		Top = Both;
	}
	else
	{
		for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
		{
			const FString Org = ClubTeamIds[I];
			const kbu::cards::Track* T = Season->FindTrack("team:" + KbuToUtf8(Org));
			if (!T)
			{
				continue;
			}
			const int64 Pts = kbu::cards::TrackPoints(Mine, *T);
			int32 Ready = 0;
			int32 Got = 0;
			for (int32 S = 0; S < static_cast<int32>(T->steps.size()); ++S)
			{
				Ready += kbu::cards::StepReady(Mine, *T, S) ? 1 : 0;
				Got += kbu::cards::StepClaimed(Mine, *T, S) ? 1 : 0;
			}
			TArray<int32> Marks;
			for (const auto& S : T->steps)
			{
				Marks.Add(S.need);
			}
			const TSharedRef<SWidget> Inside = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 14, 0)[SNew(SBox).WidthOverride(56).HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, Org), 44)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(T->nameKo), 20, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SBox).WidthOverride(330)[ClubMeterBar(static_cast<double>(Pts), 100, Marks, ClubTeamColor(Org), 9)]]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 18, 0)[Ready > 0
					? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2E8B57)).Padding(FMargin(12, 4))[Text(FString::Printf(TEXT("받기 %d"), Ready), 16, FLinearColor::White, true)])
					: StaticCastSharedRef<SWidget>(Text(FString::Printf(TEXT("%d점"), static_cast<int32>(Pts)), 19, KbuInk, true))];
			const FString TrackId = KbuToFString(T->id);
			const kbu::cards::Track* TP = T;
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(Inside, 74, 0, [this, TrackId, TP]
				{
					const kbu::cards::Club& M = *ClubRun().Mine;
					for (int32 S = 0; S < static_cast<int32>(TP->steps.size()); ++S)
					{
						if (kbu::cards::StepReady(M, *TP, S))
						{
							ClubClaim(TrackId, S, FString());
							return;
						}
					}
					Session->Message = TEXT("지금 받을 보상이 없습니다 · 이 구단 카드를 선발에 넣고 경기하세요");
					Session->Touch();
				}, TEXT("club_team_") + Org, [this, TP, Org]
				{
					const kbu::cards::Club& M = *ClubRun().Mine;
					const int64 P = kbu::cards::TrackPoints(M, *TP);
					TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
					for (int32 S = 0; S < static_cast<int32>(TP->steps.size()); ++S)
					{
						const auto& St = TP->steps[S];
						const int32 State = kbu::cards::StepClaimed(M, *TP, S) ? 2 : kbu::cards::StepReady(M, *TP, S) ? 1 : 0;
						const bool bCap = !St.prize.card.empty();
						const FLinearColor TeamTint = FMath::Lerp(Hex(ClubTeamColor(Org)), FLinearColor::White, 0.86f);
						Steps->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(State == 1 ? Hex(KbuYellow, 0.9f) : State == 2 ? Hex(0xDCEFE2) : bCap ? TeamTint : Hex(0xEDF1F5)).Padding(FMargin(14, 0))[SNew(SBox).HeightOverride(54).VAlign(VAlign_Center)[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(74)[Text(FString::Printf(TEXT("%d점"), St.need), 18, KbuInk, true)]]
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(ClubPrizeKo(St.prize) + (S == 3 ? TEXT(" · 타자 주장") : S == 5 ? TEXT(" · 투수 주장") : TEXT("")), 18, KbuInk, bCap)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(State == 2 ? FString(TEXT("✓ 받음")) : State == 1 ? FString(TEXT("받기")) : FString::Printf(TEXT("%d점 남음"), static_cast<int32>(FMath::Max<int64>(St.need - P, 0))), 15, State == 2 ? Hex(0x2E8B57) : State == 1 ? KbuInk : KbuDim, true)]]]];
					}
					const int32 Bat = ClubIndexOf(TP->steps[3].prize.card);
					const int32 Pit = ClubIndexOf(TP->steps[5].prize.card);
					return Card(SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(ClubTeamColor(Org))).Padding(FMargin(24, 14))[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(TP->nameKo), 28, FLinearColor::White, true)]
								+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(TP->missions[0].textKo), 15, Hex(0xE3E8EE))]]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%d / 100"), static_cast<int32>(P)), 34, FLinearColor::White, true)]]]
						+ SVerticalBox::Slot().AutoHeight()[ClubMeterBar(static_cast<double>(P), 100, {10, 25, 40, 60, 80}, ClubTeamColor(Org), 12)]
						+ SVerticalBox::Slot().AutoHeight().Padding(24, 16, 24, 0)[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()[SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Bat != INDEX_NONE ? ClubCard(Bat, 360) : SNullWidget::NullWidget]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(TEXT("60점 타자 주장"), 14, KbuDim, true)]]
							+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Pit != INDEX_NONE ? ClubCard(Pit, 360) : SNullWidget::NullWidget]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(TEXT("100점 투수 주장"), 14, KbuDim, true)]]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(22, 0, 0, 0)[Steps]]
						+ SVerticalBox::Slot().AutoHeight().Padding(24, 12, 24, 20)[Text(TEXT("Enter: 받을 수 있는 보상을 차례로 받습니다"), 15, KbuDim)], Hex(0xF7F8FA), FMargin(0));
				}, bFirst)];
			bFirst = false;
		}
	}
	TSharedRef<SWidget> Right = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 프로그램"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ClubTabRow({TEXT("1회 XP 보상 길"), TEXT("시리즈 프로그램"), TEXT("구단 프로그램")}, ClubProgTab)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 16)[Top]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(660)[SNew(SScrollBox) + SScrollBox::Slot()[List]]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0)[Right]], {{EKbuPad::Prev, TEXT("탭")}});
}

// 컬렉션: 라이브 시리즈 / 원년 1982 / 새 유니폼 (docs/34 §4.8)
TSharedRef<SWidget> SKbuUi::ClubCollections()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Season* Season = ClubSeason();
	if (!Season)
	{
		return Full(Paper(Wrap(TEXT("시즌 보상표를 읽지 못했습니다: ") + R.Error, 18, KbuInk)));
	}
	const auto Data = Session->Data();
	const char* Tabs[] = {"live", "original82", "newuniform27"};
	const std::string Shown = Tabs[FMath::Clamp(ClubColTab, 0, 2)];
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	bool bFirst = true;
	for (const kbu::cards::Collection& C : Season->collections)
	{
		if (C.tab != Shown)
		{
			continue;
		}
		const int32 Have = kbu::cards::CollectionHave(Mine, *Season, C);
		for (int32 K = 0; K < static_cast<int32>(C.tiers.size()); ++K)
		{
			const auto& Tier = C.tiers[K];
			const int32 State = kbu::cards::TierClaimed(Mine, C, K) ? 2 : kbu::cards::TierReady(Mine, *Season, C, K) ? 1 : 0;
			const kbu::cards::Card* Reward = R.Cat->Find(Tier.card);
			const bool bLeague = !C.parts.empty();
			const FString Org = KbuToFString(C.org);
			const FString Name = C.tiers.size() > 1 ? (K + 1 < static_cast<int32>(C.tiers.size()) ? FString::Printf(TEXT("%d단계 · %d장"), K + 1, Tier.need) : FString::Printf(TEXT("전부 · %d장"), Tier.need)) : KbuToFString(C.nameKo);
			const FString Cond = bLeague ? FString::Printf(TEXT("구단 컬렉션 %d / %d 완성"), FMath::Min(Have, Tier.need), Tier.need) : FString::Printf(TEXT("%d / %d장"), FMath::Min(Have, Tier.need), Tier.need);
			TSharedRef<SHorizontalBox> Inside = SNew(SHorizontalBox);
			if (!Org.IsEmpty())
			{
				Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 12, 0)[SNew(SBox).WidthOverride(52).HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, Org), 40)]];
			}
			else
			{
				Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 12, 0)[SNew(SBox).WidthOverride(52).HeightOverride(40).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(bLeague ? KbuNavy : 0x8B5A2B)).Padding(FMargin(6, 3))[Text(bLeague ? FString(C.id == "live:all" ? TEXT("ALL") : C.id == "live:dream" ? TEXT("드림") : TEXT("나눔")) : FString::Printf(TEXT("%d"), K + 1), 14, FLinearColor::White, true)]]];
			}
			Inside->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Name, 20, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SBox).WidthOverride(300)[ClubMeterBar(FMath::Min(Have, Tier.need), Tier.need, {}, State == 0 ? 0x3A8DDE : 0x2E8B57, 8)]]];
			Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Reward ? FString::Printf(TEXT("%s %d"), *KbuToFString(Reward->nameKo), Reward->ovr) : FString(), 17, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Cond, 14, KbuDim)]];
			Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 16, 0)[SNew(SBox).WidthOverride(66).HAlign(HAlign_Right)[State == 1
				? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2E8B57)).Padding(FMargin(12, 4))[Text(TEXT("받기"), 16, FLinearColor::White, true)])
				: StaticCastSharedRef<SWidget>(Text(State == 2 ? TEXT("✓") : TEXT(""), 20, Hex(0x2E8B57), true))]];
			const FString Id = KbuToFString(C.id);
			const kbu::cards::Collection* CP = &C;
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(Inside, 70, 0, [this, Id, K] { ClubClaimTier(Id, K); }, TEXT("club_col_") + Id + FString::Printf(TEXT("_%d"), K), [this, CP, K, State]
				{
					return ClubCollectionLook(*CP, K, State);
				}, bFirst)];
			bFirst = false;
		}
	}
	TSharedRef<SWidget> Right = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 컬렉션"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ClubTabRow({TEXT("라이브 시리즈"), TEXT("원년 1982"), TEXT("새 유니폼")}, ClubColTab)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 18)[Text(TEXT("카드를 가지고만 있으면 됩니다 (내지 않음) · 보상 카드는 팔 수 없습니다"), 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(660)[SNew(SScrollBox) + SScrollBox::Slot()[List]]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0)[Right]], {{EKbuPad::Prev, TEXT("탭")}});
}

// 컬렉션 자세히: 왼쪽 보상 카드, 오른쪽 모을 카드 격자 (가진 것 컬러, 없는 것 흐리게). 드림·나눔·전체는 하위 컬렉션 칸
TSharedRef<SWidget> SKbuUi::ClubCollectionLook(const kbu::cards::Collection& C, int32 Tier, int32 State)
{
	const FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Season* Season = ClubSeason();
	const auto Data = Session->Data();
	const int32 Have = kbu::cards::CollectionHave(Mine, *Season, C);
	const int32 Need = C.tiers[Tier].need;
	const int32 Reward = ClubIndexOf(C.tiers[Tier].card);
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	int32 N = 0;
	if (!C.parts.empty())
	{
		for (const std::string& Part : C.parts)
		{
			const kbu::cards::Collection* P = Season->FindCollection(Part);
			if (!P)
			{
				continue;
			}
			const int32 PH = kbu::cards::CollectionHave(Mine, *Season, *P);
			const int32 PN = kbu::cards::CollectionNeed(*Season, *P);
			const bool bDone = PH >= PN;
			Grid->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bDone ? Hex(0xDCEFE2) : Hex(0xEDF1F5)).Padding(FMargin(12, 6))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[P->org.empty() ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(36)) : StaticCastSharedRef<SWidget>(Badge(ClubMarkOf(Data, KbuToFString(P->org)), 32))]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Text(KbuToFString(P->nameKo), 18, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bDone ? FString(TEXT("✓ 완성")) : FString::Printf(TEXT("%d / %d"), PH, PN), 16, bDone ? Hex(0x2E8B57) : KbuDim, true)]]];
		}
	}
	else if (C.cards.size() > 30)
	{
		// 큰 컬렉션(구단 라이브): 작은 카드 대신 이름이 다 보이는 칸 (OVR 높은 순, 가진 카드 먼저)
		std::vector<const kbu::cards::Card*> List;
		for (const std::string& Id : C.cards)
		{
			if (const kbu::cards::Card* K = R.Cat->Find(Id))
			{
				List.push_back(K);
			}
		}
		std::stable_sort(List.begin(), List.end(), [this](const kbu::cards::Card* A, const kbu::cards::Card* B)
		{
			const bool HA = ClubOwns(KbuToFString(A->id)) > 0;
			const bool HB = ClubOwns(KbuToFString(B->id)) > 0;
			return HA != HB ? HA : A->ovr > B->ovr;
		});
		for (const kbu::cards::Card* K : List)
		{
			if (N % 4 == 0)
			{
				Grid->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[SAssignNew(Line, SHorizontalBox)];
			}
			const bool bHave = ClubOwns(KbuToFString(K->id)) > 0;
			Line->AddSlot().FillWidth(1.0f).Padding(0, 0, N % 4 == 3 ? 0 : 6, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bHave ? FLinearColor::White : Hex(0xE6EAEE)).Padding(0)[SNew(SBox).HeightOverride(38)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bHave ? Hex(ClubTierColor[static_cast<int32>(K->tier)]) : Hex(0xB9C1CA)).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(40).HAlign(HAlign_Center)[Text(FString::FromInt(K->ovr), 16, FLinearColor::White, true)]]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0, 4, 0)[Cut(KbuToFString(K->nameKo), 15, bHave ? KbuInk : KbuDim, bHave)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(bHave ? FString(TEXT("보유")) : KbuToFString(K->primaryPosition), 13, bHave ? Hex(0x2E8B57) : KbuDim, true)]]]];
			++N;
		}
	}
	else
	{
		const int32 Cols = C.cards.size() > 30 ? 10 : C.cards.size() > 12 ? 7 : 4;
		const float Tall = C.cards.size() > 30 ? 84.0f : C.cards.size() > 12 ? 128.0f : 188.0f;
		const float Gap = C.cards.size() > 12 ? 6.0f : 12.0f;
		for (const std::string& Id : C.cards)
		{
			if (N % Cols == 0)
			{
				Grid->AddSlot().AutoHeight().Padding(0, 0, 0, Gap)[SAssignNew(Line, SHorizontalBox)];
			}
			const int32 Index = ClubIndexOf(Id);
			const bool bHave = ClubOwns(KbuToFString(Id)) > 0;
			Line->AddSlot().AutoWidth().Padding(0, 0, Gap, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0).ColorAndOpacity(bHave ? FLinearColor::White : FLinearColor(0.62f, 0.64f, 0.67f, 0.55f))
				[Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Tall * 0.75f).HeightOverride(Tall))]];
			++N;
		}
	}
	const kbu::cards::Card* RC = R.Cat->Find(C.tiers[Tier].card);
	return Card(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Reward != INDEX_NONE ? ClubCard(Reward, 400) : SNullWidget::NullWidget]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[State == 1
				? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).HAlign(HAlign_Center).Padding(FMargin(20, 10))[Text(TEXT("Enter  받기"), 22, KbuInk, true)])
				: StaticCastSharedRef<SWidget>(Text(State == 2 ? FString(TEXT("✓ 이미 받았습니다")) : Need - Have > 0 && Need - Have <= 3 ? FString::Printf(TEXT("%d장 더 모으면 받습니다"), Need - Have) : FString(TEXT("다 모으면 받습니다")), 17, State == 2 ? Hex(0x2E8B57) : KbuDim, true))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(26, 0, 0, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(C.nameKo) + TEXT(" 컬렉션"), 16, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(RC ? KbuToFString(RC->nameKo) + FString::Printf(TEXT(" · OVR %d"), RC->ovr) : FString(), 30, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%d"), FMath::Min(Have, Need)), 40, Hex(0x3A8DDE), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 6)[Text(FString::Printf(TEXT("/ %d %s"), Need, C.parts.empty() ? TEXT("장") : TEXT("완성")), 18, KbuDim, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ClubMeterBar(FMath::Min(Have, Need), Need, {}, 0x3A8DDE, 12)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Grid]], Hex(0xF7F8FA), FMargin(24, 22));
}

// 화면 확인용: -KbuClubPage=8|9 -KbuClubTab=n -KbuClubGrant=xp,카드 (보상 받을 준비를 해 둔다)
void SKbuUi::ClubRewardTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	FClubRun& R = ClubRun();
	int32 Which = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubTab="), Which))
	{
		ClubProgTab = FMath::Clamp(Which, 0, 2);
		ClubColTab = FMath::Clamp(Which, 0, 2);
		ClubMarketTab = FMath::Clamp(Which, 0, 2);
		ClubExTab = FMath::Clamp(Which, 0, 1);
	}
	int32 Grant = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubGrant="), Grant) && Grant > 0 && R.Mine && ClubSeason())
	{
		// 진행 중인 구단처럼: XP, 몇 경기 이긴 것, 롯데 카드 거의 다, 원년 카드 몇 장
		R.Mine->xp = 150000;
		for (int32 I = 0; I < 9; ++I)
		{
			kbu::cards::RecordGame(*R.Mine, *R.Cat, *ClubSeason(), true);
		}
		int32 Skip = 3;
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "live27" && C.orgTeamId == KbuToUtf8(ClubTeamIds[6]) && Skip-- <= 0)
			{
				R.Mine->owned[C.id] = FMath::Max(R.Mine->owned[C.id], 1);
			}
		}
		int32 Old = 0;
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "original82" && C.acquireType == "xpPath" && Old < 3)
			{
				R.Mine->owned[C.id] = 1;
				++Old;
			}
		}
		kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *ClubSeason());
		ClubKeep();
	}
	int32 Trade = 0; // 시장·교환소 확인: 코인·남는 카드를 주고, 몇 번 사고팔고, 주문을 걸고 며칠 보낸다
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubTrade="), Trade) && Trade > 0 && R.Mine)
	{
		R.Mine->coins = 60000;
		R.Mine->exchangePoints = 2450;
		int32 Given = 0;
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "live27" && C.tier <= kbu::cards::Tier::Rare && R.Mine->owned.count(C.id) > 0 && Given < 6)
			{
				R.Mine->owned[C.id] += 1 + Given % 3;
				if (Given < 3)
				{
					ClubBasket.Add(KbuToFString(C.id), 1 + Given % 2); // 교환소에 담아 둔 모습
				}
				++Given;
			}
		}
		std::vector<std::string> Picks;
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "live27" && C.tier == kbu::cards::Tier::Rare && R.Mine->owned.count(C.id) == 0 && Picks.size() < 4)
			{
				Picks.push_back(C.id);
			}
		}
		for (int32 D = 0; D < 6; ++D)
		{
			if (D < static_cast<int32>(Picks.size()))
			{
				(void)kbu::cards::BuyNow(*R.Cat, *R.Mine, Picks[D]);
			}
			kbu::cards::AdvanceMarket(*R.Cat, *R.Mine);
		}
		if (!Picks.empty())
		{
			(void)kbu::cards::SellNow(*R.Cat, *R.Mine, Picks[0]);
		}
		if (Picks.size() > 1)
		{
			const kbu::cards::Card* C = R.Cat->Find(Picks[1]);
			(void)kbu::cards::PlaceOrder(*R.Cat, *R.Mine, C->id, false, kbu::cards::RangeOf(C->tier).high);
		}
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "live27" && C.tier == kbu::cards::Tier::Epic && R.Mine->orders.size() < 3)
			{
				(void)kbu::cards::PlaceOrder(*R.Cat, *R.Mine, C.id, true, kbu::cards::RangeOf(C.tier).low);
			}
		}
		ClubKeep();
	}
	int32 Claim = 0; // 받기 연출 확인: XP 길 첫 칸을 받고 뒤집어 둔다
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubClaim="), Claim) && Claim > 0 && R.Mine)
	{
		ClubClaim(TEXT("xp1"), 0, FString());
		ClubFlip(true);
	}
}
