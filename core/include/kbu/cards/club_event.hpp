#pragma once

// 다이아몬드 클럽 이벤트 (docs/31 §7, 2026-12-23 사용자 승인):
// 조건에 맞는 카드로만 3이닝 경기. 기간 제한 없이 목록에서 고르고, 이길수록 상대가 세진다(더쇼처럼).
// 한 판(런)은 2패면 끝나 이긴 수가 0으로 돌아간다 (2026-12-23 사용자 결정). 한 판에서 1·3·5·8·12승에 처음 닿으면
// 그 승리 단계 보상을 받는다 (이벤트마다 한 번). 다 받은 뒤에도 계속 할 수 있다 (경기 보상만).
// 내 원래 편성은 건드리지 않고, 조건에 맞는 보유 카드로 점수가 가장 높게 자동 편성한다.

#include "kbu/cards/club_game.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace kbu::cards {

enum class EventRule : std::uint8_t
{
    Series,     // 한 시리즈 카드만 (value 없음, series 에 시리즈 id)
    MaxTier,    // 등급 value 이하만
    PitcherOvr, // 투수는 OVR value 이하만 (타자는 아무나)
    StartTeam,  // 시작한 구단 카드만
    PickTeam,   // 고른 한 구단 카드만
};

struct EventDef
{
    std::string id;     // live_only …
    std::string nameKo; // 라이브 한정
    std::string rule;   // 조건 한 줄 (화면)
    EventRule kind = EventRule::Series;
    int value = 0;
    std::string series;
};

inline constexpr int kEventGoal = 12;  // 마지막 승리 단계
inline constexpr int kEventLosses = 2; // 한 판에서 이만큼 지면 처음부터

const std::vector<EventDef>& Events();
const EventDef* FindEvent(std::string_view id);

// 그 이벤트에서 쓸 구단: 시작 구단(StartTeam) 또는 고른 구단(PickTeam). 나머지는 비움
std::string EventOrg(const EventDef& e, const Club& club, std::string_view picked);

// 카드가 조건에 맞는가 (org: EventOrg 의 값)
bool EventAllows(const EventDef& e, const Card& card, std::string_view org);

// 조건에 맞는 보유 카드로 만든 편성. ok 가 아니면 missing 에 모자란 것 ("타자 3장", "투수 2장")
struct EventLineup
{
    Lineup lineup;
    double score = 0.0;
    bool ok = false;
    std::vector<std::string> missing;
};
EventLineup MakeEventLineup(const Catalog& catalog, const Club& club, const EventDef& e, std::string_view org);

// 이번 판에서 이긴 수·진 수, 한 판 최고 승수 (Club::progress "ev:<id>", "ev:<id>:l", "ev:<id>:best")
int EventWins(const Club& club, const EventDef& e);
int EventLosses(const Club& club, const EventDef& e);
int EventBest(const Club& club, const EventDef& e);

// 상대 팀 점수: 내 이벤트 편성 점수 -6 에서 시작해 1승마다 +1, 12승부터는 +6 그대로
double EventTarget(double myScore, int wins);

// AI 상대: 같은 조건 안에서 target 에 맞춘 덱 (oppOrg 카드를 먼저 쓰고, 구단 이벤트면 그 구단 카드만).
// 조건으로 27장을 못 채우면 조건 없이 만든다. 같은 시드면 같은 덱
Opponent MakeEventOpponent(const Catalog& catalog, const EventDef& e, std::string_view oppOrg, double target, std::uint64_t seed);

// 승리 단계 보상
struct EventStep
{
    int wins = 0;
    GameReward reward;
};
const std::vector<EventStep>& EventSteps();

struct EventOutcome
{
    GameReward game;                 // 이 경기 보상 (이길수록 조금씩 커진다)
    std::vector<EventStep> reached;  // 이번 승리로 받은 승리 단계 보상 (이미 클럽에 넣었다)
    int wins = 0;                    // 이 경기 뒤 이번 판 이긴 수 (판이 끝났으면 끝난 판의 승수)
    int losses = 0;                  // 이 경기 뒤 이번 판 진 수 (판이 끝났으면 kEventLosses)
    bool runOver = false;            // 이 패배로 판이 끝나 다음 경기는 0승 0패부터
    int best = 0;                    // 한 판 최고 승수
};

// 끝난 이벤트 경기를 클럽에 반영한다 (FinishGame + 이긴 수 + 승리 단계 보상). 부르고 나서 저장
EventOutcome FinishEventGame(Club& club, const EventDef& e, bool won, bool autoResult, bool direct = false);

} // namespace kbu::cards
