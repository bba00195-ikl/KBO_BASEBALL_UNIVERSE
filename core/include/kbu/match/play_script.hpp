#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/events.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/match/types.hpp"

#include <cstdint>
#include <vector>

// 연출 채널 (20 §3.4): 이미 정해진 플레이 결과에 수비·송구·주루의 시간과 위치를 붙여 3D 재생에 넘긴다.
// - 판정에 쓰지 않는다. 난수를 쓰지 않고, 이벤트·해시·저장에도 들어가지 않는다.
// - 판정기의 RunnerMove::timeMs 는 처리 순서용 상수라서 실제 시간은 여기서 거리·주력·어깨로 계산한다.
//   결과(아웃·세이프)와 득점 인정 순서는 항상 판정 결과를 따르도록 시간을 맞춘다.
// 좌표: 홈플레이트 원점, +y 중견수, +x 1루(우익) 방향, cm. 시간: 초.
// 시간 0 은 타구(낫아웃은 포수 앞 공 떨어짐)는 홈플레이트 도달 순간, 도루·견제·폭투는 투수의 첫 동작.
namespace kbu::match {

struct ScriptPoint
{
    double tSec = 0.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

enum class FielderRole : std::uint8_t
{
    Idle,  // 플레이에 직접 관여하지 않음 (to = start)
    Field, // 타구 처리
    Cover, // 송구를 받음 (베이스)
};

struct ScriptFielder
{
    domain::Position pos = domain::Position::Pitcher;
    PlayerId player;
    FielderRole role = FielderRole::Idle;
    double startX = 0.0;
    double startY = 0.0;
    double toX = 0.0; // 포구 지점 또는 커버하는 베이스
    double toY = 0.0;
    double arriveSec = 0.0;
    bool error = false;   // 실책
    bool shifted = false; // 결과에 맞추려고 시작 위치를 타구 쪽으로 옮겼음
};

struct ScriptThrow
{
    domain::Position from = domain::Position::Pitcher;
    domain::Position to = domain::Position::FirstBase;
    int base = 1; // 1~3 = 루, 4 = 홈
    double releaseSec = 0.0;
    double arriveSec = 0.0;
    bool forOut = false; // false = 아웃과 무관한 송구 (연출용)
};

struct ScriptRunner
{
    PlayerId player;
    int from = kBatter;
    int to = 1;
    double startSec = 0.0;
    double arriveSec = 0.0; // 베이스 도달 또는 아웃 시각
    bool out = false;
    OutKind outKind = OutKind::None;
    bool slide = false;
};

struct PlayScript
{
    std::uint32_t anchorSeq = 0; // 이 이벤트(타구·투구 판정·도루 시도 등) 다음에 재생한다
    PlayKind kind = PlayKind::InPlay;
    BattedBallType battedBall = BattedBallType::None;
    bool bunt = false;
    bool homeRun = false;
    bool offWall = false;
    bool caught = false; // 뜬공 포구
    bool hasFielder = false;
    domain::Position fieldedBy = domain::Position::Pitcher;
    double fieldSec = 0.0; // 공을 잡은 시각
    std::vector<ScriptPoint> ballPath; // 타구 (낙하 전 공중 궤적은 UE 가 속도·각도로 만든다, 20 §3.6)
    std::vector<ScriptFielder> fielders; // 수비수 9명
    std::vector<ScriptThrow> throws;     // 시간 순
    std::vector<ScriptRunner> runners;
    double durationSec = 0.0;
};

class IPlayScriptSink
{
public:
    virtual ~IPlayScriptSink() = default;
    virtual void OnPlayScript(const PlayScript& script) = 0;
};

// ctx 는 플레이 적용 전 상태. ball 은 타구가 없거나 번트면 nullptr. buntDir: -1 3루 쪽, 0 투수 앞, 1 1루 쪽.
PlayScript BuildPlayScript(const data::LoadedPack& pack, const PlateContext& ctx, const PlayResult& play,
                           const BattedBallData* ball, int buntDir, std::uint32_t anchorSeq);

// 끝난 경기의 이벤트만으로 연출 자료를 다시 만든다 (지난 경기 다시 보기). 선수 능력치는 pack 의 지금 값을 쓴다.
// 이벤트에 없는 것은 빠진다: 사람이 지시한 수비 대형, 득점으로 인정되지 않은 주자의 움직임.
std::vector<PlayScript> RebuildPlayScripts(const data::LoadedPack& pack, const std::vector<GameEvent>& events);

// 플레이가 없을 때 야수가 서 있는 곳과 베이스 위치 (cm, tSec·z 는 0). base: 1~3, 그 밖은 홈
ScriptPoint FielderSpot(domain::Position pos, DefenseAlignment alignment = DefenseAlignment::Normal);
ScriptPoint BasePoint(int base);

} // namespace kbu::match
