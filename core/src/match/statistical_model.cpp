#include "kbu/detmath/detmath.hpp"
#include "kbu/match/play_model.hpp"

#include <algorithm>
#include <array>

// 통계 판정기 (06 §3, §5). 모든 계수는 ModelParams(보정 데이터)에서 온다.
namespace kbu::match {
namespace {

using domain::BatAttr;
using domain::PitAttr;
using domain::Position;
namespace dm = kbu::detmath;

constexpr double kGravity = 9.80665;

// 수비 기본 위치 (각도: 0 = 중견수 방향, + = 1루 쪽 / 거리 m). 4단계 표준 수비 대형.
struct FieldSpot
{
    Position pos;
    double angleDeg;
    double distM;
};
constexpr std::array<FieldSpot, 8> kSpots = {{
    {Position::FirstBase, 34.0, 30.0},
    {Position::SecondBase, 14.0, 44.0},
    {Position::Shortstop, -14.0, 44.0},
    {Position::ThirdBase, -32.0, 30.0},
    {Position::LeftField, -28.0, 88.0},
    {Position::CenterField, 0.0, 95.0},
    {Position::RightField, 28.0, 88.0},
    {Position::Pitcher, 0.0, 18.4},
}};

RunnerMove Adv(int from, int to, int timeMs)
{
    return RunnerMove{from, to, false, OutKind::None, false, timeMs};
}

RunnerMove AdvError(int from, int to, int timeMs)
{
    return RunnerMove{from, to, false, OutKind::None, true, timeMs};
}

RunnerMove OutRunner(int from, int base, OutKind kind, int timeMs)
{
    return RunnerMove{from, base, true, kind, false, timeMs};
}

double Logit(double prob)
{
    return dm::Logit(dm::Clamp(prob, 1e-6, 1.0 - 1e-6));
}

int Attr(const domain::Player* pl, BatAttr a)
{
    return pl != nullptr ? pl->Bat(a) : domain::kAttrAverage;
}

int ContactAttr(const PlateContext& c)
{
    return c.batter->Bat(c.pitcher->throws == domain::Hand::Left ? BatAttr::ConL : BatAttr::ConR);
}

int PowerAttr(const PlateContext& c)
{
    return c.batter->Bat(c.pitcher->throws == domain::Hand::Left ? BatAttr::PowL : BatAttr::PowR);
}

int PlatoonAttr(const PlateContext& c)
{
    return c.pitcher->Pit(c.batterLeft ? PitAttr::VsL : PitAttr::VsR);
}

// 존 밖으로 벗어난 거리 (cm, 존 안이면 0)
double OutsideDistance(const PlateContext& c, double x, double z)
{
    const double dx = std::max(0.0, std::abs(x) - c.zone.halfWidthCm);
    const double dz = std::max({0.0, z - c.zone.topCm, c.zone.bottomCm - z});
    return dm::Sqrt(dx * dx + dz * dz);
}

double BatterOffenseBonus(const PlateContext& c, const ModelParams& p)
{
    return (c.homeBatter ? p.homeAdvantageLogit : 0.0) + p.timesThroughOrderLogit * (c.timesFaced - 1);
}

} // namespace

double MeterMultiplier(double quality, const ModelParams& p)
{
    const double q = dm::Clamp(quality, 0.0, 1.0);
    const double ref = dm::Clamp(p.inputMeterRefQuality, 0.01, 0.99);
    if (q >= ref) {
        return 1.0 + (p.inputMeterPerfectMult - 1.0) * (q - ref) / (1.0 - ref);
    }
    return p.inputMeterWorstMult + (1.0 - p.inputMeterWorstMult) * q / ref;
}

namespace {

const SwingInput* ActiveSwing(const SwingInput* in)
{
    return (in != nullptr && in->human && !in->neutral) ? in : nullptr;
}

} // namespace

double TimingQuality(double timingMs, const ModelParams& p)
{
    const double x = timingMs / p.inputTimingRefMs;
    return 1.0 - x * x;
}

double CursorQuality(const SwingInput& in, const ModelParams& p)
{
    const double e = dm::Sqrt(in.cursorDxCm * in.cursorDxCm + in.cursorDzCm * in.cursorDzCm);
    return 1.0 - e / p.inputCursorRefCm;
}

double SwingTypeLogit(const SwingInput* in, const ModelParams& p)
{
    in = ActiveSwing(in);
    if (in == nullptr) {
        return 0.0;
    }
    return in->type == SwingType::Contact ? p.inputContactSwingLogit
           : in->type == SwingType::Power ? p.inputPowerSwingLogit
                                           : 0.0;
}

// 컨택 확률 보정은 확률 공간에서 품질에 선형이다: p' = p + a·g·p(1-p).
// 품질 g 의 기댓값이 0 인 입력 분포면 평균 컨택 확률이 그대로다 (로짓에 더하면 젠센 효과로 컨택이 줄어든다).
double AdjustContactProb(double prob, const SwingInput* in, const ModelParams& p)
{
    in = ActiveSwing(in);
    if (in == nullptr) {
        return prob;
    }
    const double pq = prob * (1.0 - prob);
    double out = prob + std::max(p.inputTimingContactMin, p.inputTimingContactMax * TimingQuality(in->timingMs, p)) * pq;
    if (in->hasCursor) {
        out += std::max(p.inputCursorContactMin, p.inputCursorContactMax * CursorQuality(*in, p)) * pq;
    }
    return dm::Clamp(out, 0.005, 0.995);
}

double PitchFlightMs(double speedKmh)
{
    const double v = std::max(60.0, speedKmh) / 3.6 * 0.96; // 평균 속도 (감속 반영)
    return 17.0 / v * 1000.0;
}

double CarryRatio(double speedMs, double launchAngleDeg, const ModelParams& p)
{
    const double high = 1.0 - p.dragHighAngle * std::max(0.0, launchAngleDeg - 45.0);
    return std::max(0.3, p.dragBase - p.dragPerMs * speedMs) * high;
}

double StatisticalModel::FenceDistanceCm(const domain::Stadium& s, double sprayDeg)
{
    const double a = dm::Clamp(sprayDeg, -45.0, 45.0);
    for (std::size_t i = 1; i < s.fence.size(); ++i) {
        const auto& lo = s.fence[i - 1];
        const auto& hi = s.fence[i];
        if (a <= hi.angleDeg) {
            const double t = (a - lo.angleDeg) / (hi.angleDeg - lo.angleDeg);
            return lo.distanceCm + t * (hi.distanceCm - lo.distanceCm);
        }
    }
    return s.fence.back().distanceCm;
}

double StatisticalModel::FenceHeightCm(const domain::Stadium& s, double sprayDeg)
{
    const double a = dm::Clamp(sprayDeg, -45.0, 45.0);
    for (std::size_t i = 1; i < s.fence.size(); ++i) {
        const auto& lo = s.fence[i - 1];
        const auto& hi = s.fence[i];
        if (a <= hi.angleDeg) {
            const double t = (a - lo.angleDeg) / (hi.angleDeg - lo.angleDeg);
            return lo.heightCm + t * (hi.heightCm - lo.heightCm);
        }
    }
    return s.fence.back().heightCm;
}

PitchDecision StatisticalModel::DecidePitch(const PlateContext& c, random::Rng& rng) const
{
    const auto& st = *c.state;
    PitchDecision d;
    // 구종: 숙련도 가중, 볼 카운트가 불리하면 직구 선호
    std::array<double, 16> w{};
    const std::size_t n = std::min<std::size_t>(c.pitcher->arsenal.size(), w.size());
    for (std::size_t i = 0; i < n; ++i) {
        const auto& skill = c.pitcher->arsenal[i];
        const bool fb = pack.pitchTypes[skill.typeIndex].isFastball;
        double wi = 0.5 + skill.proficiency / 100.0;
        if (fb) {
            wi *= 1.6 + p.aiFastballPerBall * (st.balls - st.strikes);
        }
        w[i] = std::max(0.05, wi);
    }
    KBU_ASSERT_MSG(n > 0, "구종이 없는 투수 (야수 등판은 FillFielderPitching 필요)");
    d.arsenalIndex = static_cast<std::uint16_t>(rng.Categorical(std::span<const double>(w.data(), n)));
    const bool fastball = pack.pitchTypes[c.pitcher->arsenal[d.arsenalIndex].typeIndex].isFastball;

    // 의도: 유인구 / 한가운데 / 코너
    const double pChase =
        dm::Clamp(p.aiChaseBase + p.aiChasePerStrike * st.strikes + p.aiChasePerBall * st.balls, 0.02, 0.7);
    const double pHeart = p.aiHeartBase * (st.balls == 3 ? 2.0 : 1.0);
    const double u = rng.NextDouble01();
    d.intent = u < pChase ? PitchIntent::Chase : (u < pChase + pHeart ? PitchIntent::Heart : PitchIntent::Edge);

    const double midZ = (c.zone.topCm + c.zone.bottomCm) / 2.0;
    const double away = c.batterLeft ? -1.0 : 1.0; // 우타자 바깥쪽 = +x
    const double hw = c.zone.halfWidthCm;
    switch (d.intent) {
    case PitchIntent::Heart:
        d.targetX = rng.Normal(0.0, 5.0);
        d.targetZ = midZ + rng.Normal(0.0, 5.0);
        break;
    case PitchIntent::Edge: {
        const double side = rng.NextDouble01();
        if (side < 0.35) { // 낮은 코스
            d.targetX = rng.Uniform(-hw, hw);
            d.targetZ = c.zone.bottomCm + 4.0;
        } else if (side < 0.65) { // 바깥쪽
            d.targetX = away * (hw - 4.0);
            d.targetZ = rng.Uniform(c.zone.bottomCm, c.zone.topCm);
        } else if (side < 0.85) { // 몸쪽
            d.targetX = -away * (hw - 4.0);
            d.targetZ = rng.Uniform(c.zone.bottomCm, c.zone.topCm);
        } else { // 높은 코스
            d.targetX = rng.Uniform(-hw, hw);
            d.targetZ = c.zone.topCm - 4.0;
        }
        break;
    }
    case PitchIntent::Chase:
        if (fastball ? rng.Bernoulli(0.5) : rng.Bernoulli(0.35)) {
            // 직구는 높게, 변화구는 바깥으로
            d.targetX = fastball ? rng.Uniform(-hw, hw) : away * (hw + 12.0);
            d.targetZ = fastball ? c.zone.topCm + 12.0 : rng.Uniform(c.zone.bottomCm, midZ);
        } else {
            d.targetX = rng.Uniform(-hw, hw) + away * 6.0;
            d.targetZ = c.zone.bottomCm - 12.0;
        }
        break;
    }
    return d;
}

PitchOutcome StatisticalModel::ResolvePitch(const PlateContext& c, const PitchDecision& d, random::Rng& rng) const
{
    const auto& skill = c.pitcher->arsenal[d.arsenalIndex];
    const auto& type = pack.pitchTypes[skill.typeIndex];
    const double ctl = Dev(c.pitcher->Pit(PitAttr::Ctl));
    const double prof = Dev(skill.proficiency);
    const double f = c.fatigue;
    PitchOutcome o;
    o.pitchType = skill.typeIndex;
    o.isFastball = type.isFastball;

    double sigma = p.controlSigmaCm * dm::Exp(-p.controlCtlScale * (ctl + 0.3 * prof)) *
                   (1.0 + p.controlFatigueScale * f);
    double pMistake = dm::Clamp(p.mistakeBase * dm::Exp(-p.mistakeCtlScale * ctl) * (1.0 + f), 0.0, 0.5);
    // 직접 투구: 투구 미터 품질 → 제구 오차·실투 배율, 전력 투구 (18 §4.1). 난수 소비 순서는 같다.
    const PitchInput* in = (c.pitchInput != nullptr && c.pitchInput->human && !c.pitchInput->neutral) ? c.pitchInput
                                                                                                         : nullptr;
    if (in != nullptr) {
        const double mult = MeterMultiplier(in->meterQuality, p);
        sigma *= mult * (in->fullEffort ? p.inputEffortSigmaMult : 1.0);
        pMistake = dm::Clamp(pMistake * mult, 0.0, 0.5);
    }
    double tx = d.targetX;
    double tz = d.targetZ;
    o.mistake = rng.Bernoulli(pMistake);
    if (o.mistake) { // 실투: 가운데로 몰림
        const double midZ = (c.zone.topCm + c.zone.bottomCm) / 2.0;
        tx = 0.3 * tx;
        tz = 0.3 * tz + 0.7 * midZ;
    }
    o.plateX = tx + rng.Normal(0.0, sigma);
    o.plateZ = tz + rng.Normal(0.0, sigma);
    o.speedKmh = c.pitcher->fastballKmh * type.veloRatio * (1.0 - 0.03 * std::min(f, 1.0)) + rng.Normal(0.0, p.veloSdKmh);
    if (in != nullptr && in->fullEffort) {
        o.speedKmh += p.inputEffortVeloKmh;
    }

    double stuff = p.stuffStfCoef * Dev(c.pitcher->Pit(PitAttr::Stf)) + 0.4 * prof + 0.2 * Dev(c.pitcher->Pit(PitAttr::Dec)) - 0.3 * f;
    if (in != nullptr && in->fullEffort) {
        stuff += p.inputEffortStuff;
    }
    stuff += type.isFastball ? (o.speedKmh - p.veloRefKmh) / 15.0 :0.5 * Dev(c.pitcher->Pit(PitAttr::Brk));
    if (o.mistake) {
        stuff -= 1.0;
    }
    o.stuff = stuff;
    return o;
}

bool StatisticalModel::DecideSwing(const PlateContext& c, const PitchOutcome& o, bool inZone, random::Rng& rng) const
{
    const auto& st = *c.state;
    const double eye = Dev(c.batter->Bat(BatAttr::Eye));
    double logit = 0.0;
    if (inZone) {
        logit = p.swingZoneLogit + 0.3 * eye;
    } else {
        const double dist = OutsideDistance(c, o.plateX, o.plateZ);
        logit = p.swingChaseLogit - p.swingEyeCoef * eye + p.swingDeceptionCoef * Dev(c.pitcher->Pit(PitAttr::Dec)) +
                0.3 * o.stuff - p.swingChaseDistCoef * dist / 10.0;
    }
    if (st.strikes == 2) {
        logit += p.swingTwoStrikeLogit;
    }
    if (st.balls == 3 && st.strikes < 2) {
        logit += p.swingThreeBallLogit;
    }
    if (st.balls == 3 && st.strikes == 0) {
        logit -= 1.5; // 3-0 기다리기
    }
    return rng.Bernoulli(dm::Sigmoid(logit));
}

ContactResult StatisticalModel::ResolveSwing(const PlateContext& c, const PitchOutcome& o, bool inZone,
                                             random::Rng& rng) const
{
    const auto& st = *c.state;
    double logit = (inZone ? p.contactZoneLogit : p.contactChaseLogit) + p.contactConCoef * Dev(ContactAttr(c)) -
                   p.contactStuffCoef * o.stuff - p.contactPlatoonCoef * Dev(PlatoonAttr(c)) +
                   BatterOffenseBonus(c, p);
    if (o.mistake) {
        logit += p.contactMistakeLogit;
    }
    if (o.isFastball) {
        logit -= p.contactVeloCoef * (o.speedKmh - p.veloRefKmh) / 10.0;
    }
    logit += SwingTypeLogit(c.swingInput, p);
    if (!rng.Bernoulli(AdjustContactProb(dm::Sigmoid(logit), c.swingInput, p))) {
        return ContactResult::Miss;
    }
    double foul = p.foulLogit + (inZone ? -0.2 : 0.4);
    if (st.strikes == 2) {
        foul += p.foulDisCoef * Dev(c.batter->Bat(BatAttr::Dis));
    }
    if (rng.Bernoulli(dm::Sigmoid(foul))) {
        return rng.Bernoulli(p.foulTipShare) ? ContactResult::FoulTip : ContactResult::Foul;
    }
    return ContactResult::InPlay;
}

BattedBallData StatisticalModel::ResolveBattedBall(const PlateContext& c, const PitchOutcome& o, bool inZone,
                                                   random::Rng& rng) const
{
    BattedBallData b;
    const double pow = Dev(PowerAttr(c));
    const double con = Dev(ContactAttr(c));
    const double bonus = BatterOffenseBonus(c, p);
    double evMean = p.evMeanKmh + p.evPowCoef * pow + p.evConCoef * con - p.evStuffCoef * o.stuff + 20.0 * bonus;
    if (o.mistake) {
        evMean += p.evMistakeKmh;
    }
    if (!inZone) {
        evMean -= 6.0;
    }
    // 직접 타격: 타이밍·스윙 유형·커서 (18 §4.2)
    const SwingInput* in = (c.swingInput != nullptr && c.swingInput->human && !c.swingInput->neutral) ? c.swingInput
                                                                                                         : nullptr;
    // 타이밍 품질 g 가 기준 분포(타이밍 ~ 정규(0, 기준 ms), Var(g) = 2)일 때 타구 속도·방향의 전체 분산이
    // 자동 경기와 같도록, 입력이 더하는 분산만큼 기본 편차를 줄인다 (분산이 커지면 홈런이 늘어난다).
    double evSd = p.evSdKmh;
    if (in != nullptr) {
        evMean += std::max(p.inputTimingEvMin, p.inputTimingEvMax * TimingQuality(in->timingMs, p));
        evMean += in->type == SwingType::Contact ? p.inputContactSwingEvKmh
                  : in->type == SwingType::Power ? p.inputPowerSwingEvKmh
                                                  : 0.0;
        evSd = dm::Sqrt(std::max(1.0, p.evSdKmh * p.evSdKmh - 2.0 * p.inputTimingEvMax * p.inputTimingEvMax));
    }
    b.exitVeloKmh = dm::Clamp(rng.Normal(evMean, evSd), 30.0, 190.0);

    const double midZ = (c.zone.topCm + c.zone.bottomCm) / 2.0;
    const double halfH = (c.zone.topCm - c.zone.bottomCm) / 2.0;
    double laMean = p.laMeanDeg + p.laTendencyCoef * Dev(c.batter->Bat(BatAttr::Lau)) +
                    p.laPitchHeightCoef * (o.plateZ - midZ) / halfH;
    if (in != nullptr && in->hasCursor) {
        laMean -= p.inputCursorLaPerCm * in->cursorDzCm;
    }
    b.launchAngleDeg = dm::Clamp(rng.Normal(laMean, p.laSdDeg), -60.0, 85.0);

    const double pullDir = c.batterLeft ? 1.0 : -1.0;
    const double late = o.isFastball ? (o.speedKmh - (p.veloRefKmh - 5.0)) / 10.0 * 2.0 : -2.0;
    double sprayMean = pullDir * (p.sprayPullDeg + p.sprayPullCoef * Dev(c.batter->Bat(BatAttr::Pul)) - late);
    double spraySd = p.spraySdDeg;
    if (in != nullptr) {
        sprayMean += pullDir * (-in->timingMs * p.inputTimingSprayDegPerMs); // 빠르면(음수) 당김
        const double k = p.inputTimingSprayDegPerMs * p.inputTimingRefMs;   // 기준 분포에서 더해지는 편차
        spraySd = dm::Sqrt(std::max(1.0, p.spraySdDeg * p.spraySdDeg - k * k));
    }
    b.sprayDeg = dm::Clamp(rng.Normal(sprayMean, spraySd), -44.5, 44.5);

    const double la = b.launchAngleDeg;
    b.type = la < 10.0   ? BattedBallType::GroundBall
             : la < 25.0 ? BattedBallType::LineDrive
             : la < 50.0 ? BattedBallType::FlyBall
                         : BattedBallType::PopUp;

    // 간이 탄도: 진공 비거리 × 공기 저항 비율 × 기온·바람 보정 (06 §5.1)
    const double v = b.exitVeloKmh / 3.6;
    double distM = 0.0;
    if (la > 0.0) {
        const double theta = la * dm::kDegToRad;
        const double vacuum = v * v * dm::Sin(2.0 * theta) / kGravity;
        const double drag = CarryRatio(v, la, p);
        const double windAlong =
            c.weather.windSpeedMps * dm::Cos((c.weather.windDirDeg - b.sprayDeg) * dm::kDegToRad);
        const double carry = 1.0 + p.carryPerDegC * (c.weather.temperatureC - 20.0) + p.windCarryCoef * windAlong;
        distM = vacuum * drag * carry;
        b.hangTimeSec = 2.0 * v * dm::Sin(theta) / kGravity * 0.95;
    } else {
        distM = std::max(5.0, v * 0.6); // 땅볼: 내야 도달 지점 대략값
        b.hangTimeSec = 0.0;
    }
    const double s = b.sprayDeg * dm::kDegToRad;
    b.landingX = distM * 100.0 * dm::Sin(s);
    b.landingY = distM * 100.0 * dm::Cos(s);
    return b;
}

PlayResult StatisticalModel::ResolveFielding(const PlateContext& c, const BattedBallData& ball, random::Rng& rf,
                                             random::Rng& rr) const
{
    const GameState& st = *c.state;
    const int outs = st.outs;
    const bool on1 = st.bases[0].has_value();
    const bool on2 = st.bases[1].has_value();
    const bool on3 = st.bases[2].has_value();
    auto runner = [&](int base) { return &pack.GetPlayer(st.bases[static_cast<std::size_t>(base - 1)]->player); };
    auto fielderAt = [&](Position pos) { return c.fielders[domain::PositionIndex(pos)]; };
    const double batterSpd = Dev(c.batter->Bat(BatAttr::Spd));
    const double distM = dm::Sqrt(ball.landingX * ball.landingX + ball.landingY * ball.landingY) / 100.0;
    const double spray = ball.sprayDeg;

    PlayResult r;
    r.battedBall = ball.type;
    auto errorChance = [&](const domain::Player* f, double scale) {
        const double rate = p.errorRate * scale * dm::Exp(-p.errorHandsScale * Dev(Attr(f, BatAttr::FldHands)));
        return rf.Bernoulli(dm::Clamp(rate, 0.0, 0.5));
    };
    auto advanceLogit = [&](double base, const domain::Player* runnerPl, const domain::Player* thrower) {
        return Logit(base) + p.advanceSpeedCoef * Dev(runnerPl->Bat(BatAttr::Spd)) +
               (outs == 2 ? p.advanceTwoOutBonus : 0.0) - 0.4 * Dev(Attr(thrower, BatAttr::ArmStr));
    };

    // 주루 지시: AI 판단(난수 소비 그대로)을 추천으로 묻고 사람 판단으로 덮어쓴다.
    // AI 가 보내지 않을 상황에 보내면 송구 아웃 확률이 AI 판단 확률이 낮을수록 높아진다.
    auto decideAdvance = [&](int from, int target, AdvanceKind kind, double attemptProb, bool aiTry, double aiOutProb,
                             double& outProb) {
        outProb = aiOutProb;
        if (c.advance == nullptr) {
            return aiTry;
        }
        const double forcedOut = dm::Clamp(aiOutProb + p.tacticSendOutCoef * (1.0 - attemptProb), 0.0, 0.95);
        AdvancePrompt q;
        q.state = &st;
        q.runner = st.bases[static_cast<std::size_t>(from - 1)]->player;
        q.from = from;
        q.target = target;
        q.kind = kind;
        q.aiAttempt = aiTry;
        q.safeProb = 1.0 - (aiTry ? aiOutProb : forcedOut);
        const bool go = c.advance->ChooseAdvance(q);
        if (go && !aiTry) {
            outProb = forcedOut;
        }
        return go;
    };

    // 안타 + 주자 진루
    auto hit = [&](int bases, Position fielderPos) {
        const domain::Player* fielder = fielderAt(fielderPos);
        bool someoneThrownOut = false; // 한 플레이에서 송구 아웃은 1명까지
        auto thrownOut = [&](int from, int base, int timeMs) {
            someoneThrownOut = true;
            r.moves.push_back(OutRunner(from, base, OutKind::Tag, timeMs));
            r.credits.push_back({fielderPos, CreditKind::Assist});
            r.credits.push_back({base == 4 ? Position::Catcher : Position::ThirdBase, CreditKind::Putout});
        };
        r.cleanHitBases = bases;
        r.fieldedBy = fielderPos;
        r.moves.push_back(Adv(kBatter, bases, 1000 * bases + 3000));
        if (bases >= 3) {
            for (int b = 1; b <= 3; ++b) {
                if (st.bases[static_cast<std::size_t>(b - 1)]) {
                    r.moves.push_back(Adv(b, 4, 1000 + 500 * (3 - b)));
                }
            }
            return;
        }
        int leadDest = 5; // 앞 주자 도착 루 (5 = 없음)
        double sendOut = p.advanceThrownOutRate;
        if (on3) {
            r.moves.push_back(Adv(3, 4, 1500));
            leadDest = 4;
        }
        if (on2) {
            if (bases == 2) {
                r.moves.push_back(Adv(2, 4, 2500));
                leadDest = 4;
            } else if (const double a2 = dm::Sigmoid(advanceLogit(p.advanceScoreFromSecondOnSingle, runner(2), fielder));
                       [&] {
                           double out = 0.0;
                           const bool go = decideAdvance(2, 4, AdvanceKind::ExtraBaseOnHit, a2, rr.Bernoulli(a2),
                                                         p.advanceThrownOutRate, out);
                           sendOut = out;
                           return go;
                       }()) {
                if (rr.Bernoulli(sendOut)) {
                    thrownOut(2, 4, 4500);
                    leadDest = 5;
                } else {
                    r.moves.push_back(Adv(2, 4, 3000));
                    leadDest = 4;
                }
            } else {
                r.moves.push_back(Adv(2, 3, 2500));
                leadDest = 3;
            }
        }
        if (on1) {
            const double base = bases == 2 ? p.advanceScoreFromFirstOnDouble : p.advanceFirstToThirdOnSingle;
            const int extra = bases == 2 ? 4 : 3;
            const int normal = bases == 2 ? 3 : 2;
            double logit = advanceLogit(base, runner(1), fielder);
            if (bases == 1) {
                logit += spray > 10.0 ? 0.5 : -0.3; // 우익수 쪽 안타면 3루 진루 쉬움
            }
            const bool canTryExtra = extra == 4 || leadDest >= 4;
            const double a1 = dm::Sigmoid(logit);
            double out1 = p.advanceThrownOutRate;
            if (canTryExtra && decideAdvance(1, extra, AdvanceKind::ExtraBaseOnHit, a1, rr.Bernoulli(a1),
                                             p.advanceThrownOutRate, out1)) {
                if (!someoneThrownOut && rr.Bernoulli(out1)) {
                    thrownOut(1, extra, 5500);
                } else {
                    r.moves.push_back(Adv(1, extra, 4000));
                }
            } else {
                r.moves.push_back(Adv(1, normal, 3000));
            }
        }
    };
    // 실책 출루: 타자 1루, 밀린 주자 1개 루, 3루 주자 득점
    auto reachedOnError = [&](Position pos) {
        r.batterReachedOnError = true;
        r.moves.push_back(AdvError(kBatter, 1, 3000));
        if (on3) {
            r.moves.push_back(Adv(3, 4, 1500));
        }
        if (on2) {
            r.moves.push_back(Adv(2, 3, 2000));
        }
        if (on1) {
            r.moves.push_back(Adv(1, 2, 2500));
        }
        r.credits.push_back({pos, CreditKind::Error});
    };

    const bool air = ball.type == BattedBallType::LineDrive || ball.type == BattedBallType::FlyBall ||
                     ball.type == BattedBallType::PopUp;
    // 펜스 판정
    if (air) {
        const double fenceD = FenceDistanceCm(*c.stadium, spray);
        const double fenceH = FenceHeightCm(*c.stadium, spray);
        if (distM * 100.0 > fenceD + p.hrHeightCoef * fenceH) {
            r.cleanHitBases = 4;
            r.moves.push_back(Adv(kBatter, 4, 9000));
            for (int b = 3; b >= 1; --b) {
                if (st.bases[static_cast<std::size_t>(b - 1)]) {
                    r.moves.push_back(Adv(b, 4, 6000 + 500 * (3 - b)));
                }
            }
            return r;
        }
        // 펜스 직격. 높이 뜬 공은 거의 수직으로 떨어지므로 펜스 앞 3m 안이라도 야수가 잡는다
        if (distM * 100.0 > fenceD - (ball.type == BattedBallType::PopUp ? 0.0 : 300.0)) {
            const Position of = spray < -12  ? Position::LeftField
                                : spray > 12 ? Position::RightField
                                             : Position::CenterField;
            const bool triple = rf.Bernoulli(dm::Clamp(p.tripleShare * (1.0 + batterSpd), 0.0, 0.5));
            hit(triple ? 3 : 2, of);
            return r;
        }
    }

    if (ball.type == BattedBallType::GroundBall) {
        // 가장 가까운 내야수
        Position pos = Position::Shortstop;
        double gap = 1e9;
        for (std::size_t i = 0; i < 4; ++i) {
            const double g = std::abs(spray - kSpots[i].angleDeg);
            if (g < gap) {
                gap = g;
                pos = kSpots[i].pos;
            }
        }
        if (ball.exitVeloKmh < 105.0 && std::abs(spray) < 6.0) {
            pos = Position::Pitcher;
            gap = 0.0;
        }
        const auto* f = fielderAt(pos);
        const double range = Dev(Attr(f, BatAttr::FldRange)) + 0.5 * Dev(Attr(f, BatAttr::FldReact));
        const double alignLogit = c.alignment == DefenseAlignment::InfieldIn    ? p.tacticInfieldInHitLogit
                                  : c.alignment == DefenseAlignment::DoublePlay ? p.tacticDpDepthHitLogit
                                                                                 : 0.0;
        const double hitLogit = p.gbHitLogit + p.gbEvCoef * (ball.exitVeloKmh - 130.0) / 10.0 +
                                p.gbGapCoef * (gap - 7.0) - p.gbRangeCoef * range + p.gbSpeedCoef * batterSpd +
                                alignLogit;
        r.fieldable = true;
        r.responsibleFielder = pos;
        r.expectedOut = 1.0 - dm::Sigmoid(hitLogit + p.gbRangeCoef * range); // 평균 야수 기준
        if (rf.Bernoulli(dm::Sigmoid(hitLogit))) {
            const bool downLine = std::abs(spray) > 38.0 && ball.exitVeloKmh > 150.0 && rf.Bernoulli(0.5);
            hit(downLine ? 2 : 1, spray < -15 ? Position::LeftField : spray > 15 ? Position::RightField : Position::CenterField);
            return r;
        }
        if (errorChance(f, 1.5)) {
            reachedOnError(pos);
            return r;
        }
        const Position pivot = spray > 0 ? Position::Shortstop : Position::SecondBase;
        const double dpProb =
            dm::Clamp(p.doublePlayRate * (1.0 - p.doublePlaySpeedCoef * batterSpd * 0.5) *
                          (ball.exitVeloKmh > 120.0 ? 1.0 : 0.6) *
                          (c.alignment == DefenseAlignment::DoublePlay ? p.tacticDpDepthMult : 1.0),
                      0.0, 0.95);
        // 내야 전진: 3루 주자가 땅볼에 홈으로 들어올 확률이 줄어든다 (홈 승부)
        const double fromThirdScores =
            p.gbRunnerFromThirdScores * (c.alignment == DefenseAlignment::InfieldIn ? p.tacticInfieldInScoreMult : 1.0);
        if (on1 && outs < 2 && rf.Bernoulli(dpProb)) {
            r.moves.push_back(OutRunner(1, 2, OutKind::Force, 1500));
            r.moves.push_back(OutRunner(kBatter, 1, OutKind::Force, 2500));
            if (on2) {
                r.moves.push_back(Adv(2, 3, 2000));
            }
            if (on3) {
                const bool forced = on2;
                if (forced || rr.Bernoulli(fromThirdScores)) {
                    r.moves.push_back(Adv(3, 4, 1800));
                }
            }
            r.credits = {{pos, CreditKind::Assist},
                         {pivot, CreditKind::Putout},
                         {pivot, CreditKind::Assist},
                         {Position::FirstBase, CreditKind::Putout}};
            return r;
        }
        if (on1 && outs < 2 && rf.Bernoulli(0.3)) { // 선행 주자 포스 아웃 (야수선택)
            r.moves.push_back(OutRunner(1, 2, OutKind::Force, 1500));
            r.moves.push_back(Adv(kBatter, 1, 3000));
            if (on2) {
                r.moves.push_back(Adv(2, 3, 2000));
            }
            if (on3 && (on2 || rr.Bernoulli(fromThirdScores))) {
                r.moves.push_back(Adv(3, 4, 1800));
            }
            r.credits = {{pos, CreditKind::Assist}, {pivot, CreditKind::Putout}};
            return r;
        }
        // 타자 1루 아웃, 주자 진루
        r.moves.push_back(OutRunner(kBatter, 1, OutKind::Force, 2500));
        bool thirdFree = !on3;
        if (on3) {
            const bool forced = on1 && on2;
            if (forced || (outs < 2 && rr.Bernoulli(fromThirdScores))) {
                r.moves.push_back(Adv(3, 4, 1500));
                thirdFree = true;
            }
        }
        if (on2) {
            const bool forced = on1;
            if (forced || (thirdFree && rr.Bernoulli(p.gbRunnerFromSecondAdvances))) {
                if (thirdFree) {
                    r.moves.push_back(Adv(2, 3, 2000));
                }
            }
        }
        if (on1) {
            r.moves.push_back(Adv(1, 2, 2000));
        }
        r.credits = {{pos, CreditKind::Assist}, {Position::FirstBase, CreditKind::Putout}};
        if (pos == Position::FirstBase) {
            r.credits = {{Position::FirstBase, CreditKind::Putout}};
        }
        return r;
    }

    // 뜬공·라인드라이브·팝업: 도달 시간 여유로 포구 판정
    const double lx = ball.landingX / 100.0;
    const double ly = ball.landingY / 100.0;
    Position best = Position::CenterField;
    double bestMargin = -1e9;
    double avgMargin = -1e9; // 모든 야수가 평균 능력일 때의 최대 여유 (OAA 기대값)
    for (const auto& spot : kSpots) {
        if (spot.pos == Position::Pitcher) {
            continue;
        }
        const auto* f = fielderAt(spot.pos);
        const double a = spot.angleDeg * dm::kDegToRad;
        const double fx = spot.distM * dm::Sin(a);
        const double fy = spot.distM * dm::Cos(a);
        const double d = dm::Sqrt((lx - fx) * (lx - fx) + (ly - fy) * (ly - fy));
        const double speed = p.fielderSpeedMs * (1.0 + p.airSpeedSpdCoef * Dev(Attr(f, BatAttr::Spd)) +
                                                 p.airSpeedRangeCoef * Dev(Attr(f, BatAttr::FldRange)));
        const double react = p.fielderReactionSec * (1.0 - p.airReactCoef * Dev(Attr(f, BatAttr::FldReact)));
        const double margin = ball.hangTimeSec - react - d / speed;
        if (margin > bestMargin) {
            bestMargin = margin;
            best = spot.pos;
        }
        avgMargin = std::max(avgMargin, ball.hangTimeSec - p.fielderReactionSec - d / p.fielderSpeedMs);
    }
    const auto* f = fielderAt(best);
    const bool infielder = domain::IsInfield(best);
    double catchLogit = p.airCatchBias + p.airCatchMarginCoef * bestMargin +
                        p.airRangeCoef * Dev(Attr(f, BatAttr::FldRange));
    double avgCatchLogit = p.airCatchBias + p.airCatchMarginCoef * avgMargin;
    if (ball.type == BattedBallType::PopUp) {
        catchLogit = std::max(catchLogit, 4.0);
        avgCatchLogit = std::max(avgCatchLogit, 4.0);
    }
    r.fieldable = true;
    r.responsibleFielder = best;
    r.expectedOut = dm::Sigmoid(avgCatchLogit);
    if (!rf.Bernoulli(dm::Sigmoid(catchLogit))) {
        const bool deep = c.alignment == DefenseAlignment::NoDoubles;
        if (distM < (deep ? p.tacticNoDoublesSingleDistM : 45.0)) {
            hit(1, best);
        } else {
            const double xb = dm::Sigmoid((distM - p.extraBaseHitDistM) / 6.0 + 0.4 * batterSpd) *
                              (deep ? p.tacticNoDoublesXbMult : 1.0);
            if (rf.Bernoulli(xb)) {
                const bool triple = distM > 95.0 && std::abs(spray) > 8.0 &&
                                    rf.Bernoulli(dm::Clamp(p.tripleShare * (1.0 + batterSpd), 0.0, 0.5));
                hit(triple ? 3 : 2, best);
            } else {
                hit(1, best);
            }
        }
        return r;
    }
    if (errorChance(f, 0.6)) {
        reachedOnError(best);
        return r;
    }
    // 포구 아웃
    const int catchMs = static_cast<int>(ball.hangTimeSec * 1000.0);
    r.infieldCatchable = infielder && distM < 60.0;
    r.moves.push_back(OutRunner(kBatter, 1, OutKind::Fly, catchMs));
    r.credits = {{best, CreditKind::Putout}};
    if (outs < 2) {
        bool thirdFree = !on3;
        if (on3 && !infielder) {
            const double need = p.sacFlyMinDistM - 8.0 * Dev(runner(3)->Bat(BatAttr::Spd));
            double tagOut = p.advanceThrownOutRate * (1.0 + Dev(Attr(f, BatAttr::ArmStr)));
            if (decideAdvance(3, 4, AdvanceKind::TagUp, dm::Sigmoid((distM - need) / 8.0), distM >= need, tagOut,
                              tagOut)) {
                if (rr.Bernoulli(tagOut)) {
                    r.moves.push_back(OutRunner(3, 4, OutKind::Tag, catchMs + 3500));
                    r.credits.push_back({best, CreditKind::Assist});
                    r.credits.push_back({Position::Catcher, CreditKind::Putout});
                } else {
                    r.moves.push_back(Adv(3, 4, catchMs + 3000));
                }
                thirdFree = true;
            }
        }
        if (on2 && thirdFree && !infielder && distM >= p.tagUpSecondToThirdDistM) {
            r.moves.push_back(Adv(2, 3, catchMs + 3200));
        }
        // 라이너 직선타 후 귀루 실패 (더블 아웃)
        if (ball.type == BattedBallType::LineDrive && infielder && (on1 || on2) && rf.Bernoulli(0.08)) {
            const int lead = on2 ? 2 : 1;
            bool alreadyMoved = false;
            for (const auto& m : r.moves) {
                alreadyMoved = alreadyMoved || m.from == lead;
            }
            if (!alreadyMoved) {
                r.moves.push_back(OutRunner(lead, lead, OutKind::Tag, catchMs + 1200));
                r.credits.push_back({best, CreditKind::Assist});
                r.credits.push_back({lead == 2 ? Position::SecondBase : Position::FirstBase, CreditKind::Putout});
            }
        }
    }
    return r;
}

} // namespace kbu::match
