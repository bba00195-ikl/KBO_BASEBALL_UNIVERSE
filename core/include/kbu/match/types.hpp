#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/domain/attributes.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

// 경기 상태 전이에 쓰는 공통 타입 (06 §4, 12 §4.7).
namespace kbu::match {

enum class Half : std::uint8_t
{
    Top,
    Bottom,
};

inline constexpr int kAway = 0;
inline constexpr int kHome = 1;
inline constexpr int kHomePlate = 4; // RunnerMove::to 에서 득점
inline constexpr int kBatter = 0;    // RunnerMove::from 에서 타자

// 투구 1개의 판정 (06 §2.1 7~8단계 결과). 인플레이는 PlayResult 로 따로 적용한다.
enum class PitchCall : std::uint8_t
{
    Ball,
    CalledStrike,
    SwingingStrike,
    Foul,
    FoulTip,  // 포수 포구 파울팁 = 스트라이크 (2스트라이크에서 삼진)
    FoulBunt, // 2스트라이크 파울 번트 = 삼진
    HitByPitch,
    InPlay,
};

enum class OutKind : std::uint8_t
{
    None,
    Strikeout,
    Force,
    Tag,
    Fly,         // 뜬공·라이너 포구
    InfieldFly,  // 인필드 플라이 선언
    Interference,
    Appeal,
};

// 공식 기록 분류 (06 §4.3). 확정은 RulesModule 의 기록 판정기가 한다.
enum class PaResult : std::uint8_t
{
    Single,
    Double,
    Triple,
    HomeRun,
    Walk,
    IntentionalWalk,
    HitByPitch,
    Strikeout,           // 낫아웃으로 출루해도 삼진
    Out,                 // 일반 아웃 (땅볼·뜬공 등)
    DoublePlay,          // 타자 타석에서 2아웃 이상
    SacrificeFly,
    SacrificeBunt,
    FieldersChoice,
    ReachedOnError,
    CatcherInterference,
};

inline constexpr bool IsHit(PaResult r)
{
    return r == PaResult::Single || r == PaResult::Double || r == PaResult::Triple || r == PaResult::HomeRun;
}

inline constexpr bool CountsAsAtBat(PaResult r)
{
    return !(r == PaResult::Walk || r == PaResult::IntentionalWalk || r == PaResult::HitByPitch ||
             r == PaResult::SacrificeFly || r == PaResult::SacrificeBunt || r == PaResult::CatcherInterference);
}

std::string_view PaResultCode(PaResult r);

// 주자 1명의 이동. 플레이에 등장하지 않는 주자는 그 자리에 머문다.
struct RunnerMove
{
    int from = kBatter; // 0 = 타자, 1~3 = 루
    int to = 1;         // 1~3 = 루, 4 = 득점. 아웃이면 아웃된 루
    bool out = false;
    OutKind outKind = OutKind::None;
    bool onError = false; // 실책으로 진루·세이프 (득점은 비자책)
    int timeMs = 0;       // 플레이 시작 후 도달·아웃 시각 (타임 플레이 판정, 06 §4.2.1)
};

enum class CreditKind : std::uint8_t
{
    Putout,
    Assist,
    Error,
};

struct FieldingCredit
{
    domain::Position position = domain::Position::Pitcher;
    CreditKind kind = CreditKind::Putout;
};

enum class PlayKind : std::uint8_t
{
    InPlay,
    DroppedThirdStrike,
    StolenBase,
    CaughtStealing,
    Pickoff,
    WildPitch,
    PassedBall,
    DefensiveIndifference,
    Balk,
    ForcedAdvance, // 볼넷·사구·고의4구·타격방해에 따른 밀어내기
};

enum class BattedBallType : std::uint8_t
{
    None,
    GroundBall,
    LineDrive,
    FlyBall,
    PopUp,
};

// 판정기(Statistical/Scripted)가 만든 플레이의 "사실". 기록 분류는 RulesModule 이 한다.
struct PlayResult
{
    PlayKind kind = PlayKind::InPlay;
    std::vector<RunnerMove> moves;
    int cleanHitBases = 0;         // 실책 없이 안타로 얻은 루 수 (0 = 안타 아님)
    bool batterReachedOnError = false;
    int errorPreventedOuts = 0;    // 실책이 없었다면 잡혔을 아웃 수 (자책점 재구성, 타자 출루 실책 외)
    bool bunt = false;
    BattedBallType battedBall = BattedBallType::None;
    bool infieldCatchable = false; // 내야수가 평범한 노력으로 잡을 수 있는 뜬공 (인필드 플라이 판정)
    std::vector<FieldingCredit> credits;
    // 수비 기여(OAA 방식, 15 §8): 처리 책임 야수와 '평균 능력 야수'의 아웃 기대 확률.
    // 홈런·펜스 직격처럼 수비 기회가 아닌 타구는 fieldable = false.
    bool fieldable = false;
    domain::Position responsibleFielder = domain::Position::Pitcher;
    double expectedOut = 0.0;
    domain::Position fieldedBy = domain::Position::CenterField; // 안타 타구를 처리한 야수 (연출 채널용, 판정·기록에 쓰지 않음)
};

enum class SubKind : std::uint8_t
{
    PinchHitter,
    PinchRunner,
    Defensive,
    Pitcher,
    PositionSwitch,
};

} // namespace kbu::match
