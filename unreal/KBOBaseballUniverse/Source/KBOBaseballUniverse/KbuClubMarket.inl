// 다이아몬드 클럽 시장·교환소 화면 (docs/34 §4.9·§4.10). KbuUi.cpp 끝에서 불러 화면 부품을 함께 쓴다.
// 시장 날짜는 경기를 마칠 때마다 하루 간다 (KbuClubGame.inl). 값은 구단 시드·카드·날짜로 정해진다.

#include "kbu/cards/club_market.hpp"

namespace
{
FString ClubCoins(int64 V)
{
	return FText::AsNumber(V).ToString();
}

// 시장 목록 한 줄의 거르기
bool ClubMarketKeep(const FClubCard& C, int32 Tier, int32 Pos, int32 Team)
{
	static const TCHAR* const PosGroups[] = {TEXT(""), TEXT("P"), TEXT("C"), TEXT("IF"), TEXT("OF")};
	if (Tier > 0 && C.Tier != 6 - Tier)
	{
		return false;
	}
	if (Pos > 0)
	{
		const bool bIn = C.Pos == TEXT("1B") || C.Pos == TEXT("2B") || C.Pos == TEXT("3B") || C.Pos == TEXT("SS");
		const bool bOut = C.Pos == TEXT("LF") || C.Pos == TEXT("CF") || C.Pos == TEXT("RF") || C.Pos == TEXT("DH");
		const FString G = C.Pos == TEXT("P") ? TEXT("P") : C.Pos == TEXT("C") ? TEXT("C") : bIn ? TEXT("IF") : bOut ? TEXT("OF") : TEXT("");
		if (G != PosGroups[Pos])
		{
			return false;
		}
	}
	return Team == 0 || C.Org == ClubTeamIds[Team - 1];
}
} // namespace

// 한 줄: OVR 칸(등급 색), 로고, 이름·포지션, 가진 장수, 오른쪽에 값
TSharedRef<SWidget> SKbuUi::ClubMarketRow(int32 Index, const FString& Right, const FString& Under, const FLinearColor& RightColor)
{
	const FClubCard& C = ClubAll()[Index];
	const auto Data = Session->Data();
	const int32 Have = ClubOwns(C.Id);
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(ClubTierColor[C.Tier])).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(52).HAlign(HAlign_Center)[Text(FString::FromInt(C.Ovr), 20, FLinearColor::White, true)]]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 8, 0)[SNew(SBox).WidthOverride(34).HAlign(HAlign_Center)[Badge(ClubMarkOf(Data, C.Org), 30)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Cut(C.Name, 19, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s · %s%s%s"), *C.Pos, ClubTierKo[C.Tier], C.Series == TEXT("live27") ? TEXT("") : *(TEXT(" · ") + C.SeriesKo), Have > 0 ? *FString::Printf(TEXT(" · 보유 %d장"), Have) : TEXT("")), 13, KbuDim)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 16, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Right, 19, RightColor, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Under, 13, KbuDim)]];
}

// 꺾은선 (시세): 값들을 가로로 고르게 놓고 노란 선으로 잇는다
class SKbuTrend : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuTrend) {}
	SLATE_ARGUMENT(TArray<double>, Values)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args) { Values = Args._Values; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(400, 180); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2D Size = G.GetLocalSize();
		const TArray<FVector2D> Base = {FVector2D(0, Size.Y - 1), FVector2D(Size.X, Size.Y - 1)};
		FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Base, ESlateDrawEffect::None, FLinearColor(0.75f, 0.79f, 0.83f), true, 2.0f);
		if (Values.Num() < 2)
		{
			return Layer + 1;
		}
		double Lo = Values[0];
		double Hi = Values[0];
		for (const double V : Values)
		{
			Lo = FMath::Min(Lo, V);
			Hi = FMath::Max(Hi, V);
		}
		TArray<FVector2D> Points;
		for (int32 I = 0; I < Values.Num(); ++I)
		{
			const double Part = Hi > Lo ? (Values[I] - Lo) / (Hi - Lo) : 0.5;
			Points.Add(FVector2D(8.0 + (Size.X - 16.0) * I / (Values.Num() - 1), Size.Y - 14.0 - (Size.Y - 28.0) * Part));
		}
		FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor(0.96f, 0.72f, 0.07f), true, 5.0f);
		return Layer + 2;
	}

private:
	TArray<double> Values;
};

// 시장 오른쪽 판 (시안 13): 카드, 이름, 가진 장수, 최근 8일 시세 선, 지금 사는 값·파는 값, 사기·팔기 (주문 걸기는 Y)
TSharedRef<SWidget> SKbuUi::ClubMarketLook(int32 Index)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const FClubCard& FC = ClubAll()[Index];
	const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(FC.Id));
	if (!C)
	{
		return SNullWidget::NullWidget;
	}
	if (ClubMarketCard != FC.Id) // 다른 카드로 옮기면 걸던 주문은 접는다
	{
		ClubMarketCard = FC.Id;
		ClubOrderSide = 0;
	}
	const kbu::cards::OrderBook Book = kbu::cards::BookOf(*C, Mine.seed, Mine.marketDay);
	const std::vector<kbu::cards::MarketDay> Days = kbu::cards::History(*C, Mine.seed, Mine.marketDay, 8);
	const kbu::cards::PriceRange Range = kbu::cards::RangeOf(C->tier);
	const int32 Have = ClubOwns(FC.Id);
	const int32 CanSell = ClubSellable(FC.Id);
	const bool bLast = kbu::cards::LastInLineup(Mine, C->id);
	TArray<double> Closes;
	for (const kbu::cards::MarketDay& D : Days)
	{
		Closes.Add(static_cast<double>(D.close));
	}
	auto Price = [](const FString& Label, int64 V)
	{
		return SNew(SBox).HeightOverride(34)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Label, 18, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(20).HeightOverride(20)[SNew(SImage).Image(Picture(TEXT("club/icon_coin.png")))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(ClubCoins(V), 19, KbuInk, true)]];
	};
	// 주문장 (위 셋): 사려는 값 · 팔려는 값
	auto BookSide = [](const FString& Title, const std::vector<std::pair<int64_t, int>>& Lines)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[Text(Title, 14, Hex(0x5B6878), true)];
		for (int32 K = 0; K < FMath::Min(static_cast<int32>(Lines.size()), 3); ++K)
		{
			Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(ClubCoins(Lines[K].first), 16, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth()[Text(FString::Printf(TEXT("%d장"), Lines[K].second), 14, Hex(0x5B6878), true)]];
		}
		return Box;
	};
	TSharedRef<SWidget> Act = SNullWidget::NullWidget;
	if (!FC.bTrade)
	{
		Act = Text(TEXT("보상 카드는 시장에서 거래할 수 없습니다"), 18, KbuDim, true);
	}
	else if (ClubOrderSide != 0)
	{
		const bool bBuy = ClubOrderSide == 1;
		const FString Keep = bBuy ? FString::Printf(TEXT("묶이는 코인 %s · 남는 코인 %s"), *ClubCoins(ClubOrderPrice), *ClubCoins(Mine.coins - ClubOrderPrice))
			: FString::Printf(TEXT("판매되면 받는 코인 %s (수수료 %s)"), *ClubCoins(kbu::cards::AfterFee(ClubOrderPrice)), *ClubCoins(ClubOrderPrice - kbu::cards::AfterFee(ClubOrderPrice)));
		Act = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFBE9B7)).Padding(FMargin(20, 14))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bBuy ? TEXT("구매 주문") : TEXT("판매 주문"), 20, KbuInk, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("◀"), 22, KbuDim, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(140).HAlign(HAlign_Center)[Text(ClubCoins(ClubOrderPrice), 30, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("▶"), 22, KbuDim, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Keep, 15, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(TEXT("←→ 가격 조정 · Y 구매/판매 전환 · Enter 주문 등록 · Esc 취소 · 경기를 마칠 때마다 하루가 지나고, 가격이 맞으면 체결됩니다"), 14, Hex(0x3A4656))]];
	}
	else if (ClubMarketTab == 2)
	{
		FString Back = TEXT("돌려받는 것 없음");
		for (const kbu::cards::MarketOrder& O : Mine.orders)
		{
			if (O.card == C->id)
			{
				Back = O.buy ? FString::Printf(TEXT("맡긴 코인 %s 돌려받음"), *ClubCoins(O.price)) : FString(TEXT("맡긴 카드 1장 돌려받음"));
				break;
			}
		}
		Act = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(Back, 16, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Enter 주문 취소"), 20, KbuInk, true)];
	}
	else
	{
		const bool bCanBuy = Mine.coins >= Book.BestSell();
		const bool bCanSell = CanSell > 0 && !bLast;
		const FString Id = FC.Id;
		Act = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 12, 0)[ClubDeed(TEXT("구매"), [this, Index] { ClubMarketBuy(Index); }, TEXT("club_mk_buy"), bCanBuy, false, bCanBuy ? FString() : FString(TEXT("코인 모자람")), 64)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[ClubDeed(TEXT("판매"), [this, Index] { ClubMarketAsk = 2; ClubMarketAskAt = Index; bAnew = true; Session->Message.Reset(); Session->Touch(); }, TEXT("club_mk_sell"), bCanSell, false, bCanSell ? FString() : FString(Have <= 0 ? TEXT("보유 카드 없음") : CanSell <= 0 ? TEXT("No Sell") : TEXT("편성의 마지막 한 장")), 64)];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ClubCard(Index, 210)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(24, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s · %s"), *FC.SeriesKo, ClubTierKo[FC.Tier]), 16, Hex(0x5B6878), true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(FC.Name, 40, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s · %s · %s · OVR %d"), *FC.TeamKo, *ClubPosKo(FC.Pos), *FC.Hand, FC.Ovr), 16, Hex(0x3A4656), true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Text(FString::Printf(TEXT("보유 %d장"), Have), 17, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 14, 0)[BookSide(TEXT("구매 주문가"), Book.buys)]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[BookSide(TEXT("판매 주문가"), Book.sells)]]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 6)[Text(FString::Printf(TEXT("최근 %d일 시세 · 값 범위 %s~%s"), static_cast<int32>(Days.size()), *ClubCoins(Range.low), *ClubCoins(Range.high)), 15, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(170)[SNew(SKbuTrend).Values(Closes)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[Price(TEXT("즉시 구매가"), Book.BestSell())]
		+ SVerticalBox::Slot().AutoHeight()[Price(TEXT("즉시 판매가 (수수료 10% 제외)"), kbu::cards::AfterFee(Book.BestBuy()))]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[Act];
}

// 시장 (시안 13): 표 (카드·OVR·사는 값·파는 값·오늘), 오른쪽에 고른 카드. 위 칩: 둘러보기 / 내 카드 팔기 / 내 주문·거래
TSharedRef<SWidget> SKbuUi::ClubMarket()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const TArray<FClubCard>& All = ClubAll();
	constexpr float RowTall = 84.0f;
	TArray<TSharedRef<SWidget>> Rows;
	TSharedRef<SWidget> Filters = SNullWidget::NullWidget;
	auto Cell = [](const FString& S, float W, int32 Size, const FLinearColor& C, EHorizontalAlignment H = HAlign_Right)
	{
		return SNew(SBox).WidthOverride(W).HAlign(H)[Text(S, Size, C, true)];
	};
	auto Head = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(96, 0, 0, 0)[Text(TEXT("카드"), 15, Hex(0x3A4656), true)]
		+ SHorizontalBox::Slot().AutoWidth()[Cell(TEXT("OVR"), 90, 15, Hex(0x3A4656), HAlign_Center)]
		+ SHorizontalBox::Slot().AutoWidth()[Cell(ClubMarketTab == 2 ? TEXT("주문") : TEXT("구매가"), 160, 15, Hex(0x3A4656))]
		+ SHorizontalBox::Slot().AutoWidth()[Cell(ClubMarketTab == 2 ? TEXT("등록일") : TEXT("판매가"), 170, 15, Hex(0x3A4656))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[Cell(TEXT("오늘"), 160, 15, Hex(0x3A4656))];
	auto AddRow = [&](int32 Index, const FString& A, const FString& B, const FLinearColor& BC, TFunction<void()> Run, const FString& Key)
	{
		const FClubCard& C = All[Index];
		const kbu::cards::Card* K = R.Cat->Find(KbuToUtf8(C.Id));
		const std::vector<kbu::cards::MarketDay> Two = K ? kbu::cards::History(*K, Mine.seed, Mine.marketDay, 2) : std::vector<kbu::cards::MarketDay>();
		const int64 Move = Two.size() == 2 ? Two[1].close - Two[0].close : 0;
		const TSharedRef<SWidget> Today = Move == 0 ? StaticCastSharedRef<SWidget>(Text(TEXT("–"), 18, Hex(0x5B6878), true))
			: StaticCastSharedRef<SWidget>(Text(FString::Printf(TEXT("%s %s"), Move > 0 ? TEXT("▲") : TEXT("▼"), *ClubCoins(FMath::Abs(Move))), 18, Move > 0 ? Hex(0x2E8B57) : Hex(0xC8193C), true));
		const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(3);
		const TWeakPtr<SWidget> Self = Frame;
		Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
		const int32 Have = ClubOwns(C.Id);
		Frame->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFFFFFF, 0.0f)).Padding(FMargin(10, 0))[SNew(SBox).HeightOverride(RowTall - 10)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ClubCard(Index, 70)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(22, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(C.Name, 22, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s · %s · %s%s"), *C.SeriesKo, *C.TeamKo, *ClubPosKo(C.Pos), Have > 0 ? *FString::Printf(TEXT(" · 보유 %d장"), Have) : TEXT("")), 15, Hex(0x3A4656), true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(FString::FromInt(C.Ovr), 90, 24, KbuInk, HAlign_Center)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(A, 160, 21, KbuInk)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(B, 170, 21, BC)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(SBox).WidthOverride(160).HAlign(HAlign_Right)[Today]]]]);
		Frame->SetCursor(EMouseCursor::Hand);
		Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Frame, Run, Key, Rows.IsEmpty());
		Frame->GetMetaData<FKbuPick>()->Look = [this, Index] { return ClubMarketLook(Index); };
		Frame->GetMetaData<FKbuPick>()->Top = Rows.Num() * RowTall;
		Frame->GetMetaData<FKbuPick>()->Tall = RowTall;
		Rows.Add(SNew(SBox).HeightOverride(RowTall)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f)[Frame]
			+ SVerticalBox::Slot().AutoHeight()[Rule(Hex(0xDDE2E8))]]);
	};
	TSharedRef<SWidget> Under = SNullWidget::NullWidget;
	if (ClubMarketTab < 2)
	{
		TArray<int32> Shown;
		for (int32 I = 0; I < All.Num(); ++I)
		{
			const FClubCard& C = All[I];
			if (!C.bTrade || (ClubMarketTab == 1 && ClubSellable(C.Id) <= 0) || !ClubMarketKeep(C, ClubMarketTier, ClubMarketPos, ClubMarketTeam))
			{
				continue;
			}
			Shown.Add(I);
		}
		Shown.Sort([&All](int32 A, int32 B) { return All[A].Ovr != All[B].Ovr ? All[A].Ovr > All[B].Ovr : All[A].Name < All[B].Name; });
		for (const int32 Index : Shown)
		{
			const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(All[Index].Id));
			const kbu::cards::OrderBook Book = kbu::cards::BookOf(*C, Mine.seed, Mine.marketDay);
			AddRow(Index, ClubCoins(Book.BestSell()), ClubCoins(kbu::cards::AfterFee(Book.BestBuy())), KbuInk, [this, Index] { ClubMarketBuy(Index); }, TEXT("club_mk_") + All[Index].Id);
		}
		if (Shown.IsEmpty())
		{
			Under = Text(ClubMarketTab == 1 ? TEXT("판매할 수 있는 카드가 없습니다") : TEXT("조건에 맞는 카드가 없습니다"), 18, KbuDim, true);
		}
		TArray<FString> Teams = {TEXT("전체")};
		for (const TCHAR* T : ClubTeamKo)
		{
			Teams.Add(T);
		}
		auto Pick = [this](int32& Field) { return [this, &Field](int32 I) { Field = I; Scrolls.Remove(TEXT("clubmarket")); Session->Touch(); }; };
		Filters = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("등급"), {TEXT("전체"), TEXT("레전더리"), TEXT("에픽"), TEXT("레어"), TEXT("스페셜"), TEXT("노말"), TEXT("베이스")}, ClubMarketTier, Pick(ClubMarketTier), false, 92)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("포지션"), {TEXT("전체"), TEXT("투수"), TEXT("포수"), TEXT("내야"), TEXT("외야")}, ClubMarketPos, Pick(ClubMarketPos), false, 66)]
			+ SHorizontalBox::Slot().AutoWidth()[Spin(TEXT("구단"), Teams, ClubMarketTeam, Pick(ClubMarketTeam), false, 66)];
	}
	else
	{
		for (int32 K = 0; K < static_cast<int32>(Mine.orders.size()); ++K)
		{
			const kbu::cards::MarketOrder& O = Mine.orders[K];
			const int32 Index = ClubIndexOf(O.card);
			if (Index != INDEX_NONE)
			{
				AddRow(Index, (O.buy ? TEXT("구매 ") : TEXT("판매 ")) + ClubCoins(O.price), FString::Printf(TEXT("%d일째"), O.day + 1), Hex(0x3A4656), [this, K] { ClubCancelOrder(K); }, FString::Printf(TEXT("club_mko_%d_"), K) + KbuToFString(O.card));
			}
		}
		// 최근 거래 (체결된 것)
		TSharedRef<SVerticalBox> Deals = SNew(SVerticalBox);
		Deals->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("등록한 주문 %d / %d · 최근 거래"), static_cast<int32>(Mine.orders.size()), kbu::cards::kMaxOrders), 16, Hex(0x5B6878), true)];
		int32 Shown = 0;
		for (auto It = Mine.deals.rbegin(); It != Mine.deals.rend() && Shown < 4; ++It, ++Shown)
		{
			const kbu::cards::Card* C = R.Cat->Find(It->card);
			const FLinearColor Tone = It->buy ? Hex(0x3A8DDE) : Hex(0x288653);
			Deals->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(30)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80)[Text(FString::Printf(TEXT("%d일째"), It->day + 1), 15, Hex(0x5B6878), true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(70)[Text(It->buy ? TEXT("구매") : TEXT("판매"), 15, Tone, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(C ? KbuToFString(C->nameKo) + FString::Printf(TEXT(" %d"), C->ovr) : FString(), 16, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text((It->buy ? TEXT("-") : TEXT("+")) + ClubCoins(It->price), 16, Tone, true)]]];
		}
		if (Mine.deals.empty())
		{
			Deals->AddSlot().AutoHeight()[Text(TEXT("아직 거래가 없습니다"), 15, KbuDim, true)];
		}
		Under = Deals;
		if (Mine.orders.empty())
		{
			Filters = Text(TEXT("등록한 주문이 없습니다 · 카드에서 Y로 주문을 등록합니다"), 16, Hex(0x3A4656), true);
		}
	}
	Pane = 0.0f;
	Mist = 0.9f;
	ClubFoot = FString::Printf(TEXT("시세는 경기를 마칠 때마다 바뀝니다 · 시장 %d일째"), Mine.marketDay + 1);
	TArray<TPair<EKbuPad, FString>> More;
	if (ClubMarketTab < 2)
	{
		More.Add({EKbuPad::Ok, TEXT("구매")});
		More.Add({EKbuPad::X, TEXT("판매")});
		More.Add({EKbuPad::Y, TEXT("주문 등록")});
	}
	else
	{
		More.Add({EKbuPad::Ok, TEXT("주문 취소")});
	}
	const TSharedRef<SWidget> Table = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.96f)).Padding(FMargin(24, 20))[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 24, 0)[ClubChips({TEXT("둘러보기"), TEXT("내 카드 판매"), TEXT("내 주문·거래")}, ClubMarketTab, [this](int32 I) { ClubMarketTab = I; Scrolls.Reset(); bAnew = true; Session->Message.Reset(); Session->Touch(); }, TEXT("club_mtab"))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Filters]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 6)[Head]
		+ SVerticalBox::Slot().FillHeight(ClubMarketTab == 2 ? 0.6f : 1.0f)[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(SNew(SBox)) : Listed(Rows, TEXT("clubmarket"), -1, nullptr, RowTall)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Under]];
	// 즉시 구매·판매 확인 창 (상점 팩 구매 창과 같은 모양)
	TSharedRef<SWidget> Popup = SNullWidget::NullWidget;
	const kbu::cards::Card* AskCard = ClubMarketAsk != 0 && All.IsValidIndex(ClubMarketAskAt) ? R.Cat->Find(KbuToUtf8(All[ClubMarketAskAt].Id)) : nullptr;
	if (AskCard)
	{
		const bool bBuy = ClubMarketAsk == 1;
		const kbu::cards::OrderBook Book = kbu::cards::BookOf(*AskCard, Mine.seed, Mine.marketDay);
		const int64 Price = bBuy ? Book.BestSell() : kbu::cards::AfterFee(Book.BestBuy());
		const bool bCan = bBuy ? Mine.coins >= Price : ClubSellable(All[ClubMarketAskAt].Id) > 0 && !kbu::cards::LastInLineup(Mine, AskCard->id);
		const FString Name = All[ClubMarketAskAt].Name;
		const FString Verb = bBuy ? TEXT("구매") : TEXT("판매");
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		if (bCan)
		{
			Buttons->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(220)[ClubDeed(Verb, [this] { ClubMarketDeal(); }, TEXT("club_mk_yes"), true, false, FString(), 60)]];
		}
		Buttons->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(220)[ClubDeed(TEXT("취소"), [this] { ClubMarketAsk = 0; bAnew = true; Session->Touch(); }, TEXT("club_mk_no"), false, true, FString(), 60)]];
		const FString Ask = bCan ? FString::Printf(TEXT("%s 카드를 %s 코인에 %s할까요?"), *Name, *ClubCoins(Price), *Verb)
			: bBuy ? FString::Printf(TEXT("코인이 %s 모자라 %s 카드를 구매할 수 없습니다"), *ClubCoins(Price - Mine.coins), *Name)
			: FString::Printf(TEXT("%s 카드는 판매할 수 없습니다 (편성의 마지막 한 장, No Sell, 또는 보유하지 않음)"), *Name);
		Popup = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0B1118, 0.55f))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(900)[ClubPanel(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ClubCard(ClubMarketAskAt, 300)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(bBuy ? TEXT("시장 · 즉시 구매") : TEXT("시장 · 즉시 판매"), 16, Hex(0x5B6878), true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Ask, 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 28, 0, 0)[Buttons]], FMargin(34, 30), true)]];
	}
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Table]
		+ SHorizontalBox::Slot().AutoWidth().Padding(46, 0, 0, 0)[SNew(SBox).WidthOverride(580)[ClubPanel(SAssignNew(PeekBox, SBox).VAlign(VAlign_Fill), FMargin(34, 28), true)]], More, Popup);
}

// 구매는 확인 창부터 (Enter 한 번에 바로 사지 않게)
void SKbuUi::ClubMarketBuy(int32 Index)
{
	ClubMarketAsk = 1;
	ClubMarketAskAt = Index;
	bAnew = true;
	Session->Message.Reset();
	Session->Touch();
}

void SKbuUi::ClubMarketDeal()
{
	FClubRun& R = ClubRun();
	const int32 Index = ClubMarketAskAt;
	const bool bBuy = ClubMarketAsk == 1;
	ClubMarketAsk = 0;
	bAnew = true;
	if (!ClubAll().IsValidIndex(Index))
	{
		Session->Touch();
		return;
	}
	const FClubCard& FC = ClubAll()[Index];
	if (!bBuy)
	{
		const kbu::cards::Card* SC = R.Cat->Find(KbuToUtf8(FC.Id));
		if (!SC)
		{
			return;
		}
		const int64 Got = kbu::cards::AfterFee(kbu::cards::BookOf(*SC, R.Mine->seed, R.Mine->marketDay).BestBuy());
		const auto S = kbu::cards::SellNow(*R.Cat, *R.Mine, SC->id);
		if (S.Ok())
		{
			if (const kbu::cards::Season* Season = ClubSeason())
			{
				kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
			}
			ClubKeep();
			Session->Message = FString::Printf(TEXT("%s 카드를 판매해 %s 코인을 받았습니다 (수수료 10%%)"), *FC.Name, *ClubCoins(Got));
		}
		else
		{
			Session->Message = KbuToFString(S.GetError().message);
		}
		Session->Touch();
		return;
	}
	const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(FC.Id));
	if (!C)
	{
		return;
	}
	const int64 Price = kbu::cards::BookOf(*C, R.Mine->seed, R.Mine->marketDay).BestSell();
	const auto S = kbu::cards::BuyNow(*R.Cat, *R.Mine, C->id);
	if (!S.Ok())
	{
		Session->Message = KbuToFString(S.GetError().message);
		Session->Touch();
		return;
	}
	if (const kbu::cards::Season* Season = ClubSeason())
	{
		kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	}
	ClubKeep();
	Session->Message = FString::Printf(TEXT("%s 카드를 %s 코인에 구매했습니다"), *FC.Name, *ClubCoins(Price));
	Session->Touch();
}

void SKbuUi::ClubCancelOrder(int32 Index)
{
	FClubRun& R = ClubRun();
	if (kbu::cards::CancelOrder(*R.Mine, static_cast<std::size_t>(Index)).Ok())
	{
		ClubKeep();
		Session->Message = TEXT("주문을 취소하고 맡긴 것을 돌려받았습니다");
		bAnew = true;
	}
	Session->Touch();
}

bool SKbuUi::ClubMarketPad(EKbuPad Key)
{
	FClubRun& R = ClubRun();
	if (ClubMarketAsk != 0) // 확인 창: Enter 는 창 단추가, Esc 는 창 닫기가 받는다
	{
		return Key == EKbuPad::X || Key == EKbuPad::Y;
	}
	if (ClubMarketTab >= 2 || ClubMarketCard.IsEmpty())
	{
		return false;
	}
	const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(ClubMarketCard));
	if (!C || !kbu::cards::Tradable(*C))
	{
		return false;
	}
	const kbu::cards::OrderBook Book = kbu::cards::BookOf(*C, R.Mine->seed, R.Mine->marketDay);
	const kbu::cards::PriceRange Range = kbu::cards::RangeOf(C->tier);
	auto Done = [this](const auto& S, const FString& Good)
	{
		if (S.Ok())
		{
			ClubKeep();
			Session->Message = Good;
		}
		else
		{
			Session->Message = KbuToFString(S.GetError().message);
		}
		Session->Touch();
	};
	if (ClubOrderSide != 0)
	{
		if (Key == EKbuPad::Left || Key == EKbuPad::Right)
		{
			const int64 Step = ClubOrderPrice < 100 ? 1 : ClubOrderPrice < 1000 ? 5 : ClubOrderPrice < 10000 ? 25 : 100;
			ClubOrderPrice = FMath::Clamp<int64>(ClubOrderPrice + (Key == EKbuPad::Right ? Step : -Step), Range.low, Range.high);
			Session->Touch();
			return true;
		}
		if (Key == EKbuPad::Y)
		{
			ClubOrderSide = 3 - ClubOrderSide;
			ClubOrderPrice = ClubOrderSide == 1 ? Book.BestBuy() : Book.BestSell();
			Session->Touch();
			return true;
		}
		if (Key == EKbuPad::Ok)
		{
			const bool bBuy = ClubOrderSide == 1;
			const auto S = kbu::cards::PlaceOrder(*R.Cat, *R.Mine, C->id, bBuy, ClubOrderPrice);
			if (S.Ok())
			{
				ClubOrderSide = 0;
			}
			Done(S, FString::Printf(TEXT("%s 주문을 %s 코인에 등록했습니다 · 경기를 마칠 때마다 하루가 지납니다"), bBuy ? TEXT("구매") : TEXT("판매"), *ClubCoins(ClubOrderPrice)));
			return true;
		}
		if (Key == EKbuPad::Back)
		{
			ClubOrderSide = 0;
			Session->Touch();
			return true;
		}
		return false;
	}
	if (Key == EKbuPad::X)
	{
		const int32 At = ClubAll().IndexOfByPredicate([this](const FClubCard& X_) { return X_.Id == ClubMarketCard; });
		if (At == INDEX_NONE || ClubSellable(ClubMarketCard) <= 0)
		{
			Session->Message = ClubOwns(ClubMarketCard) > 0 ? TEXT("보상으로 받은 카드는 판매할 수 없습니다 (No Sell)") : TEXT("판매할 보유 카드가 없습니다");
			Session->Touch();
			return true;
		}
		ClubMarketAsk = 2;
		ClubMarketAskAt = At;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if (Key == EKbuPad::Y)
	{
		const bool bSell = ClubMarketTab == 1 && ClubSellable(ClubMarketCard) > 0;
		ClubOrderSide = bSell ? 2 : 1;
		ClubOrderPrice = bSell ? Book.BestSell() : Book.BestBuy();
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	return false;
}

// ---- 교환소 ----

int32 SKbuUi::ClubSpare(const FString& Id) const
{
	const FClubRun& R = ClubRun();
	const std::string Key = KbuToUtf8(Id);
	const auto It = R.Mine->owned.find(Key);
	const int32 Have = It == R.Mine->owned.end() ? 0 : It->second;
	const kbu::cards::Lineup& L = R.Mine->lineup;
	auto In = [&Key](const auto& List) { return std::find(List.begin(), List.end(), Key) != List.end(); };
	const bool bUsed = In(L.order) || In(L.bench) || In(L.rotation) || In(L.bullpen);
	return FMath::Max(FMath::Min(Have - (bUsed ? 1 : 0), ClubSellable(Id)), 0);
}

// 교환소 (시안 14): 왼쪽 교환 목록과 점수표, 가운데 넣을 수 있는 카드, 오른쪽 받을 것과 채운 점수
TSharedRef<SWidget> SKbuUi::ClubExchange()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const TArray<FClubCard>& All = ClubAll();
	const kbu::cards::Season* Season = ClubSeason();
	const std::vector<kbu::cards::ExchangeOffer> Offers = Season ? kbu::cards::ExchangeOffers(*Season) : std::vector<kbu::cards::ExchangeOffer>();
	if (Offers.empty())
	{
		return Full(Text(TEXT("교환소를 열 수 없습니다 (시즌 자료 없음)"), 20, KbuDim), {});
	}
	ClubExTab = FMath::Clamp(ClubExTab, 0, static_cast<int32>(Offers.size()) - 1);
	const kbu::cards::ExchangeOffer& O = Offers[ClubExTab];
	const bool bTaken = kbu::cards::OfferTaken(Mine, O);
	const FString From = O.from ? FString(ClubTierKo[static_cast<int32>(*O.from)]) : FString(TEXT("아무"));
	auto Dot = [](int32 Tier)
	{
		return SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(ClubTierColor[FMath::Clamp(Tier, 0, 5)]))];
	};
	auto PrizeKo = [&R](const kbu::cards::ExchangeOffer& E)
	{
		const kbu::cards::Card* C = E.card.empty() ? nullptr : R.Cat->Find(E.card);
		return C ? FString::Printf(TEXT("%s (원년 1982) · 한 번만"), *KbuToFString(C->nameKo)) : KbuToFString(E.nameKo);
	};
	auto Title = [](const kbu::cards::ExchangeOffer& E, const kbu::cards::Catalog& Cat)
	{
		const kbu::cards::Card* C = E.card.empty() ? nullptr : Cat.Find(E.card);
		return C ? KbuToFString(C->nameKo) : E.from ? FString::Printf(TEXT("%s → %s"), ClubTierKo[static_cast<int32>(*E.from)], ClubTierKo[FMath::Min(static_cast<int32>(*E.from) + 1, 5)]) : KbuToFString(E.nameKo);
	};

	// 담은 카드의 점수
	int64 Points = 0;
	int32 Count = 0;
	for (const auto& [Id, N] : ClubBasket)
	{
		if (const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(Id)))
		{
			Points += static_cast<int64>(kbu::cards::ExchangePoints(C->ovr)) * N;
			Count += N;
		}
	}
	const bool bFull = !bTaken && Points >= O.cost;

	// 왼쪽: 교환 목록 (Enter 로 고른다) + 카드 한 장 점수표
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(22, 18, 22, 8)[Text(TEXT("교환"), 15, Hex(0x5B6878), true)];
	for (int32 K = 0; K < static_cast<int32>(Offers.size()); ++K)
	{
		const kbu::cards::ExchangeOffer& E = Offers[K];
		const int32 PrizeAt = E.card.empty() ? INDEX_NONE : ClubIndexOf(E.card);
		const TSharedRef<SWidget> OfferArt = PrizeAt != INDEX_NONE ? ClubCard(PrizeAt, 88) : ClubPackArt(KbuToFString(E.pack), 88);
		const int32 FromTier = E.from ? static_cast<int32>(*E.from) : -1;
		const kbu::cards::PackKind* Pk = E.pack.empty() ? nullptr : kbu::cards::FindPack(E.pack);
		const int32 ToTier = Pk && Pk->guarantee ? static_cast<int32>(*Pk->guarantee) : -1;
		const bool bDone = kbu::cards::OfferTaken(Mine, E);
		TSharedRef<SHorizontalBox> Line1 = SNew(SHorizontalBox);
		if (FromTier >= 0)
		{
			Line1->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Dot(FromTier)];
		}
		Line1->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(FString::Printf(TEXT("%s 카드로 %s점"), FromTier >= 0 ? ClubTierKo[FromTier] : TEXT("아무"), *ClubCoins(E.cost)), 21, KbuInk, true)];
		TSharedRef<SHorizontalBox> Line2 = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(TEXT("→"), 16, Hex(0x3A4656), true)];
		if (ToTier >= 0)
		{
			Line2->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Dot(ToTier)];
		}
		Line2->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(bDone ? PrizeKo(E) + TEXT(" · 받음") : PrizeKo(E), 16, Hex(0x3A4656), true)];
		const bool bOn = K == ClubExTab;
		const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(4);
		const TWeakPtr<SWidget> Self = Frame;
		Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bOn] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : bOn ? Hex(KbuYellow, 0.55f) : FLinearColor::Transparent); }));
		Frame->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bOn ? FLinearColor::White : Hex(0xFFFFFF, 0.0f)).Padding(FMargin(18, 10))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(70).HAlign(HAlign_Center)[OfferArt]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(16, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Line1]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Line2]]]);
		const TFunction<void()> Run = [this, K] { ClubExTab = K; ClubBasket.Reset(); bClubExSure = false; Scrolls.Reset(); bAnew = true; Session->Message.Reset(); Session->Touch(); };
		Frame->SetCursor(EMouseCursor::Hand);
		Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Frame, Run, FString::Printf(TEXT("club_exo_%d"), K), false);
		Left->AddSlot().AutoHeight()[Frame];
		Left->AddSlot().AutoHeight().Padding(22, 0)[Rule(Hex(0xE3E7EB))];
	}
	// 등급별 OVR 범위와 장당 점수 (판매 카드에서 센다)
	int32 Lo[6] = {999, 999, 999, 999, 999, 999};
	int32 Hi[6] = {0, 0, 0, 0, 0, 0};
	for (const FClubCard& C : All)
	{
		if (C.bTrade)
		{
			Lo[C.Tier] = FMath::Min(Lo[C.Tier], C.Ovr);
			Hi[C.Tier] = FMath::Max(Hi[C.Tier], C.Ovr);
		}
	}
	TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
	Table->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Text(TEXT("카드 한 장 점수 (OVR이 높을수록 높음)"), 15, Hex(0x5B6878), true)];
	for (int32 T = 0; T < 6; ++T)
	{
		const bool bUsed = O.from ? static_cast<int32>(*O.from) == T : true;
		const bool bAny = std::any_of(Offers.begin(), Offers.end(), [T](const kbu::cards::ExchangeOffer& E) { return E.from && static_cast<int32>(*E.from) == T; });
		if ((!bAny && O.from) || Lo[T] > Hi[T])
		{
			continue;
		}
		const FLinearColor Ink = bUsed ? KbuInk : Hex(0x8A96A3);
		Table->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Dot(T)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(88)[Text(ClubTierKo[T], 16, Ink, true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("OVR %d~%d"), Lo[T], Hi[T]), 15, Ink, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s~%s점"), *ClubCoins(kbu::cards::ExchangePoints(Lo[T])), *ClubCoins(kbu::cards::ExchangePoints(Hi[T]))), 16, Ink, true)]];
	}
	Table->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Wrap(O.from ? TEXT("같은 등급 카드만 넣을 수 있습니다. 교환은 몇 번이든 할 수 있습니다.") : TEXT("베이스~레전더리 아무 카드나 넣을 수 있습니다. 보상 카드는 안 됩니다."), 15, Hex(0x3A4656), true)];
	Left->AddSlot().FillHeight(1.0f);
	Left->AddSlot().AutoHeight().Padding(22, 14, 22, 18)[Table];

	// 가운데: 넣을 수 있는 카드 (편성의 마지막 한 장은 안 보인다). 담은 장수는 노란 틀과 동그라미
	TArray<int32> Shown;
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(All[I].Id));
		if (C && kbu::cards::ExchangeAccepts(O, *C) && ClubSpare(All[I].Id) > 0)
		{
			Shown.Add(I);
		}
	}
	Shown.Sort([&All](int32 A, int32 B) { return All[A].Ovr != All[B].Ovr ? All[A].Ovr < All[B].Ovr : All[A].Name < All[B].Name; });
	constexpr int32 Columns = 4;
	constexpr float Tall = 210.0f;
	const float Step = Tall + 12.0f + 76.0f + 14.0f;
	TArray<TSharedRef<SWidget>> Rows;
	for (int32 Row = 0; Row * Columns < Shown.Num(); ++Row)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (int32 K = 0; K < Columns; ++K)
		{
			const int32 At = Row * Columns + K;
			if (!Shown.IsValidIndex(At))
			{
				Line->AddSlot().FillWidth(1.0f);
				continue;
			}
			const int32 Index = Shown[At];
			const FClubCard& C = All[Index];
			const int32 Spare = ClubSpare(C.Id);
			const int32* In = ClubBasket.Find(C.Id);
			const int32 N = In ? *In : 0;
			TSharedRef<SOverlay> Face = SNew(SOverlay) + SOverlay::Slot()[ClubCard(Index, Tall)];
			if (N > 0)
			{
				Face->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(-12, -12, 0, 0)[SNew(SBox).WidthOverride(36).HeightOverride(36)[SNew(SBorder).BorderImage(ClubRound()).BorderBackgroundColor(Hex(KbuYellow)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(FString::FromInt(N), 18, KbuInk, true)]]];
			}
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(6)[Face];
			const TWeakPtr<SWidget> Self = Frame;
			const bool bIn = N > 0;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bIn] { return FSlateColor(Hot(Self) ? KbuInk : bIn ? Hex(KbuYellow) : FLinearColor::Transparent); }));
			Frame->SetCursor(EMouseCursor::Hand);
			Pickable(Frame, TFunction<void()>([this, Index] { ClubBasketAdd(Index, 1); }), TEXT("club_ex_") + C.Id, At == 0);
			const auto Spot = Frame->GetMetaData<FKbuPick>();
			Spot->Top = Row * Step;
			Spot->Tall = Step;
			Line->AddSlot().FillWidth(1.0f)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Frame]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Cut(C.Name, 19, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("OVR %d · 장당 %s점"), C.Ovr, *ClubCoins(kbu::cards::ExchangePoints(C.Ovr))), 13, Hex(0x3A4656), true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FString::Printf(TEXT("넣음 %d / 보유 %d"), N, Spare), 13, N > 0 ? KbuInk : Hex(0x3A4656), true)]];
		}
		Rows.Add(SNew(SBox).HeightOverride(Step).VAlign(VAlign_Top)[Line]);
	}
	const TSharedRef<SWidget> Grid = Shown.IsEmpty()
		? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(FMargin(4, 20))[Wrap(FString::Printf(TEXT("넣을 수 있는 %s 카드가 없습니다 · 편성의 마지막 한 장과 보상 카드는 넣을 수 없습니다"), *From), 18, KbuDim, true)])
		: Listed(Rows, TEXT("clubex"), -1, nullptr, Step);
	const TSharedRef<SWidget> Middle = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("넣을 수 있는 카드"), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom).Padding(14, 0, 0, 3)[Cut(FString::Printf(TEXT("%s · 편성의 마지막 한 장은 제외"), O.from ? *FString::Printf(TEXT("%s 카드만"), *From) : TEXT("보상 카드 빼고 모두")), 15, Hex(0x3A4656), true)]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Grid], FMargin(28, 24));

	// 오른쪽: 받을 것, 채운 점수, 단추
	const int32 PrizeIndex = O.card.empty() ? INDEX_NONE : ClubIndexOf(O.card);
	const kbu::cards::PackKind* Pack = O.pack.empty() ? nullptr : kbu::cards::FindPack(O.pack);
	const TSharedRef<SWidget> PrizeArt = PrizeIndex != INDEX_NONE ? ClubCard(PrizeIndex, 210) : ClubPackArt(KbuToFString(O.pack), 210);
	const FString PrizeName = PrizeIndex != INDEX_NONE ? FString::Printf(TEXT("%s · OVR %d"), *All[PrizeIndex].Name, All[PrizeIndex].Ovr) : (Pack ? KbuToFString(Pack->nameKo) : KbuToFString(O.nameKo)) + TEXT(" 1개");
	const FString PrizeSub = PrizeIndex != INDEX_NONE ? FString(TEXT("원년 1982 · 한 번만 받을 수 있음"))
		: Pack ? FString::Printf(TEXT("카드 %d장%s"), Pack->cards, Pack->guarantee ? *FString::Printf(TEXT(" · %s 이상 1장 보장"), ClubTierKo[static_cast<int32>(*Pack->guarantee)]) : TEXT("")) : FString();
	const double Fill = O.cost > 0 ? FMath::Clamp(static_cast<double>(Points) / static_cast<double>(O.cost), 0.0, 1.0) : 0.0;
	const FString Button = bTaken ? FString(TEXT("이미 받았습니다")) : bClubExSure ? FString(TEXT("한 번 더 누르면 교환")) : FString(TEXT("교환하기"));
	const TSharedRef<SWidget> Right = ClubPanel(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("교환"), 15, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight()[Cut(Title(O, *R.Cat), 38, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s 카드로 %s점 채우기"), *From, *ClubCoins(O.cost)), 17, Hex(0x3A4656), true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 18, 0, 10)[PrizeArt]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Cut(PrizeName, 24, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(PrizeSub, 15, Hex(0x3A4656), true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 8)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("넣은 카드 %d장"), Count), 18, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(ClubCoins(Points), 28, bFull ? Hex(0x288653) : KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(4, 0, 0, 3)[Text(FString::Printf(TEXT("/ %s점"), *ClubCoins(O.cost)), 17, Hex(0x3A4656), true)]]
		+ SVerticalBox::Slot().AutoHeight()[ClubPieces(Fill, 10, 14)]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Wrap(bClubExSure ? TEXT("넣은 카드는 없어지고 되돌릴 수 없습니다") : TEXT("넣은 카드는 없어집니다 · 넘친 점수는 돌려받지 않습니다"), 15, bClubExSure ? Hex(0xC8193C) : Hex(0x3A4656), true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[ClubDeed(Button, [this] { ClubExchangePad(EKbuPad::Y); }, TEXT("club_ex_do"), bFull, false, FString(), 56)]
		+ SVerticalBox::Slot().AutoHeight()[ClubDeed(TEXT("자동으로 채우기"), [this] { ClubExFill(); }, TEXT("club_ex_fill"), false, false, FString(), 56)], FMargin(30, 24), true);

	Pane = 0.0f;
	Mist = 0.9f;
	ClubFoot.Reset();
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(440)[ClubPanel(Left, FMargin(0))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(20, 0)[Middle]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(440)[Right]],
		{{EKbuPad::Ok, TEXT("한 장 넣기")}, {EKbuPad::Back, TEXT("한 장 빼기")}, {EKbuPad::X, TEXT("자동으로 채우기")}, {EKbuPad::Y, TEXT("교환하기")}});
}

// 자동으로 채우기: 점수가 낮은 남는 카드부터 넣어 모자란 점수를 채운다
void SKbuUi::ClubExFill()
{
	FClubRun& R = ClubRun();
	const TArray<FClubCard>& All = ClubAll();
	const kbu::cards::Season* Season = ClubSeason();
	const std::vector<kbu::cards::ExchangeOffer> Offers = Season ? kbu::cards::ExchangeOffers(*Season) : std::vector<kbu::cards::ExchangeOffer>();
	if (!Offers.size() || ClubExTab < 0 || ClubExTab >= static_cast<int32>(Offers.size()))
	{
		return;
	}
	const kbu::cards::ExchangeOffer& O = Offers[ClubExTab];
	if (kbu::cards::OfferTaken(*R.Mine, O))
	{
		Session->Message = TEXT("이미 받은 교환입니다");
		Session->Touch();
		return;
	}
	int64 Points = 0;
	for (const auto& [Id, N] : ClubBasket)
	{
		if (const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(Id)))
		{
			Points += static_cast<int64>(kbu::cards::ExchangePoints(C->ovr)) * N;
		}
	}
	TArray<int32> Pool;
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(All[I].Id));
		if (C && kbu::cards::ExchangeAccepts(O, *C) && ClubSpare(All[I].Id) > 0)
		{
			Pool.Add(I);
		}
	}
	Pool.Sort([&All](int32 A, int32 B) { return All[A].Ovr != All[B].Ovr ? All[A].Ovr < All[B].Ovr : All[A].Name < All[B].Name; });
	int32 Added = 0;
	for (const int32 I : Pool)
	{
		const int32 Room = ClubSpare(All[I].Id) - (ClubBasket.Contains(All[I].Id) ? ClubBasket[All[I].Id] : 0);
		for (int32 K = 0; K < Room && Points < O.cost; ++K)
		{
			ClubBasket.FindOrAdd(All[I].Id) += 1;
			Points += kbu::cards::ExchangePoints(All[I].Ovr);
			++Added;
		}
		if (Points >= O.cost)
		{
			break;
		}
	}
	bClubExSure = false;
	Session->Message = Points >= O.cost ? FString::Printf(TEXT("카드 %d장을 더 넣어 %s점을 채웠습니다 · Y로 교환합니다"), Added, *ClubCoins(Points))
		: FString::Printf(TEXT("남는 카드를 다 넣어도 %s점이 모자랍니다"), *ClubCoins(O.cost - Points));
	bAnew = true;
	Session->Touch();
}

void SKbuUi::ClubBasketAdd(int32 Index, int32 Delta)
{
	const FClubCard& C = ClubAll()[Index];
	const int32 Spare = ClubSpare(C.Id);
	int32& N = ClubBasket.FindOrAdd(C.Id);
	N = FMath::Clamp(N + Delta, 0, Spare);
	if (N == 0)
	{
		ClubBasket.Remove(C.Id);
	}
	bClubExSure = false;
	Session->Message = Delta > 0 && Spare == 0 ? FString(TEXT("편성에 든 마지막 한 장은 넣을 수 없습니다")) : FString();
	Session->Touch();
}

void SKbuUi::ClubDoExchange()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Season* Season = ClubSeason();
	if (!Season)
	{
		return;
	}
	const std::vector<kbu::cards::ExchangeOffer> Offers = kbu::cards::ExchangeOffers(*Season);
	if (ClubExTab < 0 || ClubExTab >= static_cast<int32>(Offers.size()))
	{
		return;
	}
	const kbu::cards::ExchangeOffer O = Offers[ClubExTab];
	std::vector<std::pair<std::string, int>> Cards;
	int32 Count = 0;
	for (const auto& [Id, N] : ClubBasket)
	{
		Cards.emplace_back(KbuToUtf8(Id), N);
		Count += N;
	}
	const auto S = kbu::cards::Exchange(*R.Cat, *R.Mine, O, Cards);
	bClubExSure = false;
	if (!S.Ok())
	{
		Session->Message = KbuToFString(S.GetError().message);
		Session->Touch();
		return;
	}
	ClubBasket.Reset();
	kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	ClubKeep();
	bAnew = true;
	if (!O.card.empty())
	{
		ClubReveal(O.card, 11);
		return;
	}
	Session->Message = FString::Printf(TEXT("카드 %d장을 넣고 %s 1개를 받았습니다 · 상점의 내 팩에서 열 수 있습니다"), Count, *KbuToFString(O.nameKo));
	Session->Touch();
}

bool SKbuUi::ClubExchangePad(EKbuPad Key)
{
	if (Key == EKbuPad::X)
	{
		ClubExFill();
		return true;
	}
	if (Key == EKbuPad::Back && !bClubExSure) // 고른 카드를 담았으면 한 장 빼고, 아니면 뒤로
	{
		const auto W = KbuCursor.Pin();
		const auto Pick = W ? W->GetMetaData<FKbuPick>() : nullptr;
		if (Pick && Pick->Name.StartsWith(TEXT("club_ex_")) && ClubBasket.Contains(Pick->Name.RightChop(8)))
		{
			const int32 Index = ClubIndexOf(KbuToUtf8(Pick->Name.RightChop(8)));
			if (Index != INDEX_NONE)
			{
				ClubBasketAdd(Index, -1);
				return true;
			}
		}
		return false;
	}
	if (Key == EKbuPad::Y)
	{
		if (ClubBasket.IsEmpty())
		{
			Session->Message = TEXT("넣을 카드를 먼저 담으세요");
			Session->Touch();
			return true;
		}
		if (!bClubExSure)
		{
			bClubExSure = true;
			Session->Touch();
			return true;
		}
		ClubDoExchange();
		return true;
	}
	if (Key == EKbuPad::Back && bClubExSure)
	{
		bClubExSure = false;
		Session->Touch();
		return true;
	}
	return false;
}
