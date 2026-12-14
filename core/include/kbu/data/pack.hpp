#pragma once

#include "kbu/base/result.hpp"
#include "kbu/domain/entities.hpp"
#include "kbu/domain/league.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// 데이터 팩 (07 §2.1, 12 §6).
namespace kbu::data {

inline constexpr int kSupportedSchemaVersion = 1;

struct PackManifest
{
    std::string packId;
    std::string name;
    std::string version;
    int schemaVersion = 0;
    std::string license;
};

// RuleSet 항목 하나 (05 §1.1). 4단계에서는 모든 값을 숫자로 표현한다 (불리언은 0/1).
struct RuleValueDef
{
    std::string key;
    double value = 0.0;
    bool assumed = false; // 공식 원문 미확인 가정값 (10 문서)
    std::string source;
};

struct RuleSetDef
{
    std::string id;
    std::string extends; // 비어 있으면 최상위
    std::vector<RuleValueDef> values;
};

struct LoadedPack
{
    PackManifest manifest;
    std::vector<domain::PitchTypeDef> pitchTypes;
    std::vector<domain::Stadium> stadiums;
    std::vector<domain::Team> teams;
    std::vector<domain::Player> players;
    std::vector<RuleSetDef> rulesets;
    std::vector<std::pair<std::string, double>> calibration; // 키 오름차순
    std::vector<domain::LeagueDef> leagues;                   // leagues.json (없으면 비어 있음 — 4단계 팩 호환)
    std::vector<std::pair<std::string, double>> statsParams;  // stats_params.json (기록·WAR 계수, 키 오름차순)

    const domain::Player& GetPlayer(PlayerId id) const;
    const domain::Team& GetTeam(TeamId id) const;
    const domain::Stadium& GetStadium(StadiumId id) const;

    std::optional<PlayerId> FindPlayer(std::string_view sourceId) const;
    std::optional<TeamId> FindTeam(std::string_view sourceId) const;
    std::optional<std::uint16_t> FindPitchType(std::string_view key) const;
    const RuleSetDef* FindRuleSet(std::string_view id) const;
    std::optional<double> FindCalibration(std::string_view key) const;

    // 조회 전용 색인 (순회 금지, 13 문서 R6).
    std::unordered_map<std::string, std::uint32_t> playerIndex;
    std::unordered_map<std::string, std::uint32_t> teamIndex;
    std::unordered_map<std::string, std::uint32_t> stadiumIndex;
};

// 데이터 팩 디렉터리를 읽고 필수 필드·범위·참조 무결성을 검사한다 (12 §4.4).
Result<LoadedPack> LoadPack(const std::filesystem::path& directory);

} // namespace kbu::data
