#pragma once

#include "kbu/base/result.hpp"
#include "kbu/domain/appearance.hpp"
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
    int startYear = 0; // 0 = 지정 없음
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

// 선수의 시작 경력 상태 (players.json "career", 15 §15). 없으면 구단 로스터에서 유도한다.
enum class MilitaryStatus : std::uint8_t
{
    Pending,       // 미필
    ServingSangmu, // 상무 복무 중
    ServingActive, // 일반 복무 중
    Completed,     // 군필
    Exempt,        // 면제·특례
};

struct InitialCareer
{
    TeamId org;               // 보유 구단 (무소속이면 무효)
    bool developmental = false; // 육성선수
    MilitaryStatus military = MilitaryStatus::Pending;
    std::string enlistDate;    // YYYY-MM-DD (복무 중)
    std::string dischargeDate; // YYYY-MM-DD (복무 중)
    int serviceDays = 0;      // 누적 1군 등록일수
    int uniformNumber = 0;    // 0 = 미배정, 표시는 domain::UniformText
};

// 부상 정의 (injuries.json, 15 §10.3)
enum class InjuryCause : std::uint8_t
{
    Pitching,   // 투구 (과부하·피로)
    HitByPitch, // 사구
    Fielding,   // 수비 (다이빙·충돌)
    Running,    // 주루·슬라이딩
    NonGame,    // 경기 외 (훈련·일상)
};

struct InjuryDef
{
    std::string id;
    std::string nameKo;
    std::string bodyPart;
    InjuryCause cause = InjuryCause::NonGame;
    double weight = 1.0;        // 같은 원인 안의 상대 빈도
    int minDays = 1;            // 회복 일수 (로그 균등 분포)
    int maxDays = 1;
    double reinjuryRisk = 0.0;  // 복귀 후 같은 부위 재발 위험 배율 (복귀 후 60일)
    double permanentChance = 0.0; // 능력 상한 영구 감소 확률
    std::vector<std::string> permanentAttrs; // 영향 받는 능력치 키
    int permanentLoss = 0;      // 감소량
    bool pitcherOnly = false;
    bool fielderOnly = false;
};

// 이름·학교 생성 풀 (generators.json). 모두 가상.
struct GeneratorPools
{
    std::vector<std::string> surnames;
    std::vector<std::string> givenSyllables;
    std::vector<std::string> foreignGiven;
    std::vector<std::string> foreignFamily;
    std::vector<std::string> asiaGiven;
    std::vector<std::string> asiaFamily;
};

struct LoadedPack
{
    PackManifest manifest;
    std::vector<domain::PitchTypeDef> pitchTypes;
    std::vector<domain::Stadium> stadiums;
    std::vector<domain::Team> teams;
    std::vector<domain::Player> players;
    std::vector<InitialCareer> careers; // players 와 같은 순서
    std::vector<RuleSetDef> rulesets;
    std::vector<std::pair<std::string, double>> calibration; // 키 오름차순
    std::vector<domain::LeagueDef> leagues;                   // leagues.json (없으면 비어 있음 — 4단계 팩 호환)
    std::vector<std::pair<std::string, double>> statsParams;  // stats_params.json (기록·WAR 계수, 키 오름차순)
    std::vector<std::pair<std::string, double>> careerParams; // career_params.json (성장·노화·부상·은퇴 계수, 키 오름차순)
    std::vector<InjuryDef> injuries;                          // injuries.json
    std::vector<std::pair<std::string, double>> economyParams; // economy_params.json (연봉·FA·트레이드·재정 계수, 5단계 M3)
    GeneratorPools generators;                                // generators.json
    domain::AppearanceData appearance;                        // appearance.json (3D 외형, 판정에 쓰지 않음, 20 §3.3)
    // cards/ovr_curve.json (선택): 카드와 같은 OVR 기준선 (가치, OVR) 가치 오름차순. 있으면 시즌 OVR 도 이 표로 시작한다
    std::vector<std::pair<double, double>> ovrKnots;

    const domain::Player& GetPlayer(PlayerId id) const;
    const domain::Team& GetTeam(TeamId id) const;
    const domain::Stadium& GetStadium(StadiumId id) const;

    std::optional<PlayerId> FindPlayer(std::string_view sourceId) const;
    std::optional<TeamId> FindTeam(std::string_view sourceId) const;
    std::optional<std::uint16_t> FindPitchType(std::string_view key) const;
    const RuleSetDef* FindRuleSet(std::string_view id) const;
    std::optional<double> FindCalibration(std::string_view key) const;
    // 1군 구단 목록 (TeamLevel::First, 데이터 순서)
    std::vector<TeamId> TopTeams() const;
    // 키 오름차순 숫자 표 조회 (calibration·statsParams 등)
    static std::optional<double> FindNumber(const std::vector<std::pair<std::string, double>>& table,
                                            std::string_view key);

    // 조회 전용 색인 (순회 금지, 13 문서 R6).
    std::unordered_map<std::string, std::uint32_t> playerIndex;
    std::unordered_map<std::string, std::uint32_t> teamIndex;
    std::unordered_map<std::string, std::uint32_t> stadiumIndex;
};

// 데이터 팩 디렉터리를 읽고 필수 필드·범위·참조 무결성을 검사한다 (12 §4.4).
Result<LoadedPack> LoadPack(const std::filesystem::path& directory);

} // namespace kbu::data
