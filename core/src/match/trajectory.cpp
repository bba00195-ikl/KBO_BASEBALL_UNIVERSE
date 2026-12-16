#include "kbu/match/trajectory.hpp"

#include "kbu/detmath/detmath.hpp"
#include "kbu/match/human.hpp"
#include "kbu/match/play_model.hpp"

#include <algorithm>
#include <cmath>

namespace kbu::match {
namespace {

namespace dm = kbu::detmath;

constexpr double kG = 9.80665;
constexpr double kReleaseYM = 17.0;      // PitchFlightMs 와 같은 비행 거리
constexpr double kSpeedKeep = 0.96;      // PitchFlightMs 의 평균 속도 / 릴리스 속도
constexpr double kBallZ = 0.037;         // 땅에 닿은 공 중심 높이 (m)
constexpr double kContactZ = kContactHeightCm / 100.0;
constexpr double kBounce = 0.45;         // 튀는 속도 비율
constexpr double kMaxBounceMs = 6.0;     // 첫 바운드 상한 (높이 약 1.8m)
constexpr double kMinBounceMs = 0.8;     // 이보다 약하면 굴러간다
constexpr double kFenceClearM = 0.3;     // 홈런이 담장을 넘는 최소 여유

// 수평 감속 계수: vh (1 - e^{-kT}) / k = dist (dist > vh T 면 음수 = 가속, 뒤바람 등)
double SolveDrag(double vh, double sec, double dist)
{
    auto reach = [&](double k) { return std::abs(k) < 1e-9 ? vh * sec : vh * (1.0 - dm::Exp(-k * sec)) / k; };
    double lo = -4.0 / sec;
    double hi = 400.0 / sec;
    for (int i = 0; i < 100; ++i) {
        const double mid = 0.5 * (lo + hi);
        (reach(mid) > dist ? lo : hi) = mid;
    }
    return 0.5 * (lo + hi);
}

double Horizontal(double vh, double k, double t)
{
    return std::abs(k) < 1e-9 ? vh * t : vh * (1.0 - dm::Exp(-k * t)) / k;
}

double Vz(const BattedBallData& b)
{
    return b.exitVeloKmh / 3.6 * dm::Sin(b.launchAngleDeg * dm::kDegToRad);
}

} // namespace

double CatchHeightCm(const BattedBallData& ball)
{
    // 최소 아래로 8m/s² 는 떨어지는 공이어야 한다 (위로 휘는 라이너 방지)
    const double t = ball.hangTimeSec;
    const double z = kContactZ + Vz(ball) * t - 4.0 * t * t;
    // 높은 직선타 열 개 중 하나는 머리 위에서 뛰어올라 잡는 것으로 그린다 (연출용, 판정과 무관)
    const bool high = static_cast<long long>(ball.exitVeloKmh * 1000.0) % 10 == 0;
    return 100.0 * dm::Clamp(z, kBallZ, high ? 2.4 : 1.5);
}

PitchPath PitchPath::Make(const PitchThrownData& pitch, const domain::PitchTypeDef& type, const domain::Player& pitcher,
                          const domain::PlayerLook& look)
{
    PitchPath p;
    const double t = PitchFlightMs(pitch.speedKmh) / 1000.0;
    p.flight = t;
    const double arm = pitcher.throws == domain::Hand::Right ? -1.0 : 1.0; // 우투수 팔 = 3루 쪽 (-x)
    p.p0 = {arm * look.releaseSideCm, kReleaseYM * 100.0, look.releaseHeightCm};
    // 앞으로: 평균 속도가 릴리스 속도의 96% 가 되도록 일정하게 감속
    const double dist = kReleaseYM * 100.0;
    p.v0.y = -dist / t / kSpeedKeep;
    p.a.y = 2.0 * (-dist - p.v0.y * t) / (t * t);
    // 옆·위: 무브먼트 b 는 회전이 없을 때와의 도착 위치 차이 → 가속도 2b / t²
    const double breakX = (pitcher.throws == domain::Hand::Right ? 1.0 : -1.0) * type.breakXCm;
    p.a.x = 2.0 * breakX / (t * t);
    p.a.z = -kG * 100.0 + 2.0 * type.breakZCm / (t * t);
    p.v0.x = (pitch.plateX - p.p0.x - 0.5 * p.a.x * t * t) / t;
    p.v0.z = (pitch.plateZ - p.p0.z - 0.5 * p.a.z * t * t) / t;
    return p;
}

Vec3 PitchPath::At(double t) const
{
    t = dm::Clamp(t, 0.0, flight);
    auto axis = [t](double s, double v, double acc) { return s + v * t + 0.5 * acc * t * t; };
    return {axis(p0.x, v0.x, a.x), axis(p0.y, v0.y, a.y), axis(p0.z, v0.z, a.z)};
}

Vec3 PitchPath::VelocityAt(double t) const
{
    t = dm::Clamp(t, 0.0, flight);
    return {v0.x + a.x * t, v0.y + a.y * t, v0.z + a.z * t};
}

BallPath BallPath::Make(const BattedBallData& ball, const PlayScript& script, const domain::Stadium& stadium)
{
    BallPath b;
    const double vz = Vz(ball);
    b.dirX = dm::Sin(ball.sprayDeg * dm::kDegToRad);
    b.dirY = dm::Cos(ball.sprayDeg * dm::kDegToRad);
    b.vh = ball.exitVeloKmh / 3.6 * dm::Cos(ball.launchAngleDeg * dm::kDegToRad);
    b.track = script.ballPath;
    b.end = script.hasFielder ? script.fieldSec : ball.hangTimeSec;

    double hopStart = 0.0;
    double hopVz = vz;
    double hopZ = kContactZ;
    if (ball.type != BattedBallType::GroundBall) {
        // 낙하(또는 포구·펜스) 지점: 연출 자료의 체공 시간 지점을 그대로 쓴다
        // (이벤트 값은 0.001 단위로 반올림돼 있어 시간·방향도 이 지점에 맞춘다)
        ScriptPoint land{ball.hangTimeSec, ball.landingX, ball.landingY, 0.0};
        for (const ScriptPoint& p : script.ballPath) {
            if (p.tSec > 0.0) {
                land = p;
                break;
            }
        }
        const double t = land.tSec;
        const double dist = dm::Sqrt(land.x * land.x + land.y * land.y) / 100.0;
        if (dist > 0.01) {
            b.dirX = land.x / dist / 100.0;
            b.dirY = land.y / dist / 100.0;
        }
        if (!script.hasFielder) {
            b.end = t;
        }
        double zEnd = std::max(land.z / 100.0, kBallZ);
        b.airSec = t;
        b.drag = SolveDrag(b.vh, t, dist);
        if (script.homeRun) {
            // 담장을 넘는 높이가 되도록 떨어지는 높이(관중석)를 올린다
            const double fence = StatisticalModel::FenceDistanceCm(stadium, ball.sprayDeg) / 100.0;
            const double need = StatisticalModel::FenceHeightCm(stadium, ball.sprayDeg) / 100.0 + kFenceClearM;
            double lo = 0.0;
            double hi = t;
            for (int i = 0; i < 60; ++i) { // 담장 위를 지나는 시각
                const double mid = 0.5 * (lo + hi);
                (Horizontal(b.vh, b.drag, mid) < fence ? lo : hi) = mid;
            }
            const double q = hi / t;
            const double zFence = kContactZ + vz * hi - (kContactZ + vz * t - zEnd) * q * q;
            zEnd += std::max(0.0, need - zFence) / (q * q);
        }
        // z0 + vz t - g t²/2 = zEnd
        const double g = 2.0 * (kContactZ + vz * t - zEnd) / (t * t);
        b.hops.push_back({0.0, t, kContactZ, vz, g});
        if (script.caught || script.homeRun) {
            return b;
        }
        hopStart = t;
        hopZ = zEnd;
        hopVz = script.offWall ? 0.0 : std::min(kMaxBounceMs, kBounce * std::abs(vz - g * t));
    }
    // 바운드: 땅에 닿을 때마다 줄어들고, 약해지면 굴러간다
    for (int i = 0; i < 20 && hopStart < b.end; ++i) {
        if (hopZ <= kBallZ + 1e-9 && hopVz < kMinBounceMs) {
            break;
        }
        const double fall = (hopVz + dm::Sqrt(hopVz * hopVz + 2.0 * kG * std::max(0.0, hopZ - kBallZ))) / kG;
        b.hops.push_back({hopStart, hopStart + fall, hopZ, hopVz, kG});
        hopStart += fall;
        hopVz = std::min(kMaxBounceMs, kBounce * std::abs(hopVz - kG * fall));
        hopZ = kBallZ;
    }
    return b;
}

Vec3 BallPath::At(double t) const
{
    t = dm::Clamp(t, 0.0, end);
    Vec3 p;
    if (t < airSec || track.empty()) {
        const double s = Horizontal(vh, drag, t) * 100.0;
        p.x = s * dirX;
        p.y = s * dirY;
    } else {
        p.x = track.back().x;
        p.y = track.back().y;
        for (std::size_t i = 1; i < track.size(); ++i) {
            const ScriptPoint& a = track[i - 1];
            const ScriptPoint& b = track[i];
            if (t <= b.tSec) {
                const double u = b.tSec > a.tSec ? dm::Clamp((t - a.tSec) / (b.tSec - a.tSec), 0.0, 1.0) : 1.0;
                p.x = a.x + (b.x - a.x) * u;
                p.y = a.y + (b.y - a.y) * u;
                break;
            }
        }
    }
    p.z = kBallZ;
    for (const Hop& h : hops) {
        if (t <= h.t1) {
            const double u = t - h.t0;
            p.z = std::max(kBallZ, h.z0 + h.vz * u - 0.5 * h.g * u * u);
            break;
        }
    }
    p.z *= 100.0;
    return p;
}

Vec3 ThrowAt(const Vec3& from, const Vec3& to, double flightSec, double t)
{
    const double u = flightSec > 0.0 ? dm::Clamp(t / flightSec, 0.0, 1.0) : 1.0;
    const double lift = 0.5 * kG * 100.0 * flightSec * flightSec * u * (1.0 - u); // 양 끝에서 0
    return {from.x + (to.x - from.x) * u, from.y + (to.y - from.y) * u, from.z + (to.z - from.z) * u + lift};
}

} // namespace kbu::match
