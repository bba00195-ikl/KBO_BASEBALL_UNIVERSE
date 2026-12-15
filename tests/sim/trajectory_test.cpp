// 공 궤적 (20 §3.6): 코어의 도착 지점·시간을 지나고, 눈에 띄게 이상한 모양이 아니다
#include "kbu/match/engine.hpp"
#include "kbu/match/trajectory.hpp"
#include "kbu/random/rng.hpp"
#include "../rules/rules_fixture.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kbu::test {
namespace {

// 실제 구장 펜스와 실제 투수 폼으로 확인한다
const data::LoadedPack& Kbo()
{
    static const data::LoadedPack pack = [] {
        auto r = data::LoadPack(std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026");
        KBU_ASSERT(r.Ok());
        return std::move(r).Value();
    }();
    return pack;
}

struct Played
{
    EventLog log;
    std::vector<PlayScript> scripts;
    const domain::Stadium* stadium = nullptr;
};

const std::vector<Played>& Games()
{
    static const std::vector<Played> games = [] {
        struct Sink : IPlayScriptSink
        {
            std::vector<PlayScript>* out = nullptr;
            void OnPlayScript(const PlayScript& s) override { out->push_back(s); }
        };
        auto rs = rules::ResolveRuleSet(Kbo(), "KBO_2026");
        auto mp = LoadModelParams(Kbo());
        KBU_ASSERT(rs.Ok() && mp.Ok());
        const StatisticalModel model(Kbo(), mp.Value());
        const MatchEngine engine(Kbo(), rs.Value(), model, mp.Value());
        const auto teams = Kbo().TopTeams();
        std::vector<Played> out(400);
        for (std::size_t g = 0; g < out.size(); ++g) {
            GameSetup s;
            s.home.team = teams[g % teams.size()];
            s.away.team = teams[(g + 1 + (g / teams.size()) % (teams.size() - 1)) % teams.size()];
            s.home.rotationSlot = static_cast<int>(g % 5);
            s.away.rotationSlot = static_cast<int>((g + 2) % 5);
            s.seed = random::DeriveSeed(7306, g);
            Sink sink;
            sink.out = &out[g].scripts;
            s.script = &sink;
            KBU_ASSERT(engine.Play(s, &out[g].log).Ok());
            out[g].stadium = &Kbo().GetStadium(Kbo().GetTeam(s.home.team).homeStadium);
        }
        return out;
    }();
    return games;
}

double Dist2(const Vec3& a, double x, double y)
{
    return std::sqrt((a.x - x) * (a.x - x) + (a.y - y) * (a.y - y));
}

TEST(Trajectory, PitchesHitThePlatePoint)
{
    int n = 0;
    double worst = 0.0;
    double minAngle = 90.0;
    double maxAngle = -90.0;
    double plateSpeed = 0.0;
    double releaseSpeed = 0.0;
    for (const Played& g : Games()) {
        for (const GameEvent& e : g.log.events) {
            if (e.type != EventType::PitchThrown) {
                continue;
            }
            const auto& d = std::get<PitchThrownData>(e.data);
            const auto& pitcher = Kbo().GetPlayer(d.pitcher);
            const auto look = domain::MakePlayerLook(pitcher, Kbo().appearance);
            const PitchPath p = PitchPath::Make(d, Kbo().pitchTypes[d.pitchType], pitcher, look);
            const Vec3 at = p.At(p.FlightSec());
            worst = std::max({worst, std::abs(at.x - d.plateX), std::abs(at.y), std::abs(at.z - d.plateZ)});
            ASSERT_NEAR(p.FlightSec() * 1000.0, PitchFlightMs(d.speedKmh), 1e-6);
            const Vec3 v = p.VelocityAt(0.0);
            const double speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z) * 0.036;
            ASSERT_NEAR(speed, std::max(60.0, d.speedKmh), 2.0);
            const Vec3 end = p.VelocityAt(p.FlightSec());
            releaseSpeed += speed;
            plateSpeed += -end.y * 0.036;
            const double angle = std::atan2(v.z, -v.y) * 57.29578;
            minAngle = std::min(minAngle, angle);
            maxAngle = std::max(maxAngle, angle);
            // 던지는 팔 쪽에서 출발
            ASSERT_LT(p.At(0.0).x * (pitcher.throws == domain::Hand::Right ? 1.0 : -1.0), 0.0);
            double prevY = 1e9;
            for (int i = 0; i <= 20; ++i) {
                const Vec3 q = p.At(p.FlightSec() * i / 20.0);
                ASSERT_LT(q.y, prevY);
                prevY = q.y;
            }
            ++n;
        }
    }
    std::printf("[trajectory] 투구 %d개: 통과 지점 최대 오차 %.4fcm, 릴리스 각도 %.1f~%.1f도, 구속 %.1f → 홈 %.1fkm/h\n", n, worst,
                minAngle, maxAngle, releaseSpeed / n, plateSpeed / n);
    EXPECT_GT(n, 100000);
    EXPECT_LT(worst, 0.01);
    EXPECT_GT(minAngle, -12.0);
    EXPECT_LT(maxAngle, 14.0);
}

TEST(Trajectory, BattedBallsMatchCore)
{
    int n = 0;
    int homers = 0;
    int walls = 0;
    int raised = 0;
    int beyondFence = 0;
    int highHomers = 0; // 발사각 50도 이상 홈런
    double highestLa = 0.0;
    double worstLand = 0.0;
    double worstPick = 0.0;
    double maxSpeedup = 0.0;
    double maxStand = 0.0;
    double hrApex = 0.0;
    double minG = 1e9;
    double maxG = 0.0;
    for (const Played& g : Games()) {
        for (const PlayScript& s : g.scripts) {
            const GameEvent& e = g.log.events[s.anchorSeq];
            if (e.type != EventType::BattedBall) {
                continue;
            }
            ++n;
            const auto& d = std::get<BattedBallData>(e.data);
            const BallPath b = BallPath::Make(d, s, *g.stadium);
            const std::string where = "이벤트 " + std::to_string(s.anchorSeq);
            const Vec3 start = b.At(0.0);
            ASSERT_NEAR(start.z, kContactHeightCm, 0.01) << where;
            ASSERT_LT(Dist2(start, 0, 0), 0.01) << where;
            const double fence = StatisticalModel::FenceDistanceCm(*g.stadium, d.sprayDeg);
            const double fenceH = StatisticalModel::FenceHeightCm(*g.stadium, d.sprayDeg);
            const bool ground = d.type == BattedBallType::GroundBall;
            if (!ground) {
                const ScriptPoint& land = s.ballPath[1];
                const Vec3 at = b.At(land.tSec);
                ASSERT_NEAR(land.tSec, d.hangTimeSec, 0.001) << where;
                worstLand = std::max(worstLand, Dist2(at, land.x, land.y));
                // 펜스 직격이 아니면 코어 낙하 지점 그대로 (펜스 밖에 떨어지는 높은 뜬공만 안쪽으로)
                const double coreDist = std::sqrt(d.landingX * d.landingX + d.landingY * d.landingY);
                if (!s.offWall && coreDist <= fence - 50.0) {
                    worstLand = std::max(worstLand, Dist2(at, d.landingX, d.landingY));
                }
                if (s.caught && coreDist > fence) {
                    ++beyondFence;
                }
                // 처음 속도·각도
                const double dt = 1e-4;
                const Vec3 v = b.At(dt);
                const double speed =
                    std::sqrt(v.x * v.x + v.y * v.y + (v.z - start.z) * (v.z - start.z)) / dt * 0.036;
                ASSERT_NEAR(speed, d.exitVeloKmh, 0.5) << where;
                const double vz = d.exitVeloKmh / 3.6 * std::sin(d.launchAngleDeg / 57.29578);
                const double zT = at.z / 100.0;
                const double grav = 2.0 * (0.9 + vz * d.hangTimeSec - zT) / (d.hangTimeSec * d.hangTimeSec);
                minG = std::min(minG, grav);
                maxG = std::max(maxG, grav);
            }
            if (s.homeRun) {
                ++homers;
                highHomers += d.launchAngleDeg >= 50.0 ? 1 : 0;
                highestLa = std::max(highestLa, d.launchAngleDeg);
                double z = -1.0;
                double apex = 0.0;
                for (int i = 0; i <= 4000; ++i) {
                    const Vec3 q = b.At(b.EndSec() * i / 4000.0);
                    apex = std::max(apex, q.z);
                    if (z < 0.0 && Dist2(q, 0, 0) >= fence) {
                        z = q.z;
                    }
                }
                EXPECT_GT(z, fenceH) << where << " 홈런이 담장을 못 넘음";
                hrApex += apex;
                const double stand = b.At(b.EndSec()).z;
                raised += stand > 10.0 ? 1 : 0;
                maxStand = std::max(maxStand, stand);
            } else {
                walls += s.offWall ? 1 : 0;
                const Vec3 at = b.At(b.EndSec());
                const ScriptFielder& f = s.fielders[static_cast<std::size_t>(s.fieldedBy) - 1];
                worstPick = std::max(worstPick, Dist2(at, f.toX, f.toY));
                ASSERT_NEAR(b.EndSec(), s.fieldSec, 1e-9);
            }
            // 이어진 곡선: 순간 이동이 없고 땅속으로 들어가지 않는다
            Vec3 prev = start;
            const double step = 0.01;
            for (double t = step; t <= b.EndSec(); t += step) {
                const Vec3 q = b.At(t);
                ASSERT_TRUE(std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z)) << where;
                ASSERT_GE(q.z, 3.6) << where;
                const double v = std::sqrt((q.x - prev.x) * (q.x - prev.x) + (q.y - prev.y) * (q.y - prev.y) +
                                           (q.z - prev.z) * (q.z - prev.z)) /
                                 step * 0.036;
                maxSpeedup = std::max(maxSpeedup, v / std::max(60.0, d.exitVeloKmh));
                if (!s.homeRun) {
                    ASSERT_LT(Dist2(q, 0, 0), fence + 1.0) << where;
                }
                prev = q;
            }
        }
    }
    std::printf("[trajectory] 타구 %d개: 낙하 지점 최대 오차 %.4fcm, 처리 지점 최대 오차 %.4fcm\n", n, worstLand, worstPick);
    std::printf("[trajectory] 홈런 %d개 모두 담장 통과 (평균 최고 높이 %.1fm, 관중석 높이 보정 %d개·최대 %.1fm), 펜스 직격 %d개\n",
                homers, hrApex / homers / 100.0, raised, maxStand / 100.0, walls);
    std::printf("[trajectory] 낙하 가속도 %.1f~%.1fm/s², 처음 속도 대비 최대 속도 %.2f배, 코어 낙하 지점이 펜스 밖인 뜬공 아웃 %d개\n",
                minG, maxG, maxSpeedup, beyondFence);
    std::printf("[trajectory] 발사각 50도 이상 홈런 %d개 (%.1f%%), 최고 %.0f도\n", highHomers, 100.0 * highHomers / homers, highestLa);
    EXPECT_EQ(beyondFence, 0); // 펜스 밖에 떨어지는 공은 아웃이 될 수 없다
    EXPECT_LT(highHomers, homers / 10);
    EXPECT_GT(n, 10000);
    EXPECT_GT(homers, 300);
    EXPECT_LT(worstLand, 0.01);
    EXPECT_LT(worstPick, 0.01);
    EXPECT_LT(maxSpeedup, 1.6);
}

// 높은 발사각의 비거리: 공기 저항을 넣은 수치 적분(Cd 0.35, 양력 포함)과 비교한 값
TEST(Trajectory, HighFliesCarryLess)
{
    const double v = 160.0 / 3.6;
    const ModelParams p = LoadModelParams(Kbo()).Value();
    auto dist = [&](double la) { return v * v * std::sin(2.0 * la / 57.29578) / 9.80665 * CarryRatio(v, la, p); };
    EXPECT_DOUBLE_EQ(CarryRatio(v, 30.0, p), CarryRatio(v, 45.0, p)); // 45도까지는 이전과 같다
    EXPECT_NEAR(dist(60.0), 75.0, 13.0);
    EXPECT_NEAR(dist(70.0), 43.0, 13.0);
    EXPECT_GT(CarryRatio(v, 85.0, p), 0.0);
}

TEST(Trajectory, ThrowPassesBothEnds)
{
    const Vec3 a{-800, 4300, 180};
    const Vec3 b{1940, 1940, 120};
    const Vec3 s = ThrowAt(a, b, 1.1, 0.0);
    const Vec3 e = ThrowAt(a, b, 1.1, 1.1);
    EXPECT_DOUBLE_EQ(s.x, a.x);
    EXPECT_DOUBLE_EQ(s.z, a.z);
    EXPECT_NEAR(e.y, b.y, 1e-9);
    EXPECT_NEAR(e.z, b.z, 1e-9);
    EXPECT_GT(ThrowAt(a, b, 1.1, 0.5).z, 180.0);
}

} // namespace
} // namespace kbu::test
