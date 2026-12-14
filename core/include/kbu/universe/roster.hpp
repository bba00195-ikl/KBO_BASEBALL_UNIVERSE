#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/universe/state.hpp"

#include <string>
#include <vector>

// 로스터 규정 검증기 (15 §9, 05 §2). 모든 거래는 실행 전에 검증한다 (S6).
// 규정 ID = RuleSet 키 (예: "roster.activeMax"). 상태 규정은 "status.*".
namespace kbu::universe {

enum class Outcome : std::uint8_t
{
    Pass,
    Fail,
    Warn,
};

struct ValidationResult
{
    Outcome outcome = Outcome::Pass;
    std::string ruleId;
    std::string message;
    bool assumed = false; // 가정 규정 (10 §14) 에 의한 판정

    bool Ok() const { return outcome != Outcome::Fail; }
    std::string Describe() const; // "[ruleId] 메시지 (가정 규정)"
};

// 날짜별 1군 엔트리 한도 (확대 엔트리·더블헤더 특별 엔트리 포함)
struct EntryLimits
{
    int active = 0;       // 등록 한도
    int gameEligible = 0; // 경기 출전 한도
};
EntryLimits ComputeEntryLimits(const rules::RosterRules& r, calendar::Date date, bool doubleheaderDay);

// 검증에 필요한 상태 묶음
struct RosterView
{
    const data::LoadedPack& pack;
    const UniverseState& state;
    const rules::RuleSet& rules; // 1군 RuleSet (그 시즌)
    calendar::Date date;
    bool doubleheaderDay = false; // 그 구단이 오늘 더블헤더
};

ValidationResult Validate(const Transaction& t, const RosterView& v);

// 조회 도우미
int RegisteredCount(const UniverseState& s, TeamId team);
int ContractedCount(const UniverseState& s, TeamId team, bool includeDrafted); // 소속 정원 대상 (육성·군 복무 제외)
bool IsInjured(const Person& p, calendar::Date d);
bool IsRegistrable(const Person& p); // 소속 선수로서 1군에 오를 수 있는 상태 (부상·육성·제한 제외 전)

// 무결성 검사용: 구단별 로스터 규정 위반 목록 (검증기와 같은 규칙)
std::vector<std::string> CheckRosterRules(const RosterView& v);

} // namespace kbu::universe
