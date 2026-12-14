#pragma once

#include "kbu/base/result.hpp"
#include "kbu/season/season_lite.hpp"

#include <filesystem>
#include <string>
#include <vector>

// 보정 목표 비교 (06 §9.1, 12 §7)
namespace kbu::season {

struct CalibrationTarget
{
    std::string key;
    double value = 0.0;
    double tol = 0.0;
    bool assumed = false;
};

struct CalibrationTargets
{
    std::string season;
    std::string source;
    std::vector<CalibrationTarget> metrics; // 파일 순서
};

Result<CalibrationTargets> LoadCalibrationTargets(const std::filesystem::path& path);

// 리그 합계 → 지표 값. 알 수 없는 키면 false.
bool MetricValue(const LeagueTotals& t, const std::string& key, double& out);

struct CalibrationRow
{
    CalibrationTarget target;
    double sim = 0.0;
    bool known = false;
    bool within = false;
};

std::vector<CalibrationRow> CompareToTargets(const LeagueTotals& t, const CalibrationTargets& targets);
std::string RenderCalibrationTable(const std::vector<CalibrationRow>& rows);

} // namespace kbu::season
