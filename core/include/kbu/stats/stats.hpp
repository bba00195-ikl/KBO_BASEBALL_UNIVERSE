#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/events.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

// 시즌 기록·세이버메트릭스·WAR (15 §8).
// 경기 이벤트 + 박스스코어 → GameStats → SeasonStatBook(누적) → SeasonReport(파생 지표·WAR).
// 모든 집계는 이벤트에서 다시 만들 수 있다 (rebuild-stats).
namespace kbu::stats {

// ---------- 기본 집계 ----------

struct BattingStats
{
    int g = 0, gs = 0, pa = 0, ab = 0, r = 0, h = 0, d2 = 0, d3 = 0, hr = 0, rbi = 0;
    int bb = 0, ibb = 0, hbp = 0, so = 0, sf = 0, sh = 0, ci = 0, gidp = 0, roe = 0, fc = 0, sb = 0, cs = 0;
    int gwrbi = 0; // 결승타

    void Add(const match::BatterLine& l);
    void Add(const BattingStats& o);
    int Singles() const { return h - d2 - d3 - hr; }
    int TotalBases() const { return h + d2 + 2 * d3 + 3 * hr; }
    double Avg() const;
    double Obp() const;
    double Slg() const;
    double Ops() const { return Obp() + Slg(); }
    double Iso() const { return Slg() - Avg(); }
    double Babip() const;
};

struct PitchingStats
{
    int g = 0, gs = 0, w = 0, l = 0, sv = 0, hld = 0, bs = 0, cg = 0, sho = 0;
    int outs = 0, bf = 0, pitches = 0, strikes = 0, h = 0, r = 0, er = 0, bb = 0, ibb = 0, hbp = 0, so = 0, hr = 0;
    int wp = 0, bk = 0;

    void Add(const match::PitcherLine& l);
    void Add(const PitchingStats& o);
    double Ip() const { return outs / 3.0; }
    std::string IpText() const; // "123 1/3" 형식
    double Era() const;
    double Whip() const;
    double KPct() const;
    double BbPct() const;
};

struct FieldingStats
{
    std::array<int, domain::kPositionCount> games{};
    std::array<int, domain::kPositionCount> outs{}; // 수비 이닝(아웃 수)
    int po = 0, a = 0, e = 0;
    std::array<int, domain::kPositionCount> chances{};   // 위치별 책임 타구 수 (OAA 분모)
    std::array<double, domain::kPositionCount> oaa{};    // 위치별 실제 아웃 - 평균 야수 기대 아웃
    double TotalOaa() const;

    void Add(const FieldingStats& o);
    int TotalOuts() const;
    domain::Position MainPosition() const; // 수비 아웃이 가장 많은 위치 (없으면 DH)
};

// 상황별 기록 (06 §6.2). 타자는 '친 기록', 투수는 '맞은 기록'.
enum class Split : std::uint8_t
{
    Home,
    Away,
    VsLeft, // 상대 투수(타자 기록) 또는 상대 타자(투수 기록)가 좌
    VsRight,
    RunnersInScoringPosition,
    BasesEmpty,
    Inning1To3,
    Inning4To6,
    Inning7To9,
    InningExtra,
    MonthFirst, // MonthFirst + (월 - 3), 3~11월
    CountFirst = MonthFirst + 9, // CountFirst + 볼 × 3 + 스트라이크 (타석이 끝난 카운트)
    Count = CountFirst + 12,
};
constexpr std::size_t kSplitCount = static_cast<std::size_t>(Split::Count);
std::string SplitName(std::size_t index);

struct SplitLine
{
    int pa = 0, ab = 0, h = 0, d2 = 0, d3 = 0, hr = 0, bb = 0, hbp = 0, so = 0, sf = 0, rbi = 0;
    void Add(const SplitLine& o);
    double Avg() const;
    double Obp() const;
    double Slg() const;
};

// 타석 결과별 득점 가치 계산용 (RE24 → 선형 가중치)
constexpr int kBaseOutStates = 24; // 아웃(0~2) × 주자 8가지
constexpr int kPaResultCount = 15;

// 주루 추가 진루 기회 키: (안타 종류 1B/2B) × (출발 루 1·2) × (2아웃 여부)
constexpr int kAdvanceKeys = 8;

// 선수 한 명의 (시즌, 구단) 누적
struct PlayerLine
{
    PlayerId player;
    TeamId team;
    BattingStats bat;
    PitchingStats pit;
    FieldingStats fld;
    std::array<SplitLine, kSplitCount> batSplits{};
    std::array<SplitLine, kSplitCount> pitSplits{};
    std::array<int, kPaResultCount> paByResult{};  // 타자 타석 결과별 수 (선형 가중치 적용)
    std::array<int, kAdvanceKeys> advOpp{};         // 주자로서 추가 진루 기회
    std::array<int, kAdvanceKeys> advBases{};       // 기회에서 얻은 추가 진루(루) 합
    std::array<int, kAdvanceKeys> advOuts{};        // 기회에서 아웃된 횟수
    bool HasBatting() const { return bat.pa > 0 || bat.g > 0; }
    bool HasPitching() const { return pit.g > 0; }
};

// 리그 누적 (득점 기대값·선형 가중치·주루 기준·파크 팩터 재료)
struct LeagueAccum
{
    std::array<double, kBaseOutStates> reRuns{}; // 상태에서 이닝 끝까지 득점 합
    std::array<int, kBaseOutStates> reCount{};
    std::array<std::array<int, kBaseOutStates>, kPaResultCount> preState{};
    std::array<std::array<int, kBaseOutStates + 1>, kPaResultCount> postState{}; // 24 = 이닝 종료(3아웃)
    std::array<int, kPaResultCount> runsOnPlay{};
    std::array<int, kPaResultCount> count{};
    std::array<int, kAdvanceKeys> advOpp{};
    std::array<int, kAdvanceKeys> advBases{};
    std::array<int, kAdvanceKeys> advOuts{};
    int games = 0;
    int runs = 0;
    int outs = 0; // 수비 아웃 합 (양 팀)

    void Add(const LeagueAccum& o);
};

struct TeamSplit
{
    int g = 0, runsFor = 0, runsAgainst = 0;
};

struct TeamAccum
{
    TeamId team;
    TeamSplit home, away;
};

// 한 경기의 기록 (이벤트와 박스스코어에서 만든다)
struct GameStats
{
    std::vector<PlayerLine> players; // (선수, 구단)별
    LeagueAccum league;
    std::array<TeamAccum, 2> teams;
    int month = 0;
};

// 경기 이벤트 → 경기 기록. pack 은 선수 투타 방향 조회용.
GameStats BuildGameStats(const data::LoadedPack& pack, const std::vector<match::GameEvent>& events,
                         const match::BoxScore& box, int month);

// ---------- 시즌 누적 ----------

class SeasonStatBook
{
public:
    void AddGame(const GameStats& g);
    void Clear();

    const std::map<std::pair<std::uint32_t, std::uint32_t>, PlayerLine>& Lines() const { return lines; }
    const LeagueAccum& League() const { return league; }
    const std::map<std::uint32_t, TeamAccum>& Teams() const { return teams; }
    int Games() const { return league.games; }

    // 저장·불러오기용
    std::map<std::pair<std::uint32_t, std::uint32_t>, PlayerLine>& MutableLines() { return lines; }
    LeagueAccum& MutableLeague() { return league; }
    std::map<std::uint32_t, TeamAccum>& MutableTeams() { return teams; }

private:
    std::map<std::pair<std::uint32_t, std::uint32_t>, PlayerLine> lines; // (선수, 구단)
    LeagueAccum league;
    std::map<std::uint32_t, TeamAccum> teams;
};

// ---------- WAR 계수 (stats_params.json) ----------

struct StatsParams
{
    double replacementWinPct = 0.294;    // 대체 선수 팀 승률
    double positionPlayerWarShare = 0.57; // 대체 수준 승리 중 야수 몫
    double runsPerWinMult = 1.5;          // 승리당 득점 = 9 × 이닝당 득점 × mult + add
    double runsPerWinAdd = 3.0;
    double fieldingRunsPerOut = 0.8;      // OAA 1개의 득점 가치
    double extraBaseRuns = 0.2;           // 추가 진루 1루의 득점 가치
    double baserunningOutRuns = 0.5;      // 추가 진루 시도 중 아웃의 득점 손실
    double sbRuns = 0.2;                  // wSB: 도루 성공 가치
    double csRunsBase = 0.075;            // wSB: 도루 실패 = -(2 × 아웃당 득점 + 이 값)
    double fipHr = 13.0, fipBb = 3.0, fipK = 2.0;
    double parkRegression = 0.5;          // 파크 팩터 회귀 (0.5 = 절반)
    double qualifyPaPerTeamGame = 3.1;    // 규정 타석
    double qualifyIpPerTeamGame = 1.0;    // 규정 이닝
    // 포지션 보정 (득점 / 1,458이닝 = 4,374아웃 기준), 인덱스 = domain::PositionIndex (DH 포함)
    std::array<double, domain::kPositionCount> positionalRuns{};
};

// 팩의 stats_params.json 값 (없으면 기본값). 알 수 없는 키는 오류.
Result<StatsParams> LoadStatsParams(const data::LoadedPack& pack);

// ---------- 시즌 리포트 ----------

struct PlayerReport
{
    PlayerId player;
    std::vector<TeamId> teams; // 시즌 중 소속 (순서대로)
    BattingStats bat;
    PitchingStats pit;
    FieldingStats fld;
    std::array<SplitLine, kSplitCount> batSplits{};
    std::array<SplitLine, kSplitCount> pitSplits{};
    // 파생 지표
    double woba = 0.0, wrcPlus = 0.0, fip = 0.0;
    double battingRuns = 0.0, baserunningRuns = 0.0, fieldingRuns = 0.0, positionalRuns = 0.0;
    double leagueAdjRuns = 0.0, replacementRuns = 0.0;
    double pitchingRuns = 0.0; // FIP 기반 평균 대비 실점 억제
    double war = 0.0;          // 타자 WAR + 투수 WAR
    double batterWar = 0.0, pitcherWar = 0.0;
};

struct LeagueReport
{
    std::array<double, kBaseOutStates> runExpectancy{};
    std::array<double, kPaResultCount> linearWeights{}; // 평균 대비가 아닌 원값
    double wobaScale = 1.0;
    std::array<double, kPaResultCount> wobaWeights{};
    double lgWoba = 0.0, lgObp = 0.0, lgRunsPerPa = 0.0, lgEra = 0.0, fipConstant = 0.0, lgRa9 = 0.0;
    double runsPerWin = 10.0;
    double runsPerOut = 0.0;
    std::map<std::uint32_t, double> parkFactor; // 구단(홈) → 회귀 적용 파크 팩터
    int teamGames = 0;                          // 팀당 평균 경기 수 (규정 기준)
    int totalPa = 0;
    int totalOuts = 0;
};

struct SeasonReport
{
    LeagueReport league;
    std::vector<PlayerReport> players; // 선수 ID 순
    const PlayerReport* Find(PlayerId id) const;
};

SeasonReport BuildSeasonReport(const SeasonStatBook& book, const StatsParams& params);

// ---------- 리더보드 ----------

struct LeaderEntry
{
    PlayerId player;
    double value = 0.0;
};

// stat: avg obp slg ops hr rbi h sb r bb so war woba wrc+ | era w sv hld so_p ip whip fip war_p
// qualifiedOnly: 비율 지표는 규정 타석/이닝 적용
Result<std::vector<LeaderEntry>> Leaders(const SeasonReport& report, const StatsParams& params, std::string_view stat,
                                         std::size_t limit);

} // namespace kbu::stats
