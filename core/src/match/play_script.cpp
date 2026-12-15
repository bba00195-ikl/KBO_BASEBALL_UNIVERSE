#include "kbu/match/play_script.hpp"

#include "kbu/detmath/detmath.hpp"
#include "kbu/match/trajectory.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace kbu::match {
namespace {

using domain::BatAttr;
using domain::Player;
using domain::Position;
namespace dm = kbu::detmath;

// 아래 상수는 연출용 근사값이다 (결과 판정과 무관).
constexpr double kBaseM = 27.43;          // 루 간 거리
constexpr double kLeadM = 3.7;            // 주자 리드
constexpr double kStep = 0.05;            // 타구 처리 시점 탐색 간격 (초)
constexpr double kBallRadiusM = 0.037;
constexpr double kGroundDecel = 4.0;      // 땅볼 감속 (m/s²)
constexpr double kMargin = 0.1;           // 아웃·세이프가 눈으로 구별되는 최소 시간 차 (초)
constexpr double kReactSec = 0.35;

struct Pt
{
    double x = 0.0;
    double y = 0.0;
};

double Dist(Pt a, Pt b)
{
    return dm::Sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
}

Pt BaseXY(int base)
{
    constexpr double h = 19.396; // 27.43 / √2
    switch (base) {
    case 1: return {h, h};
    case 2: return {0.0, 2.0 * h};
    case 3: return {-h, h};
    default: return {0.0, 0.0};
    }
}

Pt Polar(double angleDeg, double distM)
{
    return {distM * dm::Sin(angleDeg * dm::kDegToRad), distM * dm::Cos(angleDeg * dm::kDegToRad)};
}

// 기본 수비 위치 (statistical_model.cpp kSpots 와 같은 값 + 포수). 수비 대형은 보이는 위치만 바꾼다.
Pt StartSpot(Position pos, DefenseAlignment align)
{
    double a = 0.0;
    double d = 0.0;
    bool corner = false;
    bool middle = false;
    bool outfield = false;
    switch (pos) {
    case Position::FirstBase: a = 34.0; d = 30.0; corner = true; break;
    case Position::SecondBase: a = 14.0; d = 44.0; middle = true; break;
    case Position::Shortstop: a = -14.0; d = 44.0; middle = true; break;
    case Position::ThirdBase: a = -32.0; d = 30.0; corner = true; break;
    case Position::LeftField: a = -28.0; d = 88.0; outfield = true; break;
    case Position::CenterField: a = 0.0; d = 95.0; outfield = true; break;
    case Position::RightField: a = 28.0; d = 88.0; outfield = true; break;
    case Position::Pitcher: d = 18.4; break;
    default: return {0.0, -1.2}; // 포수
    }
    if (align == DefenseAlignment::InfieldIn && (corner || middle)) {
        d = corner ? 24.0 : 30.0;
    } else if (align == DefenseAlignment::DoublePlay && middle) {
        d = 40.0;
    } else if (align == DefenseAlignment::NoDoubles && outfield) {
        d += 5.0;
    }
    return Polar(a, d);
}

double RunSpeed(const Player* p)
{
    return 7.6 + 0.025 * ((p != nullptr ? p->Bat(BatAttr::Spd) : 50) - 50);
}

double FieldSpeed(const Player* p)
{
    return RunSpeed(p) - 0.8;
}

double ThrowSpeed(const Player* p)
{
    return 33.0 + 0.1 * ((p != nullptr ? p->Bat(BatAttr::ArmStr) : 50) - 50);
}

class Builder
{
public:
    Builder(const data::LoadedPack& pk, const PlateContext& c, const PlayResult& r, const BattedBallData* b, int dir, std::uint32_t seq)
        : pack(pk), ctx(c), play(r), ball(b), buntDir(dir)
    {
        s.anchorSeq = seq;
        s.kind = r.kind;
        s.bunt = r.bunt;
        s.battedBall = r.kind == PlayKind::InPlay ? r.battedBall : BattedBallType::None;
    }

    PlayScript Build()
    {
        for (std::size_t i = 0; i < 9; ++i) {
            const auto pos = static_cast<Position>(i + 1);
            const Pt at = StartSpot(pos, ctx.alignment);
            ScriptFielder f;
            f.pos = pos;
            f.player = PlayerOf(pos) != nullptr ? PlayerOf(pos)->id : PlayerId{};
            f.startX = f.toX = at.x;
            f.startY = f.toY = at.y;
            s.fielders.push_back(f);
        }
        FieldBall();
        StartRunners();
        OrderRunners();
        MakeOuts();
        OrderRunners();
        if (play.kind != PlayKind::Pickoff || !play.moves.empty()) {
            ReturnThrow();
        } else { // 주자가 살아 돌아간 견제
            AddThrow(Position::Pitcher, Position::FirstBase, 1, 0.3, 0.0, false);
        }
        Finish();
        return std::move(s);
    }

private:
    const Player* PlayerOf(Position pos) const { return ctx.fielders[domain::PositionIndex(pos)]; }
    ScriptFielder& F(Position pos) { return s.fielders[static_cast<std::size_t>(pos) - 1]; }
    static Pt StartOf(const ScriptFielder& f) { return {f.startX, f.startY}; }

    double FenceM(double angle) const
    {
        return ctx.stadium != nullptr ? StatisticalModel::FenceDistanceCm(*ctx.stadium, angle) / 100.0 : 120.0;
    }

    // 정해진 시각까지 닿을 수 없으면 시작 위치를 공 쪽으로 옮긴다
    void Assign(Position pos, Pt at, double t)
    {
        ScriptFielder& f = F(pos);
        const double reach = std::max(0.0, t - kReactSec) * FieldSpeed(PlayerOf(pos));
        const double d = Dist(StartOf(f), at);
        if (d > reach + 1e-6) {
            f.startX = at.x + (f.startX - at.x) * reach / d;
            f.startY = at.y + (f.startY - at.y) * reach / d;
            f.shifted = true;
        }
        f.role = FielderRole::Field;
        f.toX = at.x;
        f.toY = at.y;
        f.arriveSec = t;
        s.hasFielder = true;
        s.fieldedBy = pos;
        s.fieldSec = t;
        holder = pos;
        holderAt = at;
        ballSec = t;
    }

    void Path(double t, Pt at, double z) { s.ballPath.push_back({t, at.x, at.y, z}); }

    void FieldBall()
    {
        switch (play.kind) {
        case PlayKind::InPlay: break;
        case PlayKind::DroppedThirdStrike:
            Path(0.0, {0.0, 0.0}, 0.1);
            Path(1.2, {1.5, -4.0}, kBallRadiusM);
            Assign(Position::Catcher, {1.5, -4.0}, 1.5);
            return;
        case PlayKind::WildPitch:
        case PlayKind::PassedBall:
            Path(1.8, {0.0, -1.2}, 0.1);
            Path(3.0, {1.0, -9.0}, kBallRadiusM);
            Assign(Position::Catcher, {1.0, -9.0}, 3.4);
            return;
        case PlayKind::StolenBase:
        case PlayKind::CaughtStealing:
            holder = Position::Catcher; // 투구 동작 1.35초 + 비행 0.42초
            holderAt = {0.0, -1.2};
            ballSec = 1.77;
            Path(1.35, {0.0, 16.8}, 1.8);
            Path(1.77, holderAt, 0.7);
            return;
        default: // 견제 등
            holder = Position::Pitcher;
            holderAt = {0.0, 18.4};
            ballSec = 0.0;
            return;
        }

        Path(0.0, {0.0, 0.0}, 0.9);
        const bool flyOut = std::any_of(play.moves.begin(), play.moves.end(), [](const RunnerMove& m) {
            return m.out && (m.outKind == OutKind::Fly || m.outKind == OutKind::InfieldFly);
        });
        const Position credited = play.credits.empty() ? play.responsibleFielder : play.credits.front().position;

        if (ball == nullptr) { // 번트
            if (flyOut) {
                s.caught = true;
                Path(1.5, {1.0, 1.5}, 1.5);
                Assign(credited, {1.0, 1.5}, 1.5);
                return;
            }
            const Pt at = Polar(buntDir * 32.0, buntDir == 0 ? 10.0 : 9.0);
            Path(1.6, at, kBallRadiusM);
            Assign(credited, at, 1.9);
            return;
        }

        const double spray = ball->sprayDeg;
        const double v = ball->exitVeloKmh / 3.6;
        const double hang = ball->hangTimeSec;
        const Pt land{ball->landingX / 100.0, ball->landingY / 100.0};
        if (play.cleanHitBases == 4) {
            s.homeRun = true;
            Path(hang, land, 0.0);
            return;
        }
        if (flyOut) {
            s.caught = true;
            // 펜스 바로 앞 낙하 지점은 야수가 펜스와 겹치지 않게 조금 안쪽으로
            const double far = Dist(land, {0.0, 0.0});
            const Pt at = Polar(spray, std::min(far, FenceM(spray) - 0.5));
            Path(hang, at, CatchHeightCm(*ball) / 100.0);
            Assign(credited, at, hang);
            return;
        }

        // 땅에 떨어진 타구: 잡을 야수
        const bool ground = ball->type == BattedBallType::GroundBall;
        Position who = play.cleanHitBases > 0 ? play.fieldedBy : credited;
        double t0 = 0.0;
        double r0 = 0.0;
        double v0 = v * 0.75;
        if (!ground) {
            t0 = hang;
            r0 = Dist(land, {0.0, 0.0});
            v0 = v * dm::Cos(ball->launchAngleDeg * dm::kDegToRad) * 0.35;
        }
        double roll = v0 * v0 / (2.0 * kGroundDecel);
        if (ground && play.cleanHitBases > 0 && roll < 55.0) {
            if (play.credits.empty() && play.cleanHitBases == 1) {
                who = play.responsibleFielder; // 느린 땅볼 안타 = 내야 안타
            } else {
                v0 = dm::Sqrt(2.0 * kGroundDecel * 70.0); // 외야수가 송구로 기록됨 → 외야까지 굴러간다
                roll = 70.0;
            }
        }
        const double wall = FenceM(spray) - 0.5;
        if (!ground && !play.fieldable) { // 펜스 직격: 튕겨 나와 멈춘다
            s.offWall = true;
            const Pt hit = Polar(spray, wall);
            const Pt rest = Polar(spray, wall - 5.0);
            Path(hang, hit, std::min(2.0, StatisticalModel::FenceHeightCm(*ctx.stadium, spray) / 100.0));
            const double t = std::max(hang + 1.5, kReactSec + Dist(StartOf(F(who)), rest) / FieldSpeed(PlayerOf(who)));
            Path(hang + 1.5, rest, kBallRadiusM);
            Assign(who, rest, t);
            return;
        }
        r0 = std::min(r0, wall);
        const double stopSec = v0 / kGroundDecel;
        auto radius = [&](double t) { // 경과 시간 t 에서 홈부터 거리 (m)
            const double u = dm::Clamp(t - t0, 0.0, stopSec);
            return std::min(wall, r0 + v0 * u - 0.5 * kGroundDecel * u * u);
        };
        if (!ground) {
            Path(hang, Polar(spray, r0), kBallRadiusM);
        }
        const double depth = Dist(StartOf(F(who)), {0.0, 0.0});
        const double limit = domain::IsInfield(who) && ground ? depth + 5.0 : 1e9; // 내야수는 내야에서 잡는다
        const double speed = FieldSpeed(PlayerOf(who));
        double pick = -1.0;
        double atDepth = -1.0;
        for (int i = 1; i <= 600; ++i) {
            const double t = t0 + i * kStep;
            const double r = radius(t);
            if (r > limit) {
                break;
            }
            if (atDepth < 0.0 && r >= depth) {
                atDepth = t;
            }
            if (kReactSec + Dist(StartOf(F(who)), Polar(spray, r)) / speed <= t) {
                pick = t;
                break;
            }
        }
        if (pick < 0.0) { // 닿지 못하는 강한 타구: 자기 깊이에서 잡고 시작 위치를 옮긴다
            pick = atDepth > 0.0 ? atDepth : t0 + kStep;
        }
        for (double t = t0 + 0.25; t < pick - 1e-9; t += 0.25) {
            Path(t, Polar(spray, radius(t)), kBallRadiusM);
        }
        const Pt at = Polar(spray, radius(pick));
        Path(pick, at, kBallRadiusM);
        Assign(who, at, pick);
    }

    PlayerId RunnerId(int from) const
    {
        if (from == kBatter) {
            return ctx.batter->id;
        }
        const auto& r = ctx.state->bases[static_cast<std::size_t>(from - 1)];
        return r ? r->player : PlayerId{};
    }

    void StartRunners()
    {
        for (std::size_t i = 0; i < play.moves.size(); ++i) {
            const RunnerMove& m = play.moves[i];
            ScriptRunner r;
            r.player = RunnerId(m.from);
            r.from = m.from;
            r.to = m.to;
            r.out = m.out;
            r.outKind = m.outKind;
            const double speed = RunnerSpeed(m.from);
            const int bases = std::max(0, m.to - m.from);
            const double turns = 0.25 * std::max(0, bases - 1);
            if (s.homeRun) {
                r.startSec = m.from == kBatter ? 0.3 : 1.0;
                r.arriveSec = r.startSec + bases * kBaseM / 5.2; // 홈런 조깅
            } else if (m.out && (m.outKind == OutKind::Fly || m.outKind == OutKind::InfieldFly)) {
                r.arriveSec = s.fieldSec; // 포구 순간 아웃
            } else if (m.from == kBatter) {
                r.startSec = 0.3;
                r.arriveSec = 0.9 + bases * kBaseM / speed + turns;
            } else if (bases == 0) { // 직선타 귀루 실패·견제사
                r.arriveSec = s.caught ? s.fieldSec + 0.8 : 0.6;
            } else if (s.caught) { // 태그업
                r.startSec = s.fieldSec + 0.1;
                r.arriveSec = r.startSec + 0.6 + bases * kBaseM / speed;
            } else {
                r.startSec = play.kind == PlayKind::InPlay || play.kind == PlayKind::DroppedThirdStrike ? 0.1 : 0.2;
                if (play.kind == PlayKind::WildPitch || play.kind == PlayKind::PassedBall) {
                    r.startSec = 2.0;
                }
                r.arriveSec = r.startSec + 0.5 + (bases * kBaseM - kLeadM) / speed + turns;
            }
            s.runners.push_back(r);
        }
    }

    double RunnerSpeed(int from) const
    {
        const PlayerId id = RunnerId(from);
        return RunSpeed(id.IsValid() ? &pack.GetPlayer(id) : nullptr);
    }

    // 뒷주자가 앞주자를 앞지르지 않는다: 같은 루(홈)에는 앞 주자가 먼저 닿고,
    // 앞 주자가 떠난 루에 뒷주자가 먼저 닿지 않는다.
    void OrderRunners()
    {
        for (int lead = 3; lead >= 1; --lead) {
            const ScriptRunner* a = Find(lead);
            if (a == nullptr || a->out) {
                continue;
            }
            for (int trail = lead - 1; trail >= 0; --trail) {
                ScriptRunner* b = Find(trail);
                if (b == nullptr || b->out || b->to != a->to) {
                    continue;
                }
                b->arriveSec = std::max(b->arriveSec, a->arriveSec + 0.5);
            }
        }
    }

    ScriptRunner* Find(int from)
    {
        for (ScriptRunner& r : s.runners) {
            if (r.from == from) {
                return &r;
            }
        }
        return nullptr;
    }

    // 송구를 만들고 받는 야수를 베이스로 보낸다. 도착은 minArrive 와 커버 도착보다 빠르지 않다.
    double AddThrow(Position from, Position to, int base, double transferSec, double minArrive, bool forOut)
    {
        const Pt target = BaseXY(base);
        const double flight = std::max(0.15, Dist(holderAt, target) / ThrowSpeed(PlayerOf(from)));
        double arrive = ballSec + transferSec + flight;
        ScriptFielder& f = F(to);
        double cover = 0.0;
        if (f.role == FielderRole::Idle) {
            cover = kReactSec + Dist(StartOf(f), target) / FieldSpeed(PlayerOf(to));
        } else { // 이미 움직인 야수가 다시 받는 경우
            cover = f.arriveSec + Dist({f.toX, f.toY}, target) / FieldSpeed(PlayerOf(to));
        }
        arrive = std::max({arrive, cover, minArrive});
        s.throws.push_back({from, to, base, arrive - flight, arrive, forOut});
        if (f.role == FielderRole::Idle) {
            f.role = FielderRole::Cover;
            f.toX = target.x;
            f.toY = target.y;
            f.arriveSec = cover;
        }
        holder = to;
        holderAt = target;
        ballSec = arrive;
        return arrive;
    }

    void MakeOuts()
    {
        std::vector<std::size_t> outs;
        for (std::size_t i = 0; i < play.moves.size(); ++i) {
            if (play.moves[i].out) {
                outs.push_back(i);
            }
        }
        std::stable_sort(outs.begin(), outs.end(), [&](std::size_t a, std::size_t b) {
            return play.moves[a].timeMs < play.moves[b].timeMs;
        });
        std::size_t credit = 0;
        int outCount = ctx.state->outs;
        for (const std::size_t i : outs) {
            ++outCount;
            Position thrower = holder;
            Position receiver = holder;
            for (; credit < play.credits.size(); ++credit) {
                const FieldingCredit& c = play.credits[credit];
                if (c.kind == CreditKind::Assist) {
                    thrower = c.position;
                } else if (c.kind == CreditKind::Putout) {
                    receiver = c.position;
                    ++credit;
                    break;
                }
            }
            const RunnerMove& m = play.moves[i];
            if (m.outKind == OutKind::Fly || m.outKind == OutKind::InfieldFly) {
                continue;
            }
            // 타임 플레이: 세 번째 아웃이 태그면 득점 인정 여부와 시간 순서를 맞춘다
            double minArrive = 0.0;
            if (outCount == 3 && m.outKind == OutKind::Tag) {
                for (std::size_t k = 0; k < play.moves.size(); ++k) {
                    const RunnerMove& o = play.moves[k];
                    if (!o.out && o.to == kHomePlate && o.timeMs < m.timeMs) {
                        minArrive = std::max(minArrive, s.runners[k].arriveSec + kMargin);
                    }
                }
            }
            double arrive = 0.0;
            if (thrower == receiver) { // 직접 베이스를 밟거나 태그
                const Pt target = BaseXY(m.to);
                arrive = std::max(minArrive, ballSec + Dist(holderAt, target) / FieldSpeed(PlayerOf(receiver)));
                holderAt = target;
                ballSec = arrive;
            } else {
                const bool outfield = !domain::IsInfield(thrower);
                const bool relay = !s.throws.empty();
                double transfer = play.kind == PlayKind::Pickoff ? 0.4 : outfield ? 0.9 : relay ? 0.5 : 0.7;
                if (play.kind == PlayKind::InPlay && m.from == kBatter && !outfield && !relay) {
                    // 여유 있는 1루 송구는 서두르지 않는다 (타자보다 0.5초 앞서 도착)
                    const double flight = Dist(holderAt, BaseXY(m.to)) / ThrowSpeed(PlayerOf(thrower));
                    transfer = dm::Clamp(s.runners[i].arriveSec - 0.5 - flight - ballSec, 0.7, 1.4);
                }
                arrive = AddThrow(thrower, receiver, m.to, transfer, minArrive, true);
            }
            ScriptRunner& r = s.runners[i];
            r.arriveSec = std::max(r.arriveSec, arrive + kMargin);
            r.slide = m.to >= 2 && r.arriveSec - arrive < 0.6;
            if (outCount == 3 && m.outKind == OutKind::Tag) { // 인정되지 않는 득점은 아웃 뒤에 들어온다
                for (std::size_t k = 0; k < play.moves.size(); ++k) {
                    const RunnerMove& o = play.moves[k];
                    if (!o.out && o.to == kHomePlate && o.timeMs >= m.timeMs) {
                        s.runners[k].arriveSec = std::max(s.runners[k].arriveSec, arrive + kMargin);
                    }
                }
            }
        }
    }

    // 아웃과 무관한 송구 (안타 뒤 내야 송구, 희생플라이 홈 송구, 도루 허용). 세이프인 주자보다 늦게 닿는다.
    void ReturnThrow()
    {
        if (s.homeRun || !s.throws.empty() || (!s.hasFielder && play.kind != PlayKind::StolenBase)) {
            return;
        }
        int base = 0;
        if (play.kind == PlayKind::StolenBase) {
            base = play.moves.empty() ? 2 : play.moves.front().to;
        } else if (play.kind == PlayKind::DroppedThirdStrike) {
            base = 1;
        } else if (play.kind == PlayKind::InPlay && s.caught) {
            for (const RunnerMove& m : play.moves) {
                if (!m.out) {
                    base = std::max(base, m.to); // 태그업 주자가 향한 루
                }
            }
        } else if (play.kind == PlayKind::InPlay && play.cleanHitBases > 0) {
            if (domain::IsInfield(holder) && play.cleanHitBases == 1) {
                base = 1;
            } else {
                int last = 0;
                for (const RunnerMove& m : play.moves) {
                    last = m.to <= 3 ? std::max(last, m.to) : last;
                }
                base = std::min(4, last + 1);
                for (const RunnerMove& m : play.moves) {
                    if (m.from == 2 && m.to == kHomePlate && play.cleanHitBases == 1) {
                        base = 4; // 2루 주자 홈 승부
                    }
                }
            }
        }
        if (base == 0) {
            return;
        }
        Position to = Position::Catcher;
        if (base == 1) {
            to = Position::FirstBase;
        } else if (base == 2) {
            to = ball != nullptr && ball->sprayDeg < 0.0 ? Position::SecondBase : Position::Shortstop;
        } else if (base == 3) {
            to = Position::ThirdBase;
        }
        if (to == holder) {
            return;
        }
        double minArrive = 0.0;
        for (ScriptRunner& r : s.runners) {
            if (!r.out && r.to == base) {
                minArrive = std::max(minArrive, r.arriveSec + kMargin);
            }
        }
        const double arrive = AddThrow(holder, to, base, domain::IsInfield(holder) ? 0.7 : 0.9, minArrive, false);
        for (ScriptRunner& r : s.runners) {
            r.slide = r.slide || (!r.out && r.to == base && base >= 2 && arrive - r.arriveSec < 0.5);
        }
    }

    void Finish()
    {
        if (!play.credits.empty() && play.credits.front().kind == CreditKind::Error) {
            F(play.credits.front().position).error = true;
        }
        double end = s.fieldSec;
        for (const ScriptPoint& p : s.ballPath) {
            end = std::max(end, p.tSec);
        }
        for (const ScriptThrow& t : s.throws) {
            end = std::max(end, t.arriveSec);
        }
        for (const ScriptRunner& r : s.runners) {
            end = std::max(end, r.arriveSec);
        }
        s.durationSec = end + 0.5;
        // m → cm
        for (ScriptPoint& p : s.ballPath) {
            p.x *= 100.0;
            p.y *= 100.0;
            p.z *= 100.0;
        }
        for (ScriptFielder& f : s.fielders) {
            f.startX *= 100.0;
            f.startY *= 100.0;
            f.toX *= 100.0;
            f.toY *= 100.0;
        }
    }

    const data::LoadedPack& pack;
    const PlateContext& ctx;
    const PlayResult& play;
    const BattedBallData* ball;
    int buntDir;
    PlayScript s;
    Position holder = Position::Pitcher; // 지금 공을 가진 야수
    Pt holderAt;
    double ballSec = 0.0;
};

} // namespace

PlayScript BuildPlayScript(const data::LoadedPack& pack, const PlateContext& ctx, const PlayResult& play,
                           const BattedBallData* ball, int buntDir, std::uint32_t anchorSeq)
{
    return Builder(pack, ctx, play, ball, buntDir, anchorSeq).Build();
}

ScriptPoint FielderSpot(Position pos, DefenseAlignment alignment)
{
    const Pt p = StartSpot(pos, alignment);
    return {0.0, p.x * 100.0, p.y * 100.0, 0.0};
}

ScriptPoint BasePoint(int base)
{
    const Pt p = BaseXY(base);
    return {0.0, p.x * 100.0, p.y * 100.0, 0.0};
}
} // namespace kbu::match
