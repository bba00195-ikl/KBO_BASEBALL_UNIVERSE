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
	const kbu::cards::Season* Season = ClubSeason();
	const std::vector<kbu::cards::ExchangeOffer> Offers = Season ? kbu::cards::ExchangeOffers(*Season) : std::vector<kbu::cards::ExchangeOffer>();
	if (Offers.empty())
	{
		return Full(Text(TEXT("교환소를 열 수 없습니다 (시즌 자료 없음)"), 20, KbuDim), {});
	}
	ClubExTab = FMath::Clamp(ClubExTab, 0, static_cast<int32>(Offers.size()) - 1);
	const kbu::cards::ExchangeOffer& O = Offers[ClubExTab];
	const bool bTaken = kbu::cards::OfferTaken(Mine, O);
	const kbu::cards::Card* Prize = O.card.empty() ? nullptr : R.Cat->Find(O.card);
	const kbu::cards::PackKind* Pack = O.pack.empty() ? nullptr : kbu::cards::FindPack(O.pack);
	const FString From = O.from ? KbuToFString(std::string(kbu::cards::TierKo(*O.from))) : FString(TEXT("아무 등급"));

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

	// 왼쪽: 이 교환에 넣을 수 있는 가진 카드 (더쇼 교환 화면처럼 큰 카드. 안 고른 카드는 어둡게 + 교환 점수)
	TArray<int32> Shown;
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const kbu::cards::Card* C = R.Cat->Find(KbuToUtf8(All[I].Id));
		if (C && kbu::cards::ExchangeAccepts(O, *C) && ClubOwns(All[I].Id) > 0)
		{
			Shown.Add(I);
		}
	}
	// 담은 것, 남는 장수가 많은 것, OVR 낮은 것부터
	Shown.Sort([&All, this](int32 A, int32 B)
		{
			const bool IA = ClubBasket.Contains(All[A].Id);
			const bool IB = ClubBasket.Contains(All[B].Id);
			if (IA != IB)
			{
				return IA;
			}
			const int32 SA = ClubSpare(All[A].Id);
			const int32 SB = ClubSpare(All[B].Id);
			return SA != SB ? SA > SB : All[A].Ovr < All[B].Ovr;
		});
	constexpr int32 Columns = 5;
	constexpr float Tall = 300.0f;
	const float Wide = FMath::RoundToFloat(Tall * 0.75f);
	const float Step = Tall + 12.0f + 8.0f;
	TArray<TSharedRef<SWidget>> Rows;
	for (int32 Row = 0; Row * Columns < Shown.Num(); ++Row)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (int32 K = 0; K < Columns; ++K)
		{
			const int32 At = Row * Columns + K;
			if (!Shown.IsValidIndex(At))
			{
				continue;
			}
			const int32 Index = Shown[At];
			const FClubCard& C = All[Index];
			const int32 Spare = ClubSpare(C.Id);
			const int32* In = ClubBasket.Find(C.Id);
			const int32 Value = kbu::cards::ExchangePoints(C.Ovr);
			TSharedRef<SOverlay> Face = SNew(SOverlay) + SOverlay::Slot()[ClubCard(Index, Tall)];
			if (In)
			{
				Face->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, Tall * 0.2f)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(FMargin(12, 3))
					[Text(*In > 1 ? FString::Printf(TEXT("교환 ×%d"), *In) : FString(TEXT("교환")), 17, KbuInk, true)]];
			}
			else
			{
				Face->AddSlot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0B1118, 0.62f))];
				Face->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x1B2430, 0.88f)).Padding(FMargin(14, 6))[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(ClubCoins(Value), 26, FLinearColor::White, true)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("교환 점수"), 14, Hex(0xC9D1D9), true)]]];
			}
			// 넣을 수 있는 장수 (편성에 든 마지막 한 장은 못 넣는다)
			Face->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6, 6, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Spare > 0 ? Hex(0x26394E, 0.9f) : Hex(0xC8193C, 0.9f)).Padding(FMargin(8, 2))
				[Text(Spare > 0 ? FString::Printf(TEXT("%d장"), Spare) : FString(TEXT("편성 중")), 14, FLinearColor::White, true)]];
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(6)[Face];
			const TWeakPtr<SWidget> Self = Frame;
			const bool bIn = In != nullptr;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bIn] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : bIn ? Hex(0x3A8DDE) : FLinearColor::Transparent); }));
			Frame->SetCursor(EMouseCursor::Hand);
			Frame->SetRenderTransformPivot(FVector2D(0.5, 0.5));
			Frame->SetRenderTransform(TAttribute<TOptional<FSlateRenderTransform>>::CreateLambda([Self] { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(Hot(Self) ? 1.03f : 1.0f)); }));
			Pickable(Frame, TFunction<void()>([this, Index] { ClubBasketAdd(Index, 1); }), TEXT("club_ex_") + C.Id, At == 0);
			const auto Spot = Frame->GetMetaData<FKbuPick>();
			Spot->Top = Row * Step;
			Spot->Tall = Step;
			Line->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Frame];
		}
		Rows.Add(SNew(SBox).HeightOverride(Tall + 12.0f + 8.0f).VAlign(VAlign_Top)[Line]);
	}
	TSharedRef<SWidget> Grid = Shown.IsEmpty()
		? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(FMargin(8, 20))[Text(FString::Printf(TEXT("넣을 수 있는 %s 카드가 없습니다 (보상 카드는 안 됨)"), *From), 18, KbuDim)])
		: Listed(Rows, TEXT("clubex"), -1, nullptr, Step);

	// 오른쪽: 진행 + 넣을 카드
	const FString PrizeName = Prize ? FString::Printf(TEXT("%s %d (원년 1982)"), *KbuToFString(Prize->nameKo), Prize->ovr) : Pack ? KbuToFString(Pack->nameKo) + TEXT(" 1개") : KbuToFString(O.pack);
	const int32 PrizeIndex = Prize ? ClubIndexOf(Prize->id) : INDEX_NONE;
	TSharedRef<SWidget> PrizeArt = PrizeIndex != INDEX_NONE ? ClubCard(PrizeIndex, 150) : ClubPackArt(KbuToFString(O.pack), 150);
	const FString Goal = FString::Printf(TEXT("%s 카드로 %s점을 채워 %s 받기%s"), *From, *ClubCoins(O.cost), *PrizeName, Prize ? TEXT(" · 한 번만") : TEXT(""));
	const float Fill = O.cost > 0 ? FMath::Clamp(static_cast<float>(Points) / static_cast<float>(O.cost), 0.0f, 1.0f) : 0.0f;
	const int32 Percent = FMath::FloorToInt(Fill * 100.0f);
	auto Head = [](const TCHAR* Title)
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0x26394E)).Padding(FMargin(20, 0))[SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[Text(Title, 19, FLinearColor::White, true)]];
	};
	TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	Items->AddSlot().AutoHeight().Padding(20, 8, 20, 4)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("카드"), 14, KbuDim, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 26, 0)[Text(TEXT("OVR"), 14, KbuDim, true)]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(56)[Text(TEXT("장수"), 14, KbuDim, true)]]];
	for (const auto& [Id, N] : ClubBasket)
	{
		const int32 Index = ClubIndexOf(KbuToUtf8(Id));
		if (Index == INDEX_NONE)
		{
			continue;
		}
		const FClubCard& C = All[Index];
		Items->AddSlot().AutoHeight().Padding(20, 3)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(C.Name, 18, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 24, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(ClubTierColor[FMath::Clamp(C.Tier, 0, 5)])).Padding(FMargin(8, 1))[Text(FString::FromInt(C.Ovr), 15, FLinearColor::White, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(56)[Text(FString::FromInt(N), 18, KbuInk, true)]]];
	}
	if (ClubBasket.IsEmpty())
	{
		Items->AddSlot().AutoHeight().Padding(20, 10)[Wrap(TEXT("왼쪽 카드에서 Enter로 한 장씩 담고, X로 뺍니다"), 16, KbuDim)];
	}
	const FString Button = bTaken ? FString(TEXT("이미 받았습니다"))
		: Count == 0 ? FString(TEXT("Y  교환하기 (담은 카드 없음)"))
		: FString::Printf(TEXT("Y  교환하기%s"), bClubExSure ? TEXT(" · 한 번 더") : TEXT(""));
	TSharedRef<SWidget> Right = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA)).Padding(0)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Head(TEXT("진행"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(20, 14, 20, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[PrizeArt]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(18, 0, 0, 0).VAlign(VAlign_Center)[Wrap(Goal, 18, KbuInk, true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(20, 14, 20, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%s / %s"), *ClubCoins(Points), *ClubCoins(O.cost)), 17, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%d%%"), Percent), 28, bFull ? Hex(0x288653) : Hex(0x3A8DDE), true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(20, 6, 20, 0)[SNew(SBox).HeightOverride(14)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(Fill, 0.0001f))[SNew(SImage).Image(White()).ColorAndOpacity(bFull ? Hex(0x288653) : Hex(KbuYellow))]
			+ SHorizontalBox::Slot().FillWidth(FMath::Max(1.0f - Fill, 0.0001f))[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xDDE3EA))]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)[Head(TEXT("넣을 카드"))]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot()[Items]]
		+ SVerticalBox::Slot().AutoHeight().Padding(20, 10, 20, 0)[Wrap(bClubExSure ? TEXT("한 번 더 누르면 교환합니다. 넣은 카드는 없어지고 되돌릴 수 없습니다") : TEXT("넣은 카드는 없어집니다 · 넘친 점수는 돌려받지 않습니다"), 15, bClubExSure ? Hex(0xC8193C) : KbuDim, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(20, 8, 20, 18)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bClubExSure ? Hex(0xC8193C) : bFull ? Hex(KbuYellow) : Hex(0xE3E7EB)).Padding(FMargin(20, 0))[SNew(SBox).HeightOverride(62).VAlign(VAlign_Center)
			[Text(Button, 21, bClubExSure ? FLinearColor::White : bFull ? KbuInk : KbuDim, true)]]]];

	Pane = 0.0f;
	Mist = 0.9f;
	TArray<FString> Names;
	for (const kbu::cards::ExchangeOffer& E : Offers)
	{
		const kbu::cards::Card* C = E.card.empty() ? nullptr : R.Cat->Find(E.card);
		Names.Add(C ? KbuToFString(C->nameKo) : E.from ? FString::Printf(TEXT("%s → %s"), *KbuToFString(std::string(kbu::cards::TierKo(*E.from))), *KbuToFString(std::string(kbu::cards::TierKo(static_cast<kbu::cards::Tier>(static_cast<int>(*E.from) + 1))))) : KbuToFString(E.nameKo));
	}
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 교환소"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ClubTabRow(Names, ClubExTab)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 16)[Text(TEXT("카드 OVR 만큼 교환 점수가 됩니다 · 같은 등급 카드로 채우면 한 단계 위 팩 · 몇 번이든 다시 할 수 있습니다"), 15, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Columns * (Wide + 12.0f + 8.0f) + 22.0f)[Grid]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(20, 0, 0, 0)[Right]],
		{{EKbuPad::Prev, TEXT("교환 바꾸기")}, {EKbuPad::X, TEXT("빼기")}, {EKbuPad::Y, TEXT("교환하기")}});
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
	Session->Message = FString::Printf(TEXT("카드 %d장을 넣고 %s 1개를 받았습니다 · 상점에서 엽니다"), Count, *KbuToFString(O.nameKo));
	Session->Touch();
}

bool SKbuUi::ClubExchangePad(EKbuPad Key)
{
	if (Key == EKbuPad::Prev || Key == EKbuPad::Next)
	{
		const kbu::cards::Season* Season = ClubSeason();
		const int32 Num = Season ? static_cast<int32>(kbu::cards::ExchangeOffers(*Season).size()) : 1;
		ClubExTab = (ClubExTab + (Key == EKbuPad::Next ? 1 : Num - 1)) % FMath::Max(Num, 1);
		ClubBasket.Reset(); // 교환마다 넣을 수 있는 카드가 다르다
		bClubExSure = false;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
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
