// 다이아몬드 클럽 5차례: 프로그램·컬렉션 (docs/34 §4.7·§4.8, docs/31 §7.1·§7.2·§17). KbuClubGame.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club_reward.hpp"

namespace
{
FString ClubSeriesKo(const kbu::cards::Card& C) // 레코드, 어워드 … (카드 파일에 적힌 시리즈)
{
	const int32 I = ClubIndexOf(C.id);
	return I != INDEX_NONE ? ClubAll()[I].SeriesKo : FString();
}
} // namespace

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
		Session->Message = kbu::cards::StepClaimed(*R.Mine, *T, Step) ? FString(TEXT("이미 받은 보상입니다")) : FString::Printf(TEXT("%s까지 모으면 받을 수 있습니다"), *ClubNumber(T->steps[Step].need));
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

// 확인 창에서 등록을 눌렀을 때: 등록한 카드는 보관함에서 사라진다
void SKbuUi::ClubRegister(const FString& CollectionId)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Season* Season = ClubSeason();
	const kbu::cards::Collection* C = Season ? Season->FindCollection(KbuToUtf8(CollectionId)) : nullptr;
	const FString Ask = ClubRegAsk;
	ClubRegAsk.Reset();
	bAnew = true;
	if (!C || Ask.IsEmpty())
	{
		Session->Touch();
		return;
	}
	if (Ask == TEXT("all"))
	{
		Session->Message = FString::Printf(TEXT("카드 %d장을 컬렉션에 등록했습니다"), kbu::cards::RegisterAll(*R.Mine, *C));
	}
	else
	{
		const auto S = kbu::cards::RegisterCard(*R.Mine, *C, KbuToUtf8(Ask));
		Session->Message = S.Ok() ? ClubCardName(KbuToUtf8(Ask)) + TEXT(" 카드를 컬렉션에 등록했습니다") : KbuToFString(S.GetError().message);
	}
	kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	if (!ClubKeep())
	{
		Session->Message = TEXT("저장하지 못했습니다");
	}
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
		Session->Message = kbu::cards::TierClaimed(*R.Mine, *C, Tier) ? FString(TEXT("이미 받은 보상입니다")) : FString::Printf(TEXT("%d / %d · 더 등록하면 받을 수 있습니다"), kbu::cards::CollectionHave(*R.Mine, *Season, *C), C->tiers[Tier].need);
		Session->Touch();
		return;
	}
	kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	ClubKeep();
	if (!Got.Value().empty())
	{
		ClubReveal(Got.Value(), 9);
		return;
	}
	Session->Message = TEXT("코인 ") + ClubNumber(C->tiers[Tier].coins) + TEXT(" 받음");
	bAnew = true;
	Session->Touch();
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
			Sub = FString::Printf(TEXT("%s %s · OVR %d · %s"), *ClubSeriesKo(*C), ClubTierKo[static_cast<int32>(C->tier)], C->ovr, *ClubPosKo(KbuToFString(C->Spot())));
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

// 보상 그림: 카드면 카드, 팩이면 팩, 코인이면 코인 아이콘
TSharedRef<SWidget> SKbuUi::ClubPrizeArt(const kbu::cards::Prize& P, float Tall)
{
	if (!P.card.empty())
	{
		const int32 Index = ClubIndexOf(P.card);
		return Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(Tall));
	}
	if (!P.pack.empty())
	{
		return ClubPackArt(KbuToFString(P.pack), Tall);
	}
	return SNew(SBox).WidthOverride(Tall * 0.6f).HeightOverride(Tall).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(Tall * 0.5f).HeightOverride(Tall * 0.5f)[SNew(SImage).Image(Picture(TEXT("club/icon_coin.png")))]];
}

// 동그라미 바탕 (회색 테두리)
static const FSlateBrush* ClubRound()
{
	static const FSlateRoundedBoxBrush Round(FLinearColor::White, 24.0f, Hex(0xC9D1D9), 3.0f);
	return &Round;
}

// 조각 막대: 칸 N개로 나눈 진행 막대
static TSharedRef<SWidget> ClubPieces(double Rate, int32 N, float Tall)
{
	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
	for (int32 K = 0; K < N; ++K)
	{
		const float Part = static_cast<float>(FMath::Clamp(Rate * N - K, 0.0, 1.0));
		Bar->AddSlot().FillWidth(1.0f).Padding(0, 0, K + 1 < N ? 4 : 0, 0)[SNew(SBox).HeightOverride(Tall)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(Part, 0.0001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(1.0f - Part, 0.0001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xD5DBE2))]]];
	}
	return Bar;
}

// 얻는 법 상자 (회색)
static TSharedRef<SWidget> ClubHowBox(const FString& Label, const FString& Big, const FString& Small)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(Label, 14, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Cut(Big, 19, KbuInk, true)];
	if (!Small.IsEmpty())
	{
		Box->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Cut(Small, 14, Hex(0x5B6878), true)];
	}
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE9EDF1, 0.97f)).Padding(FMargin(20, 14))[Box];
}

// 프로그램 하나 자세히 (시안 08 오른쪽): 제목·내 점수, 단계마다 그림·동그라미·이름, 점수 얻는 법
TSharedRef<SWidget> SKbuUi::ClubTrackLook(const kbu::cards::Track& T)
{
	const kbu::cards::Club& Mine = *ClubRun().Mine;
	const int64 Pts = kbu::cards::TrackPoints(Mine, T);
	const bool bTeam = T.kind != "series";
	const int32 N = static_cast<int32>(T.steps.size());
	TSharedRef<SHorizontalBox> Arts = SNew(SHorizontalBox);
	TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
	TSharedRef<SHorizontalBox> Names = SNew(SHorizontalBox);
	for (int32 S = 0; S < N; ++S)
	{
		const kbu::cards::RewardStep& Step = T.steps[S];
		const bool bGot = kbu::cards::StepClaimed(Mine, T, S);
		const bool bReady = !bGot && kbu::cards::StepReady(Mine, T, S);
		const bool bReach = Pts >= Step.need;
		Arts->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Bottom)[SNew(SBox).RenderOpacity(bGot ? 0.55f : 1.0f)[ClubPrizeArt(Step.prize, 172)]];
		const TSharedRef<SWidget> Line_ = SNew(SBox).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(bReach ? Hex(KbuYellow) : Hex(0xD5DBE2))];
		Dots->AddSlot().FillWidth(1.0f)[SNew(SOverlay)
			+ SOverlay::Slot().VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[S == 0 ? StaticCastSharedRef<SWidget>(SNew(SBox)) : Line_]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[S + 1 == N ? StaticCastSharedRef<SWidget>(SNew(SBox)) : StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(Pts >= T.steps[S + 1].need ? Hex(KbuYellow) : Hex(0xD5DBE2))])]]
			+ SOverlay::Slot().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(48).HeightOverride(48)[SNew(SBorder).BorderImage(ClubRound())
				.BorderBackgroundColor(bReach ? Hex(KbuYellow) : FLinearColor::White).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(FString::FromInt(Step.need), 17, KbuInk, true)]]]];
		Names->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(ClubPrizeKo(Step.prize), 18, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(bGot ? FString(TEXT("받음")) : bReady ? FString(TEXT("받기 · Enter")) : FString::Printf(TEXT("%d점"), Step.need), 15, bReady ? Hex(0x2E8B57) : Hex(0x5B6878), true)]];
	}
	TSharedRef<SGridPanel> How = SNew(SGridPanel);
	for (int32 M = 0; M < static_cast<int32>(T.missions.size()); ++M)
	{
		const kbu::cards::Mission& Mi = T.missions[M];
		const int32 Done = kbu::cards::MissionDone(Mine, T, Mi);
		How->AddSlot(M % 3, M / 3).Padding(0, 0, M % 3 < 2 ? 14 : 0, 12)[SNew(SBox).WidthOverride(352)[ClubHowBox(TEXT("점수 얻는 법"), KbuToFString(Mi.textKo), FString::Printf(TEXT("%d점 · %d / %d번"), Mi.points, FMath::Min(Done, Mi.times), Mi.times))]];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(bTeam ? TEXT("구단 프로그램") : TEXT("시리즈 프로그램"), 16, Hex(0x5B6878), true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(T.nameKo), 44, KbuInk, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(TEXT("내 점수"), 15, Hex(0x5B6878), true)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%d"), static_cast<int32>(Pts)), 64, KbuInk, true)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 12)[Text(FString::Printf(TEXT("/ %d"), T.maxPoints), 28, KbuInk, true)]]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 10)[SNew(SBox).HeightOverride(196)[Arts]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(48)[Dots]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 26)[Names]
		+ SVerticalBox::Slot().AutoHeight()[How];
}

// 진행: XP 보상 길 (시안 09) / 프로그램 (시안 08)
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
	int32 Waiting = 0; // 받을 수 있는 보상 수 (아래 오른쪽)
	for (const kbu::cards::Track& T : Season->tracks)
	{
		for (int32 S = 0; S < static_cast<int32>(T.steps.size()); ++S)
		{
			Waiting += !kbu::cards::StepClaimed(Mine, T, S) && kbu::cards::StepReady(Mine, T, S) ? 1 : 0;
		}
	}
	ClubFoot = FString::Printf(TEXT("받을 보상 %d"), Waiting);
	Pane = 0.0f;
	if (ClubProgTab == 0)
	{
		// XP 보상 길: 레벨(받을 수 있게 된 단계 수), 조각 막대, 단계 칸을 가로로
		const kbu::cards::Track& T = *Season->FindTrack("xp1");
		const int32 N = static_cast<int32>(T.steps.size());
		int32 Level = 0;
		int32 Next = N;
		for (int32 S = 0; S < N; ++S)
		{
			Level += Mine.xp >= T.steps[S].need ? 1 : 0;
			if (Next == N && !kbu::cards::StepClaimed(Mine, T, S))
			{
				Next = S;
			}
		}
		const int64 ToNext = Level < N ? T.steps[Level].need - Mine.xp : 0;
		constexpr float TileW = 208.0f;
		constexpr float TileGap = 14.0f;
		const TSharedRef<SScrollBar> RoadBar = SNew(SScrollBar).Orientation(Orient_Horizontal).Thickness(FVector2D(6, 6)).Padding(0);
		const TSharedRef<SScrollBox> Road = SNew(SScrollBox).Style(&Flat()).Orientation(Orient_Horizontal).ExternalScrollbar(RoadBar)
			.OnUserScrolled_Lambda([this](float Offset) { Scrolls.Add(TEXT("clubroad"), Offset); });
		const FString TrackId = KbuToFString(T.id);
		int32 Count = 0;
		auto Tile = [&](int32 S, const kbu::cards::Prize& P, const FString& Pick, const FString& Under)
		{
			const bool bGot = kbu::cards::StepClaimed(Mine, T, S);
			const bool bReady = !bGot && kbu::cards::StepReady(Mine, T, S);
			const bool bNext = S == Next;
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(5);
			const TWeakPtr<SWidget> Self = Frame;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bNext] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : bNext ? Hex(KbuYellow, 0.55f) : FLinearColor::Transparent); }));
			Frame->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, bGot ? 0.7f : 0.97f)).Padding(FMargin(10, 18, 10, 14))[SNew(SBox).WidthOverride(TileW - 30).HeightOverride(366)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("레벨 %d"), S + 1), 16, bGot ? Hex(0x9AA5B3) : Hex(0x3A4656), true)]
				+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).RenderOpacity(bGot ? 0.5f : 1.0f)[ClubPrizeArt(P, 236)]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(ClubPrizeKo(P), 20, bGot ? Hex(0x9AA5B3) : KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(bGot ? FString(TEXT("받음")) : bReady ? FString(TEXT("받기 · Enter")) : bNext ? FString(TEXT("다음 보상")) : Under, 15, bReady ? Hex(0x2E8B57) : Hex(0x5B6878), true)]]]);
			const TFunction<void()> Claim = [this, TrackId, S, Pick] { ClubClaim(TrackId, S, Pick); };
			Frame->SetCursor(EMouseCursor::Hand);
			Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Claim](const FGeometry&, const FPointerEvent&) { Claim(); return FReply::Handled(); }));
			Pickable(Frame, Claim, TEXT("club_step_") + TrackId + FString::Printf(TEXT("_%d_"), S) + Pick, bNext);
			Road->AddSlot().Padding(0, 0, TileGap, 0)[Frame];
			++Count;
		};
		int32 NextAt = 0;
		for (int32 S = 0; S < N; ++S)
		{
			const kbu::cards::RewardStep& Step = T.steps[S];
			if (S == Next)
			{
				NextAt = Count;
			}
			const FString Under = FString::Printf(TEXT("%s XP"), *ClubNumber(Step.need));
			if (!Step.choice.empty()) // 보스: 둘 중 하나
			{
				for (const std::string& Pick : Step.choice)
				{
					kbu::cards::Prize P;
					P.card = Pick;
					Tile(S, P, KbuToFString(Pick), Under + TEXT(" · 둘 중 하나"));
				}
				continue;
			}
			Tile(S, Step.prize, FString(), Under);
		}
		const float* Kept = Scrolls.Find(TEXT("clubroad"));
		Road->SetScrollOffset(Kept ? *Kept : FMath::Max(NextAt - 3, 0) * (TileW + TileGap));
		auto How = [](const FString& Big, const FString& Small) { return ClubHowBox(TEXT("XP 얻는 법"), Big, Small); };
		Mist = 0.9f;
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("1회 XP 보상 길"), 16, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("레벨 %d"), Level), 64, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)[SNew(SBox).WidthOverride(840)[ClubPieces(T.maxPoints > 0 ? static_cast<double>(Mine.xp) / T.maxPoints : 0.0, 10, 14)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Text(FString::Printf(TEXT("%s XP · %s · 끝까지 레벨 %d"), *ClubNumber(Mine.xp), Level < N ? *FString::Printf(TEXT("다음 보상까지 %s XP"), *ClubNumber(ToNext)) : TEXT("모든 보상에 닿았습니다"), N), 19, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center).Padding(0, 10, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Road]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SBox).HeightOverride(6)[RoadBar]]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[How(TEXT("빠른 도전 승리 100"), TEXT("패배 시 40"))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[How(TEXT("도전 길·리그 경기 승리 200"), TEXT("패배 시 80"))]
				+ SHorizontalBox::Slot().AutoWidth()[How(TEXT("리그 우승 5,000"), TEXT("준우승 3,000 · 4강 2,000"))]]);
	}

	// 프로그램: 왼쪽 목록(시리즈 → 구단), 오른쪽 고른 프로그램
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(22, 0, 0, 12)[Text(TEXT("진행 중인 프로그램"), 16, Hex(0x5B6878), true)];
	TArray<const kbu::cards::Track*> Tracks;
	for (const kbu::cards::Track& T : Season->tracks)
	{
		if (T.kind == "series")
		{
			Tracks.Add(&T);
		}
	}
	for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
	{
		if (const kbu::cards::Track* T = Season->FindTrack("team:" + KbuToUtf8(ClubTeamIds[I])))
		{
			Tracks.Add(T);
		}
	}
	TArray<TSharedRef<SWidget>> Rows;
	constexpr float RowTall = 64.0f;
	for (int32 K = 0; K < Tracks.Num(); ++K)
	{
		const kbu::cards::Track* TP = Tracks[K];
		const int64 Pts = kbu::cards::TrackPoints(Mine, *TP);
		int32 Ready = 0;
		int32 Got = 0;
		for (int32 S = 0; S < static_cast<int32>(TP->steps.size()); ++S)
		{
			Got += kbu::cards::StepClaimed(Mine, *TP, S) ? 1 : 0;
			Ready += !kbu::cards::StepClaimed(Mine, *TP, S) && kbu::cards::StepReady(Mine, *TP, S) ? 1 : 0;
		}
		const bool bDone = Got == static_cast<int32>(TP->steps.size()) && Got > 0;
		const FString Org = TP->kind == "series" ? FString() : KbuToFString(TP->id).RightChop(5);
		const TSharedRef<SBorder> Row = SNew(SBorder).BorderImage(White()).Padding(4);
		const TWeakPtr<SWidget> Self = Row;
		Row->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
		TSharedRef<SHorizontalBox> Inside = SNew(SHorizontalBox);
		if (!Org.IsEmpty())
		{
			Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Badge(ClubMarkOf(Data, Org), 34)];
		}
		Inside->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(KbuToFString(TP->nameKo), 20, KbuInk, true)];
		Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Ready > 0
			? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2E8B57)).Padding(FMargin(10, 3))[Text(FString::Printf(TEXT("받기 %d"), Ready), 15, FLinearColor::White, true)])
			: StaticCastSharedRef<SWidget>(Text(bDone ? FString(TEXT("완료")) : FString::Printf(TEXT("%d / %d점"), static_cast<int32>(Pts), TP->maxPoints), 17, KbuInk, true))];
		Row->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.97f)).Padding(FMargin(18, 0))[SNew(SBox).HeightOverride(RowTall - 8)[Inside]]);
		const FString TrackId = KbuToFString(TP->id);
		const TFunction<void()> Claim = [this, TrackId, TP]
			{
				const kbu::cards::Club& M = *ClubRun().Mine;
				for (int32 S = 0; S < static_cast<int32>(TP->steps.size()); ++S)
				{
					if (!kbu::cards::StepClaimed(M, *TP, S) && kbu::cards::StepReady(M, *TP, S))
					{
						ClubClaim(TrackId, S, FString());
						return;
					}
				}
				Session->Message = TP->kind == "series" ? FString(TEXT("지금 받을 보상이 없습니다 · 아래 '점수 얻는 법'으로 점수를 모으세요")) : FString(TEXT("지금 받을 보상이 없습니다 · 이 구단 카드를 선발에 넣고 경기하세요"));
				Session->Touch();
			};
		Row->SetCursor(EMouseCursor::Hand);
		Row->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Claim](const FGeometry&, const FPointerEvent&) { Claim(); return FReply::Handled(); }));
		Pickable(Row, Claim, TEXT("club_prog_") + TrackId, K == 0);
		Row->GetMetaData<FKbuPick>()->Look = [this, TP] { return ClubTrackLook(*TP); };
		Row->GetMetaData<FKbuPick>()->Top = K * RowTall;
		Row->GetMetaData<FKbuPick>()->Tall = RowTall;
		Rows.Add(SNew(SBox).HeightOverride(RowTall)[Row]);
	}
	List->AddSlot().FillHeight(1.0f)[Listed(Rows, TEXT("clubprog"), -1, nullptr, RowTall)];
	Mist = 0.9f;
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(520)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFAFBFC, 0.9f)).Padding(FMargin(0, 22, 0, 10))[List]]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(48, 0, 0, 0)[ClubPanel(SAssignNew(PeekBox, SBox).VAlign(VAlign_Top), FMargin(40, 30), true)]);
}

// 컬렉션 (시안 10): 왼쪽 목록, 가운데 고른 컬렉션의 카드(가진 것 그대로·없는 것 흐리게), 오른쪽 모은 정도와 보상. Enter 로 열면 단계별로 받는다
TSharedRef<SWidget> SKbuUi::ClubCollections()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Season* Season = ClubSeason();
	if (!Season)
	{
		return Full(Paper(Wrap(TEXT("시즌 보상표를 읽지 못했습니다: ") + R.Error, 18, KbuInk)));
	}
	if (!ClubColOpen.IsEmpty())
	{
		if (const kbu::cards::Collection* Open = Season->FindCollection(KbuToUtf8(ClubColOpen)))
		{
			return ClubCollectionDetail(*Open);
		}
		ClubColOpen.Reset();
	}
	const auto Data = Session->Data();
	const char* Tabs[] = {"live", "original82", "newuniform27"};
	const std::string Shown = Tabs[FMath::Clamp(ClubColTab, 0, 2)];
	TArray<TSharedRef<SWidget>> Rows;
	constexpr float RowTall = 72.0f;
	int32 Waiting = 0;
	for (const kbu::cards::Collection& C : Season->collections)
	{
		if (C.tab != Shown)
		{
			continue;
		}
		const int32 Have = kbu::cards::CollectionHave(Mine, *Season, C);
		const int32 Total = kbu::cards::CollectionNeed(*Season, C);
		int32 Ready = 0;
		for (int32 K = 0; K < static_cast<int32>(C.tiers.size()); ++K)
		{
			Ready += !kbu::cards::TierClaimed(Mine, C, K) && kbu::cards::TierReady(Mine, *Season, C, K) ? 1 : 0;
		}
		Waiting += Ready;
		const bool bLeague = !C.parts.empty();
		const FString Org = KbuToFString(C.org);
		const kbu::cards::Card* Top = C.tiers.empty() ? nullptr : R.Cat->Find(C.tiers.back().card);
		TSharedRef<SHorizontalBox> Inside = SNew(SHorizontalBox);
		Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(46).HAlign(HAlign_Center)[!Org.IsEmpty() ? StaticCastSharedRef<SWidget>(Badge(ClubMarkOf(Data, Org), 36))
			: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(bLeague ? KbuNavy : 0x8B5A2B)).Padding(FMargin(6, 3))[Text(bLeague ? FString(C.id == "live:all" ? TEXT("ALL") : C.id == "live:dream" ? TEXT("드림") : TEXT("나눔")) : FString(TEXT("◆")), 13, FLinearColor::White, true)])]];
		Inside->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(KbuToFString(C.nameKo), 21, KbuInk, true)];
		Inside->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Top ? FString::Printf(TEXT("%s %d"), *KbuToFString(Top->nameKo), Top->ovr) : FString(), 16, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Ready > 0
				? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2E8B57)).Padding(FMargin(8, 1))[Text(FString::Printf(TEXT("받기 %d"), Ready), 14, FLinearColor::White, true)])
				: StaticCastSharedRef<SWidget>(Text(FString::Printf(TEXT("%d / %d"), FMath::Min(Have, Total), Total), 18, KbuInk, true))]];
		const FString Id = KbuToFString(C.id);
		const kbu::cards::Collection* CP = &C;
		const TSharedRef<SBorder> Row = SNew(SBorder).BorderImage(White()).Padding(4);
		const TWeakPtr<SWidget> Self = Row;
		Row->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
		Row->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.97f)).Padding(FMargin(18, 0))[SNew(SBox).HeightOverride(RowTall - 8)[Inside]]);
		const TFunction<void()> Open = [this, Id] { ClubColOpen = Id; Scrolls.Remove(TEXT("clubcol")); bAnew = true; Session->Message.Reset(); Session->Touch(); };
		Row->SetCursor(EMouseCursor::Hand);
		Row->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Open](const FGeometry&, const FPointerEvent&) { Open(); return FReply::Handled(); }));
		Pickable(Row, Open, TEXT("club_col_") + Id, Rows.IsEmpty());
		Row->GetMetaData<FKbuPick>()->Look = [this, CP] { ClubColHot = KbuToFString(CP->id); return ClubCollectionPeek(*CP); };
		Row->GetMetaData<FKbuPick>()->Top = Rows.Num() * RowTall;
		Row->GetMetaData<FKbuPick>()->Tall = RowTall;
		Rows.Add(SNew(SBox).HeightOverride(RowTall)[Row]);
	}
	Pane = 0.0f;
	Mist = 0.9f;
	ClubFoot = FString::Printf(TEXT("%s · 받을 보상 %d"), ClubColTab == 1 ? TEXT("원년 1982") : ClubColTab == 2 ? TEXT("새 유니폼") : TEXT("라이브 시리즈"), Waiting);
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(440)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[ClubChips({TEXT("라이브 시리즈"), TEXT("원년 1982"), TEXT("새 유니폼")}, ClubColTab, [this](int32 I) { ClubColTab = I; Scrolls.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_ctab"))]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFAFBFC, 0.9f)).Padding(FMargin(0, 8))[Listed(Rows, TEXT("clubcollist"), -1, nullptr, RowTall)]]]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SAssignNew(PeekBox, SBox).VAlign(VAlign_Fill)],
		{{EKbuPad::X, TEXT("받기")}});
}

// 목록에서 고른 컬렉션: 가운데 모을 카드, 오른쪽 모은 정도와 다 모으면 받는 카드
TSharedRef<SWidget> SKbuUi::ClubCollectionPeek(const kbu::cards::Collection& C)
{
	const FClubRun& R = ClubRun();
	const kbu::cards::Season* Season = ClubSeason();
	const auto Data = Session->Data();
	const int32 Have = kbu::cards::CollectionHave(*R.Mine, *Season, C);
	const int32 Total = kbu::cards::CollectionNeed(*Season, C);
	constexpr int32 Cols = 6;
	constexpr float Tall = 160.0f;
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	int32 N = 0;
	FString Head;
	if (!C.parts.empty())
	{
		Head = FString::Printf(TEXT("%s 컬렉션 구단"), *KbuToFString(C.nameKo));
		for (const std::string& Part : C.parts)
		{
			const kbu::cards::Collection* P = Season->FindCollection(Part);
			if (!P)
			{
				continue;
			}
			const int32 PH = kbu::cards::CollectionHave(*R.Mine, *Season, *P);
			const int32 PN = kbu::cards::CollectionNeed(*Season, *P);
			const bool bDone = PH >= PN;
			if (N % 4 == 0)
			{
				Grid->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SAssignNew(Line, SHorizontalBox)];
			}
			Line->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(190).HeightOverride(150)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bDone ? Hex(0xDCEFE2) : Hex(0xF7F8FA, 0.95f)).Padding(FMargin(12, 12))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[P->org.empty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Badge(ClubMarkOf(Data, KbuToFString(P->org)), 54))]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(KbuToFString(P->nameKo), 17, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(bDone ? FString(TEXT("완성")) : FString::Printf(TEXT("%d / %d장"), PH, PN), 15, bDone ? Hex(0x2E8B57) : Hex(0x5B6878), true)]]]];
			++N;
		}
	}
	else
	{
		Head = FString::Printf(TEXT("%s 컬렉션 카드"), *KbuToFString(C.nameKo));
		std::vector<std::string> Ids = C.cards;
		std::stable_sort(Ids.begin(), Ids.end(), [&R](const std::string& A, const std::string& B)
		{
			const kbu::cards::Card* KA = R.Cat->Find(A);
			const kbu::cards::Card* KB = R.Cat->Find(B);
			return (KA ? KA->ovr : 0) > (KB ? KB->ovr : 0);
		});
		for (const std::string& Id : Ids)
		{
			if (N % Cols == 0)
			{
				Grid->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[SAssignNew(Line, SHorizontalBox)];
			}
			const int32 Index = ClubIndexOf(Id);
			const bool bHave = ClubInCollection(Id);
			Line->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0).ColorAndOpacity(bHave ? FLinearColor::White : FLinearColor(0.78f, 0.8f, 0.83f, 0.42f))
				[Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Tall * kClubCardShape).HeightOverride(Tall))]];
			++N;
		}
	}
	// 오른쪽: 모은 정도, 다 모으면 받는 카드, 중간 코인
	const kbu::cards::CollectionTier* Last = C.tiers.empty() ? nullptr : &C.tiers.back();
	const int32 Reward = Last ? ClubIndexOf(Last->card) : INDEX_NONE;
	const kbu::cards::Card* RC = Last ? R.Cat->Find(Last->card) : nullptr;
	TSharedRef<SVerticalBox> Coins = SNew(SVerticalBox);
	for (int32 K = 0; K < static_cast<int32>(C.tiers.size()); ++K)
	{
		const kbu::cards::CollectionTier& T = C.tiers[K];
		const bool bGot = kbu::cards::TierClaimed(*R.Mine, C, K);
		const bool bReady = !bGot && kbu::cards::TierReady(*R.Mine, *Season, C, K);
		Coins->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(30)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(T.need >= Total ? FString(TEXT("완성하면")) : FString::Printf(TEXT("%d%s"), T.need, C.parts.empty() ? TEXT("장") : TEXT("개 완성")), 16, Hex(0x3A4656), true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(T.card.empty() ? TEXT("코인 ") + ClubNumber(T.coins) : RC && T.card == Last->card ? KbuToFString(RC->nameKo) + TEXT(" 카드") : TEXT("보상 카드"), 16, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bGot ? FString(TEXT("받음")) : bReady ? FString(TEXT("받기")) : FString(), 15, bReady ? Hex(0x2E8B57) : Hex(0x5B6878), true)]]];
	}
	const TSharedRef<SWidget> SidePanel = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s%s"), ClubColTab == 1 ? TEXT("원년 1982") : ClubColTab == 2 ? TEXT("새 유니폼") : TEXT("라이브 시리즈"), C.org.empty() ? TEXT("") : *(TEXT(" · ") + KbuToFString(C.nameKo))), 15, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(C.nameKo) + TEXT(" 컬렉션"), 36, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::FromInt(FMath::Min(Have, Total)), 58, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 10)[Text(FString::Printf(TEXT("/ %d"), Total), 26, KbuInk, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 18)[ClubPieces(Total > 0 ? static_cast<double>(FMath::Min(Have, Total)) / Total : 0.0, 10, 12)]
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("완성하면"), 15, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 8)[Reward != INDEX_NONE ? ClubCard(Reward, 210) : SNullWidget::NullWidget]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(RC ? FString::Printf(TEXT("%s · OVR %d"), *KbuToFString(RC->nameKo), RC->ovr) : FString(), 24, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(RC ? FString::Printf(TEXT("%d %s · %s"), ClubAll()[Reward].Season, *ClubAll()[Reward].TeamKo, *ClubSeriesKo(*RC)) : FString(), 15, Hex(0x3A4656), true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE9EDF1)).Padding(FMargin(16, 8))[Coins]], FMargin(30, 26), true);
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(Head, 24, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(14, 0, 0, 3)[Text(TEXT("흐린 카드는 아직 등록하지 않은 카드 · Enter로 열어 등록"), 15, Hex(0x3A4656), true)]]
			+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox).Style(&Flat()) + SScrollBox::Slot()[Grid]]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(24, 0, 0, 0)[SNew(SBox).WidthOverride(450)[SidePanel]];
}

// 연 컬렉션 (더쇼 배치): 왼쪽에 모을 카드 전부 4장씩 (아래로 스크롤, 가진 것 컬러·없는 것 흐리게), 오른쪽에 단계별 보상
TSharedRef<SWidget> SKbuUi::ClubCollectionDetail(const kbu::cards::Collection& C)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Season* Season = ClubSeason();
	const auto Data = Session->Data();
	const int32 Have = kbu::cards::CollectionHave(Mine, *Season, C);
	const int32 Total = kbu::cards::CollectionNeed(*Season, C);
	constexpr int32 Cols = 4;
	constexpr float Tall = 322.0f;
	const float Wide = FMath::RoundToFloat(Tall * kClubCardShape);
	constexpr float Gap = 16.0f;
	TArray<TSharedRef<SWidget>> Items;
	const std::vector<std::string> Ready = kbu::cards::Registrable(Mine, C);
	auto AskReg = [this](const FString& What)
	{
		return TFunction<void()>([this, What]
		{
			if (const TSharedPtr<SScrollBox> Box = ClubColScroll.Pin())
			{
				Scrolls.Add(TEXT("clubcol"), Box->GetScrollOffset());
			}
			ClubRegAsk = What;
			bAnew = true;
			Session->Message.Reset();
			Session->Touch();
		});
	};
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
			Items.Add(SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bDone ? Hex(0xDCEFE2) : Hex(0xE6EAEE)).Padding(FMargin(14, 18))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[P->org.empty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Badge(ClubMarkOf(Data, KbuToFString(P->org)), 120))]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(KbuToFString(P->nameKo), 22, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 6)[ClubMeterBar(FMath::Min(PH, PN), PN, {}, bDone ? 0x2E8B57 : 0x3A8DDE, 8)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(bDone ? FString(TEXT("✓ 완성")) : FString::Printf(TEXT("%d / %d장"), PH, PN), 17, bDone ? Hex(0x2E8B57) : KbuDim, true)]]]);
		}
	}
	else
	{
		std::vector<std::string> Ids = C.cards;
		// 지금 등록할 수 있는 카드를 앞에, 그다음 OVR 높은 순
		std::stable_sort(Ids.begin(), Ids.end(), [&R, &Ready](const std::string& A, const std::string& B)
		{
			const bool CA = std::find(Ready.begin(), Ready.end(), A) != Ready.end();
			const bool CB = std::find(Ready.begin(), Ready.end(), B) != Ready.end();
			if (CA != CB)
			{
				return CA;
			}
			const kbu::cards::Card* KA = R.Cat->Find(A);
			const kbu::cards::Card* KB = R.Cat->Find(B);
			return (KA ? KA->ovr : 0) > (KB ? KB->ovr : 0);
		});
		for (const std::string& Id : Ids)
		{
			const int32 Index = ClubIndexOf(Id);
			const bool bHave = ClubInCollection(Id);
			const int32 Own = bHave ? 0 : ClubOwns(KbuToFString(Id));
			const bool bCan = std::find(Ready.begin(), Ready.end(), Id) != Ready.end();
			const TSharedRef<SOverlay> Face = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0).ColorAndOpacity(bHave || Own > 0 ? FLinearColor::White : FLinearColor(0.55f, 0.57f, 0.60f, 0.6f))
					[Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Wide).HeightOverride(Tall))]]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 40, 0, 0)[SNew(SBorder).Visibility(bHave || Own > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed).BorderImage(White()).BorderBackgroundColor(bHave ? Hex(0x2E8B57, 0.92f) : bCan ? Hex(KbuYellow, 0.95f) : Hex(0x3A4656, 0.92f)).Padding(FMargin(18, 4))
					[Text(bHave ? TEXT("등록됨") : bCan ? TEXT("등록하기") : TEXT("편성 중"), 17, bCan ? KbuInk : FLinearColor::White, true)]];
			if (!bCan)
			{
				Items.Add(Face);
				continue;
			}
			// 등록할 수 있는 카드는 골라서 한 장씩
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(0)[Face];
			const TWeakPtr<SWidget> Self = Frame;
			Frame->SetBorderBackgroundColor(FLinearColor::Transparent);
			Face->AddSlot()[SNew(SBorder).Visibility_Lambda([Self] { return Hot(Self) ? EVisibility::HitTestInvisible : EVisibility::Hidden; }).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow, 0.28f))];
			Frame->SetCursor(EMouseCursor::Hand);
			const TFunction<void()> Run = AskReg(KbuToFString(Id));
			Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
			Items.Add(Pickable(Frame, Run, TEXT("club_reg_") + KbuToFString(Id)));
		}
	}
	// 페이지 없이 한 칸에 전부: 4장씩 줄을 쌓고 아래로 스크롤 (마우스 휠 · LB·RB · 오른쪽 스틱)
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	const int32 Rows = FMath::Max((Items.Num() + Cols - 1) / Cols, 1);
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (int32 K = 0; K < Cols; ++K)
		{
			const int32 At = Row * Cols + K;
			Line->AddSlot().AutoWidth().Padding(0, 0, K + 1 < Cols ? Gap : 0.0f, 0)[Items.IsValidIndex(At) ? Items[At] : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Wide).HeightOverride(Tall))];
		}
		Grid->AddSlot().AutoHeight().Padding(0, 0, 0, Row + 1 < Rows ? Gap : 0.0f)[Line];
	}
	const TSharedRef<SScrollBar> ColBar = SNew(SScrollBar).Orientation(Orient_Vertical).Thickness(FVector2D(8, 8)).Padding(0);
	const TSharedRef<SScrollBox> ColBox = SNew(SScrollBox).Style(&Flat()).ExternalScrollbar(ColBar)
		.OnUserScrolled_Lambda([this](float Offset) { Scrolls.Add(TEXT("clubcol"), Offset); })
		+ SScrollBox::Slot()[Grid];
	if (const float* Kept = Scrolls.Find(TEXT("clubcol")))
	{
		ColBox->SetScrollOffset(*Kept);
	}
	ClubColScroll = ColBox;
	const TSharedRef<SWidget> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("카드 %d"), Items.Num()) + (C.parts.empty() ? TEXT("장") : TEXT("개 구단")), 22, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Text(Rows > 2 ? FString(TEXT("아래로 스크롤하면 전부 보입니다 · LB·RB로 한 줄씩")) : FString(), 16, KbuDim)]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(Tall * 2.0f + Gap)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ColBox]
			+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)[SNew(SBox).WidthOverride(8)[ColBar]]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Text(TEXT("등록한 카드는 보관함에서 사라지고 되돌릴 수 없습니다 · 컬렉션 보상 카드는 No Sell"), 15, KbuDim)];

	// 오른쪽: 목표, 모은 정도, 단계별 보상 (Enter 로 받기)
	TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
	for (int32 K = static_cast<int32>(C.tiers.size()) - 1; K >= 0; --K) // 더쇼처럼 "ALL" 이 맨 위
	{
		const int32 Need = C.tiers[K].need;
		const int32 State = kbu::cards::TierClaimed(Mine, C, K) ? 2 : kbu::cards::TierReady(Mine, *Season, C, K) ? 1 : 0;
		const int32 Index = ClubIndexOf(C.tiers[K].card);
		const kbu::cards::Card* RC = R.Cat->Find(C.tiers[K].card);
		const bool bCoin = C.tiers[K].card.empty(); // 중간 보상 코인: 낮은 칸
		const TSharedRef<SWidget> Inside = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[bCoin
				? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(70).HAlign(HAlign_Center)[Text(FString::Printf(TEXT("%d장"), Need), 22, KbuInk, true)])
				: SNew(SBox).WidthOverride(70)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(C.parts.empty() ? TEXT("등록") : TEXT("완성"), 14, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Need >= Total ? FString(TEXT("ALL")) : FString::FromInt(Need), Need >= Total ? 30 : 32, KbuInk, true)]]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 14, 0)[Index != INDEX_NONE ? ClubCard(Index, 112) : SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(RC ? KbuToFString(RC->nameKo) : TEXT("코인 ") + ClubNumber(C.tiers[K].coins), 20, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[RC ? Text(FString::Printf(TEXT("%s · OVR %d"), *ClubSeriesKo(*RC), RC->ovr), 15, KbuDim, true) : SNullWidget::NullWidget]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 14, 0)[State == 1
				? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x2E8B57)).Padding(FMargin(14, 5))[Text(TEXT("받기"), 17, FLinearColor::White, true)])
				: State == 2 ? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xDCEFE2)).Padding(FMargin(10, 4))[Text(TEXT("✓ 완료"), 15, Hex(0x2E8B57), true)])
				: StaticCastSharedRef<SWidget>(Text(FString::Printf(TEXT("%d 남음"), FMath::Max(Need - Have, 0)), 15, KbuDim, true))];
		const FString Id = KbuToFString(C.id);
		Steps->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Band(Inside, bCoin ? 56 : 134, State == 1 ? 3 : 0, [this, Id, K] { ClubClaimTier(Id, K); }, TEXT("club_coltier_") + Id + FString::Printf(TEXT("_%d"), K), TFunction<TSharedRef<SWidget>()>(), K + 1 == static_cast<int32>(C.tiers.size()))];
	}
	const TSharedRef<SWidget> RightPanel = Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(C.nameKo) + TEXT(" 컬렉션"), 28, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(C.parts.empty() ? FString::Printf(TEXT("카드 %d장을 등록해 보상을 받습니다"), Total) : FString::Printf(TEXT("구단 컬렉션 %d개를 완성해 보상을 받습니다"), Total), 15, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::FromInt(FMath::Min(Have, Total)), 40, Hex(0x3A8DDE), true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 6)[Text(FString::Printf(TEXT("/ %d"), Total), 20, KbuDim, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 14)[ClubMeterBar(FMath::Min(Have, Total), Total, {}, 0x3A8DDE, 12)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, C.parts.empty() ? 14 : 0)[C.parts.empty() ? ClubDeed(Ready.empty() ? FString(TEXT("등록할 카드 없음")) : FString::Printf(TEXT("모두 등록 · %d장"), static_cast<int32>(Ready.size())), AskReg(TEXT("all")), TEXT("club_reg_all"), !Ready.empty(), false, FString(), 50) : SNullWidget::NullWidget]
		+ SVerticalBox::Slot().AutoHeight()[Steps], FMargin(24, 22));
	Pane = 0.0f;
	Mist = 0.9f;
	const FString TabKo = ClubColTab == 1 ? TEXT("원년 1982") : ClubColTab == 2 ? TEXT("새 유니폼") : TEXT("라이브 시리즈");
	// 등록 확인: 카드가 사라지므로 한 번 묻는다
	TSharedRef<SWidget> Popup = SNullWidget::NullWidget;
	if (!ClubRegAsk.IsEmpty() && !Ready.empty())
	{
		const bool bAll = ClubRegAsk == TEXT("all");
		int64 Worth = 0;
		for (const std::string& Id : Ready)
		{
			const kbu::cards::Card* K = R.Cat->Find(Id);
			if (K && (bAll || KbuToFString(Id) == ClubRegAsk) && kbu::cards::Tradable(*K) && kbu::cards::SellableCount(Mine, Id) > 0)
			{
				Worth += kbu::cards::AfterFee(kbu::cards::BookOf(*K, Mine.seed, Mine.marketDay).BestBuy());
			}
		}
		const FString Id = KbuToFString(C.id);
		const int32 Show = ClubIndexOf(bAll ? Ready.front() : KbuToUtf8(ClubRegAsk));
		const FString What = bAll ? FString::Printf(TEXT("카드 %d장을"), static_cast<int32>(Ready.size())) : ClubCardName(KbuToUtf8(ClubRegAsk)) + TEXT(" 카드를");
		Popup = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0B1118, 0.55f))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(900)[ClubPanel(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Show != INDEX_NONE ? ClubCard(Show, 300) : SNullWidget::NullWidget]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("컬렉션 등록"), 16, Hex(0x5B6878), true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(What + TEXT(" 컬렉션에 등록할까요?"), 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Wrap(TEXT("등록한 카드는 보관함에서 사라지고, 다시 팔거나 쓸 수 없습니다."), 17, Hex(0xC8193C), true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Text(Worth > 0 ? FString::Printf(TEXT("지금 팔면 %s 코인"), *ClubNumber(Worth)) : FString(TEXT("No Sell 카드")), 17, Hex(0x3A4656), true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 24, 0, 0)[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(220)[ClubDeed(TEXT("등록"), [this, Id] { ClubRegister(Id); }, TEXT("club_reg_yes"), true, false, FString(), 60)]]
						+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(220)[ClubDeed(TEXT("취소"), [this] { ClubRegAsk.Reset(); bAnew = true; Session->Touch(); }, TEXT("club_reg_no"), false, true, FString(), 60)]]]], FMargin(34, 30), true)]];
	}
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(TabKo == KbuToFString(C.nameKo) ? TabKo : TabKo + TEXT(" · ") + KbuToFString(C.nameKo), 18, KbuDim, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Left]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SNew(SBox).VAlign(VAlign_Top)[RightPanel]]], {{EKbuPad::Ok, TEXT("선택")}}, Popup);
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
	else
	{
		// 모을 카드: 한 줄 네 장씩 크게 (큰 컬렉션은 가진 카드 먼저, OVR 높은 순)
		std::vector<std::string> Ids = C.cards;
		if (Ids.size() > 30)
		{
			std::stable_sort(Ids.begin(), Ids.end(), [this, &R](const std::string& A, const std::string& B)
			{
				const bool HA = ClubInCollection(A);
				const bool HB = ClubInCollection(B);
				const kbu::cards::Card* KA = R.Cat->Find(A);
				const kbu::cards::Card* KB = R.Cat->Find(B);
				return HA != HB ? HA : (KA ? KA->ovr : 0) > (KB ? KB->ovr : 0);
			});
		}
		constexpr int32 Cols = 4;
		constexpr float Tall = 228.0f;
		constexpr float Gap = 12.0f;
		for (const std::string& Id : Ids)
		{
			if (N % Cols == 0)
			{
				Grid->AddSlot().AutoHeight().Padding(0, 0, 0, Gap)[SAssignNew(Line, SHorizontalBox)];
			}
			const int32 Index = ClubIndexOf(Id);
			const bool bHave = ClubInCollection(Id);
			Line->AddSlot().AutoWidth().Padding(0, 0, N % Cols == Cols - 1 ? 0 : Gap, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent).Padding(0).ColorAndOpacity(bHave ? FLinearColor::White : FLinearColor(0.62f, 0.64f, 0.67f, 0.55f))
				[Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Tall * kClubCardShape).HeightOverride(Tall))]];
			++N;
		}
	}
	const kbu::cards::Card* RC = R.Cat->Find(C.tiers[Tier].card);
	return Card(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Reward != INDEX_NONE ? ClubCard(Reward, 400) : SNullWidget::NullWidget]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[State == 1
				? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).HAlign(HAlign_Center).Padding(FMargin(20, 10))[Text(TEXT("Enter  받기"), 22, KbuInk, true)])
				: StaticCastSharedRef<SWidget>(Text(State == 2 ? FString(TEXT("✓ 이미 받았습니다")) : Need - Have > 0 && Need - Have <= 3 ? FString::Printf(TEXT("%d장 더 등록하면 받습니다"), Need - Have) : FString(TEXT("다 등록하면 받습니다")), 17, State == 2 ? Hex(0x2E8B57) : KbuDim, true))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(26, 0, 0, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(C.nameKo) + TEXT(" 컬렉션"), 16, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(RC ? KbuToFString(RC->nameKo) + FString::Printf(TEXT(" · OVR %d"), RC->ovr) : FString(), 30, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%d"), FMath::Min(Have, Need)), 40, Hex(0x3A8DDE), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 6)[Text(FString::Printf(TEXT("/ %d %s"), Need, C.parts.empty() ? TEXT("장") : TEXT("완성")), 18, KbuDim, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ClubMeterBar(FMath::Min(Have, Need), Need, {}, 0x3A8DDE, 12)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SBox).MaxDesiredHeight(600)[SNew(SScrollBox).Style(&Flat()) + SScrollBox::Slot()[Grid]]]], Hex(0xF7F8FA), FMargin(24, 22));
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
		ClubExTab = FMath::Clamp(Which, 0, 3);
		ClubShopTab = FMath::Clamp(Which, 0, 1);
	}
	FString Col;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubCol="), Col)) // 연 컬렉션 화면
	{
		ClubColOpen = Col;
		if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubColPage="), ClubColPage)) // 시험: 몇 줄 내린 화면
		{
			Scrolls.Add(TEXT("clubcol"), ClubColPage * 338.0f);
		}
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
		int32 Given = 0;
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "live27" && C.tier <= kbu::cards::Tier::Rare && R.Mine->owned.count(C.id) > 0 && Given < 6)
			{
				R.Mine->owned[C.id] += 1 + Given % 3;
				++Given;
			}
		}
		int32 Put = 0; // 교환소(베이스 → 노말)에 담아 둔 모습: 남는 베이스 카드를 몇 장씩
		for (const kbu::cards::Card& C : R.Cat->Cards())
		{
			if (C.series == "live27" && C.tier == kbu::cards::Tier::Base && C.sellable && R.Mine->owned.count(C.id) > 0 && Put < 5)
			{
				R.Mine->owned[C.id] += 3;
				ClubBasket.Add(KbuToFString(C.id), 2 + Put % 2);
				++Put;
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
