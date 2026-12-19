#pragma once

#include "kbu/base/result.hpp"
#include "kbu/calendar/date.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/model_params.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/random/rng.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/stats/stats.hpp"
#include "kbu/universe/career_params.hpp"
#include "kbu/universe/economy.hpp"
#include "kbu/universe/league_params.hpp"
#include "kbu/universe/roster.hpp"
#include "kbu/universe/state.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

// 유니버스: 메모리의 세계 상태가 권위 원본이고 SQLite 는 저장소다 (15 §3 S1, §5, §6).
// 모든 무작위 결정은 (유니버스 시드, 용도, 날짜, 대상)에서 유도한 난수로 한다 (S4) —
// 저장 → 불러오기 → 이어서 진행한 결과가 끊지 않고 진행한 결과와 같다.
// 선수 능력치: pack.players 는 "오늘 경기용 실효값", Person 은 기본값·잠재 상한·상태를 가진다.
namespace kbu::universe {

struct AdvanceOptions
{
    int threads = 0; // 0 = 하드웨어 스레드 수
};

// 사용자 구단 경기를 화면에서 직접 진행 (18 M3). 진행 함수를 부른 스레드에서, 그날 다른 경기를 다 치른 뒤 호출된다.
class ILiveGame
{
public:
    virtual ~ILiveGame() = default;
    // 경기 시작 직전. nullptr 이면 자동 경기.
    virtual match::IHumanController* BeginLiveGame(const match::GameSetup& setup, const league::ScheduledGame& game) = 0;
    virtual match::IEventSink* LiveSink() = 0;
    virtual match::IPlayScriptSink* LiveScripts() { return nullptr; } // 연출 채널 (20 §3.4), 3D 화면만 쓴다
    // 경기 결과 전달. 반환할 때까지 유니버스는 다음 진행을 멈춘다 (화면이 경기를 다 보여 줄 때까지 기다릴 수 있다).
    virtual void EndLiveGame(const Result<match::GameSummary>& result) = 0;
};

class Universe
{
public:
    // 데이터 팩을 읽어 새 유니버스를 만든다. 날짜 = startYear 1월 1일, 첫 시즌 일정까지 생성.
    static Result<std::unique_ptr<Universe>> Create(const std::filesystem::path& packDir, std::uint64_t seed,
                                                    int startYear);
    // 저장소에서 읽은 상태로 만든다 (persist 모듈 사용). players 가 비어 있으면 팩에서 선수 상태를 만든다
    // (스키마 1 저장 파일 변환).
    static Result<std::unique_ptr<Universe>> FromState(const std::filesystem::path& packDir, UniverseState state,
                                                       std::vector<domain::Player> players);

    Status AdvanceDay(const AdvanceOptions& opt = {});
    Status AdvanceDays(int days, const AdvanceOptions& opt = {});
    Status AdvanceTo(calendar::Date date, const AdvanceOptions& opt = {});
    Status AdvanceToPhase(Phase phase, const AdvanceOptions& opt = {});
    Status AdvanceSeasons(int seasons, const AdvanceOptions& opt = {}); // 1군 시즌 n개가 끝날 때까지

    // 조회
    const UniverseState& State() const { return state; }
    UniverseState& MutableState() { return state; }
    const data::LoadedPack& Pack() const { return pack; }
    const std::filesystem::path& PackDir() const { return packDir; }
    const stats::StatsParams& StatsParams() const { return statsParams; }
    const CareerParams& Career() const { return career; }
    const EconomyParams& Economy() const { return econ; }
    const LeagueParamsAll& LeagueSettings() const { return leagueParams; }

    // ---- 경제 조회 (M3) ----
    const rules::RuleSet& TopRulesFor(int year) const; // 그 연도 1군 RuleSet (미래는 직전 규정 상속)
    Money MinSalary(int year) const;                // 그 해 최저 연봉 (물가 조정)
    Money Scaled(double amount, int year) const;    // 규정 기준 연도 이후 물가 조정
    Money CapUpper(int year) const;
    Money CapLower(int year) const;
    Money CapPayroll(TeamId team, int year) const;  // 샐러리캡 산정액
    Money Payroll(TeamId team, int year) const;     // 그 해 연봉 총액 (외국인 포함)
    int FaSeasons(PlayerId id) const;               // FA 인정 시즌 수 (등록일수 합산)
    int FaRequiredSeasons(PlayerId id) const;       // 이번 FA 에 필요한 시즌 수
    bool FaEligible(PlayerId id) const;
    FaGrade ComputeFaGrade(PlayerId id, int year) const;
    double ProjectedWar(PlayerId id, int year) const; // 다음 시즌 예상 WAR
    Money FairSalary(PlayerId id, int year) const;    // 보류 선수 고과 연봉
    Money FaAnnualValue(PlayerId id, int year) const; // FA 시장 연평균 가치
    double ScoutedOverall(TeamId team, PlayerId id, int year) const; // 구단 스카우팅 추정 OVR (Q13)
    double TradeValue(TeamId team, PlayerId id, int year) const;     // 트레이드 평가 가치
    // 외국인 시장 (docs/30): 무소속 외국인·아시아쿼터 후보, 요구 연봉(만 달러), 구단의 남은 상한(만 달러)
    std::vector<PlayerId> ForeignCandidates(bool asia) const;
    int ForeignAsk(PlayerId id) const;
    int ForeignResignAsk(PlayerId id) const;   // 재계약 요구액 (올해 연봉 +10%, 만 달러)
    int ForeignResignFloor(PlayerId id) const; // 재계약 협상에서 받아들이는 최저 금액
    int ForeignCapLeft(TeamId team, bool asia) const;
    bool ForeignMarketOpen(calendar::Date d) const; // 12/10 ~ 다음 해 8/15
    int ForeignChangesLeft(TeamId team, bool asia) const;
    bool ForeignSlotOpen(TeamId team, PlayerId id, std::string* why) const; // 이 구단에 이 후보 자리가 있는가
    bool ForeignInSeasonChange(calendar::Date today) const; // 시즌 중이라 교체 횟수를 쓰는가
    // 트레이드 상대 구단의 판단 (실행하지 않는다): 받는 가치가 내주는 가치(여유 포함) 이상이면 수락
    struct TradeOpinion
    {
        double gives = 0.0; // 상대가 내주는 가치 (여유 포함)
        double gets = 0.0;  // 상대가 받는 가치
        bool Accepts() const { return gets >= gives; }
    };
    Result<TradeOpinion> JudgeTrade(TeamId team, TeamId other, const std::vector<PlayerId>& give, const std::vector<PlayerId>& get) const;
    // 영입 화면용 조회: 상태도 난수도 바꾸지 않는다
    static int PositionGroup(const domain::Player& pl);           // 0 포수, 1 내야, 2 외야·지명, 3 선발, 4 불펜
    std::vector<int> TeamNeeds(TeamId team, std::size_t max) const; // 리그 평균보다 약한 포지션 그룹 (약한 차례)
    Money ExpectedPayroll(TeamId team, int year) const;           // 끝나는 계약을 고과 연봉으로 다시 맺는다고 본 연봉 총액
    struct FaView
    {
        std::vector<TeamId> suitors; // 이 선수를 영입할 만한 다른 구단 (필요·예산·정원)
        Money floor = 0;             // 선수가 받아들이는 최저 연평균 금액
        double rival = 0.0;          // 다른 구단이 낼 만한 제시의 크기 (연봉 × 연수, 원소속 할인 포함)
    };
    FaView FaOutlook(PlayerId id) const;
    // 신인 드래프트 (지명일 전 공개): 다음 지명일, 지명 전 지원자, 우리 스카우트의 평가 (지명 AI 와 같은 값)
    calendar::Date NextDraftDay() const;
    std::vector<PlayerId> DraftPool() const;
    // 10년에 한 번꼴인 특급 신인이 나오는 해인가. 10년 묶음마다 한 해, 간격 5~15년
    static bool GenerationalYear(std::uint64_t seed, int year);
    double DraftScout(TeamId team, PlayerId id, calendar::Date draftDay) const;
    TeamId PickOwner(int year, int round, TeamId original) const;
    const TeamFinance* Finance(TeamId team) const;
    const LeagueSeason* Season(int league) const;
    std::vector<league::StandingRow> Standings(int league) const;
    // 이번 시즌 정규시즌 기록 리포트 (지난 시즌은 archive 의 book 으로 직접)
    stats::SeasonReport RegularReport(int league = 0) const;
    Result<std::vector<match::GameEvent>> GameEvents(const GameRecord& g) const;
    const rules::RuleSet& TopRules() const; // 이번 시즌 1군 RuleSet
    const Person& GetPerson(PlayerId id) const { return state.people[id.value]; }
    int Age(PlayerId id, int year) const; // 그 해 나이 (연 나이)
    // 선수 가치 (로스터 AI·은퇴 판단용, 실제 능력치 기준)
    double PlayerValue(PlayerId id) const;
    // 종합 가치 (기본 능력치 기준). 오버롤 변환표의 입력.
    static double CompositeValue(const domain::Player& pl, const std::array<std::uint8_t, domain::kBatAttrCount>& bat,
                                 const std::array<std::uint8_t, domain::kPitAttrCount>& pit);
    // 오버롤 40~99 (15 §21)
    int Overall(PlayerId id) const;
    double OverallKey(PlayerId id) const;
    int OverallOf(double value) const;
    bool InOverallPopulation(PlayerId id) const; // 오버롤 분포 기준 모집단 (프로 구단 소속선수)
    std::vector<PlayerId> OrgPlayers(TeamId org) const; // 보유 선수 (복무·지명 대기 포함)

    // 이번 시즌 경기들의 이벤트로 기록을 다시 만든다 (불러오기·무결성 검사)
    Status RebuildCurrentStats(std::vector<stats::SeasonStatBook>& regular,
                               std::vector<stats::SeasonStatBook>& postseason) const;

    // 무결성 검사 (15 §13). 위반 목록.
    std::vector<std::string> CheckIntegrity(bool full) const;

    // 거래 관문 (S6): 검증 → 상태 변경 → 기록. 실패하면 상태 불변.
    ValidationResult ApplyTransaction(Transaction t);
    ValidationResult ValidateTransaction(const Transaction& t) const;

    // 마지막 진행 명령에서 생긴 일 (CLI 출력용)
    const std::vector<std::string>& Notices() const { return notices; }

    // 사용자 구단(경기 운영 = 사용자) 경기를 live 로 진행. nullptr = 모두 자동.
    void SetLiveGame(ILiveGame* live) { liveGame = live; }
    // 사용자 구단 다음 경기 (오늘 이후, 없으면 nullptr)
    const league::ScheduledGame* NextGameOf(TeamId team) const;

private:
    Universe() = default;
    Status Init(const std::filesystem::path& dir);
    const rules::RuleSet& RuleSetFor(const std::string& id);
    const rules::RuleSet& RuleSetFor(const std::string& id) const;
    const rules::RuleSet& DoubleheaderRuleSet(const std::string& id); // 더블헤더 이닝 적용본

    // ---- 시즌 진행 (universe.cpp) ----
    Status StartSeason(int year);
    Status PlayDay(calendar::Date today, const AdvanceOptions& opt);
    void CollectGames(LeagueSeason& ls, calendar::Date today, std::vector<std::size_t>& wave0,
                      std::vector<std::size_t>& wave1, std::vector<std::size_t>& wave2);
    // 우천 취소·노게임: 정규시즌은 재편성, 순위결정전·포스트시즌은 다음 날
    void Postpone(LeagueSeason& ls, std::size_t index, calendar::Date today, const char* why);
    Status PlayGames(const std::vector<std::pair<int, std::size_t>>& games, const AdvanceOptions& opt);
    void AfterGames(LeagueSeason& ls, const std::vector<std::size_t>& played, calendar::Date today);
    void AfterRegularDay(LeagueSeason& ls, calendar::Date today);
    void StartPostseason(LeagueSeason& ls, calendar::Date firstDay);
    void SchedulePostseasonGame(LeagueSeason& ls, std::size_t round, calendar::Date date);
    void FinishSeason(LeagueSeason& ls);
    std::vector<league::GameOutcome> Outcomes(int league, league::GameType type) const;
    void SyncPhase();

    // ---- 세계·선수 (world.cpp) ----
    void InitPeople(int year);
    void FillFielderPitching();
    void FillFielderPitching(domain::Player& pl) const;
    void BuildOverallCurve();
    Person MakePerson(std::size_t index, const data::InitialCareer& c, int year) const;
    void InitPotentials(Person& p, const domain::Player& pl, int year, std::uint64_t key) const;
    void ApplyEffective(PlayerId id);
    void ApplyEffectiveAll();
    void RebuildRosters(calendar::Date today);
    std::vector<PlayerId> Unavailable(TeamId team, calendar::Date date, int gameEligibleMax) const;
    void AfterGameUsage(const GameRecord& rec, const std::vector<match::GameEvent>& events);
    void AccrueServiceDays(calendar::Date today);
    void Record(Transaction t);
    void Mutate(const Transaction& t);
    RosterView View(calendar::Date date, TeamId team) const;
    bool DoubleheaderDay(TeamId team, calendar::Date date) const;
    PlayerId AddPlayer(domain::Player p, Person person); // 새 선수 (드래프트·생성)
    std::string MakeName(random::Rng& rng, domain::Origin origin) const;
    int FreeUniformNumber(TeamId org, bool pitcher, PlayerId self) const;
    random::Rng RngFor(std::string_view purpose, calendar::Date date, std::uint64_t id) const;

    // ---- 로스터 AI (roster_ai.cpp) ----
    void RosterAiDaily(calendar::Date today);
    void RosterAiTeam(TeamId team, calendar::Date today);
    bool TryRegister(TeamId team, PlayerId id, calendar::Date today, const std::string& note);
    void EndSpecialEntries(calendar::Date today);
    double RegistrationValue(PlayerId id) const;
    void IndependentTeamAi(calendar::Date today);

    // ---- 선수 생애 (career.cpp) ----
    void DailyCareer(calendar::Date today);
    void MonthlyGrowth(calendar::Date today);
    void MonthlyForm(calendar::Date today);
    bool IsYoungProspect(PlayerId id, int year) const; // 입단 3년차 이하 + OVR 60 이하 (성장 폭 확대)
    void AnnualGrowthAndAging(calendar::Date today);
    void GrowPlayer(PlayerId id, int year, double share, bool aging, random::Rng& rng);
    void NonGameInjuries(calendar::Date today);
    void InflictInjury(PlayerId id, TeamId team, data::InjuryCause cause, calendar::Date today, bool inGame,
                       random::Rng& rng);
    void ProcessInGameInjuries(const GameRecord& rec, const std::vector<match::GameEvent>& events);
    void Retirements(calendar::Date today);
    void HallOfFame(calendar::Date today);
    void AppendHistory(const SeasonArchive& a);
    double CoachTeaching(TeamId org, StaffRole role) const;
    double InjuryMultiplier(PlayerId id, calendar::Date today) const;
    match::InjuryRates GameInjuryRates(const match::GameSetup& setup, calendar::Date date) const;

    // ---- 스태프 (staff.cpp) ----
    void InitStaff(int year);
    void StaffOffseason(calendar::Date today);
    void ApplyManagers();
    Staff MakeStaff(random::Rng& rng, StaffRole role, int year) const;

    // ---- 드래프트 (draft.cpp) ----
    void ShiftProspect(PlayerId id, int by); // 신인의 현재 능력치를 고르게 올리거나 내린다 (잠재력은 그대로 이상)
    void OpenDraftClass(calendar::Date draftDay); // 지원자 생성 (지명일 기준 난수라 공개 시점과 무관하게 같은 선수)
    void RunDraft(calendar::Date today);
    void RunSecondDraft(calendar::Date today);
    void SettleDraftDuties(calendar::Date today);
    void JoinDraftees(calendar::Date today);
    void ReserveList(calendar::Date today);
    // 소속선수(정원 대상)를 target 명 이하로: 1군 미등록·가치 낮은 선수부터 방출. 방출 인원 반환
    int TrimContracted(TeamId team, calendar::Date today, int target, const char* note);
    std::vector<TeamId> DraftOrder(int year) const;
    domain::Player GenerateProspect(random::Rng& rng, int year, domain::EntryPath path, double quality,
                                    bool pitcher, Person& person) const;

    // ---- 경제 (economy.cpp) ----
    void InitEconomy(int year);
    void InitialContract(PlayerId id, int year);
    void SetContract(PlayerId id, Contract c);
    void RookieContract(PlayerId id, TeamId team, int year, int round, bool developmental, calendar::Date today);
    void Book(TeamId team, LedgerCat cat, Money amount);
    void EconomyDaily(calendar::Date today);
    void NewYearFinance(int year);
    void PayMonthly(calendar::Date today);
    void GameFinance(GameRecord& rec);
    void SeasonEndEconomy(int year);
    void UpdateBudget(TeamId team, int year);
    void SalaryNegotiationStart(calendar::Date today);
    void SalaryNegotiationDay(calendar::Date today);
    void ContractExtensions(calendar::Date today);
    // ---- FA·트레이드·외국인·해외 (market.cpp) ----
    void FaOpen(calendar::Date today);
    void FaMarketDay(calendar::Date today);
    void FaClose(calendar::Date today);
    void FaSigned(PlayerId id, TeamId team, Contract c, calendar::Date today);
    void FaCompensate(PlayerId id, TeamId newTeam, TeamId oldTeam, calendar::Date today);
    void TradeDay(calendar::Date today, bool offseason);
    bool TryTrade(TeamId buyer, calendar::Date today, random::Rng& rng);
    void ForeignOffseason(calendar::Date today);
    void ForeignFill(calendar::Date today);
    void ForeignInSeason(calendar::Date today);
    bool SignForeign(TeamId team, bool pitcher, bool asia, calendar::Date today, bool injuryReplacement);
    // 외국인 시장 (docs/30)
    PlayerId GenerateForeignPlayer(random::Rng& rng, bool pitcher, bool asia, int season); // 가상 후보 (무소속)
    bool SignForeignPlayer(TeamId team, PlayerId id, int usd, calendar::Date today, bool injuryReplacement, const char* how);
    void ResignForeign(TeamId team, PlayerId id, calendar::Date today, int usd = 0); // usd 0 = 요구액
    void ReleaseForeign(TeamId team, PlayerId id, calendar::Date today, const char* note);
    bool ForeignResignRule(PlayerId id, int year) const; // 지금 규칙(AI)으로 재계약하는가
    void ForeignPoolRefresh(calendar::Date today);
    void ForeignMarketDay(calendar::Date today);
    void ForeignEmptySlotWarning();
    void OverseasDeparture(calendar::Date today);
    void OverseasSeason(int year);
    void OverseasReturns(calendar::Date today);
    void UpdateGmStyles(int year);

    // ---- 에디터·사용자 구단 (user.cpp, 15 §12.4) ----
public:
    Status ApplyEdit(const std::string& target, const std::string& idKey, const std::string& field, const std::string& value);
    Result<int> ApplyEditFile(const std::filesystem::path& file);
    Result<std::string> UserCommandRun(TeamId team, const std::string& cmd, const std::vector<std::string>& args);
    Result<std::uint32_t> ResolvePlayer(const std::string& key) const;
    Result<std::uint32_t> ResolveTeam(const std::string& key) const;
    const UserControl* User(TeamId t) const;
    void RunTournamentForTest(const TournamentDef& d, calendar::Date today) { RunTournament(d, today); }
    bool AiHandles(TeamId t, int area) const; // area 0 로스터, 1 계약, 2 드래프트, 3 경기
    int LeagueOf(TeamId t) const;             // 현재 소속 리그 (없으면 -1)
    int LeagueIndex(std::string_view sourceId) const;
    const domain::PostseasonFormat& PostseasonFor(const LeagueSeason& ls) const;

private:
    UserControl* User(TeamId t);
    void RecordUserCommand(TeamId t, PlayerId p, const std::string& note);
    Result<std::string> ProposeTrade(TeamId team, TeamId other, const std::vector<PlayerId>& give, const std::vector<PlayerId>& get);
    Status ExecuteTrade(TeamId a, TeamId b, const std::vector<PlayerId>& giveA, const std::vector<PlayerId>& giveB, calendar::Date today);
    Result<std::string> ResolveDecision(PendingDecision& d);
    void DecisionsDaily(calendar::Date today);
    void AddDecision(PendingDecision d);
    Status ApplyPackEdit(EditRecord& e);
    Status ReplayPackEdits();
    Status RebuildRuleSets();
    void InitMembership();
    void MoveTeamLeague(TeamId team, int to, calendar::Date when, const std::string& reason);
    const SeasonArchive* Archive(int year, int league) const;
    void ApplyPromotion(int year);
    double BroadcastWeight(TeamId t) const;

    // ---- 시상·올스타·국제대회 (awards.cpp, events_special.cpp) ----
    void GiveAward(AwardRecord a);
    void SeasonAwards(const LeagueSeason& ls);
    std::array<std::vector<TeamId>, 2> AllStarGroups() const;
    std::vector<PlayerId> SelectAllStars(const std::vector<TeamId>& teams, const stats::SeasonReport& rep,
                                         random::Rng& rng) const;
    void RunAllStar(calendar::Date today);
    void HomeRunDerby(calendar::Date today);
    void TournamentDay(calendar::Date today);
    void RunTournament(const TournamentDef& d, calendar::Date today);

    // ---- 군 복무 (military.cpp) ----
    void MilitaryEvents(calendar::Date today);
    void SangmuTopUp(calendar::Date today);

    std::filesystem::path packDir;
    data::LoadedPack pack;
    match::ModelParams params;
    std::unique_ptr<match::StatisticalModel> model;
    stats::StatsParams statsParams;
    CareerParams career;
    EconomyParams econ;
    LeagueParamsAll leagueParams;
    std::map<std::string, rules::RuleSet> ruleSets;
    UniverseState state;
    std::vector<std::string> notices;
    ILiveGame* liveGame = nullptr;
};

std::string_view AwardTypeKo(AwardType t);
std::string_view TitleKo(std::string_view key);

} // namespace kbu::universe
