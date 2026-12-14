#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/model_params.hpp"
#include "kbu/rules/ruleset.hpp"

#include <array>
#include <string>
#include <vector>

// 능력치 반응성·극단값 검증 (06 §9.2, 작업 4-12).
// 모든 선수 능력치를 50으로 맞춘 리그에서 시험 팀(0번) 한 능력치만 바꿔 가며
// 같은 시드 묶음(공통 난수)으로 경기를 돌려 지표의 단조성을 본다.
namespace kbu::season {

inline constexpr std::array<int, 5> kResponseLevels = {20, 35, 50, 65, 80};

struct ResponseRow
{
    std::string attribute; // 바꾼 능력치
    std::string metric;    // 관찰 지표
    int direction = 1;     // +1 = 증가해야 함, -1 = 감소해야 함
    std::array<double, kResponseLevels.size()> values{};
    bool monotonic = false;
};

struct ExtremeRow
{
    std::string label;
    double avg = 0.0;
    double ops = 0.0;
    double lo = 0.0; // 타율 허용 범위
    double hi = 0.0;
    bool within = false;
};

struct ResponseReport
{
    std::vector<ResponseRow> rows;
    std::vector<ExtremeRow> extremes;
    int gamesPerLevel = 0;
    bool AllPass() const;
    std::string Render() const;
};

ResponseReport RunResponsiveness(const data::LoadedPack& pack, const rules::RuleSet& rs,
                                 const match::ModelParams& params, int gamesPerLevel, std::uint64_t seed,
                                 int threads = 0);

} // namespace kbu::season
