#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"

#include <functional>
#include <string>
#include <vector>

// 간이 시즌 (12 §4.10): 4단계 검증·보정용. 정식 시즌·리그 운영은 5단계.
namespace kbu::season {

// 리그 전체 타격·투구 합계 (보정 목표 비교용)
struct LeagueTotals
{
    long long games = 0, runs = 0, pa = 0, ab = 0, h = 0, d2 = 0, d3 = 0, hr = 0, bb = 0, ibb = 0, hbp = 0, so = 0,
              sf = 0, sh = 0, sb = 0, cs = 0, gidp = 0, errors = 0, pitches = 0, ties = 0, extraInnings = 0, er = 0,
              outs = 0;
    double minutes = 0.0;

    void Add(const match::BoxScore& box, const match::GameSummary& sum);
    std::string Describe() const; // 한국어 요약 한 덩어리
};

struct TeamRecord
{
    TeamId team;
    int wins = 0, losses = 0, ties = 0, runsFor = 0, runsAgainst = 0;
    double WinPct() const { return wins + losses == 0 ? 0.0 : static_cast<double>(wins) / (wins + losses); }
};

struct ScheduledGame
{
    int day = 0;
    TeamId away;
    TeamId home;
};

// 원형(circle) 방식 라운드로빈. 팀 수가 홀수면 매 라운드 1팀 휴식.
std::vector<ScheduledGame> MakeSchedule(const std::vector<TeamId>& teams, int gamesPerTeam);

struct SeasonConfig
{
    std::uint64_t seed = 1;
    int gamesPerTeam = 144;
    int threads = 0;          // 0 = 하드웨어 스레드 수
    bool checkConsistency = true;
    bool hashEvents = true;   // 경기별 이벤트 해시 (결정론 검증)
    int month = 6;
};

struct SeasonResult
{
    std::vector<TeamRecord> standings; // 승률 순
    LeagueTotals totals;
    std::uint64_t hash = 0;            // 경기 해시를 순서대로 결합
    std::vector<std::string> problems; // 정합성 위반 ("경기 n: ...")
    int gamesPlayed = 0;
};

class SeasonRunner
{
public:
    SeasonRunner(const data::LoadedPack& pack, const rules::RuleSet& rs, const match::ModelParams& params);

    Result<SeasonResult> Run(const SeasonConfig& config) const;

    // 단일 경기 (이벤트 수집)
    Result<match::GameSummary> PlayOne(const match::GameSetup& setup, match::IEventSink* sink) const;

private:
    const data::LoadedPack& pack;
    const rules::RuleSet& rs;
    match::ModelParams params;
    match::StatisticalModel model;
    match::MatchEngine engine;
};

std::uint64_t CombineHash(std::uint64_t h, std::uint64_t v);

} // namespace kbu::season
