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
		}
	}
	return R;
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
		return !C.pitcher ? 2 : C.stamina >= kbu::cards::kStarterStamina ? 0 : 1;
	}
	return C.pitcher ? 0 : 2;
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

// 홈 오른쪽의 한 줄: 점, 이름, 오른쪽 값
TSharedRef<SWidget> ClubDot(const FString& Name, const FString& Note, bool bOn)
{
	return SNew(SBox).HeightOverride(34)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(8).HeightOverride(8)[SNew(SImage).Image(White()).ColorAndOpacity(bOn ? Hex(KbuYellow) : Hex(0xB9C3CD))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(Name, 17, bOn ? KbuInk : KbuDim, bOn)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Note, 15, KbuDim)]];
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
	ClubRewardTest();
	return ClubPage == 1 ? ClubCards() : ClubPage == 2 ? ClubTeamPage() : ClubPage == 3 ? ClubShop() : ClubPage == 4 ? ClubOpenView()
		: ClubPage == 5 ? ClubGames() : ClubPage == 6 ? ClubPrep() : ClubPage == 7 ? ClubResult() : ClubPage == 8 ? ClubPrograms() : ClubPage == 9 ? ClubCollections() : ClubPage == 10 ? ClubMarket() : ClubPage == 11 ? ClubExchange() : ClubPage == 12 ? ClubLeague() : ClubHome();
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
	if (ClubPage == 9 && !ClubColOpen.IsEmpty()) // 연 컬렉션 → 목록
	{
		ClubColOpen.Reset();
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
	if (ClubPage == 6 || ClubPage == 7) // 준비·결과 → 경기 목록 (리그 경기는 리그 화면)
	{
		ClubPage = ClubKind == 2 ? 12 : 5;
		ClubOutcome.Reset();
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if (ClubPage == 12) // 리그 → 경기 목록
	{
		ClubPage = 5;
		bClubLeagueQuit = false;
		bAnew = true;
		Session->Message.Reset();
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
	if ((Key == EKbuPad::Prev || Key == EKbuPad::Next) && bCards) // 카드 목록의 시리즈
	{
		ClubSeries = (ClubSeries + (Key == EKbuPad::Next ? 1 : UE_ARRAY_COUNT(ClubSeriesIds) - 1)) % UE_ARRAY_COUNT(ClubSeriesIds);
		Scrolls.Remove(TEXT("clubcards"));
		bAnew = true;
		Session->Touch();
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
	if ((Key == EKbuPad::Prev || Key == EKbuPad::Next) && R.Mine.IsSet() && ClubPage == 3 && ClubBuying.IsEmpty()) // 팩 사기 / 내 팩
	{
		ClubShopTab = 1 - ClubShopTab;
		bAnew = true;
		Session->Message.Reset();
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
	if ((Key == EKbuPad::Prev || Key == EKbuPad::Next) && R.Mine.IsSet() && (ClubPage == 8 || ClubPage == 9)) // 프로그램·컬렉션 탭
	{
		int32& Which = ClubPage == 8 ? ClubProgTab : ClubColTab;
		Which = (Which + (Key == EKbuPad::Next ? 1 : 2)) % 3;
		Scrolls.Reset();
		bAnew = true;
		Session->Message.Reset();
		Session->Touch();
		return true;
	}
	if ((Key == EKbuPad::Prev || Key == EKbuPad::Next) && R.Mine.IsSet() && ClubPage == 2) // 필드 / 로테이션
	{
		ClubView = 1 - ClubView;
		ClubEdit = -1;
		bAnew = true;
		Session->Touch();
		return true;
	}
	if (Key == EKbuPad::X && R.Mine.IsSet() && ClubPage == 2) // 자동 편성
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
	const TFunction<void()> Make = [this, Tones, ParkIds]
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
			ClubKeep();
			ClubPage = 0;
			bAnew = true;
			Session->Message = TEXT("시작 팀 27장과 일반 팩 10개를 받았습니다. 팩은 상점에서 엽니다");
			Session->Touch();
		};

	TSharedRef<SVerticalBox> Form = SNew(SVerticalBox);
	Form->AddSlot().AutoHeight()[Text(TEXT("다이아몬드 클럽 시작하기"), 34, KbuInk, true)];
	Form->AddSlot().AutoHeight().Padding(2, 4, 0, 30)[Text(TEXT("셋을 정하면 시작 팀 27장과 일반 팩 10개를 받습니다"), 16, KbuDim)];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Step(TEXT("1"), TEXT("팀 이름"))];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 30).HAlign(HAlign_Left)[SNew(SBox).WidthOverride(590).HeightOverride(56)[Field(NameBox, TEXT("club_name"))]];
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
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("홈 ") + ParkKo, 15, bLight ? KbuDim : Hex(0xE3E8ED))]]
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
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Gift(TEXT("받자마자 자동 편성"), Some)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[Text(FString::Printf(TEXT("%s 스페셜 카드 %d장 중 OVR 높은 넷"), ClubTeamKo[ClubPickTeam], Specials), 16, KbuDim, true)]
		+ SVerticalBox::Slot().AutoHeight()[Samples], FMargin(30, 26));
	Pane = 0.0f;
	Mist = 0.9f;
	Art = TEXT("field_soft.jpg");
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(640)[Form]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Top).Padding(60, 0, 0, 0)[Preview], {});
}

// 홈: 왼쪽 세로 메뉴, 오른쪽 아래 팀 점수와 선발 9명 (docs/34 §4.2)
TSharedRef<SWidget> SKbuUi::ClubHome()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const double Score = kbu::cards::TeamScore(*R.Cat, Mine.lineup);
	int32 Owned = 0;
	for (const auto& [Id, N] : Mine.owned)
	{
		Owned += N;
	}
	int32 Packs = 0;
	for (const auto& [Id, N] : Mine.packs)
	{
		Packs += N;
	}
	TSharedRef<SVerticalBox> Menu = SNew(SVerticalBox);
	auto Add = [&Menu](const TCHAR* Name, const TCHAR* Sub, const FString& Count, TFunction<void()> Run, bool bStart = false) { Menu->AddSlot().AutoHeight()[MenuItem(Name, Sub, Count, MoveTemp(Run), 86, bStart)]; };
	Add(TEXT("경기"), TEXT("빠른 도전, 리그, 도전 길 (이벤트는 곧)"), FString::Printf(TEXT("%d승"), Mine.wins), [this] { ClubPage = 5; Session->Message.Reset(); Session->Touch(); }, true);
	Add(TEXT("내 팀"), TEXT("라인업, 수비 위치, 선발 투수, 불펜"), FString::Printf(TEXT("%.1f"), Score), [this] { ClubPage = 2; ClubEdit = -1; Session->Message.Reset(); Session->Touch(); });
	Add(TEXT("카드"), TEXT("가진 카드와 모든 카드"), FString::Printf(TEXT("%d장"), Owned), [this] { ClubPage = 1; ClubMine = 1; Scrolls.Remove(TEXT("clubcards")); Session->Message.Reset(); Session->Touch(); });
	const kbu::cards::Season* Season = ClubSeason();
	const int32 Ready = Season ? kbu::cards::ReadyCount(Mine, *Season) : 0;
	Add(TEXT("프로그램"), TEXT("1회 XP 보상 길, 시리즈, 구단 프로그램"), Ready > 0 ? FString::Printf(TEXT("받기 %d"), Ready) : FString(), [this] { ClubPage = 8; Session->Message.Reset(); Session->Touch(); });
	Add(TEXT("컬렉션"), TEXT("라이브 시리즈, 원년 1982, 새 유니폼"), FString(), [this] { ClubPage = 9; Session->Message.Reset(); Session->Touch(); });
	Add(TEXT("상점"), TEXT("팩 사기, 받은 팩 열기"), Packs > 0 ? FString::Printf(TEXT("팩 %d"), Packs) : FString(), [this] { ClubPage = 3; ClubBuying.Reset(); Session->Message.Reset(); Session->Touch(); });
	Add(TEXT("시장"), TEXT("카드 사고팔기, 시세, 주문 걸기"), Mine.orders.empty() ? FString() : FString::Printf(TEXT("주문 %d"), static_cast<int32>(Mine.orders.size())), [this] { ClubPage = 10; ClubOrderSide = 0; Session->Message.Reset(); Session->Touch(); });
	Add(TEXT("교환소"), TEXT("남는 카드를 교환 점수로, 점수로 팩·카드"), FText::AsNumber(Mine.exchangePoints).ToString() + TEXT("점"), [this] { ClubPage = 11; ClubBasket.Reset(); bClubExSure = false; Session->Message.Reset(); Session->Touch(); });
	Add(TEXT("설정"), TEXT("조작 방식, 화면, 소리, 조작 안내"), FString(), [this] { ShowHelp(true); });

	// 선발 9명: 작은 카드
	TSharedRef<SHorizontalBox> Nine = SNew(SHorizontalBox);
	for (int32 K = 0; K < 9; ++K)
	{
		const int32 Index = ClubIndexOf(Mine.lineup.order[K]);
		Nine->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Index != INDEX_NONE ? ClubCard(Index, 132) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(99).HeightOverride(132))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[Text(FString::Printf(TEXT("%d %s"), K + 1, *ClubPosKo(KbuToFString(Mine.lineup.spot[K]))), 13, KbuDim)]];
	}
	int32 Old = 0; // 가진 원년 1982 카드
	for (const auto& [Id, N] : Mine.owned)
	{
		Old += Id.find(":original82:") != std::string::npos ? 1 : 0;
	}
	const auto Issues = kbu::cards::CheckLineup(*R.Cat, Mine);
	const TSharedRef<SWidget> Panel = SNew(SBox).WidthOverride(980)[Card(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("팀 점수"), 16, KbuDim, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, -6, 0, -6)[Text(FString::Printf(TEXT("%.1f"), Score), 54, Hex(ClubScoreColor(Score)), true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(24, 0, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(KbuToFString(Mine.name), 22, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(TEXT("선발 타자 9명 · 선발 투수 5명 · 불펜 상위 4명의 OVR 평균"), 15, KbuDim)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(Issues.empty() ? FString(TEXT("편성 문제 없음 · 경기에 나갈 수 있습니다")) : FString::Printf(TEXT("편성 문제 %d개 · 내 팀에서 고치세요"), static_cast<int32>(Issues.size())), 15, Issues.empty() ? Hex(ClubFitColor[0]) : Hex(ClubFitColor[2]), true)]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 8)[Text(TEXT("선발 라인업"), 17, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight()[Nine]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 10)[Rule(Hex(0xCFD5DB))]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 30, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("지금 열린 것"), 17, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("1회 XP 보상 길"), FString::Printf(TEXT("%s XP"), *FText::AsNumber(Mine.xp).ToString()), true)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("원년 1982 프로그램"), FString::Printf(TEXT("%d / 100점"), Season ? static_cast<int32>(kbu::cards::TrackPoints(Mine, *Season->FindTrack("prog:original82"))) : 0), true)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("새 유니폼 프로그램"), FString::Printf(TEXT("%d / 100점"), Season ? static_cast<int32>(kbu::cards::TrackPoints(Mine, *Season->FindTrack("prog:newuniform27"))) : 0), true)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("가장 가까운 보상"), 17, KbuInk, true)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("받을 수 있는 보상"), Ready > 0 ? FString::Printf(TEXT("%d개 · 프로그램에서"), Ready) : FString(TEXT("없음")), Ready > 0)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("원년 1982 컬렉션 4장"), FString::Printf(TEXT("%d / 4 · 김용철"), FMath::Min(Old, 4)), true)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("코인"), FText::AsNumber(Mine.coins).ToString(), true)]
				+ SVerticalBox::Slot().AutoHeight()[ClubDot(TEXT("교환 점수"), FText::AsNumber(Mine.exchangePoints).ToString(), true)]]], Hex(0xEBEFF3, 0.95f), FMargin(28, 20))];
	return Stage(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("다이아몬드 클럽"), 33, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(2, 4, 0, 0)[Text(FString::Printf(TEXT("%s · 코인 %s · 교환 점수 %d · 안 연 팩 %d"), *KbuToFString(Mine.name), *FText::AsNumber(Mine.coins).ToString(), Mine.exchangePoints, Packs), 15, KbuDim)],
		SNew(SBox).Padding(FMargin(0, -84, 0, 0))[Menu], Panel, Hints({{EKbuPad::Ok, TEXT("선택")}, {EKbuPad::Back, TEXT("타이틀로")}}, {}, 86), ClubHomeArt(Mine));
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
	const FString FitKo = Fit == 0 ? FString(TEXT("이 자리에 잘 맞습니다")) : Fit == 1 ? (Slot >= 14 && Slot < 19 ? FString(TEXT("체력이 낮아 선발로는 오래 못 던집니다")) : FString(TEXT("할 수 있는 자리입니다"))) : FString(TEXT("맞지 않는 자리라 감점이 있습니다"));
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
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Wrap(C->pitcher ? FString::Printf(TEXT("%d (선발은 %d 이상)"), C->stamina, kbu::cards::kStarterStamina) : Places_.IsEmpty() ? FString(TEXT("지명타자만")) : Places_, 17, KbuInk, true)]];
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
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(KbuToFString(O.nameKo) + TEXT("  ") + KbuToFString(O.primaryPosition) + (At != INDEX_NONE ? TEXT(" · 지금 ") + ClubSlotName(At) : FString(TEXT(" · 편성 밖"))), 16, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SBox).WidthOverride(90).HAlign(HAlign_Right)[Text(FMath::Abs(Gap) < 0.05 ? FString(TEXT("팀 ±0.0")) : FString::Printf(TEXT("팀 %s%.1f"), Gap > 0 ? TEXT("+") : TEXT("-"), FMath::Abs(Gap)), 15, Gap > 0.05 ? Hex(ClubFitColor[0]) : Gap < -0.05 ? Hex(0xC8193C) : KbuDim, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[SNew(SBox).WidthOverride(34).HAlign(HAlign_Right)[Text(FString::FromInt(O.ovr), 20, KbuInk, true)]]]];
	}
	return Paper(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[ClubCard(Index, 420)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(28, 0, 0, 0)[Info]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[Rule(Hex(0xCFD5DB))]
		+ SVerticalBox::Slot().AutoHeight()[Others]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Pair(TEXT("얻는 곳"), F.Get)]
		+ SVerticalBox::Slot().AutoHeight()[Pair(TEXT("바꾸려면"), TEXT("A로 이 자리에 넣을 카드 고르기 · X 자동 편성"))], FMargin(28, 24));
}


// 내 팀 필드·로테이션의 작은 자세히: 이름, 자리, 맞는 정도, 능력 다섯
TSharedRef<SWidget> SKbuUi::ClubSlotBrief(int32 Slot, const FString& With)
{
	const FClubRun& R = ClubRun();
	const kbu::cards::Card* Was = R.Cat->Find(ClubSlot(R.Mine->lineup, Slot));
	const kbu::cards::Card* C = With.IsEmpty() ? Was : R.Cat->Find(TCHAR_TO_UTF8(*With));
	const int32 WasIndex = Was ? ClubIndexOf(Was->id) : INDEX_NONE;
	const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
	if (!C || Index == INDEX_NONE)
	{
		return Paper(Text(TEXT("비어 있는 자리입니다. A로 카드를 넣으세요"), 17, KbuDim), FMargin(22, 18));
	}
	const FClubCard& F = ClubAll()[Index];
	const int32 Fit = ClubFit(*C, R.Mine->lineup, Slot);
	const FString FitKo = Fit == 0 ? FString(TEXT("이 자리에 잘 맞습니다")) : Fit == 1 ? (Slot >= 14 && Slot < 19 ? FString(TEXT("체력이 낮아 오래 못 던집니다")) : FString(TEXT("할 수 있는 자리입니다"))) : FString(TEXT("맞지 않는 자리라 감점이 있습니다"));
	const bool bVersus = !With.IsEmpty() && Was && WasIndex != INDEX_NONE;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Bottom)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(bVersus ? FString::Printf(TEXT("%s에 넣으면 · 지금 %s"), *ClubSlotName(Slot), *KbuToFString(Was->nameKo)) : ClubSlotName(Slot) + TEXT(" · ") + ClubSlotKind(R.Mine->lineup, Slot), 14, bVersus ? Hex(KbuNavy) : KbuDim, true)]
			+ SVerticalBox::Slot().AutoHeight()[Cut(F.Name, 28, KbuInk, true)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10, 0, 0, 2)[Text(FString::FromInt(F.Ovr), 44, KbuInk, true)]];
	Box->AddSlot().AutoHeight()[Cut(FString::Printf(TEXT("%s %s · %s · %s"), *F.SeriesKo, ClubTierKo[F.Tier], *ClubPosKo(F.Pos), *F.Hand), 14, KbuDim)];
	Box->AddSlot().AutoHeight().Padding(0, 8, 0, 4)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(ClubFitMark[Fit], 16, Hex(ClubFitColor[Fit]), true)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Cut(FitKo + (C->pitcher ? FString::Printf(TEXT(" · 체력 %d"), C->stamina) : FString()), 15, KbuInk, true)]];
	Box->AddSlot().AutoHeight().Padding(0, 4, 0, 4)[Rule(Hex(KbuNavy), 2)];
	for (int32 K = 0; K < FMath::Min(F.Skills.Num(), 5); ++K)
	{
		if (!bVersus)
		{
			Box->AddSlot().AutoHeight()[ClubMeter(F.Skills[K].Key, F.Skills[K].Value)];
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
		Box->AddSlot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[ClubMeter(F.Skills[K].Key, F.Skills[K].Value)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(50).HAlign(HAlign_Right)[Text(Gap == 0 ? FString(TEXT("±0")) : FString::Printf(TEXT("%s%d"), Gap > 0 ? TEXT("+") : TEXT("-"), FMath::Abs(Gap)), 15, Gap > 0 ? Hex(ClubFitColor[0]) : Gap < 0 ? Hex(0xC8193C) : KbuDim, true)]]];
	}
	if (C->pitcher && !F.Pitches.IsEmpty())
	{
		FString Line;
		for (const FString& P : F.Pitches)
		{
			TArray<FString> Part;
			P.ParseIntoArray(Part, TEXT("|"));
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" · ")) + (Part.IsValidIndex(0) ? Part[0] : FString()) + (Part.IsValidIndex(1) ? TEXT(" ") + Part[1] : FString());
		}
		Box->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Text(TEXT("구종 (km/h)"), 14, KbuDim, true)];
		Box->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Wrap(Line, 15, KbuInk)];
	}
	return Paper(Box, FMargin(22, 16));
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

// 내 팀: 필드(수비 자리에 카드, 오른쪽에 타순·후보) / 로테이션(선발 다섯·불펜 여덟)
TSharedRef<SWidget> SKbuUi::ClubTeamPage()
{
	FClubRun& R = ClubRun();
	const kbu::cards::Club& Mine = *R.Mine;
	const kbu::cards::Catalog& Cat = *R.Cat;
	const double Score = kbu::cards::TeamScore(Cat, Mine.lineup);
	const bool bEditing = ClubEdit >= 0 && ClubEdit < ClubSlots;
	const bool bField = ClubView == 0;
	const int32 FirstSlot = bField ? 0 : 14;

	auto EditOf = [this](int32 Slot) { return TFunction<void()>([this, Slot] { ClubEdit = Slot; Session->Message.Reset(); Session->Touch(); }); };
	// 카드 한 장과 아래 이름표. 바꾸는 중인 자리는 남색 테두리
	auto Spot_ = [&](int32 Slot, float Tall, const FString& Chip, const FString& Under) -> TSharedRef<SWidget>
	{
		const kbu::cards::Card* C = Cat.Find(ClubSlot(Mine.lineup, Slot));
		const int32 Index = C ? ClubIndexOf(C->id) : INDEX_NONE;
		const int32 Fit = C ? ClubFit(*C, Mine.lineup, Slot) : 2;
		const float Wide = FMath::RoundToFloat(Tall * 0.75f);
		const TSharedRef<SWidget> Face = Index != INDEX_NONE ? ClubCard(Index, Tall) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(Wide).HeightOverride(Tall)
			[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xFFFFFF, 0.55f)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(TEXT("비어 있음"), 15, KbuDim, true)]]);
		const bool bThis = bEditing && ClubEdit == Slot;
		const TSharedRef<SBorder> Frame = SNew(SBorder).BorderImage(White()).Padding(4)[Face];
		const TWeakPtr<SWidget> Self = Frame;
		Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bThis] { return FSlateColor(bThis ? Hex(0x58A6E0) : Hot(Self) ? Hex(KbuYellow) : FLinearColor::Transparent); }));
		if (!bEditing)
		{
			Frame->SetCursor(EMouseCursor::Hand);
			const TFunction<void()> Edit = EditOf(Slot);
			Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Edit](const FGeometry&, const FPointerEvent&) { Edit(); return FReply::Handled(); }));
			Frame->SetRenderTransformPivot(FVector2D(0.5, 0.5));
			Frame->SetRenderTransform(TAttribute<TOptional<FSlateRenderTransform>>::CreateLambda([Self] { return TOptional<FSlateRenderTransform>(FSlateRenderTransform(Hot(Self) ? 1.05f : 1.0f)); }));
			Pickable(Frame, Edit, FString::Printf(TEXT("club_slot_%d"), Slot), Slot == FirstSlot);
			Frame->GetMetaData<FKbuPick>()->Look = [this, Slot] { return ClubSlotBrief(Slot); };
		}
		const TSharedRef<SWidget> Label = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(bThis ? 0x58A6E0 : KbuNavy, 0.94f)).Padding(FMargin(12, 3))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Chip, 15, FLinearColor::White, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Text(C ? ClubFitMark[Fit] : TEXT(""), 14, Hex(ClubFitColor[Fit]), true)]];
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Frame]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Label];
		if (!Under.IsEmpty())
		{
			Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 0)[Text(Under, 13, KbuDim, true)];
		}
		return Box;
	};

	// 오른쪽: 바꿀 카드 목록 (같은 쪽 카드를 맞는 순·OVR 순으로, 팀 점수와 OVR 변화)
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
		constexpr float Step = 62.0f;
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
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self] { return FSlateColor(Hot(Self) ? Hex(KbuYellow) : Hex(0xFFFFFF, 0.92f)); }));
			Frame->SetContent(SNew(SBox).HeightOverride(Step - 8)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(Face ? Hex(ClubTierColor[Face->Tier]) : Hex(0xB9C3CD))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[SNew(SBox).WidthOverride(22)[Text(ClubFitMark[D.Fit], 15, Hex(ClubFitColor[D.Fit]), true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Cut(KbuToFString(D.C->nameKo), 17, KbuInk, true)]
					+ SVerticalBox::Slot().AutoHeight()[Cut((Face ? Face->Pos + TEXT(" · ") + ClubTierKo[Face->Tier] : FString()) + Where_, 13, KbuDim)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).WidthOverride(78).HAlign(HAlign_Right)[Text(DeltaKo, 14, Delta > 0.05 ? Hex(ClubFitColor[0]) : Delta < -0.05 ? Hex(0xC8193C) : KbuDim, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 12, 0)[SNew(SBox).WidthOverride(36).HAlign(HAlign_Right)[Text(FString::FromInt(D.C->ovr), 21, D.C->ovr > NowOvr ? Hex(ClubFitColor[0]) : D.C->ovr < NowOvr ? Hex(0xC8193C) : KbuInk, true)]]]);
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
		const FString NowKo = NowCard ? FString::Printf(TEXT("지금: %s · %s · OVR %d"), *KbuToFString(NowCard->nameKo), *KbuToFString(NowCard->primaryPosition), NowCard->ovr) : FString(TEXT("지금: 비어 있음"));
		return Paper(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("%s · %s 자리에 넣을 카드"), *ClubSlotName(ClubEdit), *ClubSlotKind(Mine.lineup, ClubEdit)), 20, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(0xDDE7F2)).Padding(FMargin(12, 6))[Cut(NowKo, 15, KbuInk, true)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 10)[Text(TEXT("● 주 포지션  ○ 할 수 있는 자리  ▲ 다른 자리"), 13, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight()[Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("넣을 수 있는 카드가 없습니다"), 17, KbuDim)) : StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride((Step + 4.0f) * 8.0f)[Listed(Rows, TEXT("clubswap"), -1, nullptr, Step + 4.0f)])]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Text(FString::Printf(TEXT("넣을 수 있는 카드 %d장 · 가운데에 능력 비교"), Rows.Num()), 13, KbuDim)], FMargin(22, 18));
	};

	// 오른쪽: 타순·후보 줄 목록 (더쇼의 LINEUP·BENCH)
	auto Lineup_ = [&]() -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		auto Head = [&Box](const TCHAR* Name, const TCHAR* Right_)
		{
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy)).Padding(FMargin(12, 5))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(Name, 15, FLinearColor::White, true)]
				+ SHorizontalBox::Slot().AutoWidth()[Text(Right_, 13, Hex(0xC9D3DD), true)]]];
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
			const bool bThis = bEditing && ClubEdit == Slot;
			Frame->SetBorderBackgroundColor(TAttribute<FSlateColor>::CreateLambda([Self, bThis] { return FSlateColor(bThis ? Hex(0xDDE7F2) : Hot(Self) ? Hex(KbuYellow) : Hex(0xFFFFFF, 0.92f)); }));
			Frame->SetContent(SNew(SBox).HeightOverride(36)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(5)[SNew(SImage).Image(White()).ColorAndOpacity(Index != INDEX_NONE ? Hex(ClubTierColor[ClubAll()[Index].Tier]) : Hex(0xB9C3CD))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[SNew(SBox).WidthOverride(22)[Text(Lead, 15, KbuDim, true)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Cut(C ? KbuToFString(C->nameKo) : FString(TEXT("비어 있음")), 17, C ? KbuInk : Hex(ClubFitColor[2]), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(40)[Text(Pos_, 14, KbuDim, true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(20)[Text(C ? ClubFitMark[Fit] : TEXT(""), 13, Hex(ClubFitColor[Fit]), true)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(34).HAlign(HAlign_Right)[Text(C ? FString::FromInt(C->ovr) : FString(), 19, KbuInk, true)]]]);
			if (!bEditing)
			{
				Frame->SetCursor(EMouseCursor::Hand);
				const TFunction<void()> Edit = EditOf(Slot);
				Frame->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Edit](const FGeometry&, const FPointerEvent&) { Edit(); return FReply::Handled(); }));
				Pickable(Frame, Edit, FString::Printf(TEXT("club_row_%d"), Slot), false);
				Frame->GetMetaData<FKbuPick>()->Look = [this, Slot] { return ClubSlotBrief(Slot); };
			}
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[Frame];
		};
		Head(TEXT("타순"), TEXT("POS  OVR"));
		for (int32 Slot = 0; Slot < 9; ++Slot)
		{
			Line(Slot);
		}
		Box->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SBox)];
		Head(TEXT("후보"), TEXT(""));
		for (int32 Slot = 9; Slot < 14; ++Slot)
		{
			Line(Slot);
		}
		return Paper(Box, FMargin(18, 16));
	};

	TSharedRef<SWidget> Stage_ = SNew(SBox);
	TSharedRef<SWidget> Right = SNew(SBox);
	if (bField)
	{
		// 구장 위 수비 자리마다 카드. 가운데에는 고른 선수 자세히
		TSharedRef<SConstraintCanvas> Field = SNew(SConstraintCanvas);
		for (int32 Slot = 0; Slot < 9; ++Slot)
		{
			const FVector2D At = ClubFieldAt(Mine.lineup.spot[Slot]);
			Field->AddSlot().Anchors(FAnchors(At.X, At.Y)).Alignment(FVector2D(0.5, 0.0)).AutoSize(true)
				[Spot_(Slot, 172.0f, FString::Printf(TEXT("%d  %s"), Slot + 1, *ClubPosKo(KbuToFString(Mine.lineup.spot[Slot]))), FString())];
		}
		const TSharedRef<SWidget> Middle = SAssignNew(PeekBox, SBox).VAlign(VAlign_Top);
		Field->AddSlot().Anchors(FAnchors(0.5f, 0.255f)).Alignment(FVector2D(0.5, 0.0)).AutoSize(true)[SNew(SBox).WidthOverride(400)[Middle]];
		Stage_ = Field;
		Right = bEditing ? Swaps() : Lineup_();
	}
	else
	{
		TSharedRef<SHorizontalBox> Starters = SNew(SHorizontalBox);
		for (int32 K = 0; K < 5; ++K)
		{
			const kbu::cards::Card* C = Cat.Find(Mine.lineup.rotation[K]);
			Starters->AddSlot().FillWidth(1.0f).HAlign(HAlign_Center)[Spot_(14 + K, 262.0f, FString::Printf(TEXT("%d선발"), K + 1), C ? FString::Printf(TEXT("체력 %d · %s"), C->stamina, *KbuToFString(C->primaryPosition)) : FString())];
		}
		TSharedRef<SHorizontalBox> Pen = SNew(SHorizontalBox);
		for (int32 K = 0; K < 8; ++K)
		{
			const kbu::cards::Card* C = Cat.Find(Mine.lineup.bullpen[K]);
			Pen->AddSlot().FillWidth(K == 0 || K == 5 || K == 7 ? 1.12f : 1.0f).HAlign(K == 0 ? HAlign_Left : K == 7 ? HAlign_Right : HAlign_Center)[Spot_(19 + K, 186.0f, ClubPenRole[K], C ? FString::Printf(TEXT("체력 %d"), C->stamina) : FString())];
		}
		auto Band = [](const TCHAR* Name, const TCHAR* Note)
		{
			return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Hex(KbuNavy, 0.94f)).Padding(FMargin(14, 6))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Text(Name, 17, FLinearColor::White, true)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(14, 2, 0, 0)[Text(Note, 13, Hex(0xC9D3DD))]];
		};
		Stage_ = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Band(TEXT("선발 투수"), TEXT("다섯 명이 차례로 나섭니다 · 체력 45 이상이 선발에 맞습니다"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 22)[Starters]
			+ SVerticalBox::Slot().AutoHeight()[Band(TEXT("불펜"), TEXT("롱릴리프 · 중간 넷 · 셋업 둘 · 마무리"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Pen];
		Right = bEditing ? Swaps() : StaticCastSharedRef<SWidget>(SAssignNew(PeekBox, SBox).VAlign(VAlign_Top));
	}

	// 위: 제목, 필드/로테이션 갈래, 팀 점수
	auto ViewTab = [this](const TCHAR* Name, int32 View)
	{
		const bool bOn = ClubView == View;
		const TSharedRef<SBorder> B = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bOn ? Hex(KbuYellow) : Hex(0xFFFFFF, 0.8f)).Padding(FMargin(20, 7))[Text(Name, 17, KbuInk, bOn)];
		B->SetCursor(EMouseCursor::Hand);
		B->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([this, View](const FGeometry&, const FPointerEvent&) { ClubView = View; ClubEdit = -1; bAnew = true; Session->Touch(); return FReply::Handled(); }));
		return B;
	};
	const auto Issues = kbu::cards::CheckLineup(Cat, Mine);
	if (!bEditing)
	{
		LeftMore = {{EKbuPad::X, TEXT("자동 편성")}};
	}
	Pane = 0.0f;
	Mist = bField ? 0.62f : 0.86f;
	Art = TEXT("field_soft.jpg");
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(TEXT("다이아몬드 클럽 · 내 팀"), 32, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(18, 0, 0, 5)[Text(KbuToFString(Mine.name), 16, KbuDim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(34, 0, 0, 0)[ViewTab(TEXT("필드 · 타순"), 0)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 0)[ViewTab(TEXT("로테이션 · 불펜"), 1)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 10, 7)[Text(TEXT("팀 점수"), 16, KbuDim, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Text(FString::Printf(TEXT("%.1f"), Score), 36, Hex(ClubScoreColor(Score)), true)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(Issues.empty() ? FString(TEXT("편성 문제 없음 · 경기에 나갈 수 있습니다")) : TEXT("고칠 것: ") + KbuToFString(Issues.front()) + (Issues.size() > 1 ? FString::Printf(TEXT(" 외 %d개"), static_cast<int32>(Issues.size()) - 1) : FString()), 16, Issues.empty() ? Hex(ClubFitColor[0]) : Hex(ClubFitColor[2]), true)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("● "), 15, Hex(ClubFitColor[0]), true)] + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 18, 0)[Text(TEXT("주 포지션"), 15, KbuDim)]
				+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("○ "), 15, Hex(ClubFitColor[1]), true)] + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 18, 0)[Text(TEXT("할 수 있는 자리"), 15, KbuDim)]
				+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("▲ "), 15, Hex(ClubFitColor[2]), true)] + SHorizontalBox::Slot().AutoWidth()[Text(TEXT("다른 자리(감점)"), 15, KbuDim)]]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Stage_]
			+ SHorizontalBox::Slot().AutoWidth().Padding(26, 0, 0, 0)[SNew(SBox).WidthOverride(bField ? 470.0f : 480.0f)[Right]]],
		{{EKbuPad::Next, bField ? TEXT("로테이션") : TEXT("필드")}});
}
