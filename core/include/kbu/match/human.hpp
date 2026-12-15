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

// --- 작전 (감독 결정, 18 §3 M2) ---
// 타석 시작: 투수 교체·마운드 방문 (수비 팀)
struct PitchingPrompt
{
    const GameState* state = nullptr;
    int team = kHome;
    PlayerId current;
    int pitches = 0;
    double fatigue = 0.0;
    int runsAllowed = 0;
    bool mustChange = false;  // 퇴장·부상: 반드시 교체
    bool aiChange = false;
    PlayerId aiReliever;      // aiChange 일 때 AI 가 고른 투수
    bool aiMoundVisit = false;
    bool moundVisitAllowed = false;
    std::vector<PlayerId> options; // 등판 가능 투수
};

struct PitchingOrder
{
    bool change = false;
    PlayerId reliever; // 무효면 AI 선택
    bool moundVisit = false;
};

enum class SubKindPrompt : std::uint8_t
{
    PinchRunner,
    PinchHitter,
};

// 타석 시작: 대주자·대타 (공격 팀)
struct SubPrompt
{
    const GameState* state = nullptr;
    int team = kAway;
    SubKindPrompt kind = SubKindPrompt::PinchHitter;
    int base = 0;       // 대주자: AI 가 고른 루 (없으면 0). 대타: 0
    PlayerId current;   // 대타: 현재 타자
    PlayerId aiChoice;  // AI 추천 (무효 = 교체 안 함)
    std::vector<PlayerId> bench;
};

struct SubOrder
{
    int base = 0;      // 대주자: 바꿀 루 (1~3)
    PlayerId player;   // 무효 = 교체 안 함
};

// --- 사람 결정 제공자. 엔진 스레드에서 호출된다 (InteractiveGame 은 여기서 화면 응답을 기다린다). ---
// 작전·주루 함수의 기본 구현은 AI 추천을 그대로 따른다.
class IHumanController : public IAdvanceDecider
{
public:
    ~IHumanController() override = default;
    virtual bool ControlsPitching(const GameState& s, int fieldingTeam) = 0;
    virtual bool ControlsBatting(const GameState& s, int battingTeam) = 0;
    virtual HumanPitch ChoosePitch(const PitchPrompt& prompt) = 0;
    virtual HumanSwing ChooseSwing(const SwingPrompt& prompt) = 0;

    // 작전: 투수 교체·마운드 방문·고의4구·견제·수비 대형 (수비 팀), 대타·대주자·번트·도루 (공격 팀)
    virtual bool ControlsTactics(const GameState&, int /*team*/) { return false; }
    // 주루: 추가 진루·태그업 (공격 팀)
    virtual bool ControlsRunning(const GameState&, int /*team*/) { return false; }

    virtual PitchingOrder ChoosePitching(const PitchingPrompt& p)
    {
        return PitchingOrder{p.aiChange || p.mustChange, p.aiReliever, p.aiMoundVisit};
    }
    virtual SubOrder ChooseSub(const SubPrompt& p) { return SubOrder{p.base, p.aiChoice}; }
    virtual bool ChooseIntentionalWalk(const GameState&, int /*team*/, bool ai) { return ai; }
    virtual bool ChooseBunt(const GameState&, int /*team*/, bool ai, bool /*allowed*/) { return ai; }
    virtual bool ChooseSteal(const GameState&, int /*team*/, int /*from*/, bool ai) { return ai; }
    virtual bool ChoosePickoff(const GameState&, int /*team*/, bool ai) { return ai; }
    virtual DefenseAlignment Alignment(const GameState&, int /*team*/) { return DefenseAlignment::Normal; }
    // 타석 시작 알림 (난수·결과에 영향 없음). 화면이 관전 속도를 맞추고 작전 지시를 넣을 수 있게 기다릴 수 있다.
    virtual void OnPlateAppearanceStart(const GameState&) {}
    bool ChooseAdvance(const AdvancePrompt& p) override { return p.aiAttempt; }
};

// 투구 비행 시간 (ms): 릴리스 → 홈플레이트 약 17.0m, 평균 속도는 초속의 96%
double PitchFlightMs(double speedKmh);

} // namespace kbu::match
