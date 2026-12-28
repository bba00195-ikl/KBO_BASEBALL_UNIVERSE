// 다이아몬드 클럽 2차례: 시작하기·홈·내 팀 (docs/34 §4.1·4.2·4.5). KbuClubUi.inl 다음에 KbuUi.cpp 끝에서 불러 쓴다.

#include "kbu/cards/club.hpp"
#include "kbu/cards/club_reward.hpp"

namespace
{
// 코어의 카드 목록과 내 구단. 저장 파일은 시즌 모드와 따로 (Saved/DiamondClub/club.kbc)
struct FClubRun
{
	TOptional<kbu::cards::Catalog> Cat;
	TOptional<kbu::cards::Club> Mine;
	FString File;
	FString Error;
	bool bRead = false;
};

FClubRun& ClubRun()
{
	static FClubRun R;
	if (R.bRead)
	{
		return R;
	}
	R.bRead = true;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KbuClubFile="), R.File)) // 화면 확인용으로 다른 파일을 쓸 수 있다
	{
		R.File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DiamondClub") / TEXT("club.kbc"));
	}
	auto Cat = kbu::cards::Catalog::Load(std::filesystem::path(*FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory())));
	if (!Cat)
	{
		R.Error = KbuToFString(Cat.GetError().message);
		return R;
	}
	R.Cat.Emplace(std::move(Cat).Value());
	if (FPaths::FileExists(R.File))
	{
		auto Kept = kbu::cards::LoadClub(std::filesystem::path(*R.File));
		if (Kept)
		{
			R.Mine.Emplace(std::move(Kept).Value());
		}
		else
		{
			R.Error = KbuToFString(Kept.GetError().message);
		}
	}
	int32 Test = 0; // 화면 확인용: 저장이 없으면 이 구단(1~10)으로 바로 만든다
	if (!R.Mine && FParse::Value(FCommandLine::Get(), TEXT("KbuClubNew="), Test) && Test >= 1 && Test <= 10)
	{
		auto Made = kbu::cards::StartClub(*R.Cat, KbuToUtf8(ClubTeamIds[Test - 1]), "부산 갈매기", 0x0B2D5B, "kbo:stadium_sajik", 2027);
		if (Made)
		{
			R.Mine.Emplace(std::move(Made).Value());
			FString Short;
			FParse::Value(FCommandLine::Get(), TEXT("KbuClubAbbr="), Short);
			R.Mine->abbr = KbuToUtf8(Short);
		}
	}
	return R;
}

int64 ClubSellPrice(const FString& Id)
{
	const FClubRun& R = ClubRun();
	const kbu::cards::Card* C = R.Cat && R.Mine ? R.Cat->Find(KbuToUtf8(Id)) : nullptr;
	return C ? kbu::cards::BookOf(*C, R.Mine->seed, R.Mine->marketDay).BestSell() : -1;
}

int32 ClubOwns(const FString& Id)
{
	const FClubRun& R = ClubRun();
	if (!R.Mine)
	{
		return 0;
	}
	const auto It = R.Mine->owned.find(KbuToUtf8(Id));
	return It == R.Mine->owned.end() ? 0 : It->second;
}

// 가진 장수 가운데 팔 수 있는 장수 (보상으로 받은 카드는 No Sell)
int32 ClubSellable(const FString& Id)
{
	const FClubRun& R = ClubRun();
	return R.Mine ? kbu::cards::SellableCount(*R.Mine, KbuToUtf8(Id)) : 0;
}

bool ClubInCollection(const std::string& Id)
{
	const FClubRun& R = ClubRun();
	return R.Mine && kbu::cards::Registered(*R.Mine, Id);
}

bool ClubKeep()
{
	FClubRun& R = ClubRun();
	if (!R.Mine)
	{
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(R.File), true);
	return kbu::cards::SaveClub(std::filesystem::path(*R.File), *R.Mine).Ok();
}

// 시즌 1 보상표 (카드 목록을 읽은 뒤 한 번)
const kbu::cards::Season* ClubSeason()
{
	static TOptional<kbu::cards::Season> Season;
	static bool bTried = false;
	FClubRun& R = ClubRun();
	if (!bTried && R.Cat)
	{
		bTried = true;
		auto Got = kbu::cards::LoadSeason(std::filesystem::path(*FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory())), *R.Cat);
		if (Got)
		{
			Season.Emplace(std::move(Got).Value());
		}
		else
		{
			R.Error = KbuToFString(Got.GetError().message);
		}
	}
	return Season.GetPtrOrNull();
}

int32 ClubIndexOf(const std::string& Id)
{
	static TMap<FString, int32> Map;
	if (Map.IsEmpty())
	{
		const TArray<FClubCard>& All = ClubAll();
		for (int32 I = 0; I < All.Num(); ++I)
		{
			Map.Add(All[I].Id, I);
		}
	}
	const int32* Found = Map.Find(KbuToFString(Id));
	return Found ? *Found : INDEX_NONE;
}

uint32 ClubTeamColor(const FString& Org)
{
	for (const FClubCard& C : ClubAll())
	{
		if (C.Org == Org && C.Series == TEXT("live27"))
		{
			return C.Color;
		}
	}
	return 0x1F3A5F;
}

uint32 ClubScoreColor(double Score)
{
	return Score >= 85 ? ClubTierColor[4] : Score >= 75 ? ClubTierColor[3] : Score >= 65 ? ClubTierColor[2] : Score >= 55 ? ClubTierColor[1] : ClubTierColor[0];
}

// 0~8 타순, 9~13 후보, 14~18 선발, 19~26 불펜
constexpr int32 ClubSlots = 27;
std::string& ClubSlot(kbu::cards::Lineup& L, int32 S)
{
	return S < 9 ? L.order[S] : S < 14 ? L.bench[S - 9] : S < 19 ? L.rotation[S - 14] : L.bullpen[S - 19];
}
const std::string& ClubSlot(const kbu::cards::Lineup& L, int32 S)
{
	return ClubSlot(const_cast<kbu::cards::Lineup&>(L), S);
}

int32 ClubWhereIs(const kbu::cards::Lineup& L, const std::string& Id)
{
	for (int32 S = 0; S < ClubSlots; ++S)
	{
		if (ClubSlot(L, S) == Id)
		{
			return S;
		}
	}
	return INDEX_NONE;
}

FString ClubSlotName(int32 S)
{
	return S < 9 ? FString::Printf(TEXT("%d번"), S + 1) : S < 14 ? FString::Printf(TEXT("후보 %d"), S - 8) : S < 19 ? FString::Printf(TEXT("선발 %d"), S - 13) : FString::Printf(TEXT("불펜 %d"), S - 18);
}

FString ClubSlotKind(const kbu::cards::Lineup& L, int32 S)
{
	return S < 9 ? ClubPosKo(KbuToFString(L.spot[S])) : S < 14 ? FString(TEXT("후보 타자")) : S < 19 ? FString(TEXT("선발 투수")) : FString(TEXT("불펜 투수"));
}

// 이 자리에 맞는 정도: 0 주 포지션 ●, 1 가능한 포지션 ○, 2 다른 자리 ▲ (감점)
int32 ClubFit(const kbu::cards::Card& C, const kbu::cards::Lineup& L, int32 S)
{
	if (S < 9)
	{
		const std::string& Spot = L.spot[S];
		if (C.pitcher)
		{
			return 2;
		}
		if (C.primaryPosition == Spot)
		{
			return 0;
		}
		return C.CanPlay(Spot) ? 1 : 2;
	}
	if (S < 14)
	{
		return C.pitcher ? 2 : 0;
	}
	if (S < 19)
	{
		return !C.pitcher ? 2 : C.Starts() ? 0 : 1;
	}
	return !C.pitcher ? 2 : C.Relieves() ? 0 : 1; // 불펜은 RP·CP 를 가리지 않는다
}

const TCHAR* const ClubFitMark[] = {TEXT("●"), TEXT("○"), TEXT("▲")};
const uint32 ClubFitColor[] = {0x2E8B57, 0x6B7785, 0xD9822B};

// 자리를 바꾼 편성. 들어올 카드가 다른 자리에 있었으면 서로 맞바꾼다
kbu::cards::Lineup ClubSwapped(const kbu::cards::Lineup& L, int32 S, const std::string& Id)
{
	kbu::cards::Lineup Out = L;
	const int32 Was = ClubWhereIs(L, Id);
	const std::string Old = ClubSlot(Out, S);
	ClubSlot(Out, S) = Id;
	if (Was != INDEX_NONE)
	{
		ClubSlot(Out, Was) = Old;
	}
	return Out;
}

TeamId ClubMarkOf(const TSharedPtr<FKbuCoreData>& Data, const FString& Org)
{
	for (std::size_t I = 0; Data && I < Data->Pack.teams.size(); ++I)
	{
		if (KbuToFString(Data->Pack.teams[I].sourceId) == Org)
		{
			return TeamId(static_cast<uint32>(I));
		}
	}
	return TeamId();
}

// 내 팀의 한 줄: 자리, 이름, 포지션, 맞는 정도, OVR
TSharedRef<SWidget> ClubRowFace(const FString& Lead, const FString& Spot, const kbu::cards::Card* C, int32 Fit, TAttribute<FSlateColor> Ground)
{
	const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
	const FClubCard* Face = Index != INDEX_NONE ? &ClubAll()[Index] : nullptr;
	const FLinearColor Tone = Face ? Hex(ClubTierColor[Face->Tier]) : Hex(0xB9C3CD);
	return SNew(SBox).HeightOverride(44)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ground).Padding(0)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(Tone)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[SNew(SBox).WidthOverride(26)[Text(Lead, 16, KbuDim, true)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(92)[Text(Spot, 16, KbuInk)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(C ? KbuToFString(C->nameKo) : FString(TEXT("비어 있음")), 18, C ? KbuInk : Hex(ClubFitColor[2]), true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).WidthOverride(30)[Text(Face ? Face->Pos : FString(), 14, KbuDim)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[SNew(SBox).WidthOverride(20).HAlign(HAlign_Center)[Text(C ? ClubFitMark[Fit] : TEXT(""), 15, Hex(ClubFitColor[Fit]), true)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 14, 0)[SNew(SBox).WidthOverride(40).HAlign(HAlign_Right)[Text(C ? FString::FromInt(C->ovr) : FString(TEXT("-")), 22, Face && Face->Tier >= 2 ? Tone : KbuInk, true)]]]];
}

// 홈 배경: 내 클럽 홈 구장을 게임에서 찍은 항공 화면 (data/ui/home/<구장>.jpg, 마크가 보여 로컬 전용).
// 클럽에 구장이 없으면 구단 연고 구장, 그림이 없으면 New잠실 그림
FString ClubHomeArt(const kbu::cards::Club& Mine)
{
	FString Park = KbuToFString(Mine.stadium);
	if (Park.IsEmpty())
	{
		static const TMap<FString, FString> Homes = {{TEXT("kbo:team_kia"), TEXT("gwangju")}, {TEXT("kbo:team_lg"), TEXT("new_jamsil")}, {TEXT("kbo:team_hanwha"), TEXT("daejeon")},
			{TEXT("kbo:team_kiwoom"), TEXT("gocheok")}, {TEXT("kbo:team_nc"), TEXT("changwon")}, {TEXT("kbo:team_samsung"), TEXT("daegu")}, {TEXT("kbo:team_lotte"), TEXT("sajik")},
			{TEXT("kbo:team_doosan"), TEXT("new_jamsil")}, {TEXT("kbo:team_ssg"), TEXT("incheon")}, {TEXT("kbo:team_kt"), TEXT("suwon")}};
		const FString* Home = Homes.Find(KbuToFString(Mine.startTeam));
		Park = Home ? *Home : FString();
	}
	Park.RemoveFromStart(TEXT("kbo:stadium_"));
	if (Park == TEXT("new_jamsil"))
	{
		return TEXT("new_jamsil_day.jpg");
	}
	const FString File = TEXT("home/") + Park + TEXT(".jpg");
	for (const TCHAR* Up : {TEXT("../../ui"), TEXT("../ui")})
	{
		if (!Park.IsEmpty() && FPaths::FileExists(FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / File)))
		{
			return File;
		}
	}
	return TEXT("new_jamsil_day.jpg");
}
} // namespace

// ---- 공통 틀 (시안 out/ui_sian/club_home/all): 위 띠의 큰 메뉴(LT/RT)와 작은 탭(LB/RB)

int32 SKbuUi::ClubBig() const
{
	switch (ClubPage)
	{
	case 5:
	case 6:
	case 7:
	case 12:
	case 13:
	case 14: return 1;
	case 2: return 2;
	case 1: return 3;
	case 8:
	case 9: return 4;
	case 3:
	case 4:
	case 10:
	case 11: return 5;
	default: return 0;
	}
}

TArray<FString> SKbuUi::ClubSubs(int32& On) const
{
	On = 0;
	switch (ClubBig())
	{
	case 0:
		On = ClubHomeTab;
		return {TEXT("추천"), TEXT("리그"), TEXT("도전 길"), TEXT("빠른 도전"), TEXT("이벤트")};
	case 1:
		if (ClubPage == 6 || ClubPage == 7)
		{
			return {};
		}
		On = ClubPage == 12 ? 1 : ClubPage == 13 ? 4 : ClubPage == 14 ? 5 : ClubPage == 15 ? 6 : ClubGameTab;
		return {TEXT("전체"), TEXT("리그"), TEXT("도전 길"), TEXT("빠른 도전"), TEXT("이벤트"), TEXT("컨퀘스트"), TEXT("쇼다운")};
	case 2:
		On = ClubView;
		return {TEXT("라인업"), TEXT("투수진"), TEXT("벤치"), TEXT("팀 점수")};
	case 3:
		On = ClubSeries == 1 ? 1 : ClubSeries == 3 ? 2 : ClubSeries == 2 ? 3 : ClubSeries == 12 ? 4 : 0; // 탭이 없는 시리즈는 모든 카드 안에서 거른 것
		return {TEXT("모든 카드"), TEXT("라이브"), TEXT("원년 1982"), TEXT("새 유니폼"), TEXT("보상 카드")};
	case 4:
		On = ClubPage == 9 ? 2 : ClubProgTab == 0 ? 0 : 1;
		return {TEXT("XP 보상 길"), TEXT("프로그램"), TEXT("컬렉션")};
	default:
		if (ClubPage == 4 && ClubBackTo != 3) // 보상 카드 받기는 탭 없이 제목만
		{
			return {};
		}
		On = ClubPage == 4 ? 1 : ClubPage == 10 ? 2 : ClubPage == 11 ? 3 : ClubShopTab;
		return {TEXT("팩 구매"), TEXT("내 팩"), TEXT("시장"), TEXT("교환소")};
	}
}

FString SKbuUi::ClubTitle() const
{
	if (ClubPage == 6)
	{
		return ClubKind == 5 ? TEXT("쇼다운") : ClubKind == 4 ? TEXT("컨퀘스트 본거지 경기") : ClubKind == 3 ? TEXT("이벤트 경기") : ClubKind == 2 ? TEXT("리그 경기") : ClubKind == 1 ? TEXT("도전 길 경기") : TEXT("빠른 도전");
	}
	return ClubPage == 7 ? TEXT("경기 결과") : ClubPage == 4 ? (ClubBackTo == 3 ? TEXT("팩 열기") : TEXT("보상 받기")) : FString();
}

// 큰 메뉴로 옮기기: 그 메뉴의 첫 화면
void SKbuUi::ClubGoBig(int32 Big)
{
	ClubEdit = -1;
	ClubBuying.Reset();
	ClubColOpen.Reset();
	ClubRegAsk.Reset();
	ClubOrderSide = 0;
	ClubMarketAsk = 0;
	bClubExSure = false;
	bClubLeagueQuit = false;
	ClubBasket.Reset();
	switch ((Big % 6 + 6) % 6)
	{
	case 1: ClubPage = 5; ClubGameTab = 0; break;
	case 2: ClubPage = 2; ClubView = 0; break;
	case 3: ClubPage = 1; ClubMine = 1; ClubSeries = 0; break;
	case 4: ClubPage = 8; ClubProgTab = 0; break;
	case 5: ClubPage = 3; ClubShopTab = 0; break;
	default: ClubPage = 0; break;
	}
	Scrolls.Reset();
	bAnew = true;
	Session->Message.Reset();
	Session->Touch();
}

// 작은 탭으로 옮기기
void SKbuUi::ClubGoSub(int32 Sub)
{
	ClubEdit = -1;
	switch (ClubBig())
	{
	case 0: ClubHomeTab = Sub; break;
	case 1:
		bClubLeagueQuit = false;
		if (Sub == 1)
		{
			ClubPage = 12;
		}
		else if (Sub == 4)
		{
			ClubPage = 13;
		}
		else if (Sub == 5)
		{
			ClubPage = 14;
			ClubCqFrom = -1;
		}
		else if (Sub == 6)
		{
			ClubPage = 15;
		}
		else
		{
			ClubPage = 5;
			ClubGameTab = Sub;
		}
		break;
	case 2: ClubView = Sub; break;
	case 3:
	{
		static const int32 Series[] = {0, 1, 3, 2, 12};
		ClubSeries = Series[FMath::Clamp(Sub, 0, 4)];
		break;
	}
	case 4:
		ClubColOpen.Reset();
		ClubRegAsk.Reset();
		if (Sub == 2)
		{
			ClubPage = 9;
		}
		else
		{
			ClubPage = 8;
			ClubProgTab = Sub == 0 ? 0 : 1;
		}
		break;
	default:
		ClubBuying.Reset();
		ClubOrderSide = 0;
		ClubMarketAsk = 0;
		bClubExSure = false;
		ClubBasket.Reset();
		ClubPage = Sub <= 1 ? 3 : Sub == 2 ? 10 : 11;
		ClubShopTab = Sub <= 1 ? Sub : ClubShopTab;
		break;
	}
	Scrolls.Reset();
	bAnew = true;
	Session->Message.Reset();
	Session->Touch();
}

TSharedRef<SWidget> SKbuUi::ClubTopBar()
{
	const kbu::cards::Club& Mine = *ClubRun().Mine;
	static const TCHAR* Names[] = {TEXT("홈"), TEXT("경기"), TEXT("내 팀"), TEXT("카드"), TEXT("진행"), TEXT("상점")};
	const int32 Big = ClubBig();
	TSharedRef<SHorizontalBox> Menu = SNew(SHorizontalBox);
	auto Trigger = [this](EKbuPad K)
	{
		const TSharedRef<SButton> B = Click([this, K] { Pad(K, bPad); bKbuMouse = true; });
		B->SetContent(Cap(K));
		return B;
	};
	Menu->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[Trigger(EKbuPad::Prev2)];
	for (int32 I = 0; I < 6; ++I)
	{
		const bool bOn = I == Big;
		const TSharedRef<SButton> Item = Click([this, I] { ClubGoBig(I); });
		Item->SetContent(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Names[I], bOn ? 32 : 18, bOn ? KbuInk : Hex(0x9AA5B3), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[SNew(SBox).HeightOverride(5)[SNew(SImage).Image(White()).ColorAndOpacity(bOn ? Hex(KbuYellow) : FLinearColor::Transparent)]]);
		Menu->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, bOn ? 0 : 6, 12, 0)[Item];
	}
	Menu->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(2, 0, 0, 0)[Trigger(EKbuPad::Next2)];

	int32 On = 0;
	const TArray<FString> Subs = ClubSubs(On);
	TSharedRef<SWidget> Second = SNullWidget::NullWidget;
	if (!Subs.IsEmpty())
	{
		TSharedRef<SHorizontalBox> Track = SNew(SHorizontalBox);
		for (int32 I = 0; I < Subs.Num(); ++I)
		{
			const bool bOn = I == On;
			const TSharedRef<SButton> Pill = Click([this, I] { ClubGoSub(I); });
			Pill->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bOn ? Hex(KbuYellow) : FLinearColor::Transparent).Padding(FMargin(16, 7))[Text(Subs[I], 20, bOn ? KbuInk : Hex(0x5B6878), true)]);
			Track->AddSlot().AutoWidth()[Pill];
		}
		Second = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Cap(EKbuPad::Prev)]
				+ SHorizontalBox::Slot().AutoWidth()[Cap(EKbuPad::Next)]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xE3E8EE, 0.96f)).Padding(4)[Track]];
	}
	else if (const FString Title = ClubTitle(); !Title.IsEmpty())
	{
		Second = SNew(SBox).Padding(FMargin(0, 38, 0, 0))[Text(Title, 30, KbuInk, true)];
	}
	auto Purse = [](const TCHAR* Icon, const TCHAR* Name, const FString& Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(34).HeightOverride(34)[SNew(SImage).Image(Picture(Icon))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Name, 13, Hex(0x5B6878), true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, -4, 0, 0)[Text(Value, 22, KbuInk, true)]];
	};
	const TSharedRef<SWidget> Wallet = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFAFBFC, 0.92f)).Padding(FMargin(22, 8))[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 26, 0)[Purse(TEXT("club/icon_coin.png"), TEXT("코인"), FText::AsNumber(Mine.coins).ToString())]
		+ SHorizontalBox::Slot().AutoWidth()[Purse(TEXT("club/icon_xp.png"), TEXT("XP"), FText::AsNumber(Mine.xp).ToString())]];

	return SNew(SBox).HeightOverride(110)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 30, 5)[SNew(SBox).WidthOverride(70).HeightOverride(70)[SNew(SImage).Image(Picture(TEXT("logo/kbo_prime_cut_light.png")))]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 0, 14)[Menu]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(26, 0, 26, 14)[SNew(SBox).WidthOverride(2).HeightOverride(50)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xC9D1D9))]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 0, 16)[Second]
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 0, 8)[Wallet]];
}

// 화면 안의 작은 고르기: 고른 것은 노란 칸. 방향키로 가서 누른다
TSharedRef<SWidget> SKbuUi::ClubChips(const TArray<FString>& Names, int32 Now, TFunction<void(int32)> Pick, const FString& Key)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		const bool bOn = I == Now;
		const TSharedRef<SBorder> Chip = SNew(SBorder).BorderImage(White()).Padding(FMargin(16, 7))[Text(Names[I], 18, bOn ? KbuInk : Hex(0x5B6878), true)];
		const TWeakPtr<SWidget> Self = Chip;
		Chip->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bOn] { return FSlateColor(bOn ? Hex(KbuYellow) : Hot(Self) ? Hex(0xFFFFFF) : Hex(0xE3E8EE, 0.96f)); }));
		Chip->SetCursor(EMouseCursor::Hand);
		Chip->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Pick, I](const FGeometry&, const FPointerEvent&) { Pick(I); return FReply::Handled(); }));
		Pickable(Chip, TFunction<void()>([Pick, I] { Pick(I); }), Key + FString::FromInt(I), false);
		Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBorder).BorderImage(White()).Padding(2).BorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }))[Chip]];
	}
	return Row;
}

TSharedRef<SWidget> SKbuUi::ClubScreen()
{
	const FClubRun& R = ClubRun();
	if (!R.Cat)
	{
		Art = TEXT("field_soft.jpg");
		return Full(Paper(Wrap(TEXT("카드 파일을 읽지 못했습니다: ") + R.Error, 18)), {});
	}
	if (!R.Mine)
	{
		return ClubStart();
	}
	ClubShopTest();
	ClubGameTest();
	ClubLeagueTest();
	ClubEventTest();
	ClubShowdownTest();
	ClubConquestTest();
	ClubRewardTest();
	ClubBackdrop = ClubHomeArt(*R.Mine);
	ClubFoot = FString::Printf(TEXT("%s   ·   내 팀 %.1f"), *KbuToFString(R.Mine->name), kbu::cards::TeamScore(*R.Cat, R.Mine->lineup));
	ClubTop = ClubTopBar();
	const TSharedRef<SWidget> Page = ClubPage == 1 ? ClubCards() : ClubPage == 2 ? ClubTeamPage() : ClubPage == 3 ? ClubShop() : ClubPage == 4 ? ClubOpenView()
		: ClubPage == 5 ? ClubGames() : ClubPage == 6 ? ClubPrep() : ClubPage == 7 ? ClubResult() : ClubPage == 8 ? ClubPrograms() : ClubPage == 9 ? ClubCollections() : ClubPage == 10 ? ClubMarket() : ClubPage == 11 ? ClubExchange() : ClubPage == 12 ? ClubLeague() : ClubPage == 13 ? ClubEvents() : ClubPage == 14 ? ClubConquest() : ClubPage == 15 ? ClubShowdown() : ClubHome();
	ClubTop.Reset(); // 틀을 안 쓴 화면이 남긴 것을 다른 화면이 쓰지 않게
	ClubFoot.Reset();
	bClubFlat = false;
	ClubSolid = FLinearColor::Transparent;
	return Page;
}

bool SKbuUi::ClubBack()
{
	if (!ClubRun().Mine)
	{
		return false;
	}
	if (ClubEdit >= 0)
	{
		ClubEdit = -1;
		Session->Touch();
		return true;
	}
	if (ClubPage == 10 && ClubOrderSide != 0) // 주문 걸기를 그만둔다
	{
		ClubOrderSide = 0;
		Session->Touch();
		return true;
	}
	if (ClubPage == 9 && !ClubRegAsk.IsEmpty()) // 등록 확인 창 닫기
	{
		ClubRegAsk.Reset();
		bAnew = true;
		Session->Touch();
		return true;
	}
	if (ClubPage == 9 && !ClubColOpen.IsEmpty()) // 연 컬렉션 → 목록
	{
		ClubColOpen.Reset();
		ClubRegAsk.Reset();
		Scrolls.Remove(TEXT("clubcol"));
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if (ClubPage == 11 && bClubExSure)
	{
		bClubExSure = false;
		Session->Touch();
		return true;
	}
	if (ClubPage == 4) // 팩 열기 → 상점 (결과는 이미 저장). 보상 카드면 프로그램·컬렉션으로
	{
		ClubPage = ClubBackTo;
		bAnew = true;
		Session->Touch();
		return true;
	}
	if (ClubPage == 14 && bClubCqGoals) // 목표 창 닫기
	{
		bClubCqGoals = false;
		Session->Touch();
		return true;
	}
	if (ClubPage == 14 && ClubCqFrom >= 0) // 고른 칸 풀기
	{
		ClubCqFrom = -1;
		Session->Touch();
		return true;
	}
	if (ClubPage == 6 && ClubKind == 4) // 본거지 경기를 안 하고 나가면 공격 취소 (팬은 그대로)
	{
		ClubRun().Mine->conquest.battle = kbu::cards::ConquestBattle{};
		ClubKeep();
	}
	if (ClubPage == 6 || ClubPage == 7) // 준비·결과 → 경기 목록 (리그 경기는 리그 화면)
	{
		ClubPage = ClubKind == 2 ? 12 : ClubKind == 3 ? 13 : ClubKind == 4 ? 14 : ClubKind == 5 ? 15 : 5;
		ClubOutcome.Reset();
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if (ClubPage == 12 || ClubPage == 13 || ClubPage == 14 || ClubPage == 15) // 리그·이벤트·컨퀘스트·쇼다운 → 경기 목록
	{
		ClubPage = 5;
		bClubLeagueQuit = false;
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if (ClubPage == 10 && ClubMarketAsk != 0) // 시장 확인 창 닫기
	{
		ClubMarketAsk = 0;
		bAnew = true;
		Session->Touch();
		return true;
	}
	if (ClubPage == 3 && !ClubBuying.IsEmpty())
	{
		ClubBuying.Reset();
		bAnew = true;
		Session->Touch();
		return true;
	}
	if (ClubPage != 0)
	{
		ClubPage = 0;
		ClubView = 0;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	return false;
}

bool SKbuUi::ClubPad(EKbuPad Key)
{
	FClubRun& R = ClubRun();
	const bool bCards = R.Mine.IsSet() && ClubPage == 1;
	if (R.Mine.IsSet() && Key == EKbuPad::Menu) // 설정
	{
		ShowHelp(true);
		return true;
	}
	if (R.Mine.IsSet() && ClubPage == 12 && Key == EKbuPad::X && R.Mine->league.active) // 리그 그만두기 (두 번)
	{
		ClubLeagueQuit();
		return true;
	}
	if (R.Mine.IsSet() && ClubPage == 14 && Key == EKbuPad::Y) // 컨퀘스트: 다음 단계
	{
		ClubCqNext();
		return true;
	}
	if (R.Mine.IsSet() && ClubPage == 14 && Key == EKbuPad::X) // 컨퀘스트: 목표·규칙 창
	{
		bClubCqGoals = !bClubCqGoals;
		Session->Touch();
		return true;
	}
	if (R.Mine.IsSet() && (ClubPage == 0 || ClubPage == 5) && Key == EKbuPad::Y) // 홈·경기: 리그 순위표
	{
		ClubGoBig(1);
		ClubGoSub(1);
		return true;
	}
	if (R.Mine.IsSet() && (Key == EKbuPad::Prev2 || Key == EKbuPad::Next2))
	{
		ClubGoBig(ClubBig() + (Key == EKbuPad::Next2 ? 1 : 5));
		return true;
	}
	if (R.Mine.IsSet() && (Key == EKbuPad::Prev || Key == EKbuPad::Next) && ClubColOpen.IsEmpty())
	{
		int32 On = 0;
		const TArray<FString> Subs = ClubSubs(On);
		if (!Subs.IsEmpty())
		{
			ClubGoSub((On + (Key == EKbuPad::Next ? 1 : Subs.Num() - 1)) % Subs.Num());
			return true;
		}
	}
	if (R.Mine.IsSet() && ClubPage == 4 && ClubOpenPad(Key))
	{
		return true;
	}
	if (R.Mine.IsSet() && ClubPage == 10 && ClubMarketPad(Key))
	{
		return true;
	}
	if (R.Mine.IsSet() && ClubPage == 11 && ClubExchangePad(Key))
	{
		return true;
	}
	if (Key == EKbuPad::Y && bCards) // 가진 카드만 / 모든 카드
	{
		ClubMine = 1 - ClubMine;
		Scrolls.Remove(TEXT("clubcards"));
		bAnew = true;
		Session->Touch();
		return true;
	}
	if ((Key == EKbuPad::Prev || Key == EKbuPad::Next || Key == EKbuPad::RollUp || Key == EKbuPad::RollDown) && R.Mine.IsSet() && ClubPage == 9 && !ClubColOpen.IsEmpty()) // 연 컬렉션: 카드 한 줄씩 내리기
	{
		if (const TSharedPtr<SScrollBox> Box = ClubColScroll.Pin())
		{
			const bool bDown = Key == EKbuPad::Next || Key == EKbuPad::RollDown;
			const float To = FMath::Clamp(Box->GetScrollOffset() + (bDown ? 338.0f : -338.0f), 0.0f, Box->GetScrollOffsetOfEnd());
			Box->SetScrollOffset(To);
			Scrolls.Add(TEXT("clubcol"), To);
		}
		return true;
	}
	if (Key == EKbuPad::X && R.Mine.IsSet() && ClubPage == 9 && ClubColOpen.IsEmpty() && !ClubColHot.IsEmpty()) // 컬렉션 목록: 보고 있는 컬렉션의 받을 보상
	{
		if (const kbu::cards::Season* Season = ClubSeason())
		{
			if (const kbu::cards::Collection* C = Season->FindCollection(KbuToUtf8(ClubColHot)))
			{
				for (int32 K = 0; K < static_cast<int32>(C->tiers.size()); ++K)
				{
					if (!kbu::cards::TierClaimed(*R.Mine, *C, K) && kbu::cards::TierReady(*R.Mine, *Season, *C, K))
					{
						ClubClaimTier(ClubColHot, K);
						return true;
					}
				}
				Session->Message = TEXT("이 컬렉션에서 지금 받을 보상이 없습니다");
				Session->Touch();
			}
		}
		return true;
	}
	if (Key == EKbuPad::Y && R.Mine.IsSet() && ClubPage == 2 && ClubEdit < 0) // 자동 짜기
	{
		R.Mine->lineup = kbu::cards::AutoLineup(*R.Cat, *R.Mine);
		ClubEdit = -1;
		ClubKeep();
		Session->Message = TEXT("팀 점수가 가장 높게 다시 편성했습니다");
		Session->Touch();
		return true;
	}
	return false;
}

// 처음 한 번: 팀 이름, 유니폼 색, 홈 구장, 시작 구단 (docs/34 §4.1)
TSharedRef<SWidget> SKbuUi::ClubStart()
{
	const auto Data = Session->Data();
	TArray<FString> Colors;
	TArray<uint32> Tones;
	for (int32 I = 0; I < UE_ARRAY_COUNT(ClubTeamIds); ++I)
	{
		Colors.Add(FString(ClubTeamKo[I]) + TEXT(" 색"));
		Tones.Add(ClubTeamColor(ClubTeamIds[I]));
	}
	Colors.Add(TEXT("흰색"));
	Tones.Add(0xF4F6F8);
	TArray<FString> Parks;
	TArray<FString> ParkIds;
	if (Data)
	{
		for (std::size_t I = 0; I < Data->Pack.stadiums.size() && I < 9; ++I) // 1군 구장 아홉
		{
			Parks.Add(KbuToFString(Data->Pack.stadiums[I].nameKo));
			ParkIds.Add(KbuToFString(Data->Pack.stadiums[I].sourceId));
		}
	}
	ClubPickTeam = FMath::Clamp(ClubPickTeam, 0, 9);
	ClubPickColor = FMath::Clamp(ClubPickColor, 0, Colors.Num() - 1);
	ClubPickStadium = FMath::Clamp(ClubPickStadium, 0, FMath::Max(Parks.Num() - 1, 0));
	if (ClubName.IsEmpty())
	{
		ClubName = TEXT("나의 다이아몬드");
		FParse::Value(FCommandLine::Get(), TEXT("KbuClubAbbr="), ClubAbbr); // 화면 확인용
	}
	auto Step = [](const TCHAR* No, const TCHAR* Name)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(9, 1))[Text(No, 15, FLinearColor::White, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Text(Name, 20, KbuInk, true)];
	};
	auto Touch = [this](int32* Field) { return TFunction<void(int32)>([this, Field](int32 I) { *Field = I; Session->Touch(); }); };

	// 시작 구단: 마크 열 개를 다섯씩 두 줄
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	for (int32 Row = 0; Row < 2; ++Row)
	{
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (int32 K = 0; K < 5; ++K)
		{
			const int32 I = Row * 5 + K;
			const bool bOn = ClubPickTeam == I;
			const TSharedRef<SBorder> Tile = SNew(SBorder).BorderImage(White()).Padding(4);
			const TWeakPtr<SWidget> Self = Tile;
			Tile->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bOn] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : bOn ? Hex(KbuNavy) : Hex(0xFFFFFF, 0.0f)); }));
			Tile->SetContent(SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(bOn ? 0xFFFFFF : 0xF3F5F7, 0.96f)).Padding(0)[SNew(SBox).WidthOverride(110).HeightOverride(118)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 8, 0, 0)[Badge(ClubMarkOf(Data, ClubTeamIds[I]), 62)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 6)[Text(ClubTeamKo[I], 17, bOn ? KbuInk : KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(5)[SNew(SImage).Image(White()).ColorAndOpacity(bOn ? Hex(ClubTeamColor(ClubTeamIds[I])) : FLinearColor::Transparent)]]]]);
			Tile->SetCursor(EMouseCursor::Hand);
			const TFunction<void()> Choose = [this, I] { ClubPickTeam = I; Session->Touch(); };
			Tile->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Choose](const FGeometry&, const FPointerEvent&) { Choose(); return FReply::Handled(); }));
			Pickable(Tile, Choose, FString::Printf(TEXT("club_start_%d"), I));
			Line->AddSlot().AutoWidth().Padding(0, 0, 8, 8)[Tile];
		}
		Grid->AddSlot().AutoHeight()[Line];
	}

	const TSharedRef<SEditableTextBox> NameBox = SNew(SEditableTextBox).Style(&Writing()).Font(Font(20, true)).Text(FText::FromString(ClubName))
		.HintText(FText::FromString(TEXT("팀 이름")))
		.OnTextChanged_Lambda([this](const FText& T) { ClubName = T.ToString().Left(14); })
		.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { ClubName = T.ToString().Left(14); Session->Touch(); });
	const auto Abbr = [](const FString& T) { return KbuToFString(kbu::cards::TeamAbbr(KbuToUtf8(T))); };
	const auto AutoAbbr = [this, Abbr] { const FString A = Abbr(ClubName); return A.IsEmpty() ? FString(TEXT("내팀")) : A; };
	// 쓰는 동안에는 글자를 건드리지 않고(한글 조합이 끊긴다) 다 쓰면 규칙에 맞게 다듬는다
	const TSharedRef<SEditableTextBox> AbbrBox = SNew(SEditableTextBox).Style(&Writing()).Font(Font(20, true)).Text(FText::FromString(ClubAbbr))
		.HintText_Lambda([AutoAbbr] { return FText::FromString(AutoAbbr()); })
		.OnTextChanged_Lambda([this](const FText& T) { ClubAbbr = T.ToString().Left(14); })
		.OnTextCommitted_Lambda([this, Abbr](const FText& T, ETextCommit::Type) { ClubAbbr = Abbr(T.ToString()); Session->Touch(); });
	const TSharedRef<STextBlock> AbbrNote = Text(TEXT("영문 3글자 또는 한글 2글자까지"), 15, KbuDim);
	AbbrNote->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([this, Abbr]
		{
			const FString Raw = ClubAbbr.TrimStartAndEnd();
			return FSlateColor(Raw.IsEmpty() || Abbr(Raw) == Raw.ToUpper() ? KbuDim : Hex(0xC8202F)); // 규칙을 넘기면 빨갛게
		}));
	const TFunction<void()> Make = [this, Tones, ParkIds, Abbr, AutoAbbr]
		{
			FClubRun& Run = ClubRun();
			const FString Name = ClubName.TrimStartAndEnd().IsEmpty() ? FString(TEXT("나의 다이아몬드")) : ClubName.TrimStartAndEnd().Left(14);
			const uint64 Seed = static_cast<uint64>(FDateTime::Now().GetTicks());
			auto Made = kbu::cards::StartClub(*Run.Cat, KbuToUtf8(ClubTeamIds[ClubPickTeam]), KbuToUtf8(Name), Tones[ClubPickColor],
				ParkIds.IsValidIndex(ClubPickStadium) ? KbuToUtf8(ParkIds[ClubPickStadium]) : std::string(), Seed);
			if (!Made)
			{
				Session->Message = TEXT("시작 팀을 만들지 못했습니다: ") + KbuToFString(Made.GetError().message);
				Session->Touch();
				return;
			}
			Run.Mine.Emplace(std::move(Made).Value());
			Run.Mine->abbr = KbuToUtf8(Abbr(ClubAbbr).IsEmpty() ? AutoAbbr() : Abbr(ClubAbbr));
			ClubKeep();
			ClubPage = 0;
			bAnew = true;
			Session->Message = TEXT("시작 팀 카드 27장과 일반 팩 10개를 받았습니다. 팩은 상점의 내 팩에서 열 수 있습니다");
			Session->Touch();
		};

	TSharedRef<SVerticalBox> Form = SNew(SVerticalBox);
	Form->AddSlot().AutoHeight()[Text(TEXT("다이아몬드 클럽 시작하기"), 34, KbuInk, true)];
	Form->AddSlot().AutoHeight().Padding(2, 4, 0, 30)[Text(TEXT("세 가지를 정하면 시작 팀 카드 27장과 일반 팩 10개를 받습니다"), 16, KbuDim)];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBox).WidthOverride(590)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Step(TEXT("1"), TEXT("팀 이름과 약자"))]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[AbbrNote]]];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 30).HAlign(HAlign_Left)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(430).HeightOverride(56)[Field(NameBox, TEXT("club_name"))]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SNew(SBox).WidthOverride(148).HeightOverride(56)[Field(AbbrBox, TEXT("club_abbr"))]]];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Step(TEXT("2"), TEXT("유니폼 색과 홈 구장"))];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 30).HAlign(HAlign_Left)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Spin(TEXT("색"), Colors, ClubPickColor, Touch(&ClubPickColor), false, 110)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 16, 0)[SNew(SBox).WidthOverride(34).HeightOverride(34)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xB9C3CD)).Padding(2)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(Tones[ClubPickColor]))]]]
		+ SHorizontalBox::Slot().AutoWidth()[Spin(TEXT("구장"), Parks, ClubPickStadium, Touch(&ClubPickStadium), false, 210)]];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Step(TEXT("3"), TEXT("시작 구단"))];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 22)[Grid];
	Form->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(400)[Deed(TEXT("시작 팀 받기"), Make, true, true)]];

	// 오른쪽: 받을 것 미리 보기
	const FString Org = ClubTeamIds[ClubPickTeam];
	const uint32 Tone = Tones[ClubPickColor];
	const bool bLight = Tone == 0xF4F6F8;
	TArray<int32> Shows;
	const TArray<FClubCard>& All = ClubAll();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (All[I].Series == TEXT("live27") && All[I].Org == Org && All[I].Tier == 2)
		{
			Shows.Add(I);
		}
	}
	const int32 Specials = Shows.Num();
	Shows.Sort([&All](int32 A, int32 B) { return All[A].Ovr > All[B].Ovr; });
	TSharedRef<SHorizontalBox> Samples = SNew(SHorizontalBox);
	for (int32 K = 0; K < FMath::Min(Shows.Num(), 4); ++K)
	{
		Samples->AddSlot().AutoWidth().Padding(0, 0, 14, 0)[ClubCard(Shows[K], 300)];
	}
	const FString ParkKo = Parks.IsValidIndex(ClubPickStadium) ? Parks[ClubPickStadium] : FString();
	auto Gift = [](const FString& Big, const FString& Small)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 9, 12, 0)[SNew(SBox).WidthOverride(8).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Big, 19, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(Small, 15, KbuDim)]];
	};
	auto Prize = [](const TCHAR* Big, const TCHAR* Name, const FString& Small)
	{
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF1F4F7)).Padding(FMargin(18, 10))[SNew(SBox).HeightOverride(96).VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(Big, 40, KbuInk, true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 8)[Text(Name, 17, KbuInk, true)]]
			+ SVerticalBox::Slot().AutoHeight()[Text(Small, 14, KbuDim)]]];
	};
	const FString Some = Specials >= 5 ? FString(TEXT("27장은 무작위로 고르되 타자 14명·투수 13명, 모든 수비 자리와 선발 다섯을 채웁니다"))
									   : FString::Printf(TEXT("스페셜 5장(이 구단 스페셜이 %d장이라 %d장은 다른 구단 스페셜)과 베이스·노말 22장을 무작위로"), Specials, 5 - Specials);
	const TSharedRef<SWidget> Preview = Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(Tone)).Padding(FMargin(26, 18))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cut(ClubName, 30, bLight ? Hex(KbuNavy) : FLinearColor::White, true)]
				+ SVerticalBox::Slot().AutoHeight()[Text((Abbr(ClubAbbr).IsEmpty() ? AutoAbbr() : Abbr(ClubAbbr)) + TEXT("   ·   홈 ") + ParkKo, 15, bLight ? KbuDim : Hex(0xE3E8ED))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Badge(ClubMarkOf(Data, Org), 52)]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 12)[Text(TEXT("받는 것"), 20, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Prize(TEXT("27"), TEXT("선수 카드"), FString::Printf(TEXT("%s 라이브"), ClubTeamKo[ClubPickTeam]))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(14, 0, 0, 0)[Prize(TEXT("5"), TEXT("스페셜"), TEXT("나머지는 베이스·노말"))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(14, 0, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF1F4F7)).Padding(FMargin(12, 10))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(64).HeightOverride(96)[SNew(SImage).Image(Picture(TEXT("club/pack_normal.png")))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 4, 0)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("× 10"), 34, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("일반 팩 · 팩마다 3장"), 15, KbuDim)]]]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Gift(TEXT("받으면 바로 자동 편성"), Some)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[Text(FString::Printf(TEXT("%s 스페셜 카드 %d장 중 OVR 상위 4장"), ClubTeamKo[ClubPickTeam], Specials), 16, KbuDim, true)]
		+ SVerticalBox::Slot().AutoHeight()[Samples], FMargin(30, 26));
	Pane = 0.0f;
	Mist = 0.0f; // 사진 대신 클럽 공통 밝은 배경 그대로 (막 없음)
	Art = TEXT("club/bg_light.png");
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(640)[Form]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Top).Padding(60, 0, 0, 0)[Preview], {});
}

// 내 팀에서 커서가 있는 자리: 카드 그림과 맞는 정도
TSharedRef<SWidget> SKbuUi::ClubSlotLook(int32 Slot)
{
	const FClubRun& R = ClubRun();
	const std::string Id = ClubSlot(R.Mine->lineup, Slot);
	const kbu::cards::Card* C = R.Cat->Find(Id);
	const int32 Index = ClubIndexOf(Id);
	if (!C || Index == INDEX_NONE)
	{
		return Paper(Text(TEXT("비어 있는 자리입니다. A로 카드를 넣으세요"), 18, KbuDim), FMargin(26, 22));
	}
	const FClubCard& F = ClubAll()[Index];
	const int32 Fit = ClubFit(*C, R.Mine->lineup, Slot);
	const FString FitKo = Fit == 0 ? FString(TEXT("이 자리에 잘 맞습니다")) : Fit == 1 ? (Slot >= 14 && Slot < 19 ? FString(TEXT("불펜 투수라 선발로는 오래 못 던집니다")) : FString(TEXT("할 수 있는 자리입니다"))) : FString(TEXT("맞지 않는 자리라 감점이 있습니다"));
	TSharedRef<SVerticalBox> Info = SNew(SVerticalBox);
	Info->AddSlot().AutoHeight()[Text(ClubSlotName(Slot) + TEXT(" · ") + ClubSlotKind(R.Mine->lineup, Slot), 15, KbuDim, true)];
	Info->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Cut(F.Name, 32, KbuInk, true)];
	Info->AddSlot().AutoHeight()[Text(FString::Printf(TEXT("%s %s · OVR %d · %s"), *F.SeriesKo, ClubTierKo[F.Tier], F.Ovr, *F.Hand), 15, KbuDim)];
	Info->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(ClubFitMark[Fit], 18, Hex(ClubFitColor[Fit]), true)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Wrap(FitKo, 16, KbuInk)]];
	FString Places_;
	for (const auto& [P, V] : C->positions)
	{
		Places_ += (Places_.IsEmpty() ? TEXT("") : TEXT(", ")) + ClubPosKo(KbuToFString(P));
	}
	Info->AddSlot().AutoHeight().Padding(0, 10, 0, 6)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(104)[Text(C->pitcher ? TEXT("체력") : TEXT("수비 자리"), 17, KbuDim)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Wrap(C->pitcher ? FString::Printf(TEXT("%d · %s"), C->stamina, *ClubPosKo(KbuToFString(C->Spot()))) : Places_.IsEmpty() ? FString(TEXT("지명타자만")) : Places_, 17, KbuInk, true)]];
	for (int32 K = 0; K < FMath::Min(F.Skills.Num(), 5); ++K)
	{
		Info->AddSlot().AutoHeight()[ClubMeter(F.Skills[K].Key, F.Skills[K].Value)];
	}
	// 이 자리에 넣을 수 있는 다른 카드 가운데 맞는 순·OVR 순 셋
	TArray<const kbu::cards::Card*> Alts;
	for (const auto& [Other, N] : R.Mine->owned)
	{
		const kbu::cards::Card* O = N > 0 && Other != Id ? R.Cat->Find(Other) : nullptr;
		if (O && O->pitcher == C->pitcher)
		{
			Alts.Add(O);
		}
	}
	const kbu::cards::Lineup& L = R.Mine->lineup;
	Alts.Sort([&L, Slot](const kbu::cards::Card& A, const kbu::cards::Card& B)
		{
			const int32 X = ClubFit(A, L, Slot);
			const int32 Y = ClubFit(B, L, Slot);
			return X != Y ? X < Y : A.ovr != B.ovr ? A.ovr > B.ovr : A.id < B.id;
		});
	const double Before = kbu::cards::TeamScore(*R.Cat, L);
	TSharedRef<SVerticalBox> Others = SNew(SVerticalBox);
	Others->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("이 자리의 다른 후보"), 17, KbuInk, true)];
	for (int32 K = 0; K < FMath::Min(Alts.Num(), 3); ++K)
	{
		const kbu::cards::Card& O = *Alts[K];
		const double Gap = kbu::cards::TeamScore(*R.Cat, ClubSwapped(L, Slot, O.id)) - Before;
		const int32 Fit_ = ClubFit(O, L, Slot);
		const int32 At = ClubWhereIs(L, O.id);
		Others->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xF1F4F7)).Padding(FMargin(12, 7))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(24)[Text(ClubFitMark[Fit_], 15, Hex(ClubFitColor[Fit_]), true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(KbuToFString(O.nameKo) + TEXT("  ") + KbuToFString(O.Spot()) + (At != INDEX_NONE ? TEXT(" · 지금 ") + ClubSlotName(At) : FString(TEXT(" · 편성 밖"))), 16, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SBox).WidthOverride(90).HAlign(HAlign_Right)[Text(FMath::Abs(Gap) < 0.05 ? FString(TEXT("팀 ±0.0")) : FString::Printf(TEXT("팀 %s%.1f"), Gap > 0 ? TEXT("+") : TEXT("-"), FMath::Abs(Gap)), 15, Gap > 0.05 ? Hex(ClubFitColor[0]) : Gap < -0.05 ? Hex(0xC8193C) : KbuDim, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[SNew(SBox).WidthOverride(34).HAlign(HAlign_Right)[Text(FString::FromInt(O.ovr), 20, KbuInk, true)]]]];
	}
	return Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ClubCard(Index, 420)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(28, 0, 0, 0)[Info]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[Rule(Hex(0xCFD5DB))]
		+ SVerticalBox::Slot().AutoHeight()[Others]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Pair(TEXT("획득처"), F.Get)]
		+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("바꾸려면"), TEXT("A로 이 자리에 넣을 카드 고르기 · X 자동 편성"))], FMargin(28, 24));
}


// 내 팀 오른쪽 판의 고른 선수 (시안 06): 카드 그림 왼쪽, 자리·이름·능력 오른쪽. With: 바꿔 넣을 카드와 비교
TSharedRef<SWidget> SKbuUi::ClubSlotBrief(int32 Slot, const FString& With)
{
	const FClubRun& R = ClubRun();
	const kbu::cards::Card* Was = R.Cat->Find(ClubSlot(R.Mine->lineup, Slot));
	const kbu::cards::Card* C = With.IsEmpty() ? Was : R.Cat->Find(TCHAR_TO_UTF8(*With));
	const int32 WasIndex = Was ? ClubIndexOf(Was->id) : INDEX_NONE;
	const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
	if (!C || Index == INDEX_NONE)
	{
		return SNew(SBox).HeightOverride(250).VAlign(VAlign_Center)[Text(TEXT("비어 있는 자리입니다. A로 카드를 넣으세요"), 18, KbuDim, true)];
	}
	const FClubCard& F = ClubAll()[Index];
	const int32 Fit = ClubFit(*C, R.Mine->lineup, Slot);
	const FString FitKo = Fit == 0 ? FString(TEXT("이 자리에 잘 맞습니다")) : Fit == 1 ? (Slot >= 14 && Slot < 19 ? FString(TEXT("불펜 투수라 오래 못 던집니다")) : FString(TEXT("할 수 있는 자리입니다"))) : FString(TEXT("맞지 않는 자리라 감점이 있습니다"));
	const bool bVersus = !With.IsEmpty() && Was && WasIndex != INDEX_NONE;
	TSharedRef<SVerticalBox> Info = SNew(SVerticalBox);
	Info->AddSlot().AutoHeight()[Cut(bVersus ? FString::Printf(TEXT("%s에 넣으면 · 지금 %s"), *ClubSlotName(Slot), *KbuToFString(Was->nameKo)) : FString::Printf(TEXT("%s · %s"), *ClubSlotName(Slot), *F.SeriesKo), 16, bVersus ? Hex(KbuNavy) : Hex(0x5B6878), true)];
	Info->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Cut(F.Name, 40, KbuInk, true)];
	Info->AddSlot().AutoHeight()[Cut(FString::Printf(TEXT("%s · %s · OVR %d"), *F.TeamKo, *F.Hand, F.Ovr), 17, Hex(0x3A4656), true)];
	Info->AddSlot().AutoHeight().Padding(0, 6, 0, 6)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(ClubFitMark[Fit], 15, Hex(ClubFitColor[Fit]), true)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(6, 0, 0, 0)[Cut(FitKo + (C->pitcher ? FString::Printf(TEXT(" · 체력 %d"), C->stamina) : FString()), 14, KbuDim, true)]];
	for (int32 K = 0; K < FMath::Min(F.Skills.Num(), 6); ++K)
	{
		if (!bVersus)
		{
			Info->AddSlot().AutoHeight()[ClubMeter(F.Skills[K].Key, F.Skills[K].Value)];
			continue;
		}
		// 비교: 지금 선수와 같은 능력의 차이를 옆에
		int32 Before = F.Skills[K].Value;
		for (const auto& [Name, V] : ClubAll()[WasIndex].Skills)
		{
			if (Name == F.Skills[K].Key)
			{
				Before = V;
			}
		}
		const int32 Gap = F.Skills[K].Value - Before;
		Info->AddSlot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[ClubMeter(F.Skills[K].Key, F.Skills[K].Value)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(46).HAlign(HAlign_Right)[Text(Gap == 0 ? FString(TEXT("±0")) : FString::Printf(TEXT("%s%d"), Gap > 0 ? TEXT("+") : TEXT("-"), FMath::Abs(Gap)), 15, Gap > 0 ? Hex(ClubFitColor[0]) : Gap < 0 ? Hex(0xC8193C) : KbuDim, true)]]];
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ClubCard(Index, 238)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(26, 0, 0, 0)[Info]];
	if (C->pitcher && !F.Pitches.IsEmpty())
	{
		FString Line;
		for (const FString& P : F.Pitches)
		{
			TArray<FString> Part;
			P.ParseIntoArray(Part, TEXT("|"));
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" · ")) + (Part.IsValidIndex(0) ? Part[0] : FString()) + (Part.IsValidIndex(1) ? TEXT(" ") + Part[1] : FString());
		}
		Box->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Text(TEXT("구종 (km/h)"), 15, Hex(0x5B6878), true)];
		Box->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Line, 16, KbuInk)];
	}
	return Box;
}

namespace
{
// 필드에서 수비 자리마다 카드를 놓는 곳 (가로·세로 비율, 카드 위쪽 가운데 기준)
FVector2D ClubFieldAt(const std::string& Spot)
{
	static const std::map<std::string, FVector2D> At = {
		{"CF", {0.50f, 0.00f}}, {"LF", {0.15f, 0.05f}}, {"RF", {0.85f, 0.05f}},
		{"SS", {0.29f, 0.29f}}, {"2B", {0.71f, 0.29f}},
		{"3B", {0.10f, 0.52f}}, {"1B", {0.90f, 0.52f}},
		{"C", {0.50f, 0.72f}}, {"DH", {0.27f, 0.74f}}};
	const auto It = At.find(Spot);
	return It != At.end() ? It->second : FVector2D(0.73f, 0.74f);
}
const TCHAR* const ClubPenRole[] = {TEXT("롱릴리프"), TEXT("중간"), TEXT("중간"), TEXT("중간"), TEXT("중간"), TEXT("셋업"), TEXT("셋업"), TEXT("마무리")};
} // namespace

// 내 팀 (시안 06): 라인업(필드에 수비 자리마다 카드) / 투수진(선발 다섯·불펜 여덟) / 벤치(타순·후보) / 팀 점수(점수 풀이·올릴 곳)
// 오른쪽 흰 판: 팀 점수, 고른 선수, 선발 로테이션. 자리를 바꾸는 중이면 넣을 카드 목록
TSharedRef<SWidget> SKbuUi::ClubTeamPage()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Catalog& Cat = *R.Cat;
	const double Score = kbu::cards::TeamScore(Cat, Mine.lineup);
	const bool bEditing = ClubEdit >= 0 && ClubEdit < ClubSlots;
	ClubView = FMath::Clamp(ClubView, 0, 3);
	const int32 FirstSlot = ClubView == 1 ? 14 : ClubView == 2 ? 9 : 0;

	auto EditOf = [this](int32 Slot) { return TFunction<void()>([this, Slot] { ClubEdit = Slot; Session->Message.Reset(); Session->Touch(); }); };
	// 카드 한 장과 아래 자리 이름표. 바꾸는 중인 자리는 노란 이름표
	auto Spot_ = [&](int32 Slot, float Tall, const FString& Chip, const FString& Under) -> TSharedRef<SWidget>
	{
		const kbu::cards::Card* C = Cat.Find(ClubSlot(Mine.lineup, Slot));
		const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
		const int32 Fit = C ? ClubFit(*C, Mine.lineup, Slot) : 2;
		const float Wide = FMath::RoundToFloat(Tall * kClubCardShape);
		const TSharedRef<SWidget> Face = Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)
			[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFFFFFF, 0.55f)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(TEXT("비어 있음"), 15, KbuDim, true)]]);
		const bool bThis = bEditing && ClubEdit == Slot;
		const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(6)[Face];
		const TWeakPtr<SWidget> Self = Frame;
		Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bThis] { return FSlateColor(bThis || Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
		if (!bEditing)
		{
			Frame->SetCursor(EMouseCursor::Hand);
			const TFunction<void()> Edit = EditOf(Slot);
			Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Edit](const FGeometry&, const FPointerEvent&) { Edit(); return FReply::Handled(); }));
			Pickable(Frame, Edit, FString::Printf(TEXT("club_slot_%d"), Slot), Slot == FirstSlot);
			Frame->GetMetaData<FKbuPick>()->Look = [this, Slot] { return ClubSlotBrief(Slot); };
		}
		const TSharedRef<SBorder> Label = SNew(SBorder).BorderImage(White()).Padding(FMargin(12, 4));
		Label->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bThis] { return FSlateColor(bThis || Hot(Self) ? Hex(KbuYellow) : Hex(KbuNavy, 0.96f)); }));
		Label->SetContent(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(16, true)).Text(FText::FromString(Chip))
				.ColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([Self, bThis] { return FSlateColor(bThis || Hot(Self) ? KbuInk : FLinearColor::White); }))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(C && Fit > 0 ? 7 : 0, 0, 0, 0)[Text(C && Fit > 0 ? ClubFitMark[Fit] : TEXT(""), 13, Hex(ClubFitColor[Fit]), true)]);
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Frame]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Label];
		if (!Under.IsEmpty())
		{
			Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[Text(Under, 14, Hex(0x3A4656), true)];
		}
		return Box;
	};

	// 바꿀 카드 목록 (같은 쪽 카드를 맞는 순·OVR 순으로, 팀 점수와 OVR 변화)
	auto Swaps = [&]() -> TSharedRef<SWidget>
	{
		const bool bArm = ClubEdit >= 14;
		struct FCand
		{
			const kbu::cards::Card* C;
			int32 Fit;
			double After;
			int32 Was;
		};
		TArray<FCand> Cands;
		const std::string Now = ClubSlot(Mine.lineup, ClubEdit);
		const kbu::cards::Card* NowCard = Cat.Find(Now);
		const int32 NowOvr = NowCard ? NowCard->ovr : 0;
		for (const auto& [Id, N] : Mine.owned)
		{
			const kbu::cards::Card* C = N > 0 ? Cat.Find(Id) : nullptr;
			if (!C || C->pitcher != bArm || Id == Now)
			{
				continue;
			}
			Cands.Add({C, ClubFit(*C, Mine.lineup, ClubEdit), kbu::cards::TeamScore(Cat, ClubSwapped(Mine.lineup, ClubEdit, Id)), ClubWhereIs(Mine.lineup, Id)});
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Fit != B.Fit ? A.Fit < B.Fit : A.C->ovr != B.C->ovr ? A.C->ovr > B.C->ovr : A.C->id < B.C->id; });
		TArray<TSharedRef<SWidget>> Rows;
		constexpr float Step = 64.0f;
		for (int32 K = 0; K < Cands.Num(); ++K)
		{
			const FCand& D = Cands[K];
			const int32 Index = ClubIndexOf(D.C->id);
			const FClubCard* Face = Index != INDEX_NONE ? &ClubAll()[Index] : nullptr;
			const double Delta = D.After - Score;
			const FString DeltaKo = FMath::Abs(Delta) < 0.05 ? FString(TEXT("팀 ±0.0")) : FString::Printf(TEXT("팀 %s%.1f"), Delta > 0 ? TEXT("+") : TEXT("-"), FMath::Abs(Delta));
			const FString Where_ = D.Was != INDEX_NONE ? TEXT(" · 지금 ") + ClubSlotName(D.Was) : FString(TEXT(" · 편성 밖"));
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(0);
			const TWeakPtr<SWidget> Self = Frame;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xE9EDF1)); }));
			Frame->SetContent(SNew(SBox).HeightOverride(Step - 8)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(Face ? Hex(ClubTierColor[Face->Tier]) : Hex(0xB9C3CD))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[SNew(SBox).WidthOverride(22)[Text(ClubFitMark[D.Fit], 15, Hex(ClubFitColor[D.Fit]), true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(D.C->nameKo), 18, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut((Face ? Face->Pos + TEXT(" · ") + ClubTierKo[Face->Tier] : FString()) + Where_, 14, Hex(0x5B6878))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).WidthOverride(82).HAlign(HAlign_Right)[Text(DeltaKo, 15, Delta > 0.05 ? Hex(ClubFitColor[0]) : Delta < -0.05 ? Hex(0xC8193C) : KbuDim, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 14, 0)[SNew(SBox).WidthOverride(36).HAlign(HAlign_Right)[Text(FString::FromInt(D.C->ovr), 22, D.C->ovr > NowOvr ? Hex(ClubFitColor[0]) : D.C->ovr < NowOvr ? Hex(0xC8193C) : KbuInk, true)]]]);
			Frame->SetCursor(EMouseCursor::Hand);
			const std::string Id = D.C->id;
			const int32 Slot = ClubEdit;
			const TFunction<void()> Put = [this, Id, Slot]
				{
					FClubRun& Run = ClubRun();
					Run.Mine->lineup = ClubSwapped(Run.Mine->lineup, Slot, Id);
					ClubKeep();
					ClubEdit = -1;
					Session->Message.Reset();
					Session->Touch();
				};
			Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Put](const FGeometry&, const FPointerEvent&) { Put(); return FReply::Handled(); }));
			Pickable(Frame, Put, KbuToFString(Id), K == 0);
			Frame->GetMetaData<FKbuPick>()->Look = [this, Slot, Id] { return ClubSlotBrief(Slot, KbuToFString(Id)); };
			Frame->GetMetaData<FKbuPick>()->Top = K * (Step + 4.0f);
			Frame->GetMetaData<FKbuPick>()->Tall = Step + 4.0f;
			Rows.Add(SNew(SBox).Padding(FMargin(0, 0, 0, 8))[Frame]);
		}
		const FString NowKo = NowCard ? FString::Printf(TEXT("지금 %s · %s · OVR %d"), *KbuToFString(NowCard->nameKo), *KbuToFString(NowCard->Spot()), NowCard->ovr) : FString(TEXT("지금 비어 있음"));
		return ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선수 교체"), 16, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s · %s"), *ClubSlotName(ClubEdit), *ClubSlotKind(Mine.lineup, ClubEdit)), 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Cut(NowKo, 17, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 12)[Text(TEXT("● 주 포지션  ○ 할 수 있는 자리  ▲ 다른 자리(감점)"), 14, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("넣을 수 있는 카드가 없습니다"), 18, KbuDim)) : Listed(Rows, TEXT("clubswap"), -1, nullptr, Step + 4.0f)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Text(FString::Printf(TEXT("넣을 수 있는 카드 %d장 · Enter 넣기 · B 그만두기"), Rows.Num()), 14, KbuDim)], FMargin(34, 28), true);
	};

	// 타순·후보 줄 목록 (벤치 탭)
	auto Lineup_ = [&]() -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		auto Head = [&Box](const TCHAR* Name, const TCHAR* Right_)
		{
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(Name, 16, Hex(0x5B6878), true)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[Text(Right_, 14, Hex(0x5B6878), true)]];
		};
		auto Line = [&](int32 Slot)
		{
			const kbu::cards::Card* C = Cat.Find(ClubSlot(Mine.lineup, Slot));
			const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
			const int32 Fit = C ? ClubFit(*C, Mine.lineup, Slot) : 2;
			const FString Lead = FString::FromInt(Slot < 9 ? Slot + 1 : Slot - 8);
			const FString Pos_ = Slot < 9 ? KbuToFString(Mine.lineup.spot[Slot]) : (C ? KbuToFString(C->primaryPosition) : FString());
			const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(0);
			const TWeakPtr<SWidget> Self = Frame;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xE9EDF1)); }));
			Frame->SetContent(SNew(SBox).HeightOverride(40)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(Index != INDEX_NONE ? Hex(ClubTierColor[ClubAll()[Index].Tier]) : Hex(0xB9C3CD))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[SNew(SBox).WidthOverride(26)[Text(Lead, 16, Hex(0x5B6878), true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(C ? KbuToFString(C->nameKo) : FString(TEXT("비어 있음")), 18, C ? KbuInk : Hex(ClubFitColor[2]), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(44)[Text(Pos_, 15, Hex(0x3A4656), true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(20)[Text(C ? ClubFitMark[Fit] : TEXT(""), 13, Hex(ClubFitColor[Fit]), true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(34).HAlign(HAlign_Right)[Text(C ? FString::FromInt(C->ovr) : FString(), 20, KbuInk, true)]]]);
			Frame->SetCursor(EMouseCursor::Hand);
			const TFunction<void()> Edit = EditOf(Slot);
			Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Edit](const FGeometry&, const FPointerEvent&) { Edit(); return FReply::Handled(); }));
			Pickable(Frame, Edit, FString::Printf(TEXT("club_row_%d"), Slot), false);
			Frame->GetMetaData<FKbuPick>()->Look = [this, Slot] { return ClubSlotBrief(Slot); };
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Frame];
		};
		Head(TEXT("타순"), TEXT("POS   OVR"));
		for (int32 Slot = 0; Slot < 9; ++Slot)
		{
			Line(Slot);
		}
		return ClubPanel(Box, FMargin(26, 22));
	};

	// 오른쪽 판 위: 팀 점수
	const auto Issues = kbu::cards::CheckLineup(Cat, Mine);
	const TSharedRef<SWidget> ScoreHead = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("팀 점수"), 16, Hex(0x5B6878), true)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%.1f"), Score), 68, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(24, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("선발 타자 9명 · 선발 투수 5명"), 16, Hex(0x3A4656), true)]
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("불펜 핵심 4명 OVR 평균"), 16, Hex(0x3A4656), true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[Cut(Issues.empty() ? FString(TEXT("● 편성 문제 없음")) : TEXT("▲ ") + KbuToFString(Issues.front()) + (Issues.size() > 1 ? FString::Printf(TEXT(" 외 %d개"), static_cast<int32>(Issues.size()) - 1) : FString()), 14, Issues.empty() ? Hex(ClubFitColor[0]) : Hex(ClubFitColor[2]), true)]]];
	// 선발 로테이션 작은 카드 다섯 (누르면 투수진 탭)
	auto RotStrip = [&]() -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Strip = SNew(SHorizontalBox);
		FString Names;
		for (int32 K = 0; K < 5; ++K)
		{
			const kbu::cards::Card* C = Cat.Find(Mine.lineup.rotation[K]);
			const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
			Strip->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[Index != INDEX_NONE ? ClubCard(Index, 136) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(136 * kClubCardShape).HeightOverride(136)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xE3E8EE))])];
			Names += (Names.IsEmpty() ? TEXT("") : TEXT(" · ")) + (C ? KbuToFString(C->nameKo) : FString(TEXT("비어 있음")));
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Text(TEXT("선발 로테이션"), 16, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight()[Strip]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Cut(Names, 17, Hex(0x3A4656), true)];
	};
	auto SidePanel = [&](bool bRotation) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()[ScoreHead];
		Box->AddSlot().AutoHeight().Padding(0, 18, 0, 0)[SNew(SBox).MinDesiredHeight(bRotation ? 300.0f : 420.0f)[SAssignNew(PeekBox, SBox).VAlign(VAlign_Top)]];
		if (bRotation)
		{
			Box->AddSlot().FillHeight(1.0f);
			Box->AddSlot().AutoHeight()[RotStrip()];
		}
		return ClubPanel(Box, FMargin(34, 28), true);
	};

	TSharedRef<SWidget> Stage_ = SNew(SBox);
	TSharedRef<SWidget> Right = SNew(SBox);
	if (ClubView == 0)
	{
		// 구장 위 수비 자리마다 카드. 가운데에 내야 다이아몬드
		TSharedRef<SConstraintCanvas> Field = SNew(SConstraintCanvas);
		Field->AddSlot().Anchors(FAnchors(0.5f, 0.6f)).Alignment(FVector2D(0.5, 0.5)).AutoSize(true)[SNew(SBox).WidthOverride(400).HeightOverride(400).RenderTransformPivot(FVector2D(0.5, 0.5))
			.RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(45.0f))))[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFFFFFF, 0.85f)).Padding(6)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(0xE6E1C8, 0.7f))]]];
		for (int32 Slot = 0; Slot < 9; ++Slot)
		{
			const FVector2D At = ClubFieldAt(Mine.lineup.spot[Slot]);
			Field->AddSlot().Anchors(FAnchors(At.X, At.Y)).Alignment(FVector2D(0.5, 0.0)).AutoSize(true)
				[Spot_(Slot, 168.0f, FString::Printf(TEXT("%d  %s"), Slot + 1, *KbuToFString(Mine.lineup.spot[Slot])), FString())];
		}
		Stage_ = Field;
		Right = bEditing ? Swaps() : SidePanel(true);
	}
	else if (ClubView == 1)
	{
		TSharedRef<SHorizontalBox> Starters = SNew(SHorizontalBox);
		for (int32 K = 0; K < 5; ++K)
		{
			const kbu::cards::Card* C = Cat.Find(Mine.lineup.rotation[K]);
			Starters->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center)[Spot_(14 + K, 236.0f, FString::Printf(TEXT("%d선발"), K + 1), C ? FString::Printf(TEXT("%s · 체력 %d"), *KbuToFString(C->Spot()), C->stamina) : FString())];
		}
		TSharedRef<SHorizontalBox> Pen = SNew(SHorizontalBox);
		for (int32 K = 0; K < 8; ++K)
		{
			const kbu::cards::Card* C = Cat.Find(Mine.lineup.bullpen[K]);
			Pen->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center)[Spot_(19 + K, 150.0f, ClubPenRole[K], C ? FString::Printf(TEXT("%s · 체력 %d"), *KbuToFString(C->Spot()), C->stamina) : FString())];
		}
		auto Band_ = [](const TCHAR* Name, const TCHAR* Note)
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(Name, 22, KbuInk, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom).Padding(16, 0, 0, 3)[Text(Note, 15, Hex(0x3A4656), true)];
		};
		Stage_ = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Band_(TEXT("선발 투수"), TEXT("다섯 명이 차례로 나섭니다 · SP 카드가 선발에 맞습니다"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 20)[Starters]
			+ SVerticalBox::Slot().AutoHeight()[Band_(TEXT("불펜"), TEXT("롱릴리프 · 중간 넷 · 셋업 둘 · 마무리 · RP와 CP는 어느 자리든 맞습니다"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Pen];
		Right = bEditing ? Swaps() : SidePanel(false);
	}
	else if (ClubView == 2)
	{
		TSharedRef<SHorizontalBox> Bench = SNew(SHorizontalBox);
		for (int32 Slot = 9; Slot < 14; ++Slot)
		{
			const kbu::cards::Card* C = Cat.Find(ClubSlot(Mine.lineup, Slot));
			Bench->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center)[Spot_(Slot, 232.0f, FString::Printf(TEXT("후보 %d"), Slot - 8), C ? KbuToFString(C->primaryPosition) : FString())];
		}
		Stage_ = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(400)[Lineup_()]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(30, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("후보"), 22, KbuInk, true)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom).Padding(16, 0, 0, 3)[Text(TEXT("경기 중 대타·대주자·대수비로 나섭니다 · 다섯 명"), 15, Hex(0x3A4656), true)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Bench]];
		Right = bEditing ? Swaps() : SidePanel(false);
	}
	else
	{
		// 팀 점수 풀이: 무리마다 OVR 과 평균
		auto Group = [&](const TCHAR* Name, const TArray<int32>& Slots, int32 Count) -> TSharedRef<SWidget>
		{
			TArray<const kbu::cards::Card*> Cards;
			for (int32 S : Slots)
			{
				Cards.Add(Cat.Find(ClubSlot(Mine.lineup, S)));
			}
			Algo::Sort(Cards, [](const kbu::cards::Card* A, const kbu::cards::Card* B) { return (A ? A->ovr : 0) > (B ? B->ovr : 0); });
			double Sum = 0.0;
			TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
			for (int32 K = 0; K < Cards.Num(); ++K)
			{
				const kbu::cards::Card* C = Cards[K];
				const bool bCount = K < Count;
				Sum += bCount && C ? C->ovr : 0;
				Lines->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(30)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(C ? KbuToFString(C->nameKo) + TEXT("  ") + KbuToFString(C->Spot()) : FString(TEXT("비어 있음")), 16, bCount ? KbuInk : KbuDim, bCount)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(C ? FString::FromInt(C->ovr) : FString(TEXT("-")), 17, bCount ? KbuInk : KbuDim, true)]]];
			}
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom)[Text(Name, 18, KbuInk, true)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("평균 %.1f"), Count > 0 ? Sum / Count : 0.0), 22, KbuInk, true)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 8)[SNew(SBox).HeightOverride(4)[SNew(SImage).Image(White()).ColorAndOpacity(Hex(KbuYellow))]]
				+ SVerticalBox::Slot().AutoHeight()[Lines];
		};
		TArray<int32> Bats;
		TArray<int32> Arms;
		TArray<int32> Pens;
		for (int32 S = 0; S < 9; ++S)
		{
			Bats.Add(S);
		}
		for (int32 S = 14; S < 19; ++S)
		{
			Arms.Add(S);
		}
		for (int32 S = 19; S < 27; ++S)
		{
			Pens.Add(S);
		}
		TSharedRef<SVerticalBox> Fixes = SNew(SVerticalBox);
		for (const std::string& Issue : Issues)
		{
			Fixes->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Wrap(TEXT("▲ ") + KbuToFString(Issue), 16, Hex(ClubFitColor[2]), true)];
		}
		Stage_ = ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%.1f"), Score), 68, Hex(ClubScoreColor(Score)), true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom).Padding(22, 0, 0, 16)[Wrap(TEXT("= 선발 타자 9명 + 선발 투수 5명 + 불펜에서 OVR 높은 4명, 모두 18명의 OVR 평균"), 17, Hex(0x3A4656), true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 18)[Issues.empty() ? StaticCastSharedRef<SWidget>(Text(TEXT("● 편성 문제 없음 · 경기에 나갈 수 있습니다"), 16, Hex(ClubFitColor[0]), true)) : StaticCastSharedRef<SWidget>(Fixes)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 26, 0)[Group(TEXT("선발 타자 9명"), Bats, 9)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 26, 0)[Group(TEXT("선발 투수 5명"), Arms, 5)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Group(TEXT("불펜 핵심 4명"), Pens, 4)]], FMargin(34, 28));
		// 오른쪽: 한 자리만 바꿔 팀 점수가 가장 많이 오르는 셋
		struct FUp
		{
			int32 Slot;
			const kbu::cards::Card* C;
			double Gain;
		};
		TArray<FUp> Ups;
		for (int32 Slot = 0; Slot < ClubSlots; ++Slot)
		{
			if (Slot >= 9 && Slot < 14) // 후보는 점수에 들지 않는다
			{
				continue;
			}
			FUp Best{Slot, nullptr, 0.05};
			for (const auto& [Id, N] : Mine.owned)
			{
				const kbu::cards::Card* C = N > 0 ? Cat.Find(Id) : nullptr;
				if (!C || C->pitcher != (Slot >= 14) || ClubWhereIs(Mine.lineup, Id) != INDEX_NONE || ClubFit(*C, Mine.lineup, Slot) == 2)
				{
					continue;
				}
				const double Gain = kbu::cards::TeamScore(Cat, ClubSwapped(Mine.lineup, Slot, Id)) - Score;
				if (Gain > Best.Gain)
				{
					Best = {Slot, C, Gain};
				}
			}
			if (Best.C)
			{
				Ups.Add(Best);
			}
		}
		Ups.Sort([](const FUp& A, const FUp& B) { return A.Gain > B.Gain; });
		TSharedRef<SVerticalBox> UpList = SNew(SVerticalBox);
		for (int32 K = 0; K < FMath::Min(Ups.Num(), 5); ++K)
		{
			const FUp& U = Ups[K];
			const kbu::cards::Card* Now = Cat.Find(ClubSlot(Mine.lineup, U.Slot));
			const int32 Slot = U.Slot;
			const TSharedRef<SBorder> Row = SNew(SBorder).BorderImage(White()).Padding(FMargin(16, 0));
			const TWeakPtr<SWidget> Self = Row;
			Row->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xE9EDF1)); }));
			Row->SetContent(SNew(SBox).HeightOverride(70).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(ClubSlotName(Slot), 15, Hex(0x5B6878), true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut(FString::Printf(TEXT("%s → %s %d"), Now ? *KbuToFString(Now->nameKo) : TEXT("비어 있음"), *KbuToFString(U.C->nameKo), U.C->ovr), 19, KbuInk, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("팀 +%.1f"), U.Gain), 20, Hex(ClubFitColor[0]), true)]]);
			Row->SetCursor(EMouseCursor::Hand);
			const TFunction<void()> Edit = EditOf(Slot);
			Row->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Edit](const FGeometry&, const FPointerEvent&) { Edit(); return FReply::Handled(); }));
			Pickable(Row, Edit, FString::Printf(TEXT("club_up_%d"), Slot), K == 0);
			UpList->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Row];
		}
		if (Ups.IsEmpty())
		{
			UpList->AddSlot().AutoHeight()[Wrap(TEXT("지금 가진 카드로는 한 자리만 바꿔 점수를 올릴 곳이 없습니다"), 17, KbuDim, true)];
		}
		Right = bEditing ? Swaps() : ClubPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("점수 올리기"), 16, Hex(0x5B6878), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("한 자리만 바꾸면"), 34, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)[Text(TEXT("보유 카드 중 편성 밖 카드 · Enter로 교체"), 15, Hex(0x3A4656), true)]
			+ SVerticalBox::Slot().AutoHeight()[UpList]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Y 자동 편성: 팀 점수가 가장 높게 다시 편성합니다"), 15, Hex(0x3A4656), true)], FMargin(34, 28), true);
	}

	if (bEditing) // 바꾸는 중: 넣을 카드와 지금 선수의 능력 비교를 가운데 위에
	{
		Stage_ = SNew(SOverlay)
			+ SOverlay::Slot()[Stage_]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 10, 0, 0)[SNew(SBox).WidthOverride(640)[ClubPanel(SAssignNew(PeekBox, SBox).VAlign(VAlign_Top), FMargin(30, 24), true)]];
	}
	Pane = 0.0f;
	Art = TEXT("field_soft.jpg");
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Stage_]
		+ SHorizontalBox::Slot().AutoWidth().Padding(40, 0, 0, 0)[SNew(SBox).WidthOverride(640.0f)[Right]], bEditing ? TArray<TPair<EKbuPad, FString>>() : TArray<TPair<EKbuPad, FString>>{{EKbuPad::Y, TEXT("자동 편성")}});
}
