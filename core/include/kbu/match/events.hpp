#pragma once

#include "kbu/match/types.hpp"

#include <array>
#include <cstdint>
#include <variant>
#include <vector>

// 경기 이벤트 (12 §5). 기록·중계·재생의 원본.
namespace kbu::match {

enum class EventType : std::uint8_t
{
    GameStart,
    LineupSet,
    InningStart,
    PitchThrown,
    PitchResult,
    BattedBall,
    RunnerAdvance,
    Out,
    Run,
    PlateAppearanceEnd,
    Substitution,
    StolenBaseAttempt,
    PickoffAttempt,
    PitchClockViolation,
    MoundVisit,
    Balk,
    FieldingCredit,
    InningEnd,
    GameEnd,
    Injury, // 경기 중 부상 (15 §2.2, 5단계 추가 — 끝에 둬서 기존 코드 값 유지)
};

std::string_view EventTypeName(EventType t);

// 모든 이벤트에 붙는 발생 직전(또는 직후, 이벤트별 명시) 상태 스냅샷.
struct EventSnapshot
{
    int inning = 1;
    Half half = Half::Top;
    int outs = 0;
    int balls = 0;
    int strikes = 0;
    std::array<PlayerId, 3> bases{};
    int scoreAway = 0;
    int scoreHome = 0;
    PlayerId batter;  // 현재 타자
    PlayerId pitcher; // 현재 수비 팀 투수
};

struct FieldingCreditData
{
    int team = kAway;
    PlayerId fielder;
    domain::Position position = domain::Position::Pitcher;
    CreditKind kind = CreditKind::Putout;
};

// 경기 중 부상 원인 (data::InjuryCause 와 같은 순서)
enum class InjuryCauseCode : std::uint8_t
{
    Pitching,
    HitByPitch,
    Fielding,
    Running,
};

struct InjuryData
{
    int team = kAway;
    PlayerId player;
    InjuryCauseCode cause = InjuryCauseCode::Running;
};

struct GameStartData
{
    TeamId away;
    TeamId home;
    StadiumId stadium;
    std::uint64_t seed = 0;
    double temperatureC = 0.0;
    double windSpeedMps = 0.0;
    double windDirDeg = 0.0; // 바람이 불어가는 방향, 0 = 홈→중견수
};

struct LineupData
{
    int team = kAway;
    std::array<PlayerId, 9> order{};
    std::array<domain::Position, 9> positions{};
    PlayerId pitcher;
};

struct PitchThrownData
{
    PlayerId pitcher;
    PlayerId batter;
    std::uint16_t pitchType = 0;
    double targetX = 0.0;
    double targetZ = 0.0;
    double plateX = 0.0;
    double plateZ = 0.0;
    double speedKmh = 0.0;
    bool mistake = false;
};

struct PitchResultData
{
    PitchCall call = PitchCall::Ball;
    bool absJudged = false;
    double zoneTopCm = 0.0;
    double zoneBottomCm = 0.0;
};

struct BattedBallData
{
    BattedBallType type = BattedBallType::None;
    double exitVeloKmh = 0.0;
    double launchAngleDeg = 0.0;
    double sprayDeg = 0.0; // 0 = 중견수, + = 우익수 쪽
    double landingX = 0.0;
    double landingY = 0.0;
    double hangTimeSec = 0.0;
    // 수비 판정 결과에서 채움 (PlayResult 의 같은 이름 필드, OAA 계산용)
    bool fieldable = false;
    domain::Position responsibleFielder = domain::Position::Pitcher;
    double expectedOut = 0.0;
};

struct RunnerAdvanceData
{
    PlayerId runner;
    int from = 0;
    int to = 0;
    bool onError = false;
    PlayKind cause = PlayKind::InPlay;
};

struct OutData
{
    PlayerId player;
    int base = 0;
    OutKind kind = OutKind::None;
};

struct RunData
{
    PlayerId runner;
    PlayerId responsiblePitcher;
    PlayerId batter; // 타점 대상 타자 (타점 없으면 무효 ID)
    bool rbi = false;
    bool earned = false;
};

struct PlateAppearanceEndData
{
    PlayerId batter;
    PlayerId pitcher;
    PaResult result = PaResult::Out;
    int rbi = 0;
    int pitches = 0;
    BattedBallType battedBall = BattedBallType::None;
    bool groundIntoDoublePlay = false;
};

struct SubstitutionData
{
    int team = kAway;
    SubKind kind = SubKind::Defensive;
    PlayerId out;
    PlayerId in;
    int battingSlot = -1; // -1 = 타순 밖 (DH 경기의 투수)
    domain::Position position = domain::Position::Pitcher;
};

struct StolenBaseData
{
    PlayerId runner;
    int toBase = 2;
    bool success = false;
};

struct PickoffData
{
    PlayerId pitcher;
    int base = 1;
    bool out = false;
};

struct ClockViolationData
{
    bool byPitcher = true;
    PitchCall penalty = PitchCall::Ball;
};

struct MoundVisitData
{
    int team = kAway;
    PlayerId pitcher;
    int visitNumber = 1;
};

struct PitcherDecisions
{
    PlayerId win;
    PlayerId loss;
    PlayerId save;
    std::vector<PlayerId> holds;
    std::vector<PlayerId> blownSaves;
};

struct GameEndData
{
    int scoreAway = 0;
    int scoreHome = 0;
    int innings = 0;
    bool tie = false;
    bool called = false;
    PitcherDecisions decisions;
};

struct NoData
{
};

using EventPayload = std::variant<NoData, GameStartData, LineupData, PitchThrownData, PitchResultData, BattedBallData,
                                  RunnerAdvanceData, OutData, RunData, PlateAppearanceEndData, SubstitutionData,
                                  StolenBaseData, PickoffData, ClockViolationData, MoundVisitData, GameEndData,
                                  FieldingCreditData, InjuryData>;

struct GameEvent
{
    std::uint32_t seq = 0;
    EventType type = EventType::GameStart;
    EventSnapshot snap;
    EventPayload data;
};

// 이벤트의 모든 실수를 0.001 단위로 맞춘다 (기록 정밀도 = JSONL 소수 3자리 = 바이너리 코덱 ×1000).
// 경기 엔진이 이벤트를 내보낼 때 적용하므로 저장 → 복원한 이벤트의 해시가 원본과 같다.
void QuantizeEvent(GameEvent& e);

class IEventSink
{
public:
    virtual ~IEventSink() = default;
    virtual void OnEvent(const GameEvent& event) = 0;
};

// 이벤트를 메모리에 모으는 기본 구현 (테스트·후처리용).
class EventLog : public IEventSink
{
public:
    void OnEvent(const GameEvent& event) override { events.push_back(event); }
    std::vector<GameEvent> events;
};

// 여러 구독자에게 같은 이벤트를 전달
class MultiSink : public IEventSink
{
public:
    void Add(IEventSink* sink)
    {
        if (sink != nullptr) {
            sinks.push_back(sink);
        }
    }
    void OnEvent(const GameEvent& event) override
    {
        for (IEventSink* s : sinks) {
            s->OnEvent(event);
        }
    }

private:
    std::vector<IEventSink*> sinks;
};

} // namespace kbu::match
