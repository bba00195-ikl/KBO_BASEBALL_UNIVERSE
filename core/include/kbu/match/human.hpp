#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/match/game_state.hpp"
#include "kbu/match/play_model.hpp"

#include <cstdint>
#include <vector>

// 직접 플레이 결정 (18 §3, 02 §2.5·§3.4). 엔진은 사람 차례여도 AI 결정을 먼저 계산(같은 난수 소비)하고
// 사람 응답으로 덮어쓴다 → 난수 스트림이 어긋나지 않고, AI 결정은 추천으로 보여 줄 수 있다.
namespace kbu::match {

enum class SwingChoice : std::uint8_t
{
    Take,
    Swing,
    Bunt,
};

// --- 결정 요청 (엔진 → 사람) ---
struct PitchPrompt
{
    const GameState* state = nullptr;
    PlayerId pitcher;
    PlayerId batter;
    bool batterLeft = false;
    double fatigue = 0.0;
    rules::AbsZone zone;
    PitchDecision suggestion; // AI 추천
    std::vector<domain::PitchSkill> arsenal; // 던질 수 있는 구종 (arsenalIndex 순서)
    double fastballKmh = 0.0;
};

struct HumanPitch
{
    PitchDecision decision; // 구종(arsenalIndex)·목표 위치
    PitchInput input;
};

struct SwingPrompt
{
    const GameState* state = nullptr;
    PlayerId pitcher;
    PlayerId batter;
    bool batterLeft = false;
    rules::AbsZone zone;
    PitchOutcome pitch;     // 실제 투구 (화면은 궤적 애니메이션에만 쓴다)
    bool inZone = false;
    double flightMs = 0.0;  // 투수 손을 떠나 홈플레이트까지 걸리는 시간
    bool aiSwing = false;   // AI 추천: 스윙 여부
    SwingChoice aiChoice = SwingChoice::Take; // AI 추천 (번트 작전 포함)
    bool buntAllowed = false; // 주자 1·2루 (3루 주자 없음)
};

struct HumanSwing
{
    SwingChoice choice = SwingChoice::Take;
    SwingInput input;
};

// 사람 결정 제공자. 엔진 스레드에서 호출된다 (InteractiveGame 은 여기서 화면 응답을 기다린다).
class IHumanController
{
public:
    virtual ~IHumanController() = default;
    virtual bool ControlsPitching(const GameState& s, int fieldingTeam) = 0;
    virtual bool ControlsBatting(const GameState& s, int battingTeam) = 0;
    virtual HumanPitch ChoosePitch(const PitchPrompt& prompt) = 0;
    virtual HumanSwing ChooseSwing(const SwingPrompt& prompt) = 0;
};

// 투구 비행 시간 (ms): 릴리스 → 홈플레이트 약 17.0m, 평균 속도는 초속의 96%
double PitchFlightMs(double speedKmh);

} // namespace kbu::match
