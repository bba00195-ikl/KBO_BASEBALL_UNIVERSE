#pragma once

#include "Widgets/SCompoundWidget.h"

#include "KbuSession.h"
#include "kbu/cards/club_event.hpp"
#include "kbu/cards/club_league.hpp"
#include "kbu/cards/club_showdown.hpp"
#include "kbu/cards/club_conquest.hpp"
#include "kbu/cards/club_reward.hpp"
#include "kbu/cards/club_market.hpp"

class SBox;
class SScrollBox;
class SVerticalBox;

// 메뉴에서 쓰는 조작. 패드와 자판을 AKbuPlayerController 가 이것으로 바꿔 준다
enum class EKbuPad : uint8
{
	Up,
	Down,
	Left,
	Right,
	RollUp, // 글 밀기
	RollDown,
	Ok,
	Back,
	X,
	Y,
	Prev, // 왼쪽 어깨 단추
	Next,
	Menu,
	Prev2, // 왼쪽 방아쇠 (다이아몬드 클럽 큰 메뉴)
	Next2,
};

// 화면 전부 (docs/20 7-9): 첫 화면, 친선 경기, 구단 운영, 경기 중 조작 창, 경기 결과.
// 편집기 에셋 없이 Slate 로 만든다. 내용이 바뀌면(UKbuSession::Touch) 화면을 다시 만든다.
class SKbuUi : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKbuUi) {}
	SLATE_ARGUMENT(UKbuSession*, Session)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Delta) override;

	void ShowMenu(bool bOn); // 경기 중의 메뉴. 여는 동안 경기가 멈춘다
	bool InMatchMenu() const { return bMatchMenu && !bHelp; }
	bool CanOpenMenu() const;
	bool MenuOpen() const; // 패드로 메뉴를 고르는 화면인가 (경기 중 조작이 아니라)
	void Pad(EKbuPad Key, bool bGamepad);

private:
	struct FColumn
	{
		FString Name;
		float Width = 80.0f;
		bool bSort = false; // 이 칸 차례로 늘어놓았다
	};
	struct FRow
	{
		TArray<FString> Cells;
		TFunction<void()> Click; // 줄을 누르면
		FString Button;          // 끝에 붙는 단추
		TFunction<void()> Run;
		TOptional<FLinearColor> Color;
		bool bMark = false; // 우리 구단 줄
		bool bSum = false;  // 합계 줄
		kbu::PlayerId Who;  // 고르면 옆에 이 선수를 보여 준다
		TFunction<TSharedRef<SWidget>()> Look;
	};
	struct FBand // 띠 하나로 된 줄
	{
		FString Above; // 줄 위에 얹는 작은 묶음 제목
		FString Lead; // 맨 앞의 번호나 날짜
		kbu::TeamId Club;
		FString Name;
		FString Sub;
		FString Note;
		FString Tag; // 이름 옆의 짧은 표시
		FString Guess; // 오른쪽 글 앞의 판단
		TOptional<FLinearColor> GuessInk;
		FString Num; // 오른쪽의 큰 숫자
		FString Button;
		TFunction<void()> Run;   // 단추를 누르면
		TFunction<void()> Click; // 줄을 누르면
		TFunction<TSharedRef<SWidget>()> Look;
		kbu::PlayerId Who;
		float Fill = -1.0f; // 0~1 막대
		bool bMark = false;
		bool bPick = false; // 골라 둔 줄
		TOptional<FLinearColor> Ink;     // 숫자 색
		TOptional<FLinearColor> NameInk;
	};
	enum class ETab : uint8
	{
		Home,
		Roster,
		Lineup,
		Schedule,
		Standings,
		Records,
		Player,
		Transactions,
		Market,
		Honors,
		Office,
		Search,
		Away,
		Compare, // 탭 줄에는 없고 선수 화면에서 연다
		News,
		Desk,    // 주요 현안, 맡길 일, 진행 기록
		Ready,   // 다음 경기 준비
		Options, // 설정과 저장
		Modes,   // 경기 방식 자세히
	};
	struct FCrew // 한 팀의 선발 명단
	{
		kbu::TeamId Team;
		std::array<kbu::PlayerId, 9> Who{};
		std::array<int32, 9> Where{}; // 수비 번호 1~10
		kbu::PlayerId Arm;
	};
	struct FPlace // 고르고 있던 것
	{
		FString Name;
		FVector2D At;
	};

	TSharedRef<SWidget> Build();
	TSharedRef<SWidget> Title();
	TSharedRef<SWidget> NewFranchise();
	TSharedRef<SWidget> Friendly();
	TSharedRef<SWidget> ClubCards();                  // 다이아몬드 클럽: 카드 목록 (KbuClubUi.inl)
	TSharedRef<SWidget> ClubCard(int32 Index, float Tall); // 카드 그림 한 장
	TSharedRef<SWidget> ClubLook(int32 Index, bool bNarrow = false); // 고른 카드 자세히 (bNarrow: 좁은 칸용)
	TSharedRef<SWidget> ClubScreen();                 // 시작하기·홈·카드·내 팀 중 지금 것
	TSharedRef<SWidget> ClubStart();                  // 처음 한 번: 팀 이름·색·구장·구단
	TSharedRef<SWidget> ClubHome();
	TSharedRef<SWidget> ClubTeamPage();               // 내 팀: 라인업·투수진
	TSharedRef<SWidget> ClubSlotLook(int32 Slot);
	TSharedRef<SWidget> ClubPrizeArt(const kbu::cards::Prize& P, float Tall); // 보상 그림 (카드·팩·코인)
	TSharedRef<SWidget> ClubTrackLook(const kbu::cards::Track& T); // 프로그램 하나 자세히     // 내 팀에서 고른 자리 자세히
	TSharedRef<SWidget> ClubSlotBrief(int32 Slot, const FString& With = FString()); // 내 팀의 작은 자세히 (With: 바꿔 넣을 카드와 비교)
	TSharedRef<SWidget> ClubShop();                   // 상점: 파는 팩·가진 팩 (KbuClubShop.inl)
	TSharedRef<SWidget> ClubPackArt(const FString& Id, float Tall); // 팩 그림
	TSharedRef<SWidget> ClubPackLook(const FString& Id, bool bNarrow = false); // 팩 자세히: 확률표·값 (bNarrow: 그림 없이 좁게)
	TSharedRef<SWidget> ClubOpenView();               // 팩 열기: 한 장씩 뒤집기
	void ClubOpenPack(const FString& Id);             // 팩을 열고 바로 저장
	void ClubFlip(bool bAll);
	bool ClubOpenPad(EKbuPad Key);
	void ClubShopTest();                              // 화면 확인용 명령줄
	TSharedRef<SWidget> ClubGames();                  // 경기 고르기: 빠른 도전, 도전 길 10개
	TSharedRef<SWidget> ClubPrep();                   // 경기 전 준비: 내 팀 대 상대, 경기 방식
	TSharedRef<SWidget> ClubResult();                 // 결과와 받은 보상
	void ClubPickGame(int32 Kind, const FString& Org, int32 Stage); // 상대 덱을 만들고 준비 화면으로
	void ClubPlay(int32 How);                         // 0 직접 플레이, 1 관전, 2 자동 결과
	void ClubGameTest();                              // 화면 확인용 명령줄
	void ClubLeagueQuit(); // 두 번 눌러 리그 그만두기
	TSharedRef<SWidget> ClubLeague();                 // 리그: 만들기·순위표·다음 경기·포스트시즌 (KbuClubLeague.inl)
	TSharedRef<SWidget> ClubEvents();                 // 이벤트 목록 (KbuClubEvent.inl)
	void ClubLeagueTest();                            // 화면 확인용 명령줄
	void ClubEventTest();
	TSharedRef<SWidget> ClubShowdown();               // 쇼다운: 소개·드래프트·보상 고르기·관문 (KbuClubShowdown.inl)
	void ClubShowdownGo(int32 How);                   // 지금 관문 경기 (ClubPlay 의 How)
	void ClubShowdownTest();                          // 화면 확인용 명령줄
	TSharedRef<SWidget> ClubConquest();              // 컨퀘스트 지도 (KbuClubConquest.inl)
	void ClubConquestTest();
	void ClubCqTap(int32 Cell);  // 지도 칸을 눌렀다
	void ClubCqNext();           // 다음 단계
	TSharedRef<SWidget> ClubPrograms();               // 프로그램: XP 보상 길·시리즈·구단 (KbuClubProgram.inl)
	TSharedRef<SWidget> ClubCollections();            // 컬렉션: 라이브·원년 1982·새 유니폼
	TSharedRef<SWidget> ClubCollectionLook(const kbu::cards::Collection& C, int32 Tier, int32 State);
	TSharedRef<SWidget> ClubCollectionDetail(const kbu::cards::Collection& C); // 더쇼식: 왼쪽 카드 4×2 페이지, 오른쪽 단계별 보상
	TSharedRef<SWidget> ClubCollectionPeek(const kbu::cards::Collection& C);   // 목록에서 고른 컬렉션 미리 보기
	TSharedRef<SWidget> ClubPrizeLook(const kbu::cards::Prize& P, const FString& Head, const FString& Note, int32 State);
	void ClubReveal(const std::string& CardId, int32 BackTo); // 받은 카드 한 장 뒤집기
	void ClubClaim(const FString& TrackId, int32 Step, const FString& Choice);
	void ClubRegister(const FString& CollectionId);
	void ClubClaimTier(const FString& CollectionId, int32 Tier);
	void ClubRewardTest();                            // 화면 확인용 명령줄
	TSharedRef<SWidget> ClubMarket();                 // 시장: 둘러보기·팔기·내 주문 (KbuClubMarket.inl)
	TSharedRef<SWidget> ClubMarketLook(int32 Index);  // 시세 자세히
	TSharedRef<SWidget> ClubMarketRow(int32 Index, const FString& Right, const FString& Under, const FLinearColor& RightColor);
	void ClubMarketBuy(int32 Index);
	void ClubCancelOrder(int32 Index);
	bool ClubMarketPad(EKbuPad Key);
	TSharedRef<SWidget> ClubExchange();               // 교환소: 교환 하나를 골라 카드로 점수를 채운다
	int32 ClubSpare(const FString& Id) const;         // 넣거나 팔 수 있는 장수 (편성의 마지막 한 장 빼고)
	void ClubBasketAdd(int32 Index, int32 Delta);
	void ClubExFill(); // 교환소 자동으로 채우기
	void ClubDoExchange();
	bool ClubExchangePad(EKbuPad Key);
	// 다이아몬드 클럽 공통 틀: 위 띠(로고, LT/RT 큰 메뉴, LB/RB 작은 탭, 코인·XP)와 아래 안내 오른쪽 글
	int32 ClubBig() const;                          // 0 홈, 1 경기, 2 내 팀, 3 카드, 4 진행, 5 상점
	TArray<FString> ClubSubs(int32& On) const;      // 지금 큰 메뉴의 작은 탭과 고른 것
	FString ClubTitle() const;                      // 작은 탭이 없는 화면의 이름 (경기 준비, 경기 결과, 팩 열기)
	void ClubGoBig(int32 Big);
	void ClubGoSub(int32 Sub);
	TSharedRef<SWidget> ClubTopBar();
	TSharedRef<SWidget> ClubBestArt(const FString& Org, bool bMine); // 그 구단(또는 내 카드) 가장 높은 카드 그림
	TSharedRef<SWidget> ClubChips(const TArray<FString>& Names, int32 Now, TFunction<void(int32)> Pick, const FString& Key); // 화면 안의 작은 고르기 (방향키로 고른다)
	bool ClubBack();                                  // B: 한 단계 뒤로. 타이틀로 가야 하면 false
	bool ClubPad(EKbuPad Key);
	TSharedRef<SWidget> PracticeRoom(); // 연습 설정
	TSharedRef<SWidget> PracticeCard(); // 연습 중 기록과 방식 바꾸기
	TSharedRef<SWidget> Search();       // 선수 찾기, 다른 구단 선수단
	TSharedRef<SWidget> SearchResult();
	TSharedRef<SWidget> Absent();       // 부상·군 복무 현황
	TSharedRef<SWidget> AllStars();
	TSharedRef<SWidget> Tournaments();
	TSharedRef<SWidget> HallOfFame();   // 명예의 전당과 영구결번
	TSharedRef<SWidget> YearBar();      // 기록·순위 화면의 리그와 연도
	bool Ours(kbu::TeamId T) const;     // 우리 구단 또는 우리 퓨처스 팀
	TSharedRef<SWidget> Franchise();
	TSharedRef<SWidget> Header();
	TSharedRef<SWidget> Home();
	TSharedRef<SWidget> Ready();
	TSharedRef<SWidget> Modes();
	TSharedRef<SWidget> Intro();      // 경기 전 소개: 두 팀, 선발투수, 선발 명단
	TSharedRef<SWidget> IntroTeams(const std::array<FCrew, 2>& Crews);
	TSharedRef<SWidget> IntroArms(const std::array<FCrew, 2>& Crews);
	TSharedRef<SWidget> IntroOrder(const std::array<FCrew, 2>& Crews);
	FString IntroName() const;        // 정규시즌, 한국시리즈 3차전, 친선 경기
	FString IntroPlace() const;       // 날짜, 구장, 낮·밤
	void TurnIntro(int32 By);
	TSharedRef<class SOverlay> Tactics(const FCrew& Left, const FCrew& Right, int32 Field); // 작전판: 두 타순과 Field 쪽의 수비 자리
	int32 ModeNow() const;
	void PickMode(int32 Mode);
	void StartNext();
	TSharedRef<SWidget> Calendar();
	TSharedRef<SWidget> Desk();
	TSharedRef<SWidget> NextGame(); // 다음 경기 판의 내용
	TSharedRef<SWidget> Full(TSharedRef<SWidget> Inside, const TArray<TPair<EKbuPad, FString>>& More = {}, TSharedRef<SWidget> Top = SNullWidget::NullWidget); // 안쪽 화면의 바탕 (Top: 맨 위에 덮는 창)
	TSharedRef<SWidget> Stage(TSharedRef<SWidget> Head, TSharedRef<SWidget> Menu, TSharedRef<SWidget> Side_, TSharedRef<SWidget> Bar, const FString& Back = TEXT("new_jamsil_day.jpg")); // 구장 그림과 세로 메뉴
	TSharedRef<SWidget> Hints(const TArray<TPair<EKbuPad, FString>>& Left, const TArray<TPair<EKbuPad, FString>>& Right, float Side_, const FString& Middle = FString(), bool bLight = false);
	TSharedRef<SWidget> Cap(EKbuPad Key, bool bLight = false) const;
	FString Glyph(EKbuPad Key) const;
	static TArray<TPair<ETab, FString>> GroupPages(int32 Group);
	static int32 GroupOf(ETab T);
	std::vector<const kbu::universe::PendingDecision*> Waiting() const;

	void Open(ETab To);
	bool CloseInner();
	void Jump(const FString& Name);
	FString Notice() const;
	FString Job(kbu::PlayerId Id) const;
	bool Starter(kbu::PlayerId Id) const;
	FString YearLine(kbu::PlayerId Id) const;
	FBand Man(kbu::PlayerId Id, bool bClub);
	kbu::PlayerId NextArm() const;
	void Guess(kbu::TeamId Team, std::array<kbu::PlayerId, 9>& Who, std::array<int32, 9>& Where_) const;
	TSharedRef<SWidget> MarketTabs();
	TSharedRef<SWidget> Purse();
	void Back();
	void Move(EKbuPad Way);
	void Roll(float By);
	FString PageKey() const;
	void Remember();
	void Settle(const FGeometry& Geometry);
	TSharedRef<SWidget> Roster();
	TSharedRef<SWidget> Lineup();
	TSharedRef<SWidget> Schedule();
	TSharedRef<SWidget> Standings();
	TSharedRef<SWidget> Records();
	TSharedRef<SWidget> RankBoards(bool bSeason); // 통산 순위, 한 시즌 최고 기록 (실제 기록 포함)
	TSharedRef<SWidget> Milestones();             // 기록을 달성한 선수 목록
	TSharedRef<SWidget> YearRoom();               // 과거 기록실: 1982년부터 해마다 1군 전원
	TSharedRef<SWidget> OldPerson();              // 기록실에서 고른 옛 선수의 연도별 기록
	TSharedRef<SWidget> NewsPage();
	TSharedRef<SWidget> NewsCard(const kbu::universe::NewsItem& N);
	TSharedRef<SWidget> PlayerPage();
	TSharedRef<SWidget> Transactions();
	TSharedRef<SWidget> Market(); // 트레이드·FA·연봉·드래프트
	TSharedRef<SWidget> TradeDesk();
	bool CanTrade() const; // 트레이드 기간인가
	void TurnPartner(int32 To);
	void SendTrade();
	void AnswerTrade(bool bYes);
	void EndTrade(const FString& Said);
	int32 KindOf(kbu::PlayerId Id) const; // 포지션 묶음 0~4
	TSharedRef<SWidget> PosSpin();
	FString NeedText(kbu::TeamId T) const;
	FString WatchKey(kbu::PlayerId Id) const;
	void ToggleWatch(kbu::PlayerId Id);
	TSharedRef<SWidget> FreeAgents();
	TSharedRef<SWidget> Salaries();
	TSharedRef<SWidget> DraftRoom();
	TSharedRef<SWidget> ForeignMarket(); // 외국인 시장 (docs/30)
	TSharedRef<SWidget> Game();
	TSharedRef<SWidget> GameResult();
	TSharedRef<SWidget> ClipBar(); // 다시보기 중
	FString PitchText(std::optional<kbu::match::PitchCall>* Out = nullptr) const; // 마지막 공의 구종·구속·판정
	FString PlateText(bool bPitcher, int32 Line) const; // 지금 투수·타자의 이름과 기록
	kbu::PlayerId AtBat() const; // 지금 타자. 첫 공 전에는 코어가 물어본 타자
	TSharedRef<SWidget> Plates();   // 왼쪽 위 중계식 점수판
	TSharedRef<SWidget> PitchMap(); // 오른쪽 아래 투구 위치판
	TSharedRef<SWidget> ScoreBand(float Tall, bool bCount); // 두 팀 점수, 이닝, 아웃, 주자 (bCount: 볼카운트도)
	TSharedRef<SWidget> LineScore();
	TSharedRef<SWidget> Clutch();    // 승부처: 어떻게 할지 고른다
	TSharedRef<SWidget> DuelBand();  // 투수와 타자
	TSharedRef<SWidget> Reliefs();   // 불펜, 대타 명단
	TSharedRef<SWidget> DuelSheet(); // 두 선수의 기록
	TSharedRef<SWidget> Breather();  // 일시 정지
	TSharedRef<SWidget> PassBy();    // 승부처 사이를 빨리 넘기는 중
	TSharedRef<SWidget> Backdrop(TSharedRef<SWidget> Inside, float Veil, const TArray<TPair<EKbuPad, FString>>& Left, const TArray<TPair<EKbuPad, FString>>& Right);
	FString MomentName() const;
	FString ArmLeft(kbu::PlayerId Id, int32 Pitches) const;
	std::vector<kbu::PlayerId> Reserves(bool bArms) const;
	const kbu::match::TeamSetup& MyBench(const kbu::match::GameSetup& Setup) const;
	bool CanSwap() const;
	void TurnClutch(int32 Page);
	TSharedRef<SWidget> MatchMenu(); // 경기 메뉴
	TArray<FString> Said(int32 Keep, int32 Innings) const; // 문자 중계의 마지막 몇 줄
	void UpdateCaption();
	bool Caption(FString& Big, FString& Sub, int32& Team) const;
	TSharedRef<SWidget> Settings(int32 Kind);
	TSharedRef<SWidget> Help();    // 조작 안내와 설정
	TSharedRef<SWidget> Career();  // 고른 선수의 연도별 기록
	TSharedRef<SWidget> Splits();  // 고른 선수의 상황별 기록
	TSharedRef<SWidget> Fielding(); // 고른 선수의 수비 기록
	TSharedRef<SWidget> Compare(); // 두 선수 비교
	TSharedRef<SWidget> Bracket(const std::vector<kbu::league::SeriesState>& Series, const std::vector<kbu::league::StandingRow>& Rows, bool bNow); // 포스트시즌 대진표
	TSharedRef<SWidget> Commentary(); // 경기 전체 문자 중계
	TSharedRef<SWidget> Seasons(); // 역대 시즌과 시상
	TSharedRef<SWidget> Honors();  // 역대 우승·순위·시상
	TSharedRef<SWidget> Office();  // 구단 살림과 코치진
	TSharedRef<SWidget> Saves();   // 첫 화면의 저장 목록
	void ShowHelp(bool bOn);
	void RunClicks(); // 화면 확인용: 파일에 적힌 단추를 차례로 누른다 (-KbuClicks=)

	TSharedRef<SWidget> Table(const TArray<FColumn>& Columns, const TArray<FRow>& Rows, float ScrollToRow = -1.0f, const FString& Key = FString(), float Tall = 44.0f);
	TSharedRef<SWidget> Listed(const TArray<TSharedRef<SWidget>>& Rows, const FString& Key, int32 Focus = -1, TSharedPtr<SWidget> Head = nullptr, float Step = 0.0f);
	TSharedRef<SWidget> Band(TSharedRef<SWidget> Inside, float Tall, int32 Tone, TFunction<void()> Run, const FString& Name, TFunction<TSharedRef<SWidget>()> Look = nullptr, bool bStart = false);
	TSharedRef<SWidget> Bands(const TArray<FBand>& Items, const FString& Key, float Tall = 64.0f, int32 Focus = -1);
	TSharedRef<SWidget> Split(TSharedRef<SWidget> Left, TSharedRef<SWidget> Right, float Wide);
	TSharedRef<SWidget> Peek();
	void ShowPeek(const TSharedPtr<SWidget>& At);
	TSharedRef<SWidget> Sheet(kbu::PlayerId Id, TSharedPtr<SWidget> More = nullptr, TSharedPtr<SWidget> Lead = nullptr, TSharedPtr<SWidget> Aside = nullptr, int32 Guessed = -1); // Guessed: 추정 능력만 보여 줄 때
	TSharedRef<SWidget> Blank(const FString& Head, const FString& Why, const FString& Button = FString(), TFunction<void()> Run = nullptr);
	TSharedRef<SWidget> Choice(const FString& Label, const TArray<FString>& Names, int32 Chosen, TFunction<void(int32)> Pick);
	void Say(const FString& Result); // 명령 결과를 보여 주고 화면을 새로 만든다
	void LoadLineup();
	void OpenPlayer(kbu::PlayerId Id);
	void UpdateOptions();
	void UpdateLog();

	const kbu::universe::Universe& World() const { return Session->Franchise()->World(); }
	FString TeamName(kbu::TeamId T) const;
	FString PlayerName(kbu::PlayerId Id) const;
	FLinearColor TeamColor(kbu::TeamId T) const;
	const FSlateBrush* Logo(kbu::TeamId T, float Height = 0.0f) const; // 구단 로고 (퓨처스는 1군 구단의 것). 없으면 nullptr
	TSharedRef<SWidget> Badge(kbu::TeamId T, float Height) const;    // 로고 한 칸. 로고가 없으면 자리를 차지하지 않는다
	kbu::TeamId TeamByName(const FString& Name) const;               // 구단 이름이나 약칭으로. 없으면 빈 값

	UKbuSession* Session = nullptr;
	TSharedPtr<SBox> Body;
	uint32 Built = 0;
	bool bBuiltResult = false;

	int32 Away = 0;
	int32 HomeTeam = 1;
	int32 Side = 1;
	int32 Club = 0;
	int32 ClubSeries = 0; // 다이아몬드 클럽 카드 목록의 거르기
	int32 ClubTier = 0;
	int32 ClubPos = 0;
	int32 ClubTeam = 0;
	int32 ClubSort = 0;
	int32 ClubMine = 1; // 0 모든 카드, 1 가진 카드
	int32 ClubPage = 0; // 0 홈, 1 카드, 2 내 팀, 3 상점, 4 팩 열기, 5 경기, 6 경기 전, 7 결과, 8 프로그램, 9 컬렉션, 10 시장, 11 교환소, 12 리그
	FString ClubBuying; // 상점에서 사기 확인 중인 팩
	int32 ClubBuyCount = 1; // 한 번에 살 개수 (1 또는 5)
	double ClubOpenAt = 0.0; // 팩 열기: 멈췄다 뒤집히는 카드가 뒤집히는 때 (그때 화면을 다시 만든다)
	int32 ClubView = 0; // 내 팀: 0 필드(타순), 1 로테이션(투수)
	int32 ClubEdit = -1; // 내 팀에서 바꾸는 자리: 0~8 타순, 9~13 후보, 14~18 선발, 19~26 불펜
	int32 ClubPickTeam = 0; // 시작하기
	int32 ClubPickColor = 0;
	int32 ClubPickStadium = 0;
	FString ClubName;
	FString ClubAbbr; // 약자 (비면 팀 이름에서)
	int32 ClubBackTo = 3;  // 팩 열기·보상 뒤집기를 다 본 뒤 돌아갈 곳 (3 상점, 8 프로그램, 9 컬렉션, 11 교환소)
	int32 ClubProgTab = 0; // 프로그램: 0 XP 보상 길, 1 시리즈, 2 구단
	int32 ClubColTab = 0;  // 컬렉션: 0 라이브, 1 원년 1982, 2 새 유니폼
	FString ClubColOpen;   // 연 컬렉션 (비면 목록)
	FString ClubRegAsk;    // 컬렉션 등록 확인 중: 카드 id, 모두 등록이면 "all"
	FString ClubColHot;    // 목록에서 보고 있는 컬렉션 (X 받기)
	int32 ClubColPage = 0;
	TWeakPtr<SScrollBox> ClubColScroll; // 연 컬렉션 카드 칸 (패드로 내리기) // 연 컬렉션의 카드 페이지
	int32 ClubMarketTab = 0; // 시장: 0 둘러보기, 1 내 카드 팔기, 2 내 주문·거래
	int32 ClubMarketTier = 0;
	int32 ClubMarketPos = 0;
	int32 ClubMarketTeam = 0;
	FString ClubMarketCard;  // 시세를 보고 있는 카드
	int32 ClubMarketAsk = 0;    // 시장 확인 창: 0 없음, 1 즉시 구매, 2 즉시 판매
	int32 ClubMarketAskAt = -1; // 확인 중인 카드 (ClubAll 번호)
	void ClubMarketDeal();      // 확인 창에서 구매·판매를 실제로
	int32 ClubOrderSide = 0; // 주문 걸기: 0 아님, 1 사려는, 2 팔려는
	int64 ClubOrderPrice = 0;
	int32 ClubExTab = 0;     // 교환소: 고른 교환 (0 베이스 → 노말 … 마지막 교환 카드)
	int32 ClubShopTab = 0;   // 상점: 0 팩 사기, 1 내 팩 보관함
	int32 ClubHomeTab = 0;   // 홈: 0 추천, 1 리그, 2 도전 길, 3 빠른 도전, 4 이벤트
	int32 ClubGameTab = 0;   // 경기: 0 전체, 2 도전 길, 3 빠른 도전, 4 이벤트 (1 리그는 리그 화면)
	TSharedPtr<SWidget> ClubTop; // Full 이 맨 위에 까는 클럽 띠 (한 번 쓰고 비운다)
	FString ClubFoot;            // 아래 안내 오른쪽 글
	FString ClubBackdrop;        // 클럽 배경 (내 홈 구장 항공 화면)
	bool bClubFlat = false;      // 배경 사진을 고르게 흐리게 (목록이 넓은 화면)
	FLinearColor ClubSolid = FLinearColor::Transparent; // 클럽 배경을 사진 대신 이 단색으로 (불투명하면). 단추 안내도 어두운 바탕용
	TMap<FString, int32> ClubBasket; // 교환소에 담은 카드와 장수
	bool bClubExSure = false;        // 교환 확인을 한 번 받았다
	int32 ClubKind = 0;  // 경기: 0 빠른 도전, 1 도전 길, 2 리그, 3 이벤트, 4 컨퀘스트 본거지, 5 쇼다운
	int32 ClubCqFrom = -1; // 컨퀘스트: 고른 내 칸 (공격·이동 출발)
	bool bClubCqGoals = false; // 컨퀘스트: 목표·규칙 창을 열었다 (X)
	FString ClubEventId; // 이벤트 id (ClubPath 에 구단 대항전 구단)
	kbu::cards::Lineup ClubEventLineup; // 이벤트 경기에 나가는 조건 편성
	double ClubEventScore = 0.0;
	int32 ClubLeagueLen = 0; // 리그 만들기: 0 7경기, 1 18경기
	int32 ClubLeagueInn = 1; // 0 3이닝, 1 9이닝
	bool bClubLeagueQuit = false; // 리그 그만두기 확인을 한 번 받았다
	bool bClubSdQuit = false;     // 쇼다운 판 그만두기 확인을 한 번 받았다
	bool bClubSdLine = false;     // 쇼다운 관문 화면에서 큰 판 대신 이번 판 타선을 보여 준다
	FString ClubPath;    // 도전 길 구단 (org)
	int32 ClubStage = 1;
	FString ClubOppTeam; // 상대 덱의 구단
	TOptional<kbu::cards::Opponent> ClubOpp;
	struct FClubOutcome
	{
		bool bWon = false;
		bool bTie = false;
		bool bAuto = false;
		FString Level; // 직접 플레이 난이도 이름 (아니면 비움)
		bool bChallenge = false;
		bool bLeague = false;
		bool bLeagueEnd = false; // 이 경기로 리그가 끝났다
		int32 LeaguePlace = 0;
		kbu::cards::GameReward LeaguePrize;
		TArray<kbu::cards::MiniGot> LeagueMini; // 이 경기로 받은 미니시즌 미션 보상
		FString LeagueNote; // 리그 진행 한 줄
		bool bEvent = false;
		FString EventId;
		FString EventOrg;
		int32 EventWins = 0;
		int32 EventLosses = 0;
		int32 EventBest = 0;
		bool bEventOver = false; // 이 패배로 판이 끝났다
		TArray<kbu::cards::EventStep> EventGot; // 이번 승리로 받은 승리 단계 보상
		bool bShowdown = false;
		int32 SdStage = 0;  // 친 관문 (0부터)
		int32 SdNeed = 0;   // 목표 점수 (보스는 보너스를 뺀 값)
		int32 SdOuts = 0;
		bool bSdFinal = false;
		int32 SdWon = 0;    // 이 경기 뒤 이긴 관문 (비트, 판이 끝나도 남긴다)
		kbu::cards::GameReward SdClear; // 보스 승리 보상
		FString SdCard;     // 보스 첫 승리로 받은 카드
		bool bConquest = false;
		FString CqNote; // 컨퀘스트 결과 한 줄 (차지·잃은 팬·받은 목표)
		int32 Mine = 0;
		int32 Their = 0;
		int32 Innings = 0;
		int32 Stage = 0;
		FString Title;
		FString Opp;
		kbu::cards::GameReward Reward;
		TArray<TPair<FString, int32>> Gains; // 오른 프로그램 점수 (길 이름, 점수)
		int32 Filled = 0; // 이 경기로 하루가 가며 체결된 시장 주문 수
		bool bMineHome = true;
		bool bBox = false;       // 이닝별 점수를 다 안다
		TArray<int32> Line[2];   // 이닝별 득점 (0 원정, 1 홈)
		int32 Hits[2] = {0, 0};
		int32 Errs[2] = {0, 0};
		FString WinP, LoseP, SaveP; // 승·패·세 투수
	};
	TOptional<FClubOutcome> ClubOutcome;

	ETab Tab = ETab::Home;
	ETab BuiltTab = ETab::Home;
	ETab CameFrom = ETab::Home; // 선수 화면을 연 곳
	int32 HomeSide = 0;         // 홈 오른쪽: 경기와 순위, 큰 소식, 진행 기록
	bool bPad = false;          // 마지막 조작이 패드
	FString BuiltKey;
	TMap<FString, FPlace> Places;
	FVector2D LastMouse = FVector2D(-1.0e7, -1.0e7);
	int32 RosterFilter = 0;
	int32 RecordsKind = 0;
	int32 RecordsBoard = 0;   // 통산·시즌 최고: 타자, 투수
	bool bAllMilestones = false;
	int32 RoomYear = 0;       // 과거 기록실에서 보는 해 (0 = 운영 직전 해)
	int32 RoomSort = 0;
	bool bRoomArms = false;
	FString RoomTeam;         // 빈 값 = 전체
	FString RoomName;         // 찾는 이름. 있으면 연도 대신 찾은 선수
	int32 RoomPerson = -1;    // RealSeasons::people 번호
	int32 NewsScope = 0;      // 우리 구단, 주요 소식, 리그 전체
	int32 NewsTopic = 0;      // 0 전체, 1~ 종류
	int32 NewsCount = 60;     // 보여 주는 개수
	int32 TxnFilter = 0;
	int32 MarketKind = 0;
	int32 Partner = 0;              // 트레이드 상대 (1군 구단 목록의 번호)
	std::vector<kbu::PlayerId> Give; // 트레이드에 올린 선수
	std::vector<kbu::PlayerId> Get;
	kbu::PlayerId Target;            // 금액을 정하는 중인 선수
	int32 OfferYears = 2;
	int32 OfferStep = 2;
	bool bAskRelease = false;
	bool bHelp = false;
	bool bMatchMenu = false;
	int32 HonorYear = 0;
	int32 HonorKind = 0; // 시즌·시상, 올스타전, 국제대회, 명예의 전당
	int32 CupIndex = -1;
	int32 PageKind = 0;   // 선수 화면 오른쪽: 연도별, 상황별, 수비
	int32 ResultKind = 0; // 경기 결과: 기록지, 문자 중계
	uint64 CommentaryGame = 0; // 중계 목록 위치를 기억한 경기 (시드)
	int32 ScheduleTeam = -1; // 일정에서 보는 구단 (-1 = 우리)
	std::array<kbu::PlayerId, 2> Duel{}; // 비교하는 두 선수
	int32 DuelPick = -1;                 // 선수 찾기에서 고르는 중인 자리
	int32 StatYear = 0;   // 기록·순위에서 보는 해 (0 = 올해)
	int32 StatLeague = 0; // 0 1군, 1 퓨처스
	FString Wanted;       // 찾는 이름
	int32 WantTeam = 0;   // 0 전체, 1~ 구단, 그다음 무소속·은퇴
	int32 WantPos = 0;
	int32 WantSort = 0;
	TSharedPtr<class SEditableTextBox> WantBox;
	TSharedPtr<SBox> WantList;
	bool bAllAbsent = false;
	int32 AbsentLeft = 0;
	int32 AbsentRight = 0;
	FKbuPractice Plan;
	int32 PracticeTeam = 0;
	int32 PracticeRival = 1;
	FString Managing;        // 관리 칸을 펼친 저장 파일
	bool bAskDelete = false;
	TArray<FString> Clicks;
	int32 ClickWait = 0;
	FString ClickSaid;
	mutable TMap<FString, kbu::TeamId> NameTeams;
	TMap<FString, float> Scrolls;    // 화면을 새로 만들어도 목록 위치를 지킨다
	kbu::PlayerId Selected;
	std::array<kbu::PlayerId, 9> Order{};
	std::array<int32, 9> Positions{};
	std::array<kbu::PlayerId, 5> Rotation{};
	int32 EditSlot = -1; // 0~8 타순, 9~13 로테이션
	bool bLineupLoaded = false;

	// 안쪽 화면의 배치
	float Pane = 0.0f;  // 왼쪽 목록의 폭. 그 뒤에만 밝은 막을 깐다
	float Mist = 0.88f; // 전체에 까는 막의 진하기
	FString Art;        // 배경 그림. 빈 값이면 책상
	TSharedPtr<SBox> PeekBox; // 고른 줄을 자세히 보여 주는 자리
	TWeakPtr<SWidget> PeekOf;
	TWeakPtr<SWidget> PeekNext;
	float PeekWait = 0.0f;
	TMap<FString, FString> Peeked; // 화면마다 마지막으로 본 줄
	bool bJumped = false;          // 줄에서 옆의 단추로 건너온 상태
	FString SeenStatus;            // 화면을 옮길 때의 진행 상태. 바뀐 것만 아래에 보여 준다
	FString NoticeSaid; // 아래 줄에 잠깐 보여 준 결과와 그때
	double NoticeAt = 0.0;
	int32 SetKind = 0;
	int32 IntroPage = 0;
	float IntroTime = 0.0f;
	TWeakPtr<FKbuMatch> IntroOf;
	int32 CompareKind = 0;
	int32 LeaderKind = 0;
	int32 BoardStat = 0;
	int32 FreeKind = -1;
	int32 DraftKind = 0;
	int32 CalendarDay = 0;
	int32 TradeSide = -1; // 선수를 고르는 중인 쪽 (0 내줄, 1 받을)
	int32 TradeSlot = 0;
	int32 TradeStep = 0;  // 0 고르기, 1 보내기 전 확인, 2 이루어짐, 3 거절됨
	uint32 OfferId = 0;   // 보고 있는 받은 제안
	std::vector<kbu::PlayerId> DoneGive; // 방금 보낸 거래
	std::vector<kbu::PlayerId> DoneGet;
	FString TradeLine;    // 할 수 없는 까닭
	int32 PosFilter = 0;
	int32 FreeSort = 0;
	int32 ForeignAsia = 0;  // 외국인 시장: 0 미주권, 1 아시아권
	int32 ForeignSort = 0;  // 0 추정 능력, 1 나이, 2 요구 연봉
	int32 ForeignStep = 0;  // 제시 금액 단계
	bool bDark = false;   // 다음 Full 한 번: 어두운 바탕 (팩 열기)
	bool bAnew = false;   // 목록이 바뀌어 첫 줄부터 다시 고른다
	kbu::PlayerId Looked; // 옆에 자세히 보고 있는 선수
	TArray<TPair<EKbuPad, FString>> LeftMore; // 아래 안내에 더할 단추. Full 이 쓰고 비운다

	int32 ClutchPage = 0; // 승부처: 0 고르기, 1 불펜·대타, 2 기록, 3 일시 정지
	int32 ClutchSeen = 0;
	TWeakPtr<FKbuMatch> CaptionOf;
	std::size_t CaptionSeen = 0;
	FString CaptionBig;
	FString CaptionSub;
	int32 CaptionTeam = -1;
	double CaptionUntil = 0.0;
	double Clock = 0.0; // 화면이 그려진 만큼만 흐르는 시계. 느린 컴퓨터에서도 자막을 읽을 수 있다

	TSharedRef<SWidget> KeyLine(const FString& Line) const; // "[F] 전력 투구" 를 단추 그림과 글로
	FString KeyName(const FString& Key) const; // 패드를 쓰면 같은 자리의 패드 단추 이름
	TSharedPtr<class SConstraintCanvas> PitchBox; // 시안 4 그대로: 동그란 구종 단추를 정해진 자리에 띄운다
	TSharedPtr<class SVerticalBox> KeyBox;
	TArray<FString> ShownLines;
	TArray<FKbuPitchChip> ShownTypes;
	TSharedPtr<SScrollBox> OptionList;
	TSharedPtr<SVerticalBox> OptionBox;
	TArray<FString> ShownOptions;
	int32 ShownSelected = -1;
	FString LogText;
	std::size_t LogEvents = 0;
};
