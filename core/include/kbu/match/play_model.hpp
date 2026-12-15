#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/events.hpp"
#include "kbu/match/game_state.hpp"
#include "kbu/match/model_params.hpp"
#include "kbu/random/rng.hpp"
#include "kbu/rules/abs.hpp"

#include <array>

// 판정기 인터페이스 (06 §2, 12 §4.7). 4단계 구현은 StatisticalModel.
// 6단계 직접 플레이·7단계 물리 판정기는 같은 인터페이스를 구현해 교체한다.
namespace kbu::match {

enum class PitchIntent : std::uint8_t
{
    Heart,
    Edge,
    Chase,
};

struct PitchDecision
{
    std::uint16_t arsenalIndex = 0;
    PitchIntent intent = PitchIntent::Edge;
    double targetX = 0.0;
    double targetZ = 0.0;
};

struct PitchOutcome
{
    std::uint16_t pitchType = 0;
    double plateX = 0.0;
    double plateZ = 0.0;
    double speedKmh = 0.0;
    bool mistake = false;
    double stuff = 0.0; // 투구 위력 (정규화, 0 = 평균)
    bool isFastball = false;
};

enum class ContactResult : std::uint8_t
{
    Miss,
    Foul,
    FoulTip,
    InPlay,
};

struct Weather
{
    double temperatureC = 20.0;
    double windSpeedMps = 0.0;
    double windDirDeg = 0.0;
};

// 직접 플레이 입력 → 판정기 보정 (18 §4). 자동 경기에서는 nullptr.
// neutral = true 면 보정 0 (AI 와 같은 판정 — 통로 동일성 시험용).
struct PitchInput
{
    bool human = false;
    bool neutral = false;
    double meterQuality = 0.75; // 투구 미터 품질 0~1
    bool fullEffort = false;    // 전력 투구
};

enum class SwingType : std::uint8_t
{
    Normal,
    Contact,
    Power,
};

struct SwingInput
{
    bool human = false;
    bool neutral = false;
    SwingType type = SwingType::Normal;
    double timingMs = 0.0;   // 음수 = 빠름
    bool hasCursor = false;  // 타격 커서 방식
    double cursorDxCm = 0.0; // 커서 - 공 (가로, 포수 시점 +x)
    double cursorDzCm = 0.0; // 커서 - 공 (세로, + = 커서가 위)
    int buntDir = 0;         // 번트 방향: -1 3루 쪽, 0 투수 앞, +1 1루 쪽 (포수 시점 왼쪽 = 3루 쪽)
};

// 수비 지시 (18 §3): 수비 대형. 자동 경기는 Normal (판정 그대로).
enum class DefenseAlignment : std::uint8_t
{
    Normal,
    InfieldIn,  // 내야 전진: 3루 주자 홈 승부, 땅볼 안타 증가
    DoublePlay, // 병살 대형: 병살 증가, 땅볼 안타 조금 증가
    NoDoubles,  // 외야 후진: 장타 감소, 짧은 안타 증가
};

// 주루 지시 (18 §3): 안타 때 추가 진루, 뜬공 때 태그업
enum class AdvanceKind : std::uint8_t
{
    ExtraBaseOnHit,
    TagUp,
};

struct AdvancePrompt
{
    const GameState* state = nullptr;
    PlayerId runner;
    int from = 1;
    int target = 3;
    AdvanceKind kind = AdvanceKind::ExtraBaseOnHit;
    double safeProb = 0.0; // 시도하면 살 확률 (화면 표시용)
    bool aiAttempt = false; // AI 판단 (추천)
};

class IAdvanceDecider
{
public:
    virtual ~IAdvanceDecider() = default;
    virtual bool ChooseAdvance(const AdvancePrompt& prompt) = 0;
};

// 한 투구를 판정할 때 필요한 정보. 포인터는 호출 동안만 유효.
struct PlateContext
{
    const domain::Player* batter = nullptr;
    const domain::Player* pitcher = nullptr;
    const domain::Stadium* stadium = nullptr;
    const GameState* state = nullptr;
    std::array<const domain::Player*, domain::kPositionCount> fielders{}; // 수비 위치별 (DH 제외)
    bool batterLeft = false; // 이번 타석 실제 타석 방향
    double fatigue = 0.0;    // 투수 피로 (0 = 없음)
    int timesFaced = 1;      // 이 경기에서 같은 투수 상대 회차
    bool homeBatter = false;
    rules::AbsZone zone;
    Weather weather;
    const PitchInput* pitchInput = nullptr; // 직접 투구 (ResolvePitch)
    const SwingInput* swingInput = nullptr; // 직접 타격 (ResolveSwing·ResolveBattedBall)
    DefenseAlignment alignment = DefenseAlignment::Normal; // 수비 지시 (ResolveFielding)
    IAdvanceDecider* advance = nullptr;     // 주루 지시 (ResolveFielding). nullptr = AI 판단
};

class IPlayModel
{
public:
    virtual ~IPlayModel() = default;
    virtual PitchDecision DecidePitch(const PlateContext& ctx, random::Rng& rng) const = 0;
    virtual PitchOutcome ResolvePitch(const PlateContext& ctx, const PitchDecision& d, random::Rng& rng) const = 0;
    virtual bool DecideSwing(const PlateContext& ctx, const PitchOutcome& p, bool inZone, random::Rng& rng) const = 0;
    virtual ContactResult ResolveSwing(const PlateContext& ctx, const PitchOutcome& p, bool inZone,
                                       random::Rng& rng) const = 0;
    virtual BattedBallData ResolveBattedBall(const PlateContext& ctx, const PitchOutcome& p, bool inZone,
                                             random::Rng& rng) const = 0;
    // 타구 → 수비·주루 결과 (사실). 기록 분류는 RulesModule 이 한다.
    virtual PlayResult ResolveFielding(const PlateContext& ctx, const BattedBallData& ball, random::Rng& fielding,
                                       random::Rng& running) const = 0;
};

class StatisticalModel : public IPlayModel
{
public:
    StatisticalModel(const data::LoadedPack& pack, const ModelParams& params) : pack(pack), p(params) {}

    PitchDecision DecidePitch(const PlateContext& ctx, random::Rng& rng) const override;
    PitchOutcome ResolvePitch(const PlateContext& ctx, const PitchDecision& d, random::Rng& rng) const override;
    bool DecideSwing(const PlateContext& ctx, const PitchOutcome& p, bool inZone, random::Rng& rng) const override;
    ContactResult ResolveSwing(const PlateContext& ctx, const PitchOutcome& p, bool inZone,
                               random::Rng& rng) const override;
    BattedBallData ResolveBattedBall(const PlateContext& ctx, const PitchOutcome& p, bool inZone,
                                     random::Rng& rng) const override;
    PlayResult ResolveFielding(const PlateContext& ctx, const BattedBallData& ball, random::Rng& fielding,
                               random::Rng& running) const override;

    const ModelParams& Params() const { return p; }

    // 구장 펜스 (각도 보간). 단위 cm.
    static double FenceDistanceCm(const domain::Stadium& s, double sprayDeg);
    static double FenceHeightCm(const domain::Stadium& s, double sprayDeg);

private:
    const data::LoadedPack& pack;
    ModelParams p;
};

// 직접 플레이 입력 보정 (18 §4)
double MeterMultiplier(double quality, const ModelParams& p);       // 투구 미터 품질 → 제구 오차 배율
double TimingQuality(double timingMs, const ModelParams& p);         // 1 - (t / 기준)^2 (기준 분포에서 기댓값 0)
double CursorQuality(const SwingInput& in, const ModelParams& p);    // 1 - 오차 / 기준
double SwingTypeLogit(const SwingInput* in, const ModelParams& p);   // 컨택·파워 스윙 → 컨택 로짓 보정
double AdjustContactProb(double prob, const SwingInput* in, const ModelParams& p); // 타이밍·커서 → 컨택 확률

// 간이 탄도: 진공 비거리 대비 실제 비거리 비율 (기온·바람 제외)
double CarryRatio(double speedMs, double launchAngleDeg, const ModelParams& p);

// 능력치 편차 정규화: (a - 50) / 50
inline double Dev(int attr)
{
    return (static_cast<double>(attr) - 50.0) / 50.0;
}

} // namespace kbu::match
