#include "kbu/match/engine.hpp"

#include "kbu/detmath/detmath.hpp"
#include "kbu/rules/pitch_clock.hpp"

#include <algorithm>
#include <map>

namespace kbu::match {
namespace {

using domain::BatAttr;
using domain::PitAttr;
using domain::Player;
using domain::Position;
using random::Stream;
namespace dm = kbu::detmath;

double Offense(const Player& p)
{
    return (p.Bat(BatAttr::ConR) + p.Bat(BatAttr::PowR) + p.Bat(BatAttr::Eye)) / 3.0;
}

double PitchQuality(const Player& p)
{
    return p.Pit(PitAttr::Stf) + p.Pit(PitAttr::Ctl) + p.Pit(PitAttr::Brk);
}

bool Contains(const std::vector<PlayerId>& v, PlayerId id)
{
    return std::find(v.begin(), v.end(), id) != v.end();
}

RunnerMove Move(int from, int to, int timeMs = 0)
{
    return RunnerMove{from, to, false, OutKind::None, false, timeMs};
}

RunnerMove OutMove(int from, int base, OutKind kind, int timeMs = 0)
{
    return RunnerMove{from, base, true, kind, false, timeMs};
}

} // namespace

TeamPlan BuildTeamPlan(const data::LoadedPack& pack, TeamId teamId, const std::vector<PlayerId>& unavailable,
                       int rotationSlot, bool designatedHitter)
{
    const domain::Team& team = pack.GetTeam(teamId);
    std::vector<PlayerId> pitchers;
    std::vector<PlayerId> hitters;
    for (PlayerId id : team.roster) {
        const Player& p = pack.GetPlayer(id);
        if (p.role == domain::RegisteredRole::Pitcher) {
            pitchers.push_back(id);
        } else {
            hitters.push_back(id);
        }
    }
    // 선발: 체력 상위 5명 (동률은 ID 순), 품질 순 정렬
    std::vector<PlayerId> bySta = pitchers;
    std::stable_sort(bySta.begin(), bySta.end(), [&](PlayerId a, PlayerId b) {
        return pack.GetPlayer(a).Pit(PitAttr::Sta) > pack.GetPlayer(b).Pit(PitAttr::Sta);
    });
    TeamPlan plan;
    const std::size_t starters = std::min<std::size_t>(5, bySta.size());
    plan.rotation.assign(bySta.begin(), bySta.begin() + static_cast<std::ptrdiff_t>(starters));
    auto byQuality = [&](PlayerId a, PlayerId b) {
        return PitchQuality(pack.GetPlayer(a)) > PitchQuality(pack.GetPlayer(b));
    };
    std::stable_sort(plan.rotation.begin(), plan.rotation.end(), byQuality);
    plan.bullpen.assign(bySta.begin() + static_cast<std::ptrdiff_t>(starters), bySta.end());
    std::stable_sort(plan.bullpen.begin(), plan.bullpen.end(), byQuality);

    // 선발 투수: 로테이션 순번부터, 출전 불가면 다음 순번
    PlayerId starter;
    for (std::size_t k = 0; k < plan.rotation.size() && !starter.IsValid(); ++k) {
        const PlayerId cand = plan.rotation[(static_cast<std::size_t>(rotationSlot) + k) % plan.rotation.size()];
        if (!Contains(unavailable, cand)) {
            starter = cand;
        }
    }
    if (!starter.IsValid()) {
        for (PlayerId id : plan.bullpen) {
            if (!Contains(unavailable, id)) {
                starter = id;
                break;
            }
        }
    }
    plan.lineup.pitcher = starter;

    // 수비 위치 배정: 중요 포지션부터, 공격력 + 수비 숙련도
    const Position order[] = {Position::Catcher,    Position::Shortstop, Position::SecondBase, Position::CenterField,
                              Position::ThirdBase,  Position::RightField, Position::LeftField,  Position::FirstBase};
    std::vector<PlayerId> used;
    std::vector<std::pair<PlayerId, Position>> chosen;
    for (Position pos : order) {
        PlayerId best;
        double bestScore = -1e9;
        for (PlayerId id : hitters) {
            const Player& p = pack.GetPlayer(id);
            if (Contains(used, id) || Contains(unavailable, id) || p.PositionSkill(pos) == 0) {
                continue;
            }
            const double score = Offense(p) + 0.6 * p.PositionSkill(pos);
            if (score > bestScore) {
                bestScore = score;
                best = id;
            }
        }
        if (!best.IsValid()) { // 소화 가능한 선수가 없으면 아무나
            for (PlayerId id : hitters) {
                if (!Contains(used, id) && !Contains(unavailable, id)) {
                    best = id;
                    break;
                }
            }
        }
        used.push_back(best);
        chosen.emplace_back(best, pos);
    }
    if (designatedHitter) {
        PlayerId best;
        double bestScore = -1e9;
        for (PlayerId id : hitters) {
            if (!Contains(used, id) && !Contains(unavailable, id) && Offense(pack.GetPlayer(id)) > bestScore) {
                bestScore = Offense(pack.GetPlayer(id));
                best = id;
            }
        }
        chosen.emplace_back(best, Position::DesignatedHitter);
    }
    // 타순: 공격력 순위 → 3,4,2,5,1,6,7,8,9번
    std::stable_sort(chosen.begin(), chosen.end(), [&](const auto& a, const auto& b) {
        return Offense(pack.GetPlayer(a.first)) > Offense(pack.GetPlayer(b.first));
    });
    const int slotForRank[9] = {2, 3, 1, 4, 0, 5, 6, 7, 8};
    for (std::size_t rank = 0; rank < chosen.size(); ++rank) {
        const auto slot = static_cast<std::size_t>(slotForRank[rank]);
        plan.lineup.order[slot] = chosen[rank].first;
        plan.lineup.positions[slot] = chosen[rank].second;
    }
    if (!designatedHitter) {
        plan.lineup.order[8] = starter;
        plan.lineup.positions[8] = Position::Pitcher;
    }
    return plan;
}

namespace {

// 한 경기 진행 상태
class GameRun
{
public:
    GameRun(const data::LoadedPack& pack, const rules::RuleSet& rs, const IPlayModel& model, const ModelParams& p,
            const GameSetup& setup, IEventSink* sink)
        : pack(pack), rs(rs), model(model), p(p), setup(setup), rm(rs, sink), streams(setup.seed),
          clock(rs.pitchClock)
    {
    }

    Result<GameSummary> Run();

private:
    const GameState& S() const { return rm.State(); }
    const Player& Pl(PlayerId id) const { return pack.GetPlayer(id); }
    random::Rng& R(Stream s) { return streams.Get(s); }

    Status ManagePitching();
    PlayerId ChooseReliever(int team) const;
    bool Available(int team, PlayerId id) const;
    double Fatigue(const PitcherAppearance& a) const;
    PlateContext Context() const;
    Status PrePitchRunning(bool& consumed);
    Status ThrowPitch();
    Status ApplyRunnerPlay(PlayKind kind, std::vector<RunnerMove> moves, std::vector<FieldingCredit> credits = {});
    Status BuntPlay(const PlateContext& ctx);
    std::vector<RunnerMove> AllRunnersAdvance() const;

    const data::LoadedPack& pack;
    const rules::RuleSet& rs;
    const IPlayModel& model;
    const ModelParams& p;
    const GameSetup& setup;
    RulesModule rm;
    random::StreamSet streams;
    rules::PitchClockTracker clock;
    std::array<TeamPlan, 2> plans;
    const domain::Stadium* stadium = nullptr;
    Weather weather;
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> timesFaced;
    bool buntMode = false;
    int lastPaCount = -1;
    double durationSec = 0.0;
    int totalPitches = 0;
};

bool GameRun::Available(int team, PlayerId id) const
{
    const TeamState& t = S().teams[static_cast<std::size_t>(team)];
    const TeamSetup& ts = team == kAway ? setup.away : setup.home;
    return !t.IsRemoved(id) && t.pitcher != id && !Contains(ts.unavailable, id);
}

PlayerId GameRun::ChooseReliever(int team) const
{
    const auto& pen = plans[static_cast<std::size_t>(team)].bullpen;
    const int lead = S().Lead(team);
    const int inning = S().inning;
    auto firstAvailable = [&](std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < std::min(to, pen.size()); ++i) {
            if (Available(team, pen[i])) {
                return pen[i];
            }
        }
        return PlayerId{};
    };
    PlayerId pick;
    if (inning >= rs.game.regulationInnings && lead >= 1 && lead <= 3) {
        pick = firstAvailable(0, 1); // 마무리
    }
    if (!pick.IsValid() && inning >= rs.game.regulationInnings - 2 && lead >= 0 && lead <= 3) {
        pick = firstAvailable(1, 3); // 필승조
    }
    if (!pick.IsValid()) { // 추격조·롱릴리프: 품질 낮은 순
        for (auto it = pen.rbegin(); it != pen.rend() && !pick.IsValid(); ++it) {
            if (std::distance(pen.begin(), it.base()) <= 3 && lead >= 0 && inning < rs.game.regulationInnings) {
                continue; // 필승조·마무리 아끼기
            }
            if (Available(team, *it)) {
                pick = *it;
            }
        }
    }
    if (!pick.IsValid()) {
        pick = firstAvailable(0, pen.size());
    }
    if (!pick.IsValid()) { // 불펜 소진: 남은 선발 투수
        for (PlayerId id : plans[static_cast<std::size_t>(team)].rotation) {
            if (Available(team, id)) {
                return id;
            }
        }
    }
    return pick;
}

double GameRun::Fatigue(const PitcherAppearance& a) const
{
    const Player& pl = Pl(a.pitcher);
    const double limit = p.staminaBasePitches + p.staminaPerPoint * (pl.Pit(PitAttr::Sta) - 50);
    return std::max(0.0, (a.pitches - limit) * p.fatiguePerPitch);
}

Status GameRun::ManagePitching()
{
    const int def = S().FieldingTeam();
    const TeamState& t = S().teams[static_cast<std::size_t>(def)];
    const PitcherAppearance& app = S().appearances[static_cast<std::size_t>(S().currentAppearance[static_cast<std::size_t>(def)])];
    const domain::ManagerProfile& mgr = pack.GetTeam(t.team).manager;
    const bool mustChange = t.IsRemoved(t.pitcher);
    const bool inningStart = S().outs == 0 && S().RunnersOn() == 0;
    bool change = mustChange;
    if (!change && app.battersFaced >= 1) {
        const Player& pl = Pl(app.pitcher);
        if (app.starter) {
            const double staLimit = p.staminaBasePitches + p.staminaPerPoint * (pl.Pit(PitAttr::Sta) - 50) + 15.0;
            const double limit = std::min<double>(mgr.starterPitchLimit, staLimit) - 10.0 * (mgr.quickHook - 0.5);
            change = app.pitches >= limit || app.runsAllowed >= p.pullRunsAllowed || Fatigue(app) > 1.2 ||
                     (inningStart && S().inning >= 6 && app.pitches >= limit - 12.0);
        } else {
            const double target = p.relieverPitchTarget * (1.0 + Dev(pl.Pit(PitAttr::Sta)));
            change = app.pitches >= target * 1.8 || app.runsAllowed >= 3 || (inningStart && app.outsRecorded >= 3) ||
                     (inningStart && app.pitches >= target);
        }
        // 9회 세이브 상황: 이닝 시작에 마무리 투입
        const int lead = S().Lead(def);
        const auto& pen = plans[static_cast<std::size_t>(def)].bullpen;
        if (!change && inningStart && S().inning >= rs.game.regulationInnings && lead >= 1 && lead <= 3 &&
            !pen.empty() && t.pitcher != pen[0] && Available(def, pen[0])) {
            change = true;
        }
    }
    if (!change) {
        return Status::Success();
    }
    const PlayerId next = ChooseReliever(def);
    if (!next.IsValid()) {
        if (mustChange) {
            return MakeError(ErrorCode::Internal, "교체할 투수가 없음");
        }
        return Status::Success();
    }
    Status st = rm.Substitute(def, SubKind::Pitcher, t.pitcher, next, Position::Pitcher, mustChange);
    if (st) {
        durationSec += p.pitchingChangeSec;
    }
    return st;
}

PlateContext GameRun::Context() const
{
    PlateContext c;
    const GameState& st = S();
    c.state = &st;
    c.batter = &Pl(st.CurrentBatter());
    c.pitcher = &Pl(st.CurrentPitcher());
    c.stadium = stadium;
    c.weather = weather;
    c.homeBatter = st.BattingTeam() == kHome;
    c.batterLeft = c.batter->bats == domain::BatSide::Left ||
                   (c.batter->bats == domain::BatSide::Switch && c.pitcher->throws == domain::Hand::Right);
    const TeamState& d = st.Defense();
    for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
        const auto pos = static_cast<Position>(i + 1);
        if (pos == Position::DesignatedHitter) {
            continue;
        }
        const PlayerId id = d.FielderAt(pos);
        c.fielders[i] = id.IsValid() ? &Pl(id) : nullptr;
    }
    const auto& app = st.appearances[static_cast<std::size_t>(st.currentAppearance[static_cast<std::size_t>(st.FieldingTeam())])];
    c.fatigue = Fatigue(app);
    const auto it = timesFaced.find({c.pitcher->id.value, c.batter->id.value});
    c.timesFaced = it == timesFaced.end() ? 1 : it->second;
    c.zone = rules::ComputeAbsZone(rs.abs, c.batter->heightCm);
    return c;
}

std::vector<RunnerMove> GameRun::AllRunnersAdvance() const
{
    std::vector<RunnerMove> moves;
    for (int b = 3; b >= 1; --b) {
        if (S().bases[static_cast<std::size_t>(b - 1)]) {
            moves.push_back(Move(b, b + 1));
        }
    }
    return moves;
}

Status GameRun::ApplyRunnerPlay(PlayKind kind, std::vector<RunnerMove> moves, std::vector<FieldingCredit> credits)
{
    PlayResult play;
    play.kind = kind;
    play.moves = std::move(moves);
    play.credits = std::move(credits);
    if (kind == PlayKind::StolenBase || kind == PlayKind::WildPitch || kind == PlayKind::PassedBall) {
        clock.OnRunnerAdvanced();
    }
    return rm.ApplyPlay(play);
}

Status GameRun::PrePitchRunning(bool& consumed)
{
    consumed = false;
    const GameState& st = S();
    if (st.RunnersOn() == 0) {
        return Status::Success();
    }
    random::Rng& run = R(Stream::Running);
    // 보크
    if (run.Bernoulli(p.balkRate)) {
        consumed = true;
        clock.OnRunnerAdvanced();
        return rm.ApplyBalk();
    }
    // 도루: 1루 → 2루 (2루 비었을 때), 2루 → 3루 (드물게)
    int from = 0;
    if (st.bases[0] && !st.bases[1]) {
        from = 1;
    } else if (st.bases[1] && !st.bases[2] && !st.bases[0]) {
        from = 2;
    }
    if (from == 0 || (st.balls == 3 && st.strikes == 2 && st.outs < 2)) {
        return Status::Success();
    }
    const Player& runner = Pl(st.bases[static_cast<std::size_t>(from - 1)]->player);
    const double aggression = pack.GetTeam(st.Offense().team).manager.aggression;
    double attempt = p.stealAttemptBase * dm::Exp(p.stealAttemptStlCoef * Dev(runner.Bat(BatAttr::Stl))) *
                     (0.5 + aggression);
    if (from == 2) {
        attempt *= 0.25;
    }
    if (!R(Stream::AI).Bernoulli(dm::Clamp(attempt, 0.0, 0.5))) {
        return Status::Success();
    }
    consumed = true;
    const Player& pitcher = Pl(st.CurrentPitcher());
    const PlayerId catcherId = st.Defense().FielderAt(Position::Catcher);
    const int pop = catcherId.IsValid() ? Pl(catcherId).Bat(BatAttr::Pop) : 50;
    const double logit = p.stealSuccessLogit + p.stealStlCoef * Dev(runner.Bat(BatAttr::Stl)) -
                         p.stealHoldCoef * Dev(pitcher.Pit(PitAttr::Hld)) - p.stealPopCoef * Dev(pop) -
                         (from == 2 ? 0.3 : 0.0);
    const bool success = run.Bernoulli(dm::Sigmoid(logit));
    rm.Record(EventType::StolenBaseAttempt, StolenBaseData{runner.id, from + 1, success});
    if (success) {
        return ApplyRunnerPlay(PlayKind::StolenBase, {Move(from, from + 1)});
    }
    return ApplyRunnerPlay(PlayKind::CaughtStealing, {OutMove(from, from + 1, OutKind::Tag)},
                           {{Position::Catcher, CreditKind::Assist},
                            {from == 1 ? Position::Shortstop : Position::ThirdBase, CreditKind::Putout}});
}

Status GameRun::BuntPlay(const PlateContext& ctx)
{
    random::Rng& rf = R(Stream::Fielding);
    const double success = dm::Sigmoid(p.buntSuccessLogit + p.buntSkillCoef * Dev(ctx.batter->Bat(BatAttr::Bnt)));
    PlayResult play;
    play.bunt = true;
    play.battedBall = BattedBallType::GroundBall;
    const double u = rf.NextDouble01();
    if (u < success) { // 희생번트 성공
        play.moves.push_back(OutMove(kBatter, 1, OutKind::Force, 3000));
        for (auto m : AllRunnersAdvance()) {
            m.timeMs = 2000;
            if (m.to <= 3 || S().RunnersOn() == 3) {
                play.moves.push_back(m);
            }
        }
        // 3루 주자는 스퀴즈가 아니면 머문다: 만루가 아니면 3루 주자 이동 제거
        if (S().RunnersOn() != 3) {
            std::erase_if(play.moves, [](const RunnerMove& m) { return m.from == 3; });
        }
        play.credits = {{Position::Pitcher, CreditKind::Assist}, {Position::FirstBase, CreditKind::Putout}};
    } else if (u < success + (1.0 - success) * 0.5) { // 선행 주자 포스 아웃
        const int lead = S().bases[1] && S().bases[0] ? 2 : 1;
        play.moves.push_back(Move(kBatter, 1, 3000));
        play.moves.push_back(OutMove(lead, lead + 1, OutKind::Force, 1800));
        if (lead == 2) {
            play.moves.push_back(Move(1, 2, 2000));
        }
        play.credits = {{Position::Pitcher, CreditKind::Assist},
                        {lead == 2 ? Position::ThirdBase : Position::Shortstop, CreditKind::Putout}};
    } else { // 번트 뜬공
        play.battedBall = BattedBallType::PopUp;
        play.moves.push_back(OutMove(kBatter, 1, OutKind::Fly, 1500));
        play.credits = {{Position::Catcher, CreditKind::Putout}};
    }
    auto r = rm.ApplyPitch(PitchCall::InPlay);
    if (!r) {
        return r.GetError();
    }
    return rm.ApplyPlay(play);
}

Status GameRun::ThrowPitch()
{
    const GameState& st = S();
    const int halfBefore = st.halfIndex;
    PlateContext ctx = Context();
    random::Rng& pitchRng = R(Stream::Pitch);

    // 피치클락: 투구 간격 생성 → 위반 판정 (05 §9.1)
    const bool runnersOn = st.RunnersOn() > 0;
    const double interval =
        std::max(3.0, pitchRng.Normal(p.pitchIntervalSec + ctx.pitcher->tendencies.tempo * p.pitchIntervalTempoSec +
                                          (runnersOn ? p.pitchIntervalRunnerSec : 0.0),
                                      p.pitchIntervalSdSec));
    if (clock.JudgePitcher(interval, runnersOn) == rules::ClockPenalty::Ball) {
        durationSec += clock.PitchTimeLimitSec(runnersOn);
        return rm.ApplyClockViolation(rules::ClockPenalty::Ball);
    }
    durationSec += interval + p.pitchDeadTimeSec;
    ++totalPitches;

    const PitchDecision decision = model.DecidePitch(ctx, R(Stream::AI));
    const PitchOutcome pitch = model.ResolvePitch(ctx, decision, pitchRng);
    PitchThrownData thrown;
    thrown.pitcher = ctx.pitcher->id;
    thrown.batter = ctx.batter->id;
    thrown.pitchType = pitch.pitchType;
    thrown.targetX = decision.targetX;
    thrown.targetZ = decision.targetZ;
    thrown.plateX = pitch.plateX;
    thrown.plateZ = pitch.plateZ;
    thrown.speedKmh = pitch.speedKmh;
    thrown.mistake = pitch.mistake;
    rm.Record(EventType::PitchThrown, thrown);

    rules::PlateCrossing crossing{pitch.plateX, pitch.plateZ, pitch.plateX, pitch.plateZ - 3.0};
    const bool inZone = rules::IsAbsStrike(crossing, ctx.batter->heightCm, rs.abs);
    const bool dirt = pitch.plateZ < ctx.zone.bottomCm - 15.0;
    PitchResultData result;
    result.absJudged = rs.abs.enabled;
    result.zoneTopCm = ctx.zone.topCm;
    result.zoneBottomCm = ctx.zone.bottomCm;

    // 몸에 맞는 공
    const double insideDist = (ctx.batterLeft ? pitch.plateX : -pitch.plateX) - ctx.zone.halfWidthCm;
    if (insideDist > 12.0 && pitchRng.Bernoulli(p.hitByPitchRate * std::min(1.0, (insideDist - 12.0) / 15.0))) {
        result.call = PitchCall::HitByPitch;
        auto r = rm.ApplyPitch(result);
        return r ? Status::Success() : Status(r.GetError());
    }

    // 번트 작전
    if (buntMode && st.strikes < 2) {
        const double outside = std::max(0.0, std::abs(pitch.plateX) - ctx.zone.halfWidthCm);
        if (inZone || outside < 8.0) {
            if (R(Stream::Swing).Bernoulli(0.55)) {
                return BuntPlay(ctx);
            }
            result.call = PitchCall::FoulBunt;
            auto r = rm.ApplyPitch(result);
            return r ? Status::Success() : Status(r.GetError());
        }
    }

    random::Rng& swingRng = R(Stream::Swing);
    const bool swing = !(buntMode && st.strikes < 2) && model.DecideSwing(ctx, pitch, inZone, swingRng);
    if (!swing) {
        result.call = inZone ? PitchCall::CalledStrike : PitchCall::Ball;
        const bool caught = !(dirt && result.call == PitchCall::CalledStrike);
        auto r = rm.ApplyPitch(result, caught);
        if (!r) {
            return r.GetError();
        }
    } else {
        const ContactResult contact = model.ResolveSwing(ctx, pitch, inZone, swingRng);
        if (contact == ContactResult::InPlay) {
            auto r = rm.ApplyPitch(PitchCall::InPlay);
            if (!r) {
                return r.GetError();
            }
            const BattedBallData ball = model.ResolveBattedBall(ctx, pitch, inZone, R(Stream::BattedBall));
            rm.Record(EventType::BattedBall, ball);
            const PlayResult play = model.ResolveFielding(ctx, ball, R(Stream::Fielding), R(Stream::Running));
            return rm.ApplyPlay(play);
        }
        result.call = contact == ContactResult::Miss      ? PitchCall::SwingingStrike
                      : contact == ContactResult::FoulTip ? PitchCall::FoulTip
                                                          : PitchCall::Foul;
        const bool caught = !(dirt && contact == ContactResult::Miss && R(Stream::Fielding).Bernoulli(0.5));
        auto r = rm.ApplyPitch(result, caught);
        if (!r) {
            return r.GetError();
        }
        if (r.Value().awaitingPlay) { // 낫아웃 주루
            PlayResult k;
            k.kind = PlayKind::DroppedThirdStrike;
            if (R(Stream::Running).Bernoulli(0.7)) {
                k.moves.push_back(Move(kBatter, 1, 3500));
                if (st.bases[0]) { // 2사 1루 등: 밀려난 주자 진루
                    for (auto m : AllRunnersAdvance()) {
                        const bool forced = (m.from == 1) || (m.from == 2 && st.bases[0]) ||
                                            (m.from == 3 && st.bases[0] && st.bases[1]);
                        if (forced) {
                            k.moves.push_back(m);
                        }
                    }
                }
            } else {
                k.moves.push_back(OutMove(kBatter, 1, OutKind::Force, 3500));
                k.credits = {{Position::Catcher, CreditKind::Assist}, {Position::FirstBase, CreditKind::Putout}};
            }
            return rm.ApplyPlay(k);
        }
    }
    // 폭투·포일 (투구 후 주자 진루)
    if (!S().final && S().halfIndex == halfBefore && S().RunnersOn() > 0) {
        const PlayerId catcherId = S().Defense().FielderAt(Position::Catcher);
        const int blk = catcherId.IsValid() ? Pl(catcherId).Bat(BatAttr::Blk) : 50;
        random::Rng& rf = R(Stream::Fielding);
        if (dirt && rf.Bernoulli(p.wildPitchRate * dm::Exp(-p.wildPitchBlockCoef * Dev(blk)))) {
            return ApplyRunnerPlay(PlayKind::WildPitch, AllRunnersAdvance());
        }
        if (rf.Bernoulli(p.passedBallRate * dm::Exp(-p.wildPitchBlockCoef * Dev(blk)))) {
            return ApplyRunnerPlay(PlayKind::PassedBall, AllRunnersAdvance());
        }
    }
    return Status::Success();
}

Result<GameSummary> GameRun::Run()
{
    stadium = &pack.GetStadium(pack.GetTeam(setup.home.team).homeStadium);
    // 날씨 (06 §3.5)
    random::Rng& w = R(Stream::Weather);
    const auto month = static_cast<std::size_t>(std::clamp(setup.month, 1, 12) - 1);
    weather.temperatureC = stadium->monthlyTempC[month] + (stadium->roof == domain::Roof::Dome ? 0.0 : w.Normal(0.0, 3.0));
    if (stadium->roof == domain::Roof::Open) {
        weather.windSpeedMps = std::max(0.0, w.Normal(2.0, 1.5));
        weather.windDirDeg = w.Uniform(0.0, 360.0);
    }

    const bool dh = rs.game.designatedHitter;
    plans[kAway] = BuildTeamPlan(pack, setup.away.team, setup.away.unavailable, setup.away.rotationSlot, dh);
    plans[kHome] = BuildTeamPlan(pack, setup.home.team, setup.home.unavailable, setup.home.rotationSlot, dh);
    GameStartData start;
    start.away = setup.away.team;
    start.home = setup.home.team;
    start.stadium = stadium->id;
    start.seed = setup.seed;
    start.temperatureC = weather.temperatureC;
    start.windSpeedMps = weather.windSpeedMps;
    start.windDirDeg = weather.windDirDeg;
    Status st = rm.StartGame(start, plans[kAway].lineup, plans[kHome].lineup);
    if (!st) {
        return st.GetError();
    }

    int lastHalf = 0;
    int guard = 0;
    while (!S().final) {
        if (++guard > 5000) {
            return MakeError(ErrorCode::Internal, "경기 진행 한도 초과 (무한 루프 의심)");
        }
        if (S().halfIndex != lastHalf) {
            lastHalf = S().halfIndex;
            durationSec += p.inningBreakSec;
        }
        // 타석 시작: 투수 운용·고의4구·번트 작전
        const bool paStart = S().balls == 0 && S().strikes == 0 && S().paPitches == 0;
        if (paStart) {
            const int paCount = S().teams[kAway].nextSlot + S().teams[kHome].nextSlot * 100 + S().halfIndex * 10000;
            if (paCount != lastPaCount) {
                lastPaCount = paCount;
                clock.OnNewPlateAppearance();
                buntMode = false;
                durationSec += p.betweenBattersSec;
                st = ManagePitching();
                if (!st) {
                    return st.GetError();
                }
                const GameState& gs = S();
                auto& tf = timesFaced[{gs.CurrentPitcher().value, gs.CurrentBatter().value}];
                ++tf;
                const Player& batter = Pl(gs.CurrentBatter());
                const int lead = gs.Lead(gs.BattingTeam());
                // 고의4구: 7회 이후, 1루 비고 득점권 주자, 강타자, 접전
                if (gs.inning >= 7 && !gs.bases[0] && (gs.bases[1] || gs.bases[2]) && Offense(batter) >= 62.0 &&
                    std::abs(lead) <= 2 && R(Stream::AI).Bernoulli(0.3)) {
                    st = rm.ApplyIntentionalWalk();
                    if (!st) {
                        return st.GetError();
                    }
                    continue;
                }
                // 희생번트: 7회 이후, 무사 1루, 1점 차 이내, 약한 타자
                const double buntTendency = pack.GetTeam(gs.Offense().team).manager.buntTendency;
                if (gs.inning >= 7 && gs.outs == 0 && gs.bases[0] && !gs.bases[1] && std::abs(lead) <= 1 &&
                    Offense(batter) < 48.0 && R(Stream::AI).Bernoulli(p.buntAttemptRate * buntTendency * 2.0)) {
                    buntMode = true;
                }
            }
        }
        bool consumed = false;
        st = PrePitchRunning(consumed);
        if (!st) {
            return st.GetError();
        }
        if (consumed) {
            continue;
        }
        st = ThrowPitch();
        if (!st) {
            return st.GetError();
        }
    }

    GameSummary sum;
    sum.awayRuns = S().teams[kAway].runs;
    sum.homeRuns = S().teams[kHome].runs;
    sum.tie = S().tie;
    sum.innings = S().inning;
    sum.totalPitches = totalPitches;
    sum.durationMin = durationSec / 60.0;
    for (const auto& a : S().appearances) {
        sum.usage.push_back(PitcherUsage{a.pitcher, a.team, a.pitches, a.starter});
    }
    return sum;
}

} // namespace

Result<GameSummary> MatchEngine::Play(const GameSetup& setup, IEventSink* sink) const
{
    GameRun run(pack, ruleSet, model, params, setup, sink);
    return run.Run();
}

} // namespace kbu::match
