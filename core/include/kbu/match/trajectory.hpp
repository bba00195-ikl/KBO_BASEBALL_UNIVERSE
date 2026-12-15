#pragma once

#include "kbu/domain/appearance.hpp"
#include "kbu/domain/entities.hpp"
#include "kbu/match/events.hpp"
#include "kbu/match/play_script.hpp"

#include <vector>

// 공 궤적 (20 §3.6). 이미 정해진 투구·타구가 코어 값(통과 지점·낙하 지점·시간)을 정확히 지나는 곡선을 만든다.
// 연출 전용: 판정에 쓰지 않고 난수를 쓰지 않는다. 좌표는 cm (홈 원점, +y 중견수, +x 1루), 시간은 초.
namespace kbu::match {

struct Vec3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline constexpr double kContactHeightCm = 90.0; // 타구 시작 높이

// 투구: 릴리스(홈에서 17m) → 홈플레이트. 시간 0 = 릴리스.
class PitchPath
{
public:
    // look 의 릴리스 높이·좌우 위치에서 출발해 구종 무브먼트만큼 휘며 (plateX, plateZ) 에 PitchFlightMs 로 도달
    static PitchPath Make(const PitchThrownData& pitch, const domain::PitchTypeDef& type, const domain::Player& pitcher,
                          const domain::PlayerLook& look);
    double FlightSec() const { return flight; }
    Vec3 At(double t) const; // [0, FlightSec()] 밖은 양 끝으로 자른다
    Vec3 VelocityAt(double t) const; // cm/s

private:
    double flight = 0.0;
    Vec3 p0;
    Vec3 v0;
    Vec3 a;
};

// 타구: 시간 0 = 배트에 맞은 순간. 번트가 아닌 타구의 PlayScript 와 짝을 이룬다.
class BallPath
{
public:
    static BallPath Make(const BattedBallData& ball, const PlayScript& script, const domain::Stadium& stadium);
    double EndSec() const { return end; } // 야수가 잡은 시각 (홈런은 담장 너머 떨어진 시각)
    Vec3 At(double t) const;

private:
    struct Hop // 공중에 뜬 구간 하나
    {
        double t0 = 0.0;
        double t1 = 0.0;
        double z0 = 0.0;
        double vz = 0.0;
        double g = 0.0;
    };
    // 공중 비행 (땅볼은 airSec = 0)
    double airSec = 0.0;
    double dirX = 0.0;
    double dirY = 1.0;
    double vh = 0.0;   // 수평 초속 (m/s)
    double drag = 0.0; // 수평 감속 계수: s(t) = vh (1 - e^{-drag t}) / drag
    std::vector<Hop> hops;          // 높이 (시간 순, 끝난 뒤에는 굴러간다)
    std::vector<ScriptPoint> track; // 땅 위 이동 (airSec 이후)
    double end = 0.0;
};

// 뜬공을 잡는 높이 (cm): 보통 150, 아주 낮은 라이너는 공이 실제로 있을 수 있는 높이
double CatchHeightCm(const BattedBallData& ball);

// 송구: 두 지점을 flightSec 에 지나는 포물선. 시간 0 = 송구 순간.
Vec3 ThrowAt(const Vec3& from, const Vec3& to, double flightSec, double t);

} // namespace kbu::match
