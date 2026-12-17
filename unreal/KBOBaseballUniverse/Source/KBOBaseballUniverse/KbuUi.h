#pragma once

#include "Widgets/SCompoundWidget.h"

#include "KbuSession.h"

class SBox;
class SVerticalBox;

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

private:
	struct FColumn
	{
		FString Name;
		float Width = 80.0f;
	};
	struct FRow
	{
		TArray<FString> Cells;
		TFunction<void()> Click; // 줄을 누르면
		FString Button;          // 끝에 붙는 단추
		TFunction<void()> Run;
		TOptional<FLinearColor> Color;
		bool bMark = false; // 우리 구단 줄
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
	};

	TSharedRef<SWidget> Build();
	TSharedRef<SWidget> Title();
	TSharedRef<SWidget> NewFranchise();
	TSharedRef<SWidget> Friendly();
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
	TSharedRef<SWidget> NewsLine(const kbu::universe::NewsItem& N, bool bFull);
	TSharedRef<SWidget> PlayerPage();
	TSharedRef<SWidget> Transactions();
	TSharedRef<SWidget> Market(); // 트레이드·FA·연봉·드래프트
	TSharedRef<SWidget> TradeDesk();
	TSharedRef<SWidget> FreeAgents();
	TSharedRef<SWidget> Salaries();
	TSharedRef<SWidget> DraftRoom();
	TSharedRef<SWidget> Game();
	TSharedRef<SWidget> GameResult();
	TSharedRef<SWidget> ClipBar(); // 다시보기 중
	FString PitchText() const;     // 마지막 공의 구종·구속·판정
	FString PlayerLine(bool bPitcher) const; // 지금 투수·타자의 오늘 기록과 시즌 기록
	TSharedRef<SWidget> Settings();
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

	TSharedRef<SWidget> Table(const TArray<FColumn>& Columns, const TArray<FRow>& Rows, float ScrollToRow = -1.0f, const FString& Key = FString());
	TSharedRef<SWidget> Teams(int32 Chosen, TFunction<void(int32)> Pick);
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
	const FSlateBrush* Logo(kbu::TeamId T, bool bBig = false) const; // 구단 로고 (퓨처스는 1군 구단의 것). 없으면 nullptr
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

	ETab Tab = ETab::Home;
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
	int32 EditSlot = 0; // 0~8 타순, 9~13 로테이션
	bool bLineupLoaded = false;

	TSharedPtr<SVerticalBox> OptionBox;
	TArray<FString> ShownOptions;
	int32 ShownSelected = -1;
	FString LogText;
	std::size_t LogEvents = 0;
};
