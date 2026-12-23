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

// 상점 오른쪽 판 (시안 11): 팩 이름·설명·그림, 한 장마다 나올 확률, 가진 코인과 사기 단추 (내 팩이면 열기)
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
	const bool bMine = ClubShopTab == 1 || ClubPage == 4;
	// 보통 장의 등급 확률: 색 막대 하나와 두 줄 범례
	const std::array<double, 6> Odds = kbu::cards::SlotOdds(std::nullopt);
	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
	TSharedRef<SGridPanel> Legend = SNew(SGridPanel).FillColumn(0, 1.0f).FillColumn(1, 1.0f);
	int32 Cell = 0;
	for (int32 T = 0; T < 6; ++T)
	{
		if (Odds[T] <= 0.0)
		{
			continue;
		}
		Bar->AddSlot().FillWidth(FMath::Max(static_cast<float>(Odds[T]), 0.008f))[SNew(SBox).HeightOverride(14)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(ClubTierColor[T]))]];
		Legend->AddSlot(Cell % 2, Cell / 2).Padding(0, 0, Cell % 2 == 0 ? 30 : 0, 8)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(ClubTierColor[T]))]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(ClubTierKo[T], 17, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Odds[T] < 0.01 ? FString::Printf(TEXT("%.1f%%"), Odds[T] * 100.0) : FString::Printf(TEXT("%.0f%%"), Odds[T] * 100.0), 17, KbuInk, true)]];
		++Cell;
	}
	FString Guard;
	if (K->guarantee)
	{
		Guard = FString::Printf(TEXT("보장 칸 1장은 %s 이상"), ClubTierKo[static_cast<int32>(*K->guarantee)]);
		if (!K->featured.empty())
		{
			const int32 Index = ClubIndexOf(K->featured);
			Guard += FString::Printf(TEXT(" · %.0f%%로 특집 %s"), K->featuredOdds * 100.0, Index != INDEX_NONE ? *ClubAll()[Index].Name : TEXT(""));
		}
	}
	else if (!K->guaranteeSeries.empty())
	{
		Guard = TEXT("보장 칸 1장은 새 유니폼 판매 카드 14장 중 하나 (에픽 7 · 레어 7)");
	}
	const int64 Coins = R.Mine->coins;
	TSharedRef<SWidget> Buttons = SNullWidget::NullWidget;
	FString Short;
	if (bMine)
	{
		Buttons = ClubDeed(Owned > 0 ? FString::Printf(TEXT("열기 · 남은 %d개"), Owned) : FString(TEXT("보유 팩 없음")), [this, Id] { ClubOpenPack(Id); }, TEXT("club_look_open"), Owned > 0, false, FString(), 60);
	}
	else if (K->price > 0 && K->inShop)
	{
		auto Buy = [this, Id](int32 N) { return TFunction<void()>([this, Id, N] { ClubBuying = Id; ClubBuyCount = N; bAnew = true; Session->Message.Reset(); Session->Touch(); }); };
		Buttons = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 10, 0)[ClubDeed(FString::Printf(TEXT("1개 구매 · %s"), *FText::AsNumber(K->price).ToString()), Buy(1), TEXT("club_look_buy1"), Coins >= K->price, false, FString(), 60)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[ClubDeed(FString::Printf(TEXT("5개 구매 · %s"), *FText::AsNumber(K->price * 5).ToString()), Buy(5), TEXT("club_look_buy5"), false, false, FString(), 60)];
		Short = Coins >= K->price ? (Coins >= K->price * 5 ? FString::Printf(TEXT("5개 구매 후 %s 코인이 남습니다"), *FText::AsNumber(Coins - K->price * 5).ToString()) : FString::Printf(TEXT("5개는 코인이 %s 모자랍니다"), *FText::AsNumber(K->price * 5 - Coins).ToString()))
			: FString::Printf(TEXT("코인이 %s 모자랍니다"), *FText::AsNumber(K->price - Coins).ToString());
	}
	else
	{
		Short = TEXT("상점에서 판매하지 않는 팩 · 보상으로 받습니다");
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(bMine ? TEXT("내 팩") : TEXT("팩 구매"), 16, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(K->nameKo), 40, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Wrap(KbuToFString(K->note), 17, Hex(0x3A4656), true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 16, 0, 0)[ClubPackArt(Id, 250)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 24, 0, 10)[Text(TEXT("한 장마다 나올 확률"), 16, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Bar]
		+ SVerticalBox::Slot().AutoHeight()[Legend]
		+ SVerticalBox::Slot().AutoHeight()[Guard.IsEmpty() ? SNullWidget::NullWidget : Wrap(Guard, 15, Hex(0x3A4656), true)]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(bMine ? TEXT("보유 팩") : TEXT("보유 코인"), 18, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Text(bMine ? FString::Printf(TEXT("%d개"), Owned) : FText::AsNumber(Coins).ToString(), 18, KbuInk, true)]]
		+ SVerticalBox::Slot().AutoHeight()[Buttons]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Short.IsEmpty() ? SNullWidget::NullWidget : Text(Short, 15, Hex(0x3A4656), true)];
}

// 상점 (시안 11): 팩 칸을 석 줄로, 오른쪽에 고른 팩. LB·RB: 팩 사기 / 내 팩 / 시장 / 교환소
TSharedRef<SWidget> SKbuUi::ClubShop()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	UKbuSession* S = Session;
	constexpr int32 Columns = 3;
	constexpr float TileTall = 380.0f;
	struct FItem
	{
		FString Id;
		FString Sub;
		FString Under;
		bool bShort;
		TFunction<void()> Run;
	};
	TArray<FItem> Items;
	if (ClubShopTab == 0)
	{
		for (const kbu::cards::PackKind& K : kbu::cards::PackKinds())
		{
			if (K.inShop && K.price > 0)
			{
				const FString Id = KbuToFString(K.id);
				const bool bGuard = K.guarantee.has_value() || !K.guaranteeSeries.empty();
				const FString Sub = FString::Printf(TEXT("%d장"), K.cards) + (K.guarantee ? FString::Printf(TEXT(" · %s 이상 1"), ClubTierKo[static_cast<int32>(*K.guarantee)]) : bGuard ? FString(TEXT(" · 시리즈 카드 1")) : FString());
				Items.Add({Id, Sub, FText::AsNumber(K.price).ToString(), Mine.coins < K.price, [this, S, Id] { ClubBuying = Id; ClubBuyCount = 1; bAnew = true; S->Message.Reset(); S->Touch(); }});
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
			Items.Add({Id, FString::Printf(TEXT("%d장"), K.cards), FString::Printf(TEXT("× %d"), It->second), false, [this, Id] { ClubOpenPack(Id); }});
		}
	}
	TArray<TSharedRef<SWidget>> Rows;
	TSharedPtr<SHorizontalBox> Line;
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		const FItem& It = Items[I];
		const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(It.Id));
		if (I % Columns == 0)
		{
			SAssignNew(Line, SHorizontalBox);
			Rows.Add(SNew(SBox).HeightOverride(TileTall + 24.0f).VAlign(VAlign_Top)[Line.ToSharedRef()]);
		}
		const TSharedRef<SWidget> Price = ClubShopTab == 0
			? StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(22).HeightOverride(22)[SNew(SImage).Image(Picture(TEXT("club/icon_coin.png")))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(It.Under, 22, It.bShort ? Hex(ClubFitColor[2]) : KbuInk, true)])
			: StaticCastSharedRef<SWidget>(Text(It.Under, 22, KbuInk, true));
		const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(6)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF7F8FA, 0.97f)).Padding(FMargin(16, 22, 16, 18))[SNew(SBox).HeightOverride(TileTall - 52.0f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[ClubPackArt(It.Id, 232)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 12, 0, 0)[Cut(K ? KbuToFString(K->nameKo) : It.Id, 22, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(It.Sub, 16, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)[Price]]]];
		const TWeakPtr<SWidget> Self = Frame;
		Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
		Frame->SetCursor(EMouseCursor::Hand);
		const TFunction<void()> Run = It.Run;
		Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run](const FGeometry&, const FPointerEvent&) { Run(); return FReply::Handled(); }));
		Pickable(Frame, Run, TEXT("club_pack_") + It.Id, I == 0);
		const FString Id = It.Id;
		Frame->GetMetaData<FKbuPick>()->Look = [this, Id] { return ClubPackLook(Id, true); };
		Frame->GetMetaData<FKbuPick>()->Top = (I / Columns) * (TileTall + 24.0f);
		Frame->GetMetaData<FKbuPick>()->Tall = TileTall + 24.0f;
		Line->AddSlot().FillWidth(1.0f).Padding(0, 0, I % Columns + 1 < Columns ? 18 : 0, 0)[Frame];
	}
	for (int32 I = Items.Num(); I % Columns != 0; ++I) // 마지막 줄 빈칸
	{
		Line->AddSlot().FillWidth(1.0f).Padding(0, 0, I % Columns + 1 < Columns ? 18 : 0, 0)[SNew(SBox)];
	}
	const TSharedRef<SWidget> Grid = Items.IsEmpty()
		? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(FMargin(6, 30))[Text(TEXT("보유한 팩이 없습니다 · 팩 구매에서 구매하세요"), 22, KbuDim, true)])
		: Listed(Rows, ClubShopTab == 0 ? TEXT("clubshop_buy") : TEXT("clubshop_mine"), -1, nullptr, TileTall + 24.0f);

	TSharedRef<SWidget> Popup = SNullWidget::NullWidget;
	if (!ClubBuying.IsEmpty()) // 사기 확인 한 번
	{
		const kbu::cards::PackKind* K = kbu::cards::FindPack(KbuToUtf8(ClubBuying));
		const int32 N = FMath::Max(ClubBuyCount, 1);
		const int64 Price = K ? K->price * N : 0;
		const bool bCan = K && Mine.coins >= Price;
		const FString Id = ClubBuying;
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		if (bCan)
		{
			Buttons->AddSlot().AutoWidth().Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(220)[ClubDeed(TEXT("구매"), [this, S, Id, N] {
				FClubRun& Run = ClubRun();
				int32 Bought = 0;
				FString Why;
				for (int32 K_ = 0; K_ < N; ++K_)
				{
					const auto Done = kbu::cards::BuyPack(*Run.Mine, KbuToUtf8(Id));
					if (!Done.Ok())
					{
						Why = KbuToFString(Done.GetError().message);
						break;
					}
					++Bought;
				}
				ClubBuying.Reset();
				ClubBuyCount = 1;
				if (Bought > 0 && ClubKeep())
				{
					const kbu::cards::PackKind* P = kbu::cards::FindPack(KbuToUtf8(Id));
					S->Message = FString::Printf(TEXT("%s %d개를 구매했습니다%s · 남은 코인 %s · 내 팩에서 열 수 있습니다"), *ClubPackKo(Id), Bought, P && !P->bonus.empty() ? *FString::Printf(TEXT(" (덤 %s)"), *ClubPackKo(KbuToFString(P->bonus))) : TEXT(""),
						*FText::AsNumber(Run.Mine->coins).ToString());
				}
				else
				{
					S->Message = Bought > 0 ? FString(TEXT("저장하지 못했습니다")) : Why;
				}
				bAnew = true;
				S->Touch();
			}, TEXT("club_buy_yes"), true, false, FString(), 60)]];
		}
		Buttons->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(220)[ClubDeed(TEXT("취소"), [this, S] { ClubBuying.Reset(); ClubBuyCount = 1; bAnew = true; S->Touch(); }, TEXT("club_buy_no"), false, true, FString(), 60)]];
		const FString Name = ClubPackKo(Id);
		auto Coin = [](const FString& Label, int64 V, const FLinearColor& C)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Label, 15, Hex(0x5B6878), true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(FText::AsNumber(V).ToString(), 34, C, true)];
		};
		const FString Count = N > 1 ? FString::Printf(TEXT(" %d개"), N) : FString();
		Popup = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0x0B1118, 0.55f))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(860)[ClubPanel(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ClubPackArt(Id, 300)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(34, 0, 0, 0).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("팩 구매"), 16, Hex(0x5B6878), true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(bCan ? FString::Printf(TEXT("%s%s%s %s 코인에 구매할까요?"), *Name, *Count, N > 1 ? TEXT("를") : ClubObj(Name), *FText::AsNumber(Price).ToString())
						: FString::Printf(TEXT("코인이 %s 모자라 %s%s%s 구매할 수 없습니다"), *FText::AsNumber(Price - Mine.coins).ToString(), *Name, *Count, N > 1 ? TEXT("를") : ClubObj(Name)), 26, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 22)[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[Coin(TEXT("보유 코인"), Mine.coins, KbuInk)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 14, 26, 0)[Text(TEXT("→"), 30, KbuDim, true)]
						+ SHorizontalBox::Slot().AutoWidth()[Coin(TEXT("구매 후"), Mine.coins - Price, bCan ? Hex(0x2E8B57) : Hex(ClubFitColor[2]))]]
					+ SVerticalBox::Slot().AutoHeight()[Buttons]], FMargin(34, 30), true)]];
	}

	int32 Owned = 0;
	for (const auto& [Id, N] : Mine.packs)
	{
		Owned += FMath::Max(N, 0);
	}
	Pane = 0.0f;
	Mist = 0.9f;
	ClubFoot = FString::Printf(TEXT("미개봉 팩 %d"), Owned);
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Grid]
		+ SHorizontalBox::Slot().AutoWidth().Padding(30, 0, 0, 0)[SNew(SBox).WidthOverride(540)[ClubPanel(SAssignNew(PeekBox, SBox).VAlign(VAlign_Fill), FMargin(34, 28), true)]],
		{{EKbuPad::Ok, ClubShopTab == 0 ? TEXT("구매") : TEXT("열기")}}, Popup);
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

// 팩 열기 (더쇼 카드 뽑기처럼): 밝은 그라데이션 바탕, 왼쪽 위 팩 이름, 같은 크기 뒷면 카드가 한 줄로 놓이고 한 장씩 뒤집힌다.
// 레어 이상은 뒤집기 전에 테두리가 등급 색으로 빛난다 (docs/34 §4.6). 새 카드는 위에 NEW 표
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
	const bool bTiny = N > 5;
	const float Tall = N <= 1 ? 520.0f : N <= 3 ? 440.0f : N <= 5 ? 340.0f : 150.0f;
	const float Wide = FMath::RoundToFloat(Tall * 0.75f);
	const float Halo = bTiny ? 5.0f : 20.0f;
	const float Cell = bTiny ? 160.0f : Wide + Halo * 2.0f + (N <= 3 ? 50.0f : 24.0f);
	const int32 Columns = bTiny ? 10 : FMath::Max(N, 1);
	int32 Best = 0;
	for (int32 I = 1; I < N; ++I)
	{
		Best = O.Cards[I].tier > O.Cards[Best].tier ? I : Best;
	}
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	for (int32 I = 0; I < N; ++I)
	{
		if (I % Columns == 0)
		{
			Grid->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, bTiny ? 6 : 0)[SAssignNew(Line, SHorizontalBox)];
		}
		const kbu::cards::PulledCard& P = O.Cards[I];
		const int32 Index = ClubIndexOf(P.id);
		const int32 Tier = static_cast<int32>(P.tier);
		const bool bGlow = P.tier >= kbu::cards::Tier::Rare;
		const FLinearColor TierC = Hex(ClubTierColor[Tier]);
		auto Shown = [I] { return ClubOpened().RevealAt.IsValidIndex(I) && ClubOpened().RevealAt[I] <= FPlatformTime::Seconds(); };
		auto Waiting = [I] { const double T = ClubOpened().RevealAt.IsValidIndex(I) ? ClubOpened().RevealAt[I] : ClubNotYet; return T < ClubNotYet && T > FPlatformTime::Seconds(); };
		const float Edge = bTiny ? 2.0f : 3.0f;
		// 뒷면: 남색 판에 마름모 격자·금색 이중 테·가운데 로고 (tools/logo/make_club_art.py)
		const TSharedRef<SWidget> BackFace = SNew(SImage).Image(Picture(TEXT("club/card_back_kbo.png")));
		const TSharedRef<SBorder> Back = SNew(SBorder).BorderImage(White()).Padding(Edge)[SNew(SBox).WidthOverride(Wide - Edge * 2.0f).HeightOverride(Tall - Edge * 2.0f)[BackFace]];
		Back->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([bGlow, TierC, Waiting]
		{
			if (!bGlow)
			{
				return FSlateColor(Hex(0x334255));
			}
			const float Pulse = Waiting() ? 0.5f + 0.5f * FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * 18.0f) : 1.0f;
			return FSlateColor(FMath::Lerp(TierC, FLinearColor::White, 0.35f * (1.0f - Pulse)));
		}));
		Back->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		Back->SetRenderTransform(TAttribute<TOptional<FSlateRenderTransform>>::CreateLambda([Waiting] { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(Waiting() ? 1.04f : 1.0f)); }));
		const TSharedRef<SWidget> Face = Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Wide).HeightOverride(Tall));
		TSharedRef<SOverlay> Glow = SNew(SOverlay);
		if (bGlow)
		{
			Glow->AddSlot()[SNew(SImage).Image(Picture(TEXT("club/soft_halo.png"))).ColorAndOpacity(FLinearColor(TierC.R, TierC.G, TierC.B, 0.85f))];
		}
		const bool bFresh = P.fresh;
		const FClubCard* F = Index != INDEX_NONE ? &ClubAll()[Index] : nullptr;
		// 위: 새 카드면 NEW, 특집이면 특집 (뒤집은 뒤에만)
		const FString Badge = P.featured ? FString(TEXT("특집")) : bFresh ? FString(TEXT("NEW")) : FString();
		const TSharedRef<SWidget> TagBox = Badge.IsEmpty() ? StaticCastSharedRef<SWidget>(SNew(SBox)) : StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuYellow)).Padding(FMargin(bTiny ? 5 : 10, bTiny ? 0 : 2))[Text(Badge, bTiny ? 11 : 17, Hex(0x111111), true)]);
		const FString Sub = F ? FString::Printf(TEXT("%s · %s · OVR %d"), *F->SeriesKo, ClubTierKo[Tier], F->Ovr) : FString();
		Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(Cell)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).HeightOverride(bTiny ? 16.0f : 34.0f).VAlign(VAlign_Bottom)[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Visible : EVisibility::Hidden; })[TagBox]]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(Wide + Halo * 2.0f).HeightOverride(Tall + Halo * 2.0f)[SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBox).Visibility(bGlow ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Glow]]
				+ SOverlay::Slot().Padding(Halo).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Collapsed : EVisibility::Visible; })[Back]]
					+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Visible : EVisibility::Collapsed; })[Face]]]]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, bTiny ? 0 : 6, 0, 0)[SNew(SBox).Visibility_Lambda([Shown] { return Shown() ? EVisibility::Visible : EVisibility::Hidden; })[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[bTiny ? SNullWidget::NullWidget : Cut(F ? F->Name : FString(), 24, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[bTiny ? SNullWidget::NullWidget : Text(bFresh || P.featured ? Sub : Sub + TEXT(" · 중복"), 16, Hex(0x4A5868), true)]]]]];
	}

	// 왼쪽 위: 팩 이름과 장수 (위 메뉴 띠 대신)
	const FString Pack = O.Pack;
	const kbu::cards::PackKind* K = Pack.IsEmpty() ? nullptr : kbu::cards::FindPack(KbuToUtf8(Pack));
	const FString PackName = K ? KbuToFString(K->nameKo) : FString(ClubBackTo == 9 ? TEXT("컬렉션 보상") : ClubBackTo == 11 ? TEXT("교환소") : TEXT("프로그램 보상"));
	int32 More = 0;
	if (R.Mine && !Pack.IsEmpty())
	{
		const auto Left = R.Mine->packs.find(KbuToUtf8(Pack));
		More = Left != R.Mine->packs.end() ? Left->second : 0;
	}
	ClubTop = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)[SNew(SBox).WidthOverride(76).HeightOverride(76)[SNew(SImage).Image(Picture(TEXT("logo/kbo_prime_cut_light.png")))]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(PackName, 36, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight()[Text(More > 0 ? FString::Printf(TEXT("카드 %d장 · 남은 팩 %d개"), N, More) : FString::Printf(TEXT("카드 %d장"), N), 17, Hex(0x5B6878), true)]];
	ClubFoot = R.Mine ? FString::Printf(TEXT("코인 %s"), *FText::AsNumber(R.Mine->coins).ToString()) : FString();

	int32 Fresh = 0;
	int64 Dup = 0;
	for (const kbu::cards::PulledCard& P : O.Cards)
	{
		Fresh += P.fresh ? 1 : 0;
		Dup += P.fresh ? 0 : kbu::cards::QuickSellValue(P.tier);
	}
	// 단추: 뒤집기 전에는 모두 뒤집기·한 장, 다 뒤집으면 다음 팩·교환소·겹친 카드 팔기
	const FString BackKo = ClubBackTo == 8 ? TEXT("프로그램으로") : ClubBackTo == 9 ? TEXT("컬렉션으로") : ClubBackTo == 11 ? TEXT("교환소로") : TEXT("상점으로");
	const TFunction<void()> Next = [this, More, Pack]
		{
			if (More > 0 && !Pack.IsEmpty())
			{
				ClubOpenPack(Pack);
				return;
			}
			ClubPage = ClubBackTo;
			bAnew = true;
			Session->Touch();
		};
	const TSharedRef<SWidget> Before = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[SNew(SBox).MinDesiredWidth(220)[ClubDeed(TEXT("모두 뒤집기"), [this] { ClubFlip(true); }, TEXT("club_open_all"), true, !ClubAllShown(), FString(), 56)]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).MinDesiredWidth(220).Visibility(N > 1 ? EVisibility::Visible : EVisibility::Collapsed)[ClubDeed(TEXT("한 장 뒤집기"), [this] { ClubFlip(false); }, TEXT("club_open_one"), false, false, FString(), 56)]];
	TSharedRef<SHorizontalBox> After = SNew(SHorizontalBox);
	After->AddSlot().AutoWidth().Padding(0, 0, 14, 0)[SNew(SBox).MinDesiredWidth(220)[ClubDeed(More > 0 && !Pack.IsEmpty() ? FString::Printf(TEXT("다음 팩 열기 (남은 %d)"), More) : BackKo, Next, TEXT("club_open_go"), true, ClubAllShown(), FString(), 56)]];
	if (!Pack.IsEmpty() && N - Fresh > 0)
	{
		After->AddSlot().AutoWidth().Padding(0, 0, 14, 0)[ClubDeed(TEXT("중복 카드 교환소로"), [this] { ClubGoBig(5); ClubGoSub(3); }, TEXT("club_open_ex"), false, false, FString(), 56)];
		if (O.Sold < 0)
		{
			After->AddSlot().AutoWidth()[ClubDeed(FString::Printf(TEXT("중복 카드 판매 +%s"), *FText::AsNumber(Dup).ToString()), [this] { ClubOpenPad(EKbuPad::Y); }, TEXT("club_open_sell"), false, false, FString(), 56)];
		}
	}
	const bool bDone = ClubAllShown();
	const TSharedRef<SWidget> Buttons = bDone ? StaticCastSharedRef<SWidget>(After) : Before;
	double Pending = 0.0; // 에픽 이상이 멈췄다 뒤집히는 때. 그때 단추를 다시 만든다
	for (const double T : O.RevealAt)
	{
		Pending = T < ClubNotYet && T > FPlatformTime::Seconds() ? FMath::Max(Pending, T) : Pending;
	}
	ClubOpenAt = Pending;
	const FString Note = O.Sold >= 0 ? FString::Printf(TEXT("중복 카드를 판매해 %s 코인을 받았습니다"), *FText::AsNumber(O.Sold).ToString())
		: Pack.IsEmpty() ? FString(TEXT("받은 카드는 바로 보관함에 들어갔습니다 · 보상 카드는 판매할 수 없습니다"))
		: FString::Printf(TEXT("새 카드 %d · 중복 %d"), Fresh, N - Fresh);
	LeftMore.Reset();
	if (N > 1 && !ClubAllShown())
	{
		LeftMore.Add({EKbuPad::X, TEXT("모두 뒤집기")});
	}
	if (O.Sold < 0 && Dup > 0)
	{
		LeftMore.Add({EKbuPad::Y, TEXT("중복 카드 판매")});
	}
	const int32 BestTier = static_cast<int32>(O.Cards[Best].tier);
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center)[SNew(SOverlay)
			// 카드 뒤 가운데에 옅은 빛 (한 장이 레어 이상이면 등급 색)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).Visibility(bTiny ? EVisibility::Collapsed : EVisibility::HitTestInvisible).WidthOverride(1500).HeightOverride(Tall + 260.0f)
				[SNew(SImage).Image(Picture(TEXT("club/soft_radial.png"))).ColorAndOpacity(N <= 1 && BestTier >= static_cast<int32>(kbu::cards::Tier::Rare) ? FLinearColor(Hex(ClubTierColor[BestTier]).R, Hex(ClubTierColor[BestTier]).G, Hex(ClubTierColor[BestTier]).B, 0.3f) : Hex(0xFFFFFF, 0.8f))]]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Grid]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 14)[SNew(SBox).Visibility_Lambda([] { return ClubAllShown() ? EVisibility::Visible : EVisibility::Hidden; })[Text(Note, 17, Hex(0x4A5868), true)]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Buttons], {{EKbuPad::Ok, ClubAllShown() ? FString(TEXT("선택")) : FString(TEXT("뒤집기"))}});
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
			Session->Message = O.Sold > 0 ? FString::Printf(TEXT("중복 카드를 판매해 %s 코인을 받았습니다"), *FText::AsNumber(O.Sold).ToString()) : FString(TEXT("판매할 중복 카드가 없습니다"));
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
