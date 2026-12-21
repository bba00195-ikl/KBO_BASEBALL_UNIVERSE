// 다이아몬드 클럽 3차례: 상점·팩 열기 (docs/34 §4.6, docs/31 §5.2). KbuClubHome.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/packs.hpp"

namespace
{
// 막 연 팩. 결과는 연 순간 저장했고, 화면은 한 장씩 뒤집어 보여 준다
struct FClubOpened
{
	FString Pack;
	std::vector<kbu::cards::PulledCard> Cards;
	TArray<double> RevealAt; // 이 시각부터 앞면 (아직 안 뒤집었으면 아주 큰 값)
	int64 Sold = -1;         // 중복을 즉시 처분해 받은 코인
};

constexpr double ClubNotYet = 1.0e30;

FClubOpened& ClubOpened()
{
	static FClubOpened O;
	return O;
}

FString ClubPackKo(const FString& Id)
{
	const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(Id));
	return K ? KbuToFString(K->nameKo) : Id;
}

// 팩 그림: 일반 팩은 만든 그림, 나머지는 등급 색 은박 모양으로 그린다
uint32 ClubPackColor(const kbu::cards::PackKind& K)
{
	if (!K.guaranteeSeries.empty())
	{
		return 0x1F6F5C;
	}
	return K.guarantee ? ClubTierColor[static_cast<int32>(*K.guarantee)] : 0x8C96A0;
}

// 팩 이름 뒤의 을/를 (팩, 01, 40 …)
const TCHAR* ClubObj(const FString& Name)
{
	const TCHAR Last = Name.IsEmpty() ? TEXT('팩') : Name[Name.Len() - 1];
	return Last == TEXT('2') || Last == TEXT('4') || Last == TEXT('5') || Last == TEXT('9') ? TEXT("를") : TEXT("을");
}

bool ClubAllShown()
{
	const FClubOpened& O = ClubOpened();
	for (const double T : O.RevealAt)
	{
		if (T >= ClubNotYet)
		{
			return false;
		}
	}
	return O.RevealAt.Num() > 0;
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

TSharedRef<SWidget> SKbuUi::ClubPackArt(const FString& Id, float Tall)
{
	const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(Id));
	const float Wide = FMath::RoundToFloat(Tall * 2.0f / 3.0f);
	if (!K)
	{
		return SNew(SBox).WidthOverride(Wide).HeightOverride(Tall);
	}
	const FString Name = KbuToFString(K->nameKo);
	// 팩마다 따로 그린 그림(바탕은 투명). 없으면 아래에서 등급 색 상자로 그린다
	const FString Made = FString::Printf(TEXT("club/pack_%s.png"), *Id);
	if (const FSlateBrush* Drawn = Picture(Made); Drawn->DrawAs == ESlateBrushDrawType::Image)
	{
		return SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)[SNew(SImage).Image(Drawn)];
	}
	const FLinearColor Tone = Hex(ClubPackColor(*K));
	const FLinearColor Deep = FMath::Lerp(Tone, Hex(0x0B1118), 0.55f);
	const int32 Big = FMath::Max(FMath::RoundToInt(Tall * 0.075f), 10);
	return SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xC9D1D9)).Padding(FMath::Max(Tall * 0.012f, 1.0f))[SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Deep)]
		+ SOverlay::Slot().VAlign(VAlign_Top)[SNew(SBox).HeightOverride(Tall * 0.8f)[SNew(SImage).Image(Picture(TEXT("club/glow_top.png"))).ColorAndOpacity(FMath::Lerp(Tone, FLinearColor::White, 0.2f))]]
		+ SOverlay::Slot().VAlign(VAlign_Top)[SNew(SBox).HeightOverride(Tall * 0.05f)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xFFFFFF, 0.28f))]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 0, 0, Tall < 120.0f ? 0.0f : Tall * 0.18f)[Text(TEXT("◆"), FMath::RoundToInt(Tall * 0.2f), Hex(0xFFFFFF, 0.85f), true)]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBorder).Visibility(Tall < 120.0f ? EVisibility::Collapsed : EVisibility::Visible).BorderImage(White()).BorderBackgroundColor(Hex(0x0B1A2C, 0.92f)).Padding(FMargin(Wide * 0.06f, Tall * 0.04f))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("다이아몬드 클럽"), FMath::Max(Big / 2, 8), Hex(KbuYellow), true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(Name, Name.Len() > 6 ? FMath::Max(Big * 2 / 3, 9) : Big, FLinearColor::White, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("카드 %d장"), K->cards), FMath::Max(Big / 2, 8), Hex(0xC9D3DD))]]]]];
}

// 팩 하나 자세히: 큰 팩 그림, 확률표, 값과 코인
TSharedRef<SWidget> SKbuUi::ClubPackLook(const FString& Id, bool bNarrow)
{
	const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(Id));
	const FClubRun& R = ClubRun();
	if (!K || !R.Mine)
	{
		return SNew(SBox);
	}
	const auto Have = R.Mine->packs.find(KbuToUtf8(Id));
	const int32 Owned = Have == R.Mine->packs.end() ? 0 : Have->second;
	const bool bGuard = K->guarantee.has_value() || !K->guaranteeSeries.empty();
	const int32 Plain = K->cards - (bGuard ? 1 : 0);
	// 등급별 확률 한 줄: 색 칸 + 비율
	auto OddsRow = [](const FString& Title, const std::array<double, 6>& Odds) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		TSharedRef<SHorizontalBox> Nums = SNew(SHorizontalBox);
		for (int32 T = 4; T >= 0; --T) // 에픽부터, 확률만큼 넓은 칸
		{
			if (Odds[T] > 0.0)
			{
				Bar->AddSlot().FillWidth(FMath::Max(static_cast<float>(Odds[T]), 0.012f)).Padding(0, 0, 2, 0)[SNew(SBox).HeightOverride(22)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(ClubTierColor[T]))]];
			}
			Nums->AddSlot().FillWidth(1.0f).Padding(0, 0, 4, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(ClubTierColor[T], Odds[T] > 0.0 ? 1.0f : 0.2f))]]
					+ SHorizontalBox::Slot().AutoWidth()[Text(ClubTierKo[T], 15, KbuDim)]]
				+ SVerticalBox::Slot().AutoHeight()[Text(Odds[T] > 0.0 ? (Odds[T] < 0.1 ? FString::Printf(TEXT("%.1f%%"), Odds[T] * 100.0) : FString::Printf(TEXT("%.0f%%"), Odds[T] * 100.0)) : FString(TEXT("-")), 26, Odds[T] > 0.0 ? KbuInk : KbuDim, true)]];
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Text(Title, 18, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Bar]
			+ SVerticalBox::Slot().AutoHeight()[Nums];
	};
	TSharedRef<SVerticalBox> Odds = SNew(SVerticalBox);
	if (Plain > 0)
	{
		Odds->AddSlot().AutoHeight().Padding(0, 0, 0, 20)[OddsRow(FString::Printf(TEXT("보통 장 %d장 · 장마다 따로 뽑음"), Plain), kbu::cards::SlotOdds(std::nullopt))];
	}
	if (K->guarantee)
	{
		FString Title = FString::Printf(TEXT("보장 칸 1장 · %s 이상"), ClubTierKo[static_cast<int32>(*K->guarantee)]);
		if (!K->featured.empty())
		{
			const int32 Index = ClubIndexOf(K->featured);
			Title += FString::Printf(TEXT(" · %.0f%% 특집 %s"), K->featuredOdds * 100.0, Index != INDEX_NONE ? *ClubAll()[Index].Name : TEXT(""));
		}
		Odds->AddSlot().AutoHeight()[OddsRow(Title, kbu::cards::SlotOdds(K->guarantee))];
	}
	else if (!K->guaranteeSeries.empty())
	{
		Odds->AddSlot().AutoHeight()[Text(TEXT("보장 칸 1장 · 새 유니폼 판매 카드 14장 중 하나 (에픽 7 · 레어 7)"), 15, KbuInk, true)];
	}
	const int64 Coins = R.Mine->coins;
	FString Price;
	if (K->price > 0 && K->inShop)
	{
		Price = Coins >= K->price ? FString::Printf(TEXT("%s 코인 · 사면 %s 코인 남음"), *FText::AsNumber(K->price).ToString(), *FText::AsNumber(Coins - K->price).ToString())
			: FString::Printf(TEXT("%s 코인 · 코인이 %s 모자람"), *FText::AsNumber(K->price).ToString(), *FText::AsNumber(K->price - Coins).ToString());
	}
	// 팩 그림 아래 옅은 그림자 (바닥에 놓인 느낌)
	const TSharedRef<SWidget> PackPic = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ClubPackArt(Id, 560)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)[SNew(SBox).WidthOverride(300).HeightOverride(18)[SNew(SImage).Image(Picture(TEXT("club/glow_bottom.png"))).ColorAndOpacity(Hex(0x0B1118, 0.35f))]];
	if (bNarrow) // 보관함 줄에 그림이 크게 있으므로 글만
	{
		return Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(K->nameKo), 30, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(KbuToFString(K->note), 15, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 14)[Rule(Hex(0xCFD5DB))]
			+ SVerticalBox::Slot().AutoHeight()[Odds]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xEDF1F5)).Padding(FMargin(18, 12))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Wrap(Price.IsEmpty() ? FString(TEXT("상점에서 팔지 않는 팩 · 보상으로 받습니다")) : Price, 18, K->price > Coins && !Price.IsEmpty() ? Hex(ClubFitColor[2]) : KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Owned > 0 ? FString::Printf(TEXT("가진 팩 %d개"), Owned) : FString(TEXT("가진 팩 없음")), 15, KbuDim)]]], FMargin(24, 20));
	}
	return Paper(SNew(SBox).MinDesiredHeight(650)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[PackPic]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(K->nameKo), 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(KbuToFString(K->note), 16, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 14)[Rule(Hex(0xCFD5DB))]
			+ SVerticalBox::Slot().AutoHeight()[Odds]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xEDF1F5)).Padding(FMargin(20, 14))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Price.IsEmpty() ? FString(TEXT("상점에서 팔지 않는 팩 · 보상으로 받습니다")) : Price, 20, K->price > Coins && !Price.IsEmpty() ? Hex(ClubFitColor[2]) : KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Owned > 0 ? FString::Printf(TEXT("가진 팩 %d개 · 가진 팩에서 골라 엽니다"), Owned) : FString(TEXT("가진 팩 없음")), 15, KbuDim)]]]]], FMargin(28, 24));
}

// 상점: 왼쪽에 파는 팩과 가진 팩, 오른쪽에 고른 팩 자세히 (docs/34 §4.6)
TSharedRef<SWidget> SKbuUi::ClubShop()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	UKbuSession* S = Session;
	bool bFirst = ClubBuying.IsEmpty();
	// FC·더쇼처럼 큰 팩 그림을 가로 한 줄로 늘어놓고 좌우로 넘긴다. LB·RB: 팩 사기 / 내 팩
	constexpr float PackTall = 450.0f;
	const TSharedRef<SScrollBar> ShelfBar = SNew(SScrollBar).Orientation(Orient_Horizontal).Thickness(FVector2D(8, 8)).Padding(0);
	const FString ShelfKey = ClubShopTab == 0 ? TEXT("clubshop_buy") : TEXT("clubshop_mine");
	const TSharedRef<SScrollBox> Shelf = SNew(SScrollBox).Style(&Flat()).Orientation(Orient_Horizontal).ExternalScrollbar(ShelfBar)
		.OnUserScrolled_Lambda([this, ShelfKey](float Offset) { Scrolls.Add(ShelfKey, Offset); });
	int32 Count = 0;
	auto Put = [&](const FString& Id, const FString& Under, bool bShort, TFunction<void()> Run)
	{
		const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(Id));
		const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(FMargin(12, 12, 12, 10))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ClubPackArt(Id, PackTall)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[SNew(SBox).WidthOverride(FMath::RoundToFloat(PackTall * 2.0f / 3.0f))[Cut(K ? KbuToFString(K->nameKo) : Id, 21, KbuInk, true)]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Under, 19, bShort ? Hex(ClubFitColor[2]) : Hex(0x3A5F86), true)]];
		const TWeakPtr<SWidget> Self = Frame;
		Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, this] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : PeekOf.Pin() == Self.Pin() ? Hex(KbuNavy, 0.25f) : Hex(0xF8FAFB, 0.75f)); }));
		Frame->SetCursor(EMouseCursor::Hand);
		Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Frame, Run, TEXT("club_pack_") + Id, bFirst);
		Frame->GetMetaData<FKbuPick>()->Look = [this, Id] { return ClubPackLook(Id, true); };
		bFirst = false;
		Shelf->AddSlot().Padding(0, 6, 14, 6)[Frame];
		++Count;
	};
	if (ClubShopTab == 0)
	{
		for (const kbu::cards::PackKind& K : kbu::cards::PackKinds())
		{
			if (K.inShop && K.price > 0)
			{
				const FString Id = KbuToFString(K.id);
				Put(Id, FString::Printf(TEXT("%s 코인"), *FText::AsNumber(K.price).ToString()), Mine.coins < K.price, [this, S, Id] { ClubBuying = Id; bAnew = true; S->Message.Reset(); S->Touch(); });
			}
		}
	}
	else
	{
		for (const kbu::cards::PackKind& K : kbu::cards::PackKinds()) // 팩 목록 순서대로
		{
			const auto It = Mine.packs.find(K.id);
			if (It == Mine.packs.end() || It->second <= 0)
			{
				continue;
			}
			const FString Id = KbuToFString(K.id);
			Put(Id, FString::Printf(TEXT("× %d"), It->second), false, [this, Id] { ClubOpenPack(Id); });
		}
	}
	if (const float* Kept = Scrolls.Find(ShelfKey))
	{
		Shelf->SetScrollOffset(*Kept);
	}
	int32 Owned = 0;
	for (const auto& [Id, N] : Mine.packs)
	{
		Owned += FMath::Max(N, 0);
	}
	const TSharedRef<SWidget> ShelfArea = Count == 0
		? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(FMargin(6, 30))[Text(TEXT("가진 팩이 없습니다 · LB·RB 로 팩 사기"), 20, KbuDim)])
		: StaticCastSharedRef<SWidget>(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(PackTall + 112.0f)[Shelf]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).HeightOverride(8)[ShelfBar]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Text(ClubShopTab == 0 ? FString::Printf(TEXT("%d가지 · ← → 로 넘기기 · Enter 사기"), Count) : FString::Printf(TEXT("%d가지 · 모두 %d개 · ← → 로 넘기기 · Enter 열기"), Count, Owned), 16, KbuDim)]);
	const TSharedRef<SWidget> List = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[ClubTabRow({TEXT("팩 사기"), FString::Printf(TEXT("내 팩 %d"), Owned)}, ClubShopTab)]
		+ SVerticalBox::Slot().AutoHeight()[ShelfArea];

	TSharedRef<SWidget> Right = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
	TSharedRef<SWidget> Popup = SNullWidget::NullWidget;
	if (!ClubBuying.IsEmpty()) // 사기 확인 한 번
	{
		const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(ClubBuying));
		const bool bCan = K && Mine.coins >= K->price;
		auto Button = [this](const FString& Name, const FString& Key, TFunction<void()> Run, bool bStart)
		{
			const TSharedRef<SBorder> B = SNew(SBorder).BorderImage(White()).Padding(FMargin(34, 12))[Text(Name, 20, KbuInk, true)];
			const TWeakPtr<SWidget> Self = B;
			B->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xDCE1E6)); }));
			B->SetCursor(EMouseCursor::Hand);
			B->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
			Pickable(B, Run, Key, bStart);
			return B;
		};
		const FString Id = ClubBuying;
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		if (bCan)
		{
			Buttons->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("사기"), TEXT("club_buy_yes"), [this, S, Id] {
				FClubRun& Run = ClubRun();
				const auto Done = kbu::cards::BuyPack(*Run.Mine, KbuToUtf8(Id));
				ClubBuying.Reset();
				if (Done.Ok() && ClubKeep())
				{
					const kbu::cards::PackKind* P = kbu::cards::FindPack(KbuToUtf8(Id));
					S->Message = FString::Printf(TEXT("%s을(를) 샀습니다%s · 남은 코인 %s"), *ClubPackKo(Id), P && !P->bonus.empty() ? *FString::Printf(TEXT(" (덤 %s)"), *ClubPackKo(KbuToFString(P->bonus))) : TEXT(""),
						*FText::AsNumber(Run.Mine->coins).ToString());
				}
				else
				{
					S->Message = Done.Ok() ? FString(TEXT("저장하지 못했습니다")) : KbuToFString(Done.GetError().message);
				}
				bAnew = true;
				S->Touch();
			}, false)];
		}
		Buttons->AddSlot().AutoWidth()[Button(TEXT("취소"), TEXT("club_buy_no"), [this, S] { ClubBuying.Reset(); bAnew = true; S->Touch(); }, true)];
		Right = ClubPackLook(Id, true);
		const int64 Price = K ? K->price : 0;
		const FString Name = ClubPackKo(Id);
		auto Coin = [](const FString& Label, int64 V, const FLinearColor& C)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Label, 15, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FText::AsNumber(V).ToString(), 34, C, true)];
		};
		Popup = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0B1118, 0.55f))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(820)[Paper(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ClubPackArt(Id, 300)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("팩 사기"), 16, KbuDim, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(bCan ? FString::Printf(TEXT("%s%s %s 코인에 살까요?"), *Name, ClubObj(Name), *FText::AsNumber(Price).ToString())
						: FString::Printf(TEXT("코인이 %s 모자라 %s%s 살 수 없습니다"), *FText::AsNumber(Price - Mine.coins).ToString(), *Name, ClubObj(Name)), 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 22)[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[Coin(TEXT("가진 코인"), Mine.coins, KbuInk)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 14, 26, 0)[Text(TEXT("→"), 30, KbuDim, true)]
						+ SHorizontalBox::Slot().AutoWidth()[Coin(TEXT("사고 나면"), Mine.coins - Price, bCan ? Hex(0x2E8B57) : Hex(ClubFitColor[2]))]]
					+ SVerticalBox::Slot().AutoHeight()[Buttons]], FMargin(34, 30))]];
	}

	Pane = 0.0f;
	Mist = 0.9f;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 상점"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(KbuToFString(Mine.name), 16, KbuDim)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 10, 7)[Text(TEXT("가진 코인"), 16, KbuDim, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FText::AsNumber(Mine.coins).ToString(), 36, KbuInk, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 18)[Text(TEXT("확률은 사기 전에 오른쪽에 보입니다 · 팩 결과는 여는 순간 저장됩니다"), 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(1260)[List]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[Right]], {{EKbuPad::Prev, TEXT("팩 사기 / 내 팩")}}, Popup);
}

void SKbuUi::ClubOpenPack(const FString& Id)
{
	FClubRun& R = ClubRun();
	auto Got = kbu::cards::OpenPack(*R.Cat, *R.Mine, KbuToUtf8(Id));
	if (!Got)
	{
		Session->Message = KbuToFString(Got.GetError().message);
		Session->Touch();
		return;
	}
	if (!ClubKeep()) // 연 순간 저장
	{
		Session->Message = TEXT("팩 결과를 저장하지 못했습니다");
	}
	FClubOpened& O = ClubOpened();
	O.Pack = Id;
	O.Cards = std::move(Got).Value();
	O.RevealAt.Init(ClubNotYet, static_cast<int32>(O.Cards.size()));
	O.Sold = -1;
	ClubBackTo = 3;
	if (const kbu::cards::Season* Season = ClubSeason())
	{
		kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season); // 모으기 미션
		ClubKeep();
	}
	ClubPage = 4;
	bAnew = true;
	Session->Touch();
}

void SKbuUi::ClubFlip(bool bAll)
{
	FClubOpened& O = ClubOpened();
	const double Now = FPlatformTime::Seconds();
	for (int32 I = 0; I < O.RevealAt.Num(); ++I)
	{
		if (O.RevealAt[I] < ClubNotYet)
		{
			continue;
		}
		// 에픽 이상은 한 번 멈췄다 뒤집는다 (0.6초)
		O.RevealAt[I] = Now + (!bAll && O.Cards[I].tier >= kbu::cards::Tier::Epic ? 0.6 : 0.0);
		if (!bAll)
		{
			break;
		}
	}
	Session->Touch();
}

// 팩 열기: 어두운 바탕에 뒷면 카드가 놓이고, 고를 때마다 한 장씩 뒤집힌다 (docs/34 §4.6)
TSharedRef<SWidget> SKbuUi::ClubOpenView()
{
	FClubOpened& O = ClubOpened();
	const FClubRun& R = ClubRun();
	if (O.Cards.empty()) // 열어 둔 팩이 없으면 상점
	{
		ClubPage = 3;
		return ClubShop();
	}
	const int32 N = static_cast<int32>(O.Cards.size());
	const bool bMany = N > 3;
	const float Tall = N <= 1 ? 600.0f : N <= 3 ? 480.0f : 158.0f;
	const float Wide = FMath::RoundToFloat(Tall * 0.75f);
	const float Cell = bMany ? 166.0f : Wide + 60.0f; // 칸 폭을 같게 해 줄이 반듯하다
	const int32 Columns = bMany ? 10 : FMath::Max(N, 1);
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	for (int32 I = 0; I < N; ++I)
	{
		if (I % Columns == 0)
		{
			Grid->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, bMany ? 4 : 0)[SAssignNew(Line, SHorizontalBox)];
		}
		const kbu::cards::PulledCard& P = O.Cards[I];
		const int32 Index = ClubIndexOf(P.id);
		const int32 Tier = static_cast<int32>(P.tier);
		const bool bGlow = P.tier >= kbu::cards::Tier::Rare;
		const FLinearColor TierC = Hex(ClubTierColor[Tier]);
		auto Shown = [I] { return ClubOpened().RevealAt.IsValidIndex(I) && ClubOpened().RevealAt[I] <= FPlatformTime::Seconds(); };
		auto Waiting = [I] { const double T = ClubOpened().RevealAt.IsValidIndex(I) ? ClubOpened().RevealAt[I] : ClubNotYet; return T < ClubNotYet && T > FPlatformTime::Seconds(); };
		const float Edge = bMany ? 2.0f : 4.0f;
		// 뒷면: 만든 그림이 있으면 그것, 없으면 남색 바탕에 마름모
		const FSlateBrush* BackArt = Picture(TEXT("club/card_back.png"));
		const TSharedRef<SWidget> BackFace = BackArt->DrawAs == ESlateBrushDrawType::Image ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(BackArt)) : StaticCastSharedRef<SWidget>(SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x13263F))]
			+ SOverlay::Slot().VAlign(VAlign_Top)[SNew(SBox).HeightOverride(Tall * 0.7f)[SNew(SImage).Image(Picture(TEXT("club/glow_top.png"))).ColorAndOpacity(Hex(0x2C4A6E))]]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("◆"), FMath::Max(FMath::RoundToInt(Tall * 0.16f), 12), Hex(0xFFFFFF, 0.8f), true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("DIAMOND CLUB"), FMath::Max(FMath::RoundToInt(Tall * 0.04f), 8), Hex(KbuYellow), true)]]);
		// 레어 이상은 뒤집기 전에 테두리가 등급 색으로 빛나고, 에픽 이상은 멈추는 동안 깜박인다
		const TSharedRef<SBorder> Back = SNew(SBorder).BorderImage(White()).Padding(Edge)[BackFace];
		Back->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([bGlow, TierC, Waiting]
		{
			if (!bGlow)
			{
				return FSlateColor(Hex(0x5B6B7D));
			}
			const float Pulse = Waiting() ? 0.5f + 0.5f * FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * 18.0f) : 1.0f;
			return FSlateColor(FMath::Lerp(TierC, FLinearColor::White, 0.35f * (1.0f - Pulse)));
		}));
		Back->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		Back->SetRenderTransform(TAttribute<TOptional<FSlateRenderTransform>>::CreateLambda([Waiting] { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(Waiting() ? 1.04f : 1.0f)); }));
		// 앞면: 레어 이상은 등급 색 테두리
		const TSharedRef<SWidget> Card_ = Index != INDEX_NONE ? ClubCard(Index, Tall - (bGlow ? Edge * 2.0f : 0.0f)) : StaticCastSharedRef<SWidget>(SNew(SBox));
		const TSharedRef<SWidget> Face = bGlow ? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(TierC).Padding(Edge).HAlign(HAlign_Center)[Card_]) : Card_;
		// 둘레의 빛: 등급 색이 겹겹이 옅어진다 (레어 이상)
		const float Halo = bMany ? 5.0f : N <= 1 ? 60.0f : 34.0f;
		TSharedRef<SOverlay> Glow = SNew(SOverlay);
		if (bGlow)
		{
			Glow->AddSlot()[SNew(SImage).Image(Picture(TEXT("club/soft_halo.png"))).ColorAndOpacity(FLinearColor(TierC.R, TierC.G, TierC.B, bMany ? 0.7f : 0.95f))];
		}
		const bool bFresh = P.fresh;
		// 40장 팩은 새 카드를 작은 점으로 줄이고 중복은 받을 코인을 보인다
		const FString Under = P.featured ? FString(TEXT("특집 카드!")) : bFresh ? FString(bMany ? TEXT("● 새 카드") : TEXT("새 카드")) : (bMany ? FString(TEXT("중복 +")) : FString(TEXT("중복 · "))) + FText::AsNumber(kbu::cards::QuickSellValue(P.tier)).ToString() + (bMany ? FString() : FString(TEXT(" 코인")));
		const FLinearColor UnderColor = P.featured ? Hex(0xE8B923) : bFresh ? Hex(0x5BD08A, bMany ? 0.8f : 1.0f) : bMany ? Hex(KbuYellow) : Hex(0xAEB8C4);
		Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(Cell)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(Wide + Halo * 2.0f).HeightOverride(Tall + Halo * 2.0f)[SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBox).Visibility(bGlow ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Glow]]
				+ SOverlay::Slot().Padding(Halo)[SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Collapsed : EVisibility::Visible; })[Back]]
					+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Visible : EVisibility::Collapsed; })[Face]]]]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, bMany ? 0 : 6, 0, 0)[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Visible : EVisibility::Hidden; })
				[Text(Under, bMany ? 12 : 19, UnderColor, true)]]]];
	}

	// 아래: 뒤집기 / 다음 팩
	const FString Pack = O.Pack;
	int32 More = 0;
	if (R.Mine)
	{
		const auto Left = R.Mine->packs.find(KbuToUtf8(Pack));
		More = Left != R.Mine->packs.end() ? Left->second : 0;
	}
	const TSharedRef<SBorder> Go = SNew(SBorder).BorderImage(White()).Padding(FMargin(56, 15));
	const TWeakPtr<SWidget> Self = Go;
	Go->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xDCE1E6)); }));
	Go->SetContent(SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 24)).ColorAndOpacity(FSlateColor(KbuInk)).Text_Lambda([More, Pack, BackTo_ = ClubBackTo]
	{
		if (!ClubAllShown())
		{
			return FText::FromString(TEXT("한 장 뒤집기"));
		}
		const int32 Back = BackTo_;
		return FText::FromString(More > 0 && !Pack.IsEmpty() ? FString::Printf(TEXT("%s 하나 더 열기 (남은 %d)"), *ClubPackKo(Pack), More) : FString(Back == 8 ? TEXT("프로그램으로") : Back == 9 ? TEXT("컬렉션으로") : TEXT("상점으로")));
	}));
	const TFunction<void()> Run = [this, More, Pack]
	{
		if (!ClubAllShown())
		{
			ClubFlip(false);
		}
		else if (More > 0 && !Pack.IsEmpty())
		{
			ClubOpenPack(Pack);
		}
		else
		{
			ClubPage = ClubBackTo;
			bAnew = true;
			Session->Touch();
		}
	};
	Go->SetCursor(EMouseCursor::Hand);
	Go->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
	Pickable(Go, Run, TEXT("club_open_go"), true);

	int32 Fresh = 0;
	int32 Rare = 0;
	int64 Dup = 0;
	for (const kbu::cards::PulledCard& P : O.Cards)
	{
		Fresh += P.fresh ? 1 : 0;
		Rare += P.tier >= kbu::cards::Tier::Rare ? 1 : 0;
		Dup += P.fresh ? 0 : kbu::cards::QuickSellValue(P.tier);
	}
	// 다 뒤집은 뒤의 결과 요약
	auto Stat = [](const FString& Label, const FString& Value, const FLinearColor& C)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 8, 3)[Text(Label, 15, Hex(0xAEB8C4), true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(Value, 32, C, true)];
	};
	const TSharedRef<SWidget> Summary = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(28, 8))[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 30, 0)[Stat(TEXT("새 카드"), FString::FromInt(Fresh), Hex(0x5BD08A))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 30, 0)[Stat(TEXT("레어 이상"), FString::FromInt(Rare), Hex(ClubTierColor[3]))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 30, 0)[Stat(TEXT("중복"), FString::FromInt(N - Fresh), FLinearColor::White)]
		+ SHorizontalBox::Slot().AutoWidth()[Stat(O.Sold >= 0 ? TEXT("처분해 받은 코인") : TEXT("즉시 처분하면"), FText::AsNumber(O.Sold >= 0 ? O.Sold : Dup).ToString(), Hex(KbuYellow))]];
	const bool bDone = ClubAllShown();
	LeftMore.Reset();
	if (!bDone && N > 1)
	{
		LeftMore.Add({EKbuPad::X, TEXT("모두 뒤집기")});
	}
	if (O.Sold < 0 && bDone && Dup > 0)
	{
		LeftMore.Add({EKbuPad::Y, TEXT("중복 즉시 처분")});
	}
	Pane = 0.0f;
	bDark = true;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(Pack.IsEmpty() ? TEXT("보상 받기") : TEXT("팩 열기"), 32, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(Pack.IsEmpty() ? FString(ClubBackTo == 9 ? TEXT("컬렉션 보상") : TEXT("프로그램 보상")) : ClubPackKo(Pack), 18, Hex(KbuYellow), true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 10, 7)[Text(TEXT("가진 코인"), 16, Hex(0xAEB8C4), true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(R.Mine ? FText::AsNumber(R.Mine->coins).ToString() : FString(), 36, FLinearColor::White, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Pack.IsEmpty() ? TEXT("받은 카드는 바로 보관함에 들어갔습니다 · 보상 카드는 팔 수 없습니다") : TEXT("레어 이상은 뒤집기 전에 테두리가 등급 색으로 빛납니다"), 15, Hex(0xAEB8C4))]
		+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center).Padding(0, 0, 0, N <= 1 ? 30 : 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SOverlay)
				// 한 장 팩: 카드 뒤에 등급 색 둥근 빛
				+ SOverlay::Slot().HAlign(HAlign_Center)[SNew(SBox).Visibility(N <= 1 && O.Cards[0].tier >= kbu::cards::Tier::Rare ? EVisibility::HitTestInvisible : EVisibility::Collapsed).WidthOverride(1400).HeightOverride(Tall + 140.0f)
					[SNew(SImage).Image(Picture(TEXT("club/soft_radial.png"))).ColorAndOpacity(FLinearColor(Hex(ClubTierColor[static_cast<int32>(O.Cards[0].tier)]).R, Hex(ClubTierColor[static_cast<int32>(O.Cards[0].tier)]).G, Hex(ClubTierColor[static_cast<int32>(O.Cards[0].tier)]).B, 0.42f))]]
				+ SOverlay::Slot().HAlign(HAlign_Center)[Grid]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, bMany ? 10 : 20, 0, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[SNew(SBox).Visibility_Lambda([bPack = !Pack.IsEmpty()] { return bPack && ClubAllShown() ? EVisibility::Visible : EVisibility::Collapsed; })[Summary]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Go]]]);
}

bool SKbuUi::ClubOpenPad(EKbuPad Key)
{
	FClubOpened& O = ClubOpened();
	if (Key == EKbuPad::X)
	{
		ClubFlip(true);
		return true;
	}
	if (Key == EKbuPad::Y)
	{
		if (!ClubAllShown())
		{
			ClubFlip(true);
		}
		FClubRun& R = ClubRun();
		if (O.Sold < 0)
		{
			O.Sold = kbu::cards::SellDuplicates(*R.Cat, *R.Mine, O.Cards);
			ClubKeep();
			Session->Message = O.Sold > 0 ? FString::Printf(TEXT("중복 카드를 팔아 %s 코인을 받았습니다"), *FText::AsNumber(O.Sold).ToString()) : FString(TEXT("팔 중복 카드가 없습니다"));
			bAnew = true;
			Session->Touch();
		}
		return true;
	}
	return false;
}

// 화면 확인용: -KbuClubOpen=normal 이면 그 팩을 하나 열어 둔다, -KbuClubFlip=n 이면 n장 뒤집어 둔다
void SKbuUi::ClubShopTest()
{
	static bool bDone = false;
	if (bDone || !ClubRun().Mine)
	{
		return;
	}
	bDone = true;
	FString Buy;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubBuy="), Buy))
	{
		ClubBuying = Buy;
	}
	FString Open;
	if (FParse::Value(FCommandLine::Get(), TEXT("KbuClubOpen="), Open))
	{
		FClubRun& R = ClubRun();
		if (R.Mine->packs[KbuToUtf8(Open)] <= 0) // 화면 확인 파일이라 팩을 하나 넣어 둔다
		{
			R.Mine->packs[KbuToUtf8(Open)] = 1;
		}
		ClubOpenPack(Open);
		int32 Flip = 0;
		FParse::Value(FCommandLine::Get(), TEXT("KbuClubFlip="), Flip);
		FClubOpened& O = ClubOpened();
		for (int32 I = 0; I < Flip && I < O.RevealAt.Num(); ++I)
		{
			O.RevealAt[I] = 0.0;
		}
	}
}
