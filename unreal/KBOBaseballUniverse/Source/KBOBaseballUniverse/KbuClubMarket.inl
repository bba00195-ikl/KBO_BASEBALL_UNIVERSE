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
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s · %s%s%s"), *C.Pos, ClubTierKo[C.Tier], C.Series == TEXT("live27") ? TEXT("") : *(TEXT(" · ") + C.SeriesKo), Have > 0 ? *FString::Printf(TEXT(" · 가진 %d장"), Have) : TEXT("")), 13, KbuDim)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 16, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Right, 19, RightColor, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(Under, 13, KbuDim)]];
}

// 시세 자세히: 카드 그림, 값 세 칸, 7일 값 막대, 주문장, 할 수 있는 것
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
	const std::vector<kbu::cards::MarketDay> Days = kbu::cards::History(*C, Mine.seed, Mine.marketDay, 7);
	const kbu::cards::PriceRange Range = kbu::cards::RangeOf(C->tier);
	const int32 Have = ClubOwns(FC.Id);
	const bool bLast = kbu::cards::LastInLineup(Mine, C->id);

	// 값 세 칸
	auto Big = [](const FString& Label, const FString& Value, const FString& Note, const FLinearColor& Color)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Label, 15, KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Value, 30, Color, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Note, 13, KbuDim)];
	};
	TSharedRef<SHorizontalBox> Prices = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Big(TEXT("바로 사기"), ClubCoins(Book.BestSell()), TEXT("가장 싼 팔려는 값"), KbuInk)]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Big(TEXT("바로 팔기"), ClubCoins(kbu::cards::AfterFee(Book.BestBuy())), FString::Printf(TEXT("%s에서 수수료 10%% 뺀 값"), *ClubCoins(Book.BestBuy())), Hex(0x2E8B57))]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Big(TEXT("최근 거래 10건 평균"), ClubCoins(Book.RecentAverage()), FString::Printf(TEXT("값 범위 %s~%s"), *ClubCoins(Range.low), *ClubCoins(Range.high)), Hex(0x3A8DDE))];

	// 7일 값 막대: 가장 낮은 날~높은 날을 막대 높이로
	int64 Lo = TNumericLimits<int64>::Max();
	int64 Hi = 0;
	for (const kbu::cards::MarketDay& D : Days)
	{
		Lo = FMath::Min(Lo, D.close);
		Hi = FMath::Max(Hi, D.close);
	}
	TSharedRef<SHorizontalBox> Bars = SNew(SHorizontalBox);
	for (int32 K = 0; K < 7; ++K)
	{
		const int32 At = K - (7 - static_cast<int32>(Days.size()));
		if (At < 0)
		{
			Bars->AddSlot().FillWidth(1.0f).Padding(4, 0)[SNew(SBox)];
			continue;
		}
		const kbu::cards::MarketDay& D = Days[At];
		const float Part = Hi > Lo ? static_cast<float>(D.close - Lo) / static_cast<float>(Hi - Lo) : 0.5f;
		const bool bToday = At + 1 == static_cast<int32>(Days.size());
		Bars->AddSlot().FillWidth(1.0f).Padding(4, 0).VAlign(VAlign_Bottom)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(ClubCoins(D.close), 13, bToday ? KbuInk : KbuDim, bToday)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[SNew(SBox).HeightOverride(24.0f + 86.0f * Part)[SNew(SImage).Image(White()).ColorAndOpacity(bToday ? Hex(0x3A8DDE) : Hex(0xA9BCCF))]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(bToday ? FString(TEXT("오늘")) : FString::Printf(TEXT("%d일 전"), static_cast<int32>(Days.size()) - 1 - At), 13, KbuDim)]];
	}

	// 주문장
	auto BookSide = [](const FString& Title, const std::vector<std::pair<int64_t, int>>& Lines, const FLinearColor& Tone)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Tone).Padding(FMargin(12, 6))[Text(Title, 15, FLinearColor::White, true)]];
		for (const auto& [Price, Count] : Lines)
		{
			Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(32).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(12, 0, 0, 0)[Text(ClubCoins(Price), 17, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)[Text(FString::Printf(TEXT("%d장"), Count), 15, KbuDim)]]];
			Box->AddSlot().AutoHeight()[Rule(Hex(0xDDE2E8))];
		}
		return Box;
	};

	// 할 수 있는 것 / 주문 걸기
	TSharedRef<SWidget> Act = SNullWidget::NullWidget;
	if (!FC.bTrade)
	{
		Act = Text(TEXT("보상 카드는 시장에서 사고팔 수 없습니다"), 18, KbuDim, true);
	}
	else if (ClubOrderSide != 0)
	{
		const bool bBuy = ClubOrderSide == 1;
		const FString Keep = bBuy ? FString::Printf(TEXT("맡길 코인 %s · 남는 코인 %s"), *ClubCoins(ClubOrderPrice), *ClubCoins(Mine.coins - ClubOrderPrice))
			: FString::Printf(TEXT("팔리면 손에 쥐는 코인 %s (수수료 %s)"), *ClubCoins(kbu::cards::AfterFee(ClubOrderPrice)), *ClubCoins(ClubOrderPrice - kbu::cards::AfterFee(ClubOrderPrice)));
		Act = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFBE9B7)).Padding(FMargin(20, 14))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(bBuy ? TEXT("사려는 주문") : TEXT("팔려는 주문"), 20, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(24, 0, 10, 0)[Text(TEXT("◀"), 22, KbuDim, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(150).HAlign(HAlign_Center)[Text(ClubCoins(ClubOrderPrice), 32, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Text(TEXT("▶"), 22, KbuDim, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Keep, 16, KbuInk)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Text(TEXT("←→ 값 바꾸기 · Y 사기/팔기 바꾸기 · Enter 주문 걸기 · Esc 그만두기 · 경기를 마치면 하루가 가고, 그날 값이 닿으면 체결됩니다"), 14, KbuDim)]];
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
		Act = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(FMargin(20, 0))[SNew(SBox).HeightOverride(60).VAlign(VAlign_Center)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("Enter  주문 취소"), 22, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Back, 17, KbuInk, true)]]];
	}
	else
	{
		auto Chip = [](const FString& Key, const FString& Label, bool bOn)
		{
			return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bOn ? Hex(KbuYellow) : Hex(0xE3E7EB)).Padding(FMargin(16, 10))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(7, 2))[Text(Key, 14, FLinearColor::White, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Text(Label, 18, bOn ? KbuInk : KbuDim, true)]];
		};
		const bool bCanBuy = Mine.coins >= Book.BestSell();
		const bool bCanSell = Have > 0 && !bLast;
		Act = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Chip(TEXT("Enter"), FString::Printf(TEXT("바로 사기 %s"), *ClubCoins(Book.BestSell())), bCanBuy)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Chip(TEXT("X"), bCanSell ? FString::Printf(TEXT("바로 팔기 +%s"), *ClubCoins(kbu::cards::AfterFee(Book.BestBuy()))) : FString(bLast ? TEXT("편성의 마지막 한 장") : TEXT("팔 카드 없음")), bCanSell)]
			+ SHorizontalBox::Slot().AutoWidth()[Chip(TEXT("Y"), TEXT("주문 걸기"), true)];
	}

	return Card(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ClubCard(Index, 330)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(26, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s · %s · %s"), *FC.SeriesKo, ClubTierKo[FC.Tier], *FC.TeamKo), 15, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s · OVR %d"), *FC.Name, FC.Ovr), 30, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 12)[Text(FString::Printf(TEXT("가진 %d장 · 가진 코인 %s · 시장 %d일째"), Have, *ClubCoins(Mine.coins), Mine.marketDay + 1), 15, KbuDim)]
				+ SVerticalBox::Slot().AutoHeight()[Prices]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 4)[Text(TEXT("7일 값 (마감값)"), 15, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(178)[Bars]]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 12, 0)[BookSide(TEXT("사려는 값 (바로 팔면 이 값)"), Book.buys, Hex(0x2E8B57))]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[BookSide(TEXT("팔려는 값 (바로 사면 이 값)"), Book.sells, Hex(0x26394E))]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[Act], Hex(0xF7F8FA), FMargin(24, 20));
}

TSharedRef<SWidget> SKbuUi::ClubMarket()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const TArray<FClubCard>& All = ClubAll();
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	TSharedRef<SWidget> Top = SNullWidget::NullWidget;
	bool bFirst = true;
	if (ClubMarketTab < 2)
	{
		TArray<int32> Shown;
		for (int32 I = 0; I < All.Num(); ++I)
		{
			const FClubCard& C = All[I];
			if (!C.bTrade || (ClubMarketTab == 1 && ClubOwns(C.Id) <= 0) || !ClubMarketKeep(C, ClubMarketTier, ClubMarketPos, ClubMarketTeam))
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
			const FString Right = ClubMarketTab == 1 ? TEXT("+") + ClubCoins(kbu::cards::AfterFee(Book.BestBuy())) : ClubCoins(Book.BestSell());
			const FString Under = ClubMarketTab == 1 ? TEXT("바로 팔면 (수수료 뺀 값)") : FString::Printf(TEXT("평균 %s"), *ClubCoins(Book.RecentAverage()));
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(ClubMarketRow(Index, Right, Under, ClubMarketTab == 1 ? Hex(0x2E8B57) : KbuInk), 58, 0, [this, Index] { ClubMarketBuy(Index); }, TEXT("club_mk_") + All[Index].Id, [this, Index] { return ClubMarketLook(Index); }, bFirst)];
			bFirst = false;
		}
		if (Shown.IsEmpty())
		{
			List->AddSlot().AutoHeight().Padding(8, 20)[Text(ClubMarketTab == 1 ? TEXT("팔 수 있는 카드가 없습니다") : TEXT("조건에 맞는 카드가 없습니다"), 18, KbuDim)];
		}
		TArray<FString> Teams = {TEXT("전체")};
		for (const TCHAR* T : ClubTeamKo)
		{
			Teams.Add(T);
		}
		auto Pick = [this](int32& Field) { return [this, &Field](int32 I) { Field = I; Scrolls.Remove(TEXT("clubmarket")); Session->Touch(); }; };
		Top = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("등급"), {TEXT("전체"), TEXT("레전더리"), TEXT("에픽"), TEXT("레어"), TEXT("스페셜"), TEXT("노말"), TEXT("베이스")}, ClubMarketTier, Pick(ClubMarketTier), false, 92)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Spin(TEXT("포지션"), {TEXT("전체"), TEXT("투수"), TEXT("포수"), TEXT("내야"), TEXT("외야")}, ClubMarketPos, Pick(ClubMarketPos), false, 66)]
			+ SHorizontalBox::Slot().AutoWidth()[Spin(TEXT("구단"), Teams, ClubMarketTeam, Pick(ClubMarketTeam), false, 66)];
	}
	else
	{
		// 내 주문과 체결된 거래
		auto Head = [](const FString& Title)
		{
			return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(16, 0))[SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[Text(Title, 18, FLinearColor::White, true)]];
		};
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Head(FString::Printf(TEXT("걸어 둔 주문 %d / %d"), static_cast<int32>(Mine.orders.size()), kbu::cards::kMaxOrders))];
		for (int32 K = 0; K < static_cast<int32>(Mine.orders.size()); ++K)
		{
			const kbu::cards::MarketOrder& O = Mine.orders[K];
			const int32 Index = ClubIndexOf(O.card);
			if (Index == INDEX_NONE)
			{
				continue;
			}
			const FString Right = (O.buy ? TEXT("사기 ") : TEXT("팔기 ")) + ClubCoins(O.price);
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(ClubMarketRow(Index, Right, FString::Printf(TEXT("%d일째에 건 주문 · Enter 취소"), O.day + 1), O.buy ? KbuInk : Hex(0x2E8B57)), 58, 0, [this, K] { ClubCancelOrder(K); }, FString::Printf(TEXT("club_mko_%d_"), K) + KbuToFString(O.card), [this, Index] { return ClubMarketLook(Index); }, bFirst)];
			bFirst = false;
		}
		if (Mine.orders.empty())
		{
			List->AddSlot().AutoHeight().Padding(8, 6, 0, 10)[Text(TEXT("걸어 둔 주문이 없습니다. 카드에서 Y로 주문을 겁니다"), 16, KbuDim)];
		}
		List->AddSlot().AutoHeight().Padding(0, 18, 0, 0)[Head(TEXT("최근 거래"))];
		TSharedRef<SVerticalBox> Deals = SNew(SVerticalBox);
		for (auto It = Mine.deals.rbegin(); It != Mine.deals.rend(); ++It)
		{
			const kbu::cards::Card* C = R.Cat->Find(It->card);
			const FLinearColor Tone = It->buy ? Hex(0x3A8DDE) : Hex(0x288653);
			Deals->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(48).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[SNew(SBox).WidthOverride(80)[Text(FString::Printf(TEXT("%d일째"), It->day + 1), 15, KbuDim)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(78)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Tone).HAlign(HAlign_Center).Padding(FMargin(6, 3))[Text(It->buy ? TEXT("샀음") : TEXT("팔았음"), 14, FLinearColor::White, true)]]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Cut(C ? KbuToFString(C->nameKo) + FString::Printf(TEXT(" %d"), C->ovr) : FString(), 17, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)[Text((It->buy ? TEXT("-") : TEXT("+")) + ClubCoins(It->price), 17, Tone, true)]]];
			Deals->AddSlot().AutoHeight()[Rule(Hex(0xDDE2E8))];
		}
		if (Mine.deals.empty())
		{
			Deals->AddSlot().AutoHeight().Padding(8, 10)[Text(TEXT("아직 거래가 없습니다"), 16, KbuDim)];
		}
		List->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::White).Padding(FMargin(0, 2))[Deals]];
	}
	TSharedRef<SWidget> Right = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
	Pane = 0.0f;
	Mist = 0.9f;
	TArray<TPair<EKbuPad, FString>> More = {{EKbuPad::Prev, TEXT("탭")}};
	if (ClubMarketTab < 2)
	{
		More.Add({EKbuPad::X, TEXT("바로 팔기")});
		More.Add({EKbuPad::Y, TEXT("주문 걸기")});
	}
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 시장"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(24, 0, 0, 5)[Text(FString::Printf(TEXT("가진 코인 %s"), *ClubCoins(Mine.coins)), 18, Hex(0x3A8DDE), true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ClubTabRow({TEXT("시장 둘러보기"), TEXT("내 카드 팔기"), TEXT("내 주문·거래")}, ClubMarketTab)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(TEXT("AI 사용자들이 사고파는 값입니다 · 팔면 수수료 10% · 하루 변동은 ±15% 안 · 경기를 마치면 하루가 갑니다"), 15, KbuDim)]
			+ SHorizontalBox::Slot().AutoWidth()[Top]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(620)[SNew(SScrollBox) + SScrollBox::Slot()[List]]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[Right]], More);
}

void SKbuUi::ClubMarketBuy(int32 Index)
{
	FClubRun& R = ClubRun();
	const FClubCard& FC = ClubAll()[Index];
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
	Session->Message = FString::Printf(TEXT("%s 카드를 %s 코인에 샀습니다"), *FC.Name, *ClubCoins(Price));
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
	if (Key == EKbuPad::Prev || Key == EKbuPad::Next)
	{
		ClubMarketTab = (ClubMarketTab + (Key == EKbuPad::Next ? 1 : 2)) % 3;
		ClubOrderSide = 0;
		Scrolls.Remove(TEXT("clubmarket"));
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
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
			Done(S, FString::Printf(TEXT("%s 주문을 %s 코인에 걸었습니다 · 경기를 마치면 하루가 갑니다"), bBuy ? TEXT("사려는") : TEXT("팔려는"), *ClubCoins(ClubOrderPrice)));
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
		const int64 Got = kbu::cards::AfterFee(Book.BestBuy());
		Done(kbu::cards::SellNow(*R.Cat, *R.Mine, C->id), FString::Printf(TEXT("%s 카드를 팔아 %s 코인을 받았습니다 (수수료 10%%)"), *KbuToFString(C->nameKo), *ClubCoins(Got)));
		return true;
	}
	if (Key == EKbuPad::Y)
	{
		const bool bSell = ClubMarketTab == 1 && ClubOwns(ClubMarketCard) > 0;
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
	return FMath::Max(Have - (bUsed ? 1 : 0), 0);
}

TSharedRef<SWidget> SKbuUi::ClubExchange()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const TArray<FClubCard>& All = ClubAll();
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	TSharedRef<SWidget> Right = SNullWidget::NullWidget;
	bool bFirst = true;
	int32 Gain = 0;
	int32 Count = 0;
	for (const auto& [Id, N] : ClubBasket)
	{
		const int32 Index = ClubIndexOf(KbuToUtf8(Id));
		if (Index != INDEX_NONE)
		{
			Gain += kbu::cards::ExchangeValue(static_cast<kbu::cards::Tier>(All[Index].Tier)) * N;
			Count += N;
		}
	}
	if (ClubExTab == 0)
	{
		PeekBox.Reset();
		TArray<int32> Shown;
		for (int32 I = 0; I < All.Num(); ++I)
		{
			const FClubCard& C = All[I];
			if (C.bTrade && C.Tier <= 3 && ClubOwns(C.Id) > 0)
			{
				Shown.Add(I);
			}
		}
		// 남는 장수가 많은 것, 낮은 등급부터
		Shown.Sort([&All, this](int32 A, int32 B)
			{
				const int32 SA = ClubSpare(All[A].Id);
				const int32 SB = ClubSpare(All[B].Id);
				return SA != SB ? SA > SB : All[A].Ovr < All[B].Ovr;
			});
		for (const int32 Index : Shown)
		{
			const FClubCard& C = All[Index];
			const int32 Spare = ClubSpare(C.Id);
			const int32* In = ClubBasket.Find(C.Id);
			const int32 Value = kbu::cards::ExchangeValue(static_cast<kbu::cards::Tier>(C.Tier));
			const FString RightText = In ? FString::Printf(TEXT("담음 %d장"), *In) : FString::Printf(TEXT("+%d점"), Value);
			const FString Under = Spare > 0 ? FString::Printf(TEXT("넣을 수 있는 %d장 · 장당 %d점"), Spare, Value) : FString(TEXT("편성에 든 마지막 한 장"));
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Band(ClubMarketRow(Index, RightText, Under, In ? Hex(0xB8860B) : KbuInk), 58, In ? 3 : 0, [this, Index] { ClubBasketAdd(Index, 1); }, TEXT("club_ex_") + C.Id, nullptr, bFirst)];
			bFirst = false;
		}
		if (Shown.IsEmpty())
		{
			List->AddSlot().AutoHeight().Padding(8, 20)[Text(TEXT("넣을 수 있는 카드가 없습니다 (베이스~레어, 보상 카드 아님)"), 18, KbuDim)];
		}
		// 오른쪽: 담은 카드 그림, 늘어날 점수, 넣기 단추
		TSharedRef<SWrapBox> Basket = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(12, 12));
		for (const auto& [Id, N] : ClubBasket)
		{
			const int32 Index = ClubIndexOf(KbuToUtf8(Id));
			if (Index == INDEX_NONE)
			{
				continue;
			}
			const FClubCard& C = All[Index];
			Basket->AddSlot()[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SOverlay)
					+ SOverlay::Slot()[ClubCard(Index, 150)]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0, 0, 4, 4)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(8, 2))[Text(FString::Printf(TEXT("×%d"), N), 16, FLinearColor::White, true)]]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Text(FString::Printf(TEXT("+%d점"), kbu::cards::ExchangeValue(static_cast<kbu::cards::Tier>(C.Tier)) * N), 15, Hex(0x288653), true)]];
		}
		if (ClubBasket.IsEmpty())
		{
			Basket->AddSlot()[Text(TEXT("왼쪽에서 Enter로 한 장씩 담고, X로 뺍니다"), 17, KbuDim)];
		}
		auto Num = [](const FString& Label, const FString& Value, const FLinearColor& Color)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Label, 15, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(Value, 36, Color, true)];
		};
		Right = SNew(SBox).MinDesiredHeight(650)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA)).Padding(0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(24, 0))[SNew(SBox).HeightOverride(48).VAlign(VAlign_Center)[Text(TEXT("교환소에 넣을 카드"), 19, FLinearColor::White, true)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 18, 24, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Num(TEXT("담은 카드"), FString::Printf(TEXT("%d장"), Count), KbuInk)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Num(TEXT("늘어날 교환 점수"), FString::Printf(TEXT("+%s"), *ClubCoins(Gain)), Hex(0x288653))]
				+ SHorizontalBox::Slot().FillWidth(1.2f)[Num(TEXT("넣은 뒤 점수"), FString::Printf(TEXT("%s → %s"), *ClubCoins(Mine.exchangePoints), *ClubCoins(Mine.exchangePoints + Gain)), Hex(0x3A8DDE))]]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(24, 18, 24, 0)[SNew(SScrollBox) + SScrollBox::Slot()[Basket]]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 12, 24, 0)[Text(bClubExSure ? TEXT("한 번 더 누르면 넣습니다. 넣은 카드는 없어지고 되돌릴 수 없습니다") : TEXT("넣은 카드는 없어집니다 · 에픽·레전더리와 보상 카드는 넣을 수 없습니다"), 15, bClubExSure ? Hex(0xC8193C) : KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(24, 8, 24, 22)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bClubExSure ? Hex(0xC8193C) : Count > 0 ? Hex(KbuYellow) : Hex(0xE3E7EB)).Padding(FMargin(22, 0))[SNew(SBox).HeightOverride(68).VAlign(VAlign_Center)
				[Text(Count > 0 ? FString::Printf(TEXT("Y  카드 %d장 넣기 · +%s점%s"), Count, *ClubCoins(Gain), bClubExSure ? TEXT(" · 확인") : TEXT("")) : FString(TEXT("Y  넣기 (담은 카드 없음)")), 22, bClubExSure ? FLinearColor::White : KbuInk, true)]]]]];
	}
	else
	{
		const kbu::cards::Season* Season = ClubSeason();
		const std::vector<kbu::cards::ExchangeOffer> Offers = Season ? kbu::cards::ExchangeOffers(*Season) : std::vector<kbu::cards::ExchangeOffer>();
		for (int32 K = 0; K < static_cast<int32>(Offers.size()); ++K)
		{
			const kbu::cards::ExchangeOffer& O = Offers[K];
			const bool bTaken = kbu::cards::OfferTaken(Mine, O);
			const bool bCan = !bTaken && Mine.exchangePoints >= O.cost;
			const kbu::cards::Card* C = O.card.empty() ? nullptr : R.Cat->Find(O.card);
			const kbu::cards::PackKind* P = O.pack.empty() ? nullptr : kbu::cards::FindPack(O.pack);
			const FString Name = C ? FString::Printf(TEXT("%s %d · 교환 카드"), *KbuToFString(C->nameKo), C->ovr) : P ? KbuToFString(P->nameKo) : KbuToFString(O.pack);
			const FString Note = C ? FString(TEXT("원년 1982 에픽 · 한 번만 받습니다")) : P ? KbuToFString(P->note) : FString();
			const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
			const FString PackArt = TEXT("club/pack_") + KbuToFString(O.pack) + TEXT(".png");
			TSharedRef<SHorizontalBox> Inside = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Index != INDEX_NONE ? ClubCard(Index, 104) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(70).HeightOverride(104)[SNew(SImage).Image(Picture(PackArt))])]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(18, 0, 0, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(Name, 22, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Text(Note, 15, KbuDim)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 18, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(FString::Printf(TEXT("%s점"), *ClubCoins(O.cost)), 24, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text(bTaken ? FString(TEXT("받음")) : bCan ? FString(TEXT("받을 수 있음")) : FString::Printf(TEXT("%s점 모자람"), *ClubCoins(O.cost - Mine.exchangePoints)), 15, bTaken || bCan ? Hex(0x288653) : KbuDim, true)]];
			const int32 Have = Mine.exchangePoints;
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Band(Inside, 120, 0, [this, K] { ClubTakeOffer(K); }, FString::Printf(TEXT("club_exo_%d"), K), [this, Index, Name, Note, O, PackArt, Have, bCan, bTaken]
				{
					return SNew(SBox).MinDesiredHeight(650)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA)).Padding(FMargin(26, 22))[SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()[Index != INDEX_NONE ? ClubCard(Index, 520) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(347).HeightOverride(520)[SNew(SImage).Image(Picture(PackArt))])]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("교환 점수로 받기"), 16, KbuDim, true)]
								+ SVerticalBox::Slot().AutoHeight()[Wrap(Name, 30, KbuInk, true)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Wrap(Note, 18, KbuInk)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Wrap(O.card.empty() ? TEXT("받은 팩은 상점의 '받은 팩'에서 엽니다") : TEXT("받으면 바로 뒤집어 보여 주고 보관함에 들어갑니다. 팔 수 없습니다"), 15, KbuDim)]
								+ SVerticalBox::Slot().FillHeight(1.0f)
								+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE6EAEE)).Padding(FMargin(20, 14))[SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("교환 점수"), 15, KbuDim, true)]
									+ SVerticalBox::Slot().AutoHeight()[Text(bTaken ? FString(TEXT("이미 받았습니다")) : FString::Printf(TEXT("%s → %s"), *ClubCoins(Have), *ClubCoins(Have - O.cost)), 36, bCan || bTaken ? Hex(0x3A8DDE) : Hex(0xC8193C), true)]]]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bCan ? Hex(KbuYellow) : Hex(0xE3E7EB)).Padding(FMargin(22, 0))[SNew(SBox).HeightOverride(68).VAlign(VAlign_Center)
									[Text(bTaken ? FString(TEXT("받음")) : bCan ? FString::Printf(TEXT("Enter  %s점으로 받기"), *ClubCoins(O.cost)) : FString::Printf(TEXT("%s점 더 모으면 받습니다"), *ClubCoins(O.cost - Have)), 22, bCan ? KbuInk : KbuDim, true)]]]]]]];
				}, bFirst)];
			bFirst = false;
		}
		Right = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
	}
	Pane = 0.0f;
	Mist = 0.9f;
	TArray<TPair<EKbuPad, FString>> More = {{EKbuPad::Prev, TEXT("탭")}};
	if (ClubExTab == 0)
	{
		More.Add({EKbuPad::X, TEXT("빼기")});
		More.Add({EKbuPad::Y, TEXT("넣기")});
	}
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 교환소"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(24, 0, 0, 5)[Text(FString::Printf(TEXT("교환 점수 %s"), *ClubCoins(Mine.exchangePoints)), 18, Hex(0xB8860B), true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ClubTabRow({TEXT("카드 넣기"), TEXT("점수로 받기")}, ClubExTab)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 18)[Text(TEXT("남는 카드를 넣어 교환 점수를 모읍니다 · 넣은 카드는 없어집니다"), 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(660)[SNew(SScrollBox) + SScrollBox::Slot()[List]]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0).VAlign(VAlign_Top)[Right]], More);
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

void SKbuUi::ClubTakeOffer(int32 K)
{
	FClubRun& R = ClubRun();
	const kbu::cards::Season* Season = ClubSeason();
	if (!Season)
	{
		return;
	}
	const std::vector<kbu::cards::ExchangeOffer> Offers = kbu::cards::ExchangeOffers(*Season);
	if (K < 0 || K >= static_cast<int32>(Offers.size()))
	{
		return;
	}
	const kbu::cards::ExchangeOffer O = Offers[K];
	const auto S = kbu::cards::TakeOffer(*R.Cat, *R.Mine, O);
	if (!S.Ok())
	{
		Session->Message = KbuToFString(S.GetError().message);
		Session->Touch();
		return;
	}
	kbu::cards::RefreshOwnMissions(*R.Mine, *R.Cat, *Season);
	ClubKeep();
	if (!O.card.empty())
	{
		ClubReveal(O.card, 11);
		return;
	}
	Session->Message = KbuToFString(O.nameKo) + TEXT(" 받음 · 상점에서 엽니다");
	Session->Touch();
}

bool SKbuUi::ClubExchangePad(EKbuPad Key)
{
	FClubRun& R = ClubRun();
	if (Key == EKbuPad::Prev || Key == EKbuPad::Next)
	{
		ClubExTab = 1 - ClubExTab;
		bClubExSure = false;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if (ClubExTab != 0)
	{
		return false;
	}
	if (Key == EKbuPad::X)
	{
		const auto W = KbuCursor.Pin();
		const auto Pick = W ? W->GetMetaData<FKbuPick>() : nullptr;
		if (Pick && Pick->Name.StartsWith(TEXT("club_ex_")))
		{
			const int32 Index = ClubIndexOf(KbuToUtf8(Pick->Name.RightChop(8)));
			if (Index != INDEX_NONE)
			{
				ClubBasketAdd(Index, -1);
			}
		}
		return true;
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
		const int32 Before = R.Mine->exchangePoints;
		int32 Cards = 0;
		for (const auto& [Id, N] : ClubBasket)
		{
			if (kbu::cards::ExchangeCards(*R.Cat, *R.Mine, KbuToUtf8(Id), N).Ok())
			{
				Cards += N;
			}
		}
		ClubBasket.Reset();
		bClubExSure = false;
		ClubKeep();
		bAnew = true;
		Session->Message = FString::Printf(TEXT("카드 %d장을 넣어 교환 점수 %d점을 받았습니다"), Cards, R.Mine->exchangePoints - Before);
		Session->Touch();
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
