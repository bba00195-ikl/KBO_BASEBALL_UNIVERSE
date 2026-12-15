#include "kbu/match/engine.hpp"

#include "kbu/detmath/detmath.hpp"
#include "kbu/rules/pitch_clock.hpp"

#include <algorithm>
#include <array>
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

// 상대 투수 손 기준 공격력 (좌우 상성, 플래툰)
double OffenseVs(const Player& p, domain::Hand pitcherHand)
{
    if (pitcherHand == domain::Hand::Left) {
        return (p.Bat(BatAttr::ConL) + p.Bat(BatAttr::PowL) + p.Bat(BatAttr::Eye)) / 3.0;
    }
    return Offense(p);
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

// 플레이 적용 실패 시 진단 정보 (상황·이동 목록)
Status Diagnose(Status st, const GameState& s, const PlayResult& play)
{
    if (st) {
        return st;
    }
    std::string m = st.GetError().message + " [" + std::to_string(s.inning) + (s.half == Half::Top ? "회초" : "회말") +
                    " " + std::to_string(s.outs) + "아웃 주자 " + (s.bases[0] ? "1" : "-") + (s.bases[1] ? "2" : "-") +
                    (s.bases[2] ? "3" : "-") + " 이동:";
    for (const auto& mv : play.moves) {
        m += " " + std::to_string(mv.from) + (mv.out ? "x" : ">") + std::to_string(mv.to) + "@" +
             std::to_string(mv.timeMs);
    }
    m += " 타구=" + std::to_string(static_cast<int>(play.battedBall)) + "]";
    return MakeError(st.GetError().code, m);
}
} // namespace

double InjuryRates::Multiplier(PlayerId id) const
{
    const auto it = std::lower_bound(multiplier.begin(), multiplier.end(), id,
                                     [](const auto& e, PlayerId v) { return e.first < v; });
    return it != multiplier.end() && it->first == id ? it->second : 1.0;
}

TeamPlan BuildTeamPlan(const data::LoadedPack& pack, TeamId teamId, const std::vector<PlayerId>& unavailable,
                       int rotationSlot, bool designatedHitter, domain::Hand opposingHand)
{
    return BuildTeamPlan(pack, pack.GetTeam(teamId).roster, unavailable, rotationSlot, designatedHitter, opposingHand);
}

TeamPlan BuildTeamPlan(const data::LoadedPack& pack, const std::vector<PlayerId>& roster,
                       const std::vector<PlayerId>& unavailable, int rotationSlot, bool designatedHitter,
                       domain::Hand opposingHand, const std::vector<std::pair<PlayerId, double>>& lineupBonus)
{
    auto off = [&](const Player& p) { return OffenseVs(p, opposingHand); };
    auto bonus = [&](PlayerId id) {
        const auto it = std::lower_bound(lineupBonus.begin(), lineupBonus.end(), id,
                                         [](const auto& e, PlayerId v) { return e.first < v; });
        return it != lineupBonus.end() && it->first == id ? it->second : 0.0;
    };
    std::vector<PlayerId> pitchers;
    std::vector<PlayerId> hitters;
    for (PlayerId id : roster) {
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
        return pack.GetPlayer(a).Pit(PitAttr::Sta) + bonus(a) > pack.GetPlayer(b).Pit(PitAttr::Sta) + bonus(b);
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

    // 긴급: 출전 가능한 야수가 모자라면 (부상·군 팀 인원 부족) 선발이 아닌 투수가 야수로 나선다.
    // 타격이 좋은 투수부터. 실제로는 드물지만 경기를 치를 수 없는 상황을 막는다.
    {
        const int need = designatedHitter ? 9 : 8;
        int availableHitters = 0;
        for (PlayerId id : hitters) {
            availableHitters += Contains(unavailable, id) ? 0 : 1;
        }
        if (availableHitters < need) {
            std::vector<PlayerId> extra;
            for (PlayerId id : plan.bullpen) {
                if (!Contains(unavailable, id) && id != starter) {
                    extra.push_back(id);
                }
            }
            std::stable_sort(extra.begin(), extra.end(), [&](PlayerId a, PlayerId b) {
                return Offense(pack.GetPlayer(a)) > Offense(pack.GetPlayer(b));
            });
            for (std::size_t k = 0; k < extra.size() && availableHitters < need; ++k) {
                hitters.push_back(extra[k]);
                plan.bullpen.erase(std::find(plan.bullpen.begin(), plan.bullpen.end(), extra[k]));
                ++availableHitters;
            }
        }
    }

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
            const double score = off(p) + 0.6 * p.PositionSkill(pos) + bonus(id);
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
            if (!Contains(used, id) && !Contains(unavailable, id) && off(pack.GetPlayer(id)) + bonus(id) > bestScore) {
                bestScore = off(pack.GetPlayer(id)) + bonus(id);
                best = id;
            }
        }
        chosen.emplace_back(best, Position::DesignatedHitter);
    }
    // 타순: 공격력 순위 → 3,4,2,5,1,6,7,8,9번
    std::stable_sort(chosen.begin(), chosen.end(), [&](const auto& a, const auto& b) {
        return off(pack.GetPlayer(a.first)) > off(pack.GetPlayer(b.first));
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
    // 연출 채널: 결과를 적용하기 직전에 부른다 (난수·상태를 바꾸지 않음)
    void SendScript(const PlateContext& ctx, const PlayResult& play, const BattedBallData* ball = nullptr,
                    int buntDir = 0) const
    {
        if (setup.script != nullptr) {
            setup.script->OnPlayScript(BuildPlayScript(pack, ctx, play, ball, buntDir, rm.LastSeq()));
        }
    }
    Status BuntPlay(const PlateContext& ctx);
    std::vector<RunnerMove> AllRunnersAdvance() const;
    std::vector<PlayerId> Bench(int team) const;
    bool BenchCovers(int team, Position pos, PlayerId except) const;
    Status OffensiveSubs();
    Status DefensiveSubs();
    // 사용자 지정 선발·라인업 (18 M3): 검증을 통과하면 AI 구성을 덮어쓴다
    void ApplyUserStarter(TeamPlan& plan, const TeamSetup& ts) const;
    void ApplyUserLineup(TeamPlan& plan, const TeamSetup& ts, bool dh) const;
    // 경기 중 부상 (15 §2.2)
    bool RollInjury(int team, PlayerId player, InjuryCauseCode cause, double prob);
    bool IsHurt(PlayerId id) const { return Contains(injured, id); }
    const std::vector<PlayerId>& RosterOf(const TeamSetup& ts) const
    {
        return ts.roster.empty() ? pack.GetTeam(ts.team).roster : ts.roster;
    }
    Status ReplaceInjured();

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
    int paNumber = 0;                // 타석 번호 (강우 중단·서스펜디드 재개 기준)
    std::array<int, 2> halfStartRuns{0, 0};
    bool called = false;
    double durationSec = 0.0;
    int totalPitches = 0;
    std::vector<PlayerId> injured; // 이 경기에서 다친 선수 (교체 대상)
    std::map<std::uint32_t, double> effortPitches; // 직접 투구 전력 투구의 추가 피로 (투구 수 환산)
};

bool GameRun::RollInjury(int team, PlayerId player, InjuryCauseCode cause, double prob)
{
    if (!setup.injuries.enabled || !player.IsValid() || IsHurt(player) || S().final) {
        return false;
    }
    const double chance = dm::Clamp(prob * setup.injuries.Multiplier(player), 0.0, 0.5);
    if (!R(Stream::Injury).Bernoulli(chance)) {
        return false;
    }
    injured.push_back(player);
    rm.Record(EventType::Injury, InjuryData{team, player, cause});
    return true;
}

// 다친 선수 교체: 타석의 타자 → 대타, 루상 주자 → 대주자, 수비 중 야수 → 대수비.
// 투수는 ManagePitching 이 강제 교체한다. 벤치가 비면 그대로 뛴다.
Status GameRun::ReplaceInjured()
{
    if (injured.empty()) {
        return Status::Success();
    }
    const GameState& gs = S();
    {
        const int team = gs.BattingTeam();
        const TeamState& t = gs.teams[static_cast<std::size_t>(team)];
        for (int b = 1; b <= 3; ++b) {
            const auto& r = gs.bases[static_cast<std::size_t>(b - 1)];
            if (!r || !IsHurt(r->player) || t.SlotOf(r->player) < 0 || r->player == t.pitcher) {
                continue;
            }
            const int slot = t.SlotOf(r->player);
            const Position pos = t.positions[static_cast<std::size_t>(slot)];
            PlayerId best;
            int bestSpd = -1;
            for (PlayerId id : Bench(team)) {
                if (Pl(id).Bat(BatAttr::Spd) > bestSpd) {
                    bestSpd = Pl(id).Bat(BatAttr::Spd);
                    best = id;
                }
            }
            if (best.IsValid()) {
                Status st = rm.Substitute(team, SubKind::PinchRunner, r->player, best, pos, true);
                if (!st) {
                    return st;
                }
            }
        }
        const PlayerId cur = gs.CurrentBatter();
        const int slot = t.SlotOf(cur);
        if (IsHurt(cur) && slot >= 0 && cur != t.pitcher) {
            PlayerId best;
            double bestOff = -1.0;
            for (PlayerId id : Bench(team)) {
                if (Offense(Pl(id)) > bestOff) {
                    bestOff = Offense(Pl(id));
                    best = id;
                }
            }
            if (best.IsValid()) {
                Status st = rm.Substitute(team, SubKind::PinchHitter, cur, best,
                                          t.positions[static_cast<std::size_t>(slot)], true);
                if (!st) {
                    return st;
                }
            }
        }
    }
    {
        const int team = gs.FieldingTeam();
        const TeamState& t = gs.teams[static_cast<std::size_t>(team)];
        for (std::size_t slot = 0; slot < 9; ++slot) {
            const Position pos = t.positions[slot];
            const PlayerId cur = t.order[slot];
            if (!IsHurt(cur) || pos == Position::DesignatedHitter || pos == Position::Pitcher || cur == t.pitcher) {
                continue;
            }
            PlayerId best;
            int bestSkill = -1;
            for (PlayerId id : Bench(team)) {
                if (Pl(id).PositionSkill(pos) > bestSkill) {
                    bestSkill = Pl(id).PositionSkill(pos);
                    best = id;
                }
            }
            if (best.IsValid()) {
                Status st = rm.Substitute(team, SubKind::Defensive, cur, best, pos, true);
                if (!st) {
                    return st;
                }
            }
        }
    }
    return Status::Success();
}

bool GameRun::Available(int team, PlayerId id) const
{
    const TeamState& t = S().teams[static_cast<std::size_t>(team)];
    const TeamSetup& ts = team == kAway ? setup.away : setup.home;
    return !t.IsRemoved(id) && t.pitcher != id && !Contains(ts.unavailable, id) && !IsHurt(id);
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
    const auto extra = effortPitches.find(a.pitcher.value);
    const double pitches = a.pitches + (extra == effortPitches.end() ? 0.0 : extra->second);
    return std::max(0.0, (pitches - limit) * p.fatiguePerPitch);
}

std::vector<PlayerId> GameRun::Bench(int team) const
{
    const TeamState& t = S().teams[static_cast<std::size_t>(team)];
    const TeamSetup& ts = team == kAway ? setup.away : setup.home;
    std::vector<PlayerId> out;
    for (PlayerId id : RosterOf(ts)) {
        if (Pl(id).role != domain::RegisteredRole::Pitcher && !t.IsInGame(id) && !t.IsRemoved(id) &&
            !Contains(ts.unavailable, id) && !IsHurt(id)) {
            out.push_back(id);
        }
    }
    return out;
}

// 교체 후에도 그 수비 위치를 맡을 벤치 선수가 남는지 (except = 이번에 투입할 선수)
bool GameRun::BenchCovers(int team, Position pos, PlayerId except) const
{
    if (pos == Position::DesignatedHitter || Pl(except).PositionSkill(pos) > 0) {
        return true;
    }
    for (PlayerId id : Bench(team)) {
        if (id != except && Pl(id).PositionSkill(pos) > 0) {
            return true;
        }
    }
    return false;
}

Status GameRun::OffensiveSubs()
{
    const GameState& gs = S();
    const int team = gs.BattingTeam();
    const int lead = gs.Lead(team);
    const bool human = setup.human != nullptr && setup.human->ControlsTactics(gs, team);
    const bool window = !(gs.inning < 7 || lead > 3 || lead < -3); // AI 가 교체를 검토하는 상황
    if (!window && !human) {
        return Status::Success();
    }
    random::Rng& ai = R(Stream::AI);
    const TeamState& t = gs.teams[static_cast<std::size_t>(team)];
    // 대주자: 1·2루의 느린 주자, 동점·1점 차 이내 추격 또는 리드
    int aiBase = 0;
    PlayerId aiRunner;
    if (window && lead >= -2 && lead <= 1) {
        for (int b = 2; b >= 1; --b) {
            const auto& runner = gs.bases[static_cast<std::size_t>(b - 1)];
            if (!runner) {
                continue;
            }
            const PlayerId out = runner->player;
            const int slot = t.SlotOf(out);
            if (slot < 0 || out == t.pitcher) {
                continue;
            }
            const Position pos = t.positions[static_cast<std::size_t>(slot)];
            PlayerId best;
            int bestSpd = Pl(out).Bat(BatAttr::Spd) + static_cast<int>(p.pinchRunMinSpdGap);
            for (PlayerId id : Bench(team)) {
                if (Pl(id).Bat(BatAttr::Spd) >= bestSpd && BenchCovers(team, pos, id)) {
                    bestSpd = Pl(id).Bat(BatAttr::Spd);
                    best = id;
                }
            }
            if (best.IsValid() && ai.Bernoulli(p.pinchRunRate)) {
                aiBase = b;
                aiRunner = best;
            }
            break; // 한 타석에 대주자 1명까지
        }
    }
    int runBase = aiBase;
    PlayerId runIn = aiRunner;
    if (human) {
        SubPrompt q;
        q.state = &gs;
        q.team = team;
        q.kind = SubKindPrompt::PinchRunner;
        q.base = aiBase;
        q.aiChoice = aiRunner;
        q.bench = Bench(team);
        const SubOrder o = setup.human->ChooseSub(q);
        runBase = 0;
        runIn = PlayerId{};
        if (o.player.IsValid() && o.base >= 1 && o.base <= 3 && gs.bases[static_cast<std::size_t>(o.base - 1)] &&
            std::find(q.bench.begin(), q.bench.end(), o.player) != q.bench.end()) {
            const PlayerId out = gs.bases[static_cast<std::size_t>(o.base - 1)]->player;
            if (t.SlotOf(out) >= 0 && out != t.pitcher) {
                runBase = o.base;
                runIn = o.player;
            }
        }
    }
    if (runIn.IsValid()) {
        const PlayerId out = gs.bases[static_cast<std::size_t>(runBase - 1)]->player;
        const Position pos = t.positions[static_cast<std::size_t>(t.SlotOf(out))];
        Status st = rm.Substitute(team, SubKind::PinchRunner, out, runIn, pos, false);
        if (!st) {
            return st;
        }
    }
    // 대타: 약한 타자 대신 벤치의 강한 타자
    const PlayerId cur = gs.CurrentBatter();
    const int slot = t.SlotOf(cur);
    if (slot < 0 || (cur == t.pitcher && !human)) {
        return Status::Success();
    }
    const Position pos = t.positions[static_cast<std::size_t>(slot)];
    PlayerId hitIn;
    if (window && cur != t.pitcher) {
        PlayerId best;
        // 좌우 상성 기준 (현재 투수의 손)
        const domain::Hand hand = Pl(gs.CurrentPitcher()).throws;
        double bestOff = OffenseVs(Pl(cur), hand) + p.pinchHitMinGap;
        for (PlayerId id : Bench(team)) {
            if (OffenseVs(Pl(id), hand) >= bestOff && BenchCovers(team, pos, id)) {
                bestOff = OffenseVs(Pl(id), hand);
                best = id;
            }
        }
        const double urgency = (gs.RunnersOn() > 0 ? 1.0 : 0.6) * (gs.inning >= 8 ? 1.0 : 0.7);
        if (best.IsValid() && ai.Bernoulli(dm::Clamp(p.pinchHitRate * urgency, 0.0, 1.0))) {
            hitIn = best;
        }
    }
    if (human) {
        SubPrompt q;
        q.state = &gs;
        q.team = team;
        q.kind = SubKindPrompt::PinchHitter;
        q.current = cur;
        q.aiChoice = hitIn;
        q.bench = Bench(team);
        const SubOrder o = setup.human->ChooseSub(q);
        hitIn = (o.player.IsValid() && std::find(q.bench.begin(), q.bench.end(), o.player) != q.bench.end())
                    ? o.player
                    : PlayerId{};
    }
    if (hitIn.IsValid()) {
        return rm.Substitute(team, SubKind::PinchHitter, cur, hitIn, pos, false);
    }
    return Status::Success();
}
Status GameRun::DefensiveSubs()
{
    const GameState& gs = S();
    const int team = gs.FieldingTeam();
    const TeamState& t = gs.teams[static_cast<std::size_t>(team)];
    random::Rng& ai = R(Stream::AI);
    const int lead = gs.Lead(team);
    for (std::size_t slot = 0; slot < 9; ++slot) {
        const Position pos = t.positions[slot];
        const PlayerId cur = t.order[slot];
        if (pos == Position::DesignatedHitter || pos == Position::Pitcher || cur == t.pitcher) {
            continue;
        }
        const int curSkill = Pl(cur).PositionSkill(pos);
        // 수비 불가 선수(대타·대주자가 들어간 자리)는 반드시, 경기 후반 리드 시 핵심 위치는 수비 강화
        const bool mustFix = curSkill == 0;
        const bool keyPos = pos == Position::Catcher || pos == Position::Shortstop || pos == Position::SecondBase ||
                            pos == Position::CenterField;
        const bool lateLead = gs.inning >= 8 && lead >= 1 && lead <= 3 && keyPos;
        if (!mustFix && !lateLead) {
            continue;
        }
        PlayerId best;
        int bestSkill = mustFix ? 0 : curSkill + static_cast<int>(p.defensiveSubMinGap) - 1;
        for (PlayerId id : Bench(team)) {
            if (Pl(id).PositionSkill(pos) > bestSkill) {
                bestSkill = Pl(id).PositionSkill(pos);
                best = id;
            }
        }
        if (!best.IsValid() || (!mustFix && !ai.Bernoulli(p.defensiveSubRate))) {
            continue;
        }
        Status st = rm.Substitute(team, SubKind::Defensive, cur, best, pos, false);
        if (!st) {
            return st;
        }
    }
    return Status::Success();
}

Status GameRun::ManagePitching()
{
    const int def = S().FieldingTeam();
    const TeamState& t = S().teams[static_cast<std::size_t>(def)];
    const PitcherAppearance& app = S().appearances[static_cast<std::size_t>(S().currentAppearance[static_cast<std::size_t>(def)])];
    const domain::ManagerProfile& mgr = pack.GetTeam(t.team).manager;
    const bool mustChange = t.IsRemoved(t.pitcher) || IsHurt(t.pitcher);
    const bool inningStart = S().outs == 0 && S().RunnersOn() == 0;
    bool change = mustChange;
    if (!change && app.battersFaced >= 1) {
        const Player& pl = Pl(app.pitcher);
        if (app.starter) {
            const double staLimit = p.staminaBasePitches + p.staminaPerPoint * (pl.Pit(PitAttr::Sta) - 50) + 15.0;
            // 감독 한도도 체력에 따라 늘고 준다 (체력 좋은 선발은 더 길게)
            const double mgrLimit = mgr.starterPitchLimit + 0.5 * p.staminaPerPoint * (pl.Pit(PitAttr::Sta) - 50);
            const double limit = std::min(mgrLimit, staLimit) - 10.0 * (mgr.quickHook - 0.5);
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
    // 직접 작전: AI 결정(같은 난수 소비)을 추천으로 묻고 사람 결정으로 덮어쓴다 (18 §3)
    PlayerId humanNext;
    if (setup.human != nullptr && setup.human->ControlsTactics(S(), def)) {
        PitchingPrompt q;
        q.state = &S();
        q.team = def;
        q.current = t.pitcher;
        q.pitches = app.pitches;
        q.fatigue = Fatigue(app);
        q.runsAllowed = app.runsAllowed;
        q.mustChange = mustChange;
        q.aiChange = change;
        q.aiReliever = change ? ChooseReliever(def) : PlayerId{};
        q.moundVisitAllowed = app.visitsThisInning == 0 && app.battersFaced >= 1 && !mustChange;
        if (!change) {
            q.aiMoundVisit = S().RunnersOn() >= 2 && app.visitsThisInning == 0 && app.battersFaced >= 1 &&
                             R(Stream::AI).Bernoulli(p.moundVisitRate);
        }
        const TeamSetup& ts = def == kAway ? setup.away : setup.home;
        for (PlayerId id : RosterOf(ts)) {
            if (Pl(id).role != domain::RegisteredRole::Fielder && Available(def, id) && !t.IsInGame(id)) {
                q.options.push_back(id);
            }
        }
        const PitchingOrder o = setup.human->ChoosePitching(q);
        if (!o.change && !mustChange) {
            if (o.moundVisit && q.moundVisitAllowed) {
                auto v = rm.MoundVisit(def);
                if (!v) {
                    return v.GetError();
                }
                durationSec += p.moundVisitSec;
            }
            return Status::Success();
        }
        change = true;
        if (o.reliever.IsValid() && std::find(q.options.begin(), q.options.end(), o.reliever) != q.options.end()) {
            humanNext = o.reliever;
        }
    } else if (!change) {
        // 위기 상황 마운드 방문 (이닝당 1회)
        if (S().RunnersOn() >= 2 && app.visitsThisInning == 0 && app.battersFaced >= 1 &&
            R(Stream::AI).Bernoulli(p.moundVisitRate)) {
            auto v = rm.MoundVisit(def);
            if (!v) {
                return v.GetError();
            }
            durationSec += p.moundVisitSec;
        }
        return Status::Success();
    }
    PlayerId next = humanNext.IsValid() ? humanNext : ChooseReliever(def);
    if (!next.IsValid() && mustChange) {
        // 투수 소진: 벤치 야수가 마운드에 오른다 (투구 능력이 가장 나은 선수)
        double best = -1e9;
        for (PlayerId id : Bench(def)) {
            const double q = PitchQuality(Pl(id));
            if (q > best) {
                best = q;
                next = id;
            }
        }
        if (!next.IsValid()) {
            if (!t.IsRemoved(t.pitcher)) {
                return Status::Success(); // 대신할 선수가 아무도 없으면 (부상) 투수가 계속 던진다
            }
            return MakeError(ErrorCode::Internal, "교체할 투수가 없음");
        }
    }
    if (!next.IsValid()) {
        return Status::Success();
    }
    // 더블 스위치: 지명타자가 없고 투수 타순이 다음 공격 3타자 안에 오면, 방금 타격을 마친 야수 자리에 새 투수를
    if (!t.dhActive && Pl(next).role == domain::RegisteredRole::Pitcher && !t.IsRemoved(t.pitcher)) {
        int pitcherSlot = -1;
        for (int i = 0; i < 9; ++i) {
            pitcherSlot = t.positions[static_cast<std::size_t>(i)] == Position::Pitcher ? i : pitcherSlot;
        }
        const int dueIn = (pitcherSlot - t.nextSlot + 9) % 9;
        if (pitcherSlot >= 0 && dueIn <= 2) {
            const int outSlot = (t.nextSlot + 8) % 9; // 가장 늦게 돌아오는 타순
            const PlayerId outFielder = t.order[static_cast<std::size_t>(outSlot)];
            const Position pos = t.positions[static_cast<std::size_t>(outSlot)];
            PlayerId sub;
            int bestSkill = 0;
            if (outSlot != pitcherSlot && pos != Position::Pitcher && pos != Position::DesignatedHitter) {
                for (PlayerId id : Bench(def)) {
                    if (Pl(id).PositionSkill(pos) > bestSkill) {
                        bestSkill = Pl(id).PositionSkill(pos);
                        sub = id;
                    }
                }
            }
            if (sub.IsValid() && R(Stream::AI).Bernoulli(p.doubleSwitchRate)) {
                if (rm.DoubleSwitch(def, next, outFielder, sub)) {
                    durationSec += p.pitchingChangeSec;
                    return Status::Success();
                }
                // 규칙상 불가하면 일반 투수 교체
            }
        }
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
    if (setup.human != nullptr) {
        if (setup.human->ControlsRunning(st, st.BattingTeam())) {
            c.advance = setup.human;
        }
        if (setup.human->ControlsTactics(st, st.FieldingTeam())) {
            c.alignment = setup.human->Alignment(st, st.FieldingTeam());
        }
    }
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
    if (setup.script != nullptr) {
        SendScript(Context(), play);
    }
    if (kind == PlayKind::StolenBase || kind == PlayKind::WildPitch || kind == PlayKind::PassedBall) {
        clock.OnRunnerAdvanced();
    }
    return Diagnose(rm.ApplyPlay(play), S(), play);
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
    // 견제: 1루 주자 (2루 비었을 때)
    if (st.bases[0] && !st.bases[1]) {
        const Player& r1 = Pl(st.bases[0]->player);
        const Player& pit = Pl(st.CurrentPitcher());
        const double attempt = p.pickoffAttemptRate * (1.0 + 0.5 * Dev(r1.Bat(BatAttr::Stl)));
        bool pickoff = R(Stream::AI).Bernoulli(dm::Clamp(attempt, 0.0, 0.5));
        if (setup.human != nullptr && setup.human->ControlsTactics(st, st.FieldingTeam())) {
            pickoff = setup.human->ChoosePickoff(st, st.FieldingTeam(), pickoff);
        }
        if (pickoff) {
            consumed = true;
            durationSec += p.pickoffSec;
            const double outProb =
                p.pickoffOutRate * dm::Exp(0.8 * Dev(pit.Pit(PitAttr::Hld)) - 0.8 * Dev(r1.Bat(BatAttr::Brs)));
            const bool out = run.Bernoulli(dm::Clamp(outProb, 0.0, 0.3));
            rm.Record(EventType::PickoffAttempt, PickoffData{pit.id, 1, out});
            if (!out && setup.script != nullptr) {
                PlayResult safe;
                safe.kind = PlayKind::Pickoff;
                SendScript(Context(), safe);
            }
            if (clock.OnDisengagement(out) == rules::ClockPenalty::Balk) {
                return rm.ApplyBalk(); // 퓨처스: 투수판 이탈 한도 초과
            }
            if (out) {
                return ApplyRunnerPlay(PlayKind::Pickoff, {OutMove(1, 1, OutKind::Tag)},
                                       {{Position::Pitcher, CreditKind::Assist},
                                        {Position::FirstBase, CreditKind::Putout}});
            }
            return Status::Success();
        }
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
    bool steal = R(Stream::AI).Bernoulli(dm::Clamp(attempt, 0.0, 0.5));
    if (setup.human != nullptr && setup.human->ControlsTactics(st, st.BattingTeam())) {
        steal = setup.human->ChooseSteal(st, st.BattingTeam(), from, steal);
    }
    if (!steal) {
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
    RollInjury(st.BattingTeam(), runner.id, InjuryCauseCode::Running, setup.injuries.runningPerPlay);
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
    // 직접 타격의 번트 방향 (자동 경기·방향 없음은 0 = 투수 앞, 판정 그대로)
    const int dir = (ctx.swingInput != nullptr && ctx.swingInput->human && !ctx.swingInput->neutral)
                        ? std::clamp(ctx.swingInput->buntDir, -1, 1)
                        : 0;
    double dirLogit = 0.0;
    if (dir != 0) {
        // 2루 주자가 있으면 3루 쪽(3루수가 나오게 해 3루를 비움), 1루 주자만 있으면 1루 쪽(1루수가 주자를 묶고 있음)
        const int good = S().bases[1] ? -1 : 1;
        dirLogit = dir == good ? p.inputBuntGoodDirLogit : p.inputBuntBadDirLogit;
    }
    const double success =
        dm::Sigmoid(p.buntSuccessLogit + p.buntSkillCoef * Dev(ctx.batter->Bat(BatAttr::Bnt)) + dirLogit);
    const Position fielder = dir < 0 ? Position::ThirdBase : (dir > 0 ? Position::FirstBase : Position::Pitcher);
    PlayResult play;
    play.bunt = true;
    play.battedBall = BattedBallType::GroundBall;
    const double u = rf.NextDouble01();
    if (u < success) { // 희생번트 성공: 타자 아웃, 밀려나는 주자만 한 루씩 (3루 주자는 만루가 아니면 머문다)
        play.moves.push_back(OutMove(kBatter, 1, OutKind::Force, 3000));
        const auto& b = S().bases;
        const bool move1 = b[0].has_value();
        const bool move2 = b[1].has_value() && (move1 || !b[2].has_value());
        const bool move3 = b[2].has_value() && move1 && b[1].has_value();
        if (move3) {
            play.moves.push_back(Move(3, 4, 2000));
        }
        if (move2) {
            play.moves.push_back(Move(2, 3, 2000));
        }
        if (move1) {
            play.moves.push_back(Move(1, 2, 2000));
        }
        // 1루 쪽 번트는 1루수가 잡아 1루 커버에 들어온 2루수에게
        play.credits = {{fielder, CreditKind::Assist},
                        {fielder == Position::FirstBase ? Position::SecondBase : Position::FirstBase, CreditKind::Putout}};
    } else if (u < success + (1.0 - success) * 0.5) { // 선행 주자 포스 아웃
        const int lead = S().bases[1] ? 2 : 1;
        const bool forced = lead == 1 || S().bases[0].has_value();
        play.moves.push_back(Move(kBatter, 1, 3000));
        play.moves.push_back(OutMove(lead, lead + 1, forced ? OutKind::Force : OutKind::Tag, 1800));
        if (lead == 2 && S().bases[0]) {
            play.moves.push_back(Move(1, 2, 2000));
            if (S().bases[2]) { // 만루: 3루 주자도 밀려 득점
                play.moves.push_back(Move(3, 4, 1500));
            }
        }
        // 3루 포스는 3루수가 직접 잡으면 유격수가 3루 커버
        const Position cover = lead == 2 ? (fielder == Position::ThirdBase ? Position::Shortstop : Position::ThirdBase)
                                         : Position::Shortstop;
        play.credits = {{fielder, CreditKind::Assist}, {cover, CreditKind::Putout}};
    } else { // 번트 뜬공
        play.battedBall = BattedBallType::PopUp;
        play.moves.push_back(OutMove(kBatter, 1, OutKind::Fly, 1500));
        play.credits = {{Position::Catcher, CreditKind::Putout}};
    }
    auto r = rm.ApplyPitch(PitchCall::InPlay);
    if (!r) {
        return r.GetError();
    }
    SendScript(ctx, play, nullptr, dir);
    return Diagnose(rm.ApplyPlay(play), S(), play);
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

    // AI 결정은 사람 차례여도 먼저 만든다 (같은 난수 소비 → 추천으로 제시, 18 §2)
    PitchDecision decision = model.DecidePitch(ctx, R(Stream::AI));
    PitchInput pitchInput;
    if (setup.human != nullptr && setup.human->ControlsPitching(st, st.FieldingTeam())) {
        PitchPrompt prompt;
        prompt.state = &st;
        prompt.pitcher = ctx.pitcher->id;
        prompt.batter = ctx.batter->id;
        prompt.batterLeft = ctx.batterLeft;
        prompt.fatigue = ctx.fatigue;
        prompt.zone = ctx.zone;
        prompt.suggestion = decision;
        prompt.arsenal = ctx.pitcher->arsenal;
        prompt.fastballKmh = ctx.pitcher->fastballKmh;
        const HumanPitch hp = setup.human->ChoosePitch(prompt);
        decision = hp.decision;
        if (decision.arsenalIndex >= ctx.pitcher->arsenal.size()) {
            decision.arsenalIndex = 0;
        }
        decision.targetX = dm::Clamp(decision.targetX, -150.0, 150.0);
        decision.targetZ = dm::Clamp(decision.targetZ, -50.0, 250.0);
        pitchInput = hp.input;
        pitchInput.human = true;
        ctx.pitchInput = &pitchInput;
        if (pitchInput.fullEffort && !pitchInput.neutral) {
            effortPitches[ctx.pitcher->id.value] += p.inputEffortFatiguePitches;
        }
    }
    const PitchOutcome pitch = model.ResolvePitch(ctx, decision, pitchRng);
    ctx.pitchInput = nullptr;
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
    if (setup.injuries.enabled) {
        const auto& app = st.appearances[static_cast<std::size_t>(st.currentAppearance[static_cast<std::size_t>(st.FieldingTeam())])];
        RollInjury(st.FieldingTeam(), ctx.pitcher->id, InjuryCauseCode::Pitching,
                   setup.injuries.pitchingPerPitch * (1.0 + setup.injuries.pitchingFatigueMult * Fatigue(app)));
    }

    rules::PlateCrossing crossing{pitch.plateX, pitch.plateZ, pitch.plateX, pitch.plateZ - 3.0};
    const bool inZone = rules::IsAbsStrike(crossing, ctx.batter->heightCm, rs.abs);
    const bool dirt = pitch.plateZ < ctx.zone.bottomCm - 15.0;
    PitchResultData result;
    result.absJudged = rs.abs.enabled;
    result.zoneTopCm = ctx.zone.topCm;
    result.zoneBottomCm = ctx.zone.bottomCm;

    // 몸에 맞는 공
    const double insideDist = (ctx.batterLeft ? pitch.plateX : -pitch.plateX) - ctx.zone.halfWidthCm;
    if (insideDist > 6.0 && pitchRng.Bernoulli(dm::Clamp(p.hitByPitchRate * (insideDist - 6.0) / 20.0, 0.0, 0.9))) {
        result.call = PitchCall::HitByPitch;
        const int battingTeam = st.BattingTeam();
        auto r = rm.ApplyPitch(result);
        if (r) {
            RollInjury(battingTeam, ctx.batter->id, InjuryCauseCode::HitByPitch, setup.injuries.hitByPitch);
        }
        return r ? Status::Success() : Status(r.GetError());
    }

    // 번트 작전 (도루 등으로 주자 상황이 바뀌면 해제)
    if (buntMode && ((!st.bases[0] && !st.bases[1]) || st.bases[2])) {
        buntMode = false;
    }
    random::Rng& swingRng = R(Stream::Swing);
    // AI 타격 결정: 번트 작전 중(2스트라이크 전)이면 칠 만한 공에 번트, 아니면 지켜본다. 그 밖에는 스윙 판단.
    SwingChoice choice = SwingChoice::Take;
    bool needSwingRoll = true;
    if (buntMode && st.strikes < 2) {
        const double outside = std::max(0.0, std::abs(pitch.plateX) - ctx.zone.halfWidthCm);
        choice = (inZone || outside < 8.0) ? SwingChoice::Bunt : SwingChoice::Take;
        needSwingRoll = false;
    }
    if (needSwingRoll) {
        choice = model.DecideSwing(ctx, pitch, inZone, swingRng) ? SwingChoice::Swing : SwingChoice::Take;
    }
    // 직접 타격: AI 결정은 추천, 사람 응답으로 덮어쓴다 (18 §3)
    SwingInput swingInput;
    if (setup.human != nullptr && setup.human->ControlsBatting(st, st.BattingTeam())) {
        SwingPrompt prompt;
        prompt.state = &st;
        prompt.pitcher = ctx.pitcher->id;
        prompt.batter = ctx.batter->id;
        prompt.batterLeft = ctx.batterLeft;
        prompt.zone = ctx.zone;
        prompt.pitch = pitch;
        prompt.inZone = inZone;
        prompt.flightMs = PitchFlightMs(pitch.speedKmh);
        prompt.aiSwing = choice == SwingChoice::Swing;
        prompt.aiChoice = choice;
        prompt.buntAllowed = (st.bases[0].has_value() || st.bases[1].has_value()) && !st.bases[2].has_value();
        const HumanSwing hs = setup.human->ChooseSwing(prompt);
        choice = hs.choice;
        if (choice == SwingChoice::Bunt && !prompt.buntAllowed) {
            choice = SwingChoice::Take;
        }
        swingInput = hs.input;
        swingInput.human = true;
        ctx.swingInput = &swingInput;
    }
    if (choice == SwingChoice::Bunt) {
        if (swingRng.Bernoulli(0.55)) {
            return BuntPlay(ctx);
        }
        result.call = PitchCall::FoulBunt;
        auto r = rm.ApplyPitch(result);
        return r ? Status::Success() : Status(r.GetError());
    }
    const bool swing = choice == SwingChoice::Swing;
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
            BattedBallData ball = model.ResolveBattedBall(ctx, pitch, inZone, R(Stream::BattedBall));
            // 수비 판정을 먼저 해서 OAA 필드를 타구 이벤트에 싣는다 (다른 난수 스트림이라 결과 불변)
            const PlayResult play = model.ResolveFielding(ctx, ball, R(Stream::Fielding), R(Stream::Running));
            ball.fieldable = play.fieldable;
            ball.responsibleFielder = play.responsibleFielder;
            ball.expectedOut = play.expectedOut;
            rm.Record(EventType::BattedBall, ball);
            SendScript(ctx, play, &ball);
            const int battingTeam = st.BattingTeam();
            const int fieldingTeam = st.FieldingTeam();
            const PlayerId fielder =
                play.responsibleFielder != Position::DesignatedHitter ? st.Defense().FielderAt(play.responsibleFielder)
                                                                       : PlayerId{};
            Status applied = Diagnose(rm.ApplyPlay(play), S(), play);
            if (applied && setup.injuries.enabled) {
                RollInjury(battingTeam, ctx.batter->id, InjuryCauseCode::Running, setup.injuries.runningPerPlay);
                RollInjury(fieldingTeam, fielder, InjuryCauseCode::Fielding, setup.injuries.fieldingPerBip);
            }
            return applied;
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
            SendScript(ctx, k);
            return Diagnose(rm.ApplyPlay(k), S(), k);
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

void GameRun::ApplyUserStarter(TeamPlan& plan, const TeamSetup& ts) const
{
    const PlayerId id = ts.userStarter;
    if (!id.IsValid() || plan.lineup.pitcher == id) {
        return;
    }
    if (!Contains(RosterOf(ts), id) || Contains(ts.unavailable, id) || !Pl(id).CanPitch()) {
        return; // 출전 불가 → AI 로테이션
    }
    const PlayerId old = plan.lineup.pitcher;
    plan.lineup.pitcher = id;
    plan.bullpen.erase(std::remove(plan.bullpen.begin(), plan.bullpen.end(), id), plan.bullpen.end());
    for (std::size_t k = 0; k < 9; ++k) {
        if (plan.lineup.order[k] == old && plan.lineup.positions[k] == Position::Pitcher) {
            plan.lineup.order[k] = id;
        }
    }
}

void GameRun::ApplyUserLineup(TeamPlan& plan, const TeamSetup& ts, bool dh) const
{
    if (!ts.userLineup) {
        return;
    }
    const auto& roster = RosterOf(ts);
    std::vector<Position> need = {Position::Catcher,   Position::FirstBase, Position::SecondBase,
                                  Position::ThirdBase, Position::Shortstop, Position::LeftField,
                                  Position::CenterField, Position::RightField,
                                  dh ? Position::DesignatedHitter : Position::Pitcher};
    std::vector<PlayerId> seen;
    for (std::size_t k = 0; k < 9; ++k) {
        const Position pos = ts.userPositions[k];
        if (pos != Position::Pitcher) {
            const PlayerId id = ts.userOrder[k];
            if (!id.IsValid() || !Contains(roster, id) || Contains(ts.unavailable, id) || Contains(seen, id) ||
                id == plan.lineup.pitcher) {
                return; // 출전 불가·중복 → AI 라인업
            }
            seen.push_back(id);
        }
        const auto it = std::find(need.begin(), need.end(), pos);
        if (it == need.end()) {
            return; // 포지션 중복·DH 규정 불일치
        }
        need.erase(it);
    }
    for (std::size_t k = 0; k < 9; ++k) {
        plan.lineup.positions[k] = ts.userPositions[k];
        plan.lineup.order[k] = ts.userPositions[k] == Position::Pitcher ? plan.lineup.pitcher : ts.userOrder[k];
    }
    // 라인업에 든 선수는 불펜에서 뺀다 (긴급 야수 투수)
    for (PlayerId id : seen) {
        plan.bullpen.erase(std::remove(plan.bullpen.begin(), plan.bullpen.end(), id), plan.bullpen.end());
    }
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
    // 출전 가능 인원 검사: 야수 (지명타자면 9명, 아니면 8명) + 투수 1명 이상
    for (const TeamSetup* ts : {&setup.away, &setup.home}) {
        int hitters = 0;
        int pitchers = 0;
        for (PlayerId id : RosterOf(*ts)) {
            if (std::find(ts->unavailable.begin(), ts->unavailable.end(), id) != ts->unavailable.end()) {
                continue;
            }
            (pack.GetPlayer(id).role == domain::RegisteredRole::Pitcher ? pitchers : hitters) += 1;
        }
        if (hitters + pitchers < (dh ? 9 : 8) + 1 || pitchers < 1) {
            return MakeError(ErrorCode::ValidationError, pack.GetTeam(ts->team).nameKo + ": 출전 가능 인원 부족 (야수 " +
                                                             std::to_string(hitters) + ", 투수 " +
                                                             std::to_string(pitchers) + ")");
        }
    }
    // 선발 투수를 먼저 정하고 (손과 무관), 상대 선발의 손에 맞춰 라인업을 짠다 (플래툰)
    plans[kAway] = BuildTeamPlan(pack, RosterOf(setup.away), setup.away.unavailable, setup.away.rotationSlot, dh,
                                 domain::Hand::Right, setup.away.lineupBonus);
    plans[kHome] = BuildTeamPlan(pack, RosterOf(setup.home), setup.home.unavailable, setup.home.rotationSlot, dh,
                                 domain::Hand::Right, setup.home.lineupBonus);
    ApplyUserStarter(plans[kAway], setup.away);
    ApplyUserStarter(plans[kHome], setup.home);
    const domain::Hand awayStarterHand = Pl(plans[kAway].lineup.pitcher).throws;
    const domain::Hand homeStarterHand = Pl(plans[kHome].lineup.pitcher).throws;
    plans[kAway] = BuildTeamPlan(pack, RosterOf(setup.away), setup.away.unavailable, setup.away.rotationSlot, dh,
                                 homeStarterHand, setup.away.lineupBonus);
    plans[kHome] = BuildTeamPlan(pack, RosterOf(setup.home), setup.home.unavailable, setup.home.rotationSlot, dh,
                                 awayStarterHand, setup.home.lineupBonus);
    for (int side = 0; side < 2; ++side) {
        const TeamSetup& ts = side == kAway ? setup.away : setup.home;
        ApplyUserStarter(plans[static_cast<std::size_t>(side)], ts);
        ApplyUserLineup(plans[static_cast<std::size_t>(side)], ts, dh);
    }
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
            halfStartRuns = {S().teams[kAway].runs, S().teams[kHome].runs};
            durationSec += p.inningBreakSec;
            st = DefensiveSubs();
            if (!st) {
                return st.GetError();
            }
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
                // 경기 중 강우 중단 (05 §5)
                ++paNumber;
                if (setup.rainStopPerPa > 0.0 && R(Stream::Weather).Bernoulli(setup.rainStopPerPa) &&
                    paNumber > setup.resumeAfterPa) {
                    const GameState& gs = S();
                    const int minInn = rs.game.calledGameMinInnings;
                    const bool official = gs.inning - 1 >= minInn ||
                                          (gs.half == Half::Bottom && gs.inning >= minInn && gs.Lead(kHome) > 0);
                    // 미완료 이닝 초에 원정팀이 동점·역전 (홈팀 반격 전) → 서스펜디드 (OBR 7.02(a)(4))
                    const bool visitorTookLeadInIncompleteTop =
                        gs.half == Half::Top && gs.inning - 1 >= minInn &&
                        halfStartRuns[kAway] <= halfStartRuns[kHome] && gs.teams[kAway].runs >= gs.teams[kHome].runs &&
                        gs.teams[kAway].runs > halfStartRuns[kAway];
                    if (setup.suspendedOnly || (official && visitorTookLeadInIncompleteTop)) {
                        GameSummary s;
                        s.suspended = true;
                        s.suspendedAtPa = paNumber;
                        return s;
                    }
                    st = rm.CallGame();
                    if (!st) {
                        return st.GetError();
                    }
                    called = true;
                    break;
                }
                st = ReplaceInjured();
                if (!st) {
                    return st.GetError();
                }
                if (setup.human != nullptr) {
                    setup.human->OnPlateAppearanceStart(S()); // 화면 동기화 (관전 속도·작전 지시 시점)
                }
                st = ManagePitching();
                if (!st) {
                    return st.GetError();
                }
                st = OffensiveSubs();
                if (!st) {
                    return st.GetError();
                }
                const GameState& gs = S();
                auto& tf = timesFaced[{gs.CurrentPitcher().value, gs.CurrentBatter().value}];
                ++tf;
                const Player& batter = Pl(gs.CurrentBatter());
                const int lead = gs.Lead(gs.BattingTeam());
                // 고의4구: 7회 이후, 1루 비고 득점권 주자, 강타자, 접전
                bool ibb = gs.inning >= 7 && !gs.bases[0] && (gs.bases[1] || gs.bases[2]) && Offense(batter) >= 62.0 &&
                           std::abs(lead) <= 2 && R(Stream::AI).Bernoulli(0.3);
                if (setup.human != nullptr && setup.human->ControlsTactics(gs, gs.FieldingTeam())) {
                    ibb = setup.human->ChooseIntentionalWalk(gs, gs.FieldingTeam(), ibb);
                }
                if (ibb) {
                    st = rm.ApplyIntentionalWalk();
                    if (!st) {
                        return st.GetError();
                    }
                    continue;
                }
                // 희생번트: 무사(또는 1사) 1루·2루·1·2루, 3점 차 이내. 접전·경기 후반·약한 타자일수록 자주
                const double buntTendency = pack.GetTeam(gs.Offense().team).manager.buntTendency;
                const bool buntBases = (gs.bases[0] || gs.bases[1]) && !gs.bases[2];
                if (setup.human != nullptr && setup.human->ControlsTactics(gs, gs.BattingTeam())) {
                    bool aiBunt = false;
                    if (buntBases && gs.outs <= 1 && std::abs(lead) <= 3) {
                        double pb = p.buntAttemptRate * buntTendency * 2.0;
                        pb *= gs.outs == 0 ? 1.0 : 0.25;
                        pb *= gs.inning >= 7 ? 1.6 : 1.0;
                        pb *= std::abs(lead) <= 1 ? 1.4 : 0.6;
                        pb *= dm::Clamp(1.0 + (52.0 - Offense(batter)) / 10.0, 0.2, 2.5);
                        aiBunt = R(Stream::AI).Bernoulli(dm::Clamp(pb, 0.0, 0.9));
                    }
                    buntMode = setup.human->ChooseBunt(gs, gs.BattingTeam(), aiBunt, buntBases) && buntBases;
                } else if (buntBases && gs.outs <= 1 && std::abs(lead) <= 3) {
                    double pb = p.buntAttemptRate * buntTendency * 2.0;
                    pb *= gs.outs == 0 ? 1.0 : 0.25;
                    pb *= gs.inning >= 7 ? 1.6 : 1.0;
                    pb *= std::abs(lead) <= 1 ? 1.4 : 0.6;
                    pb *= dm::Clamp(1.0 + (52.0 - Offense(batter)) / 10.0, 0.2, 2.5);
                    if (R(Stream::AI).Bernoulli(dm::Clamp(pb, 0.0, 0.9))) {
                        buntMode = true;
                    }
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
    sum.called = called && !S().noGame;
    sum.noGame = S().noGame;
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
