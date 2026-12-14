#include "kbu/match/box_score.hpp"

#include <cstdio>
#include <map>

namespace kbu::match {
namespace {

int BattingTeam(const EventSnapshot& s)
{
    return s.half == Half::Top ? kAway : kHome;
}

int FieldingTeam(const EventSnapshot& s)
{
    return s.half == Half::Top ? kHome : kAway;
}

template <typename... Args>
std::string Fmt(const char* fmt, Args... args)
{
    char buf[256];
    std::snprintf(buf, sizeof(buf), fmt, args...);
    return buf;
}

} // namespace

const BatterLine* BoxScore::FindBatter(PlayerId id) const
{
    for (const auto& b : batters) {
        if (b.player == id) {
            return &b;
        }
    }
    return nullptr;
}

const PitcherLine* BoxScore::FindPitcher(PlayerId id) const
{
    for (const auto& p : pitchers) {
        if (p.player == id) {
            return &p;
        }
    }
    return nullptr;
}

BatterLine& BoxScoreBuilder::Batter(PlayerId id, int team)
{
    for (auto& b : box.batters) {
        if (b.player == id) {
            return b;
        }
    }
    box.batters.push_back(BatterLine{});
    box.batters.back().player = id;
    box.batters.back().team = team;
    return box.batters.back();
}

PitcherLine& BoxScoreBuilder::Pitcher(PlayerId id, int team)
{
    for (auto& p : box.pitchers) {
        if (p.player == id) {
            return p;
        }
    }
    box.pitchers.push_back(PitcherLine{});
    box.pitchers.back().player = id;
    box.pitchers.back().team = team;
    return box.pitchers.back();
}

FielderLine& BoxScoreBuilder::Fielder(PlayerId id, int team)
{
    for (auto& f : box.fielders) {
        if (f.player == id) {
            return f;
        }
    }
    box.fielders.push_back(FielderLine{});
    box.fielders.back().player = id;
    box.fielders.back().team = team;
    return box.fielders.back();
}

void BoxScoreBuilder::OnEvent(const GameEvent& e)
{
    const EventSnapshot& s = e.snap;
    switch (e.type) {
    case EventType::GameStart: {
        const auto& d = std::get<GameStartData>(e.data);
        box.teams[kAway].team = d.away;
        box.teams[kHome].team = d.home;
        box.seed = d.seed;
        box.temperatureC = d.temperatureC;
        break;
    }
    case EventType::LineupSet: {
        const auto& d = std::get<LineupData>(e.data);
        for (std::size_t i = 0; i < d.order.size(); ++i) {
            BatterLine& b = Batter(d.order[i], d.team);
            b.slot = static_cast<int>(i);
            b.position = d.positions[i];
        }
        Pitcher(d.pitcher, d.team).starter = true;
        break;
    }
    case EventType::InningStart: {
        auto& ls = box.teams[static_cast<std::size_t>(BattingTeam(s))].lineScore;
        if (ls.size() < static_cast<std::size_t>(s.inning)) {
            ls.resize(static_cast<std::size_t>(s.inning), 0);
        }
        break;
    }
    case EventType::PitchThrown: {
        const auto& d = std::get<PitchThrownData>(e.data);
        ++Pitcher(d.pitcher, FieldingTeam(s)).pitches;
        break;
    }
    case EventType::PitchResult: {
        const auto& d = std::get<PitchResultData>(e.data);
        if (d.call != PitchCall::Ball && d.call != PitchCall::HitByPitch && s.pitcher.IsValid()) {
            ++Pitcher(s.pitcher, FieldingTeam(s)).strikes;
        }
        break;
    }
    case EventType::Out: {
        if (s.pitcher.IsValid()) {
            ++Pitcher(s.pitcher, FieldingTeam(s)).outs;
        }
        break;
    }
    case EventType::Run: {
        const auto& d = std::get<RunData>(e.data);
        const int team = BattingTeam(s);
        ++Batter(d.runner, team).r;
        if (d.rbi && d.batter.IsValid()) {
            ++Batter(d.batter, team).rbi;
        }
        PitcherLine& p = Pitcher(d.responsiblePitcher, FieldingTeam(s));
        ++p.r;
        if (d.earned) {
            ++p.er;
        }
        TeamBox& t = box.teams[static_cast<std::size_t>(team)];
        ++t.runs;
        if (t.lineScore.size() < static_cast<std::size_t>(s.inning)) {
            t.lineScore.resize(static_cast<std::size_t>(s.inning), 0);
        }
        ++t.lineScore[static_cast<std::size_t>(s.inning - 1)];
        break;
    }
    case EventType::PlateAppearanceEnd: {
        const auto& d = std::get<PlateAppearanceEndData>(e.data);
        const int team = BattingTeam(s);
        BatterLine& b = Batter(d.batter, team);
        PitcherLine& p = Pitcher(d.pitcher, FieldingTeam(s));
        ++b.pa;
        ++p.bf;
        if (CountsAsAtBat(d.result)) {
            ++b.ab;
        }
        if (IsHit(d.result)) {
            ++b.h;
            ++p.h;
            ++box.teams[static_cast<std::size_t>(team)].hits;
        }
        switch (d.result) {
        case PaResult::Double: ++b.d2; break;
        case PaResult::Triple: ++b.d3; break;
        case PaResult::HomeRun:
            ++b.hr;
            ++p.hr;
            break;
        case PaResult::Walk:
            ++b.bb;
            ++p.bb;
            break;
        case PaResult::IntentionalWalk:
            ++b.ibb;
            ++p.ibb;
            break;
        case PaResult::HitByPitch:
            ++b.hbp;
            ++p.hbp;
            break;
        case PaResult::Strikeout:
            ++b.so;
            ++p.so;
            break;
        case PaResult::SacrificeFly: ++b.sf; break;
        case PaResult::SacrificeBunt: ++b.sh; break;
        case PaResult::CatcherInterference: ++b.ci; break;
        case PaResult::ReachedOnError: ++b.roe; break;
        case PaResult::FieldersChoice: ++b.fc; break;
        default: break;
        }
        if (d.groundIntoDoublePlay) {
            ++b.gidp;
        }
        break;
    }
    case EventType::Substitution: {
        const auto& d = std::get<SubstitutionData>(e.data);
        if (d.kind == SubKind::Pitcher) {
            Pitcher(d.in, d.team);
        }
        if (d.battingSlot >= 0 && d.kind != SubKind::PositionSwitch) {
            BatterLine& b = Batter(d.in, d.team);
            b.slot = d.battingSlot;
            b.position = d.position;
        }
        break;
    }
    case EventType::StolenBaseAttempt: {
        const auto& d = std::get<StolenBaseData>(e.data);
        BatterLine& b = Batter(d.runner, BattingTeam(s));
        if (d.success) {
            ++b.sb;
        } else {
            ++b.cs;
        }
        break;
    }
    case EventType::RunnerAdvance: {
        const auto& d = std::get<RunnerAdvanceData>(e.data);
        if (d.cause == PlayKind::WildPitch && s.pitcher.IsValid() && d.from >= 1) {
            // 폭투는 플레이당 1회: 가장 앞선 주자 이동에서만 센다
            bool lead = true;
            for (int b = d.from + 1; b <= 3; ++b) {
                lead = lead && !s.bases[static_cast<std::size_t>(b - 1)].IsValid();
            }
            if (lead) {
                ++Pitcher(s.pitcher, FieldingTeam(s)).wp;
            }
        }
        break;
    }
    case EventType::Balk: {
        if (s.pitcher.IsValid()) {
            ++Pitcher(s.pitcher, FieldingTeam(s)).bk;
        }
        break;
    }
    case EventType::FieldingCredit: {
        const auto& d = std::get<FieldingCreditData>(e.data);
        if (!d.fielder.IsValid()) {
            break;
        }
        FielderLine& f = Fielder(d.fielder, d.team);
        if (d.kind == CreditKind::Putout) {
            ++f.po;
        } else if (d.kind == CreditKind::Assist) {
            ++f.a;
        } else {
            ++f.e;
            ++box.teams[static_cast<std::size_t>(d.team)].errors;
        }
        break;
    }
    case EventType::GameEnd: {
        const auto& d = std::get<GameEndData>(e.data);
        box.innings = d.innings;
        box.tie = d.tie;
        box.called = d.called;
        box.finished = true; // 치르지 않은 말 공격은 lineScore 에 없다 (표시 X)
        auto mark = [&](PlayerId id, bool PitcherLine::*flag) {
            if (id.IsValid()) {
                for (auto& p : box.pitchers) {
                    if (p.player == id) {
                        p.*flag = true;
                    }
                }
            }
        };
        mark(d.decisions.win, &PitcherLine::win);
        mark(d.decisions.loss, &PitcherLine::loss);
        mark(d.decisions.save, &PitcherLine::save);
        for (PlayerId id : d.decisions.holds) {
            mark(id, &PitcherLine::hold);
        }
        for (PlayerId id : d.decisions.blownSaves) {
            mark(id, &PitcherLine::blownSave);
        }
        break;
    }
    default: break;
    }
}

BoxScore BuildBoxScore(const std::vector<GameEvent>& events)
{
    BoxScoreBuilder b;
    for (const auto& e : events) {
        b.OnEvent(e);
    }
    return b.Box();
}

std::vector<std::string> CheckConsistency(const BoxScore& box, const std::vector<GameEvent>& events)
{
    std::vector<std::string> v;
    if (!box.finished) {
        v.push_back("GameEnd 이벤트 없음");
        return v;
    }
    const GameEndData* end = nullptr;
    for (const auto& e : events) {
        if (e.type == EventType::GameEnd) {
            end = &std::get<GameEndData>(e.data);
        }
    }
    const int finalScore[2] = {end->scoreAway, end->scoreHome};

    std::array<int, 2> batterRuns{}, batterHits{}, batterPa{}, pitcherRunsAgainst{}, pitcherHitsAgainst{},
        pitcherBf{}, putouts{}, pitcherOuts{}, wins{}, losses{};
    for (const auto& b : box.batters) {
        const auto t = static_cast<std::size_t>(b.team);
        batterRuns[t] += b.r;
        batterHits[t] += b.h;
        batterPa[t] += b.pa;
        if (b.pa != b.ab + b.bb + b.ibb + b.hbp + b.sf + b.sh + b.ci) {
            v.push_back(Fmt("타자 %u: PA(%d) != AB+BB+IBB+HBP+SF+SH+CI", b.player.value, b.pa));
        }
        if (b.h != (b.h - b.d2 - b.d3 - b.hr) + b.d2 + b.d3 + b.hr || b.h > b.ab) {
            v.push_back(Fmt("타자 %u: 안타 > 타수", b.player.value));
        }
    }
    for (const auto& p : box.pitchers) {
        const auto opp = static_cast<std::size_t>(1 - p.team);
        const auto t = static_cast<std::size_t>(p.team);
        pitcherRunsAgainst[opp] += p.r;
        pitcherHitsAgainst[opp] += p.h;
        pitcherBf[opp] += p.bf;
        pitcherOuts[t] += p.outs;
        wins[t] += p.win ? 1 : 0;
        losses[t] += p.loss ? 1 : 0;
        if (p.er > p.r) {
            v.push_back(Fmt("투수 %u: 자책점 > 실점", p.player.value));
        }
    }
    for (const auto& f : box.fielders) {
        putouts[static_cast<std::size_t>(f.team)] += f.po;
    }
    for (std::size_t t = 0; t < 2; ++t) {
        const TeamBox& tb = box.teams[t];
        int lineSum = 0;
        for (int r : tb.lineScore) {
            lineSum += r;
        }
        if (tb.runs != finalScore[t]) {
            v.push_back(Fmt("팀 %zu: 득점 집계(%d) != 최종 점수(%d)", t, tb.runs, finalScore[t]));
        }
        if (batterRuns[t] != finalScore[t]) {
            v.push_back(Fmt("팀 %zu: 타자 득점 합(%d) != 점수(%d)", t, batterRuns[t], finalScore[t]));
        }
        if (pitcherRunsAgainst[t] != finalScore[t]) {
            v.push_back(Fmt("팀 %zu: 상대 투수 실점 합(%d) != 점수(%d)", t, pitcherRunsAgainst[t], finalScore[t]));
        }
        if (lineSum != finalScore[t]) {
            v.push_back(Fmt("팀 %zu: 라인스코어 합(%d) != 점수(%d)", t, lineSum, finalScore[t]));
        }
        if (batterHits[t] != pitcherHitsAgainst[t] || tb.hits != batterHits[t]) {
            v.push_back(Fmt("팀 %zu: 타자 안타(%d) != 상대 투수 피안타(%d)", t, batterHits[t], pitcherHitsAgainst[t]));
        }
        if (batterPa[t] != pitcherBf[t]) {
            v.push_back(Fmt("팀 %zu: 타석(%d) != 상대 투수 상대 타자(%d)", t, batterPa[t], pitcherBf[t]));
        }
        if (putouts[t] != pitcherOuts[t]) {
            v.push_back(Fmt("팀 %zu: 자살(%d) != 투수 아웃 수(%d)", t, putouts[t], pitcherOuts[t]));
        }
    }
    // 하프이닝별 아웃 수: 마지막 하프이닝 외에는 정확히 3
    std::map<int, int> outsPerHalf;
    int lastHalf = 0;
    for (const auto& e : events) {
        const int hi = (e.snap.inning - 1) * 2 + (e.snap.half == Half::Bottom ? 1 : 0);
        if (e.type == EventType::Out) {
            ++outsPerHalf[hi];
        }
        if (e.type == EventType::InningStart) {
            lastHalf = hi;
            outsPerHalf.try_emplace(hi, 0);
        }
    }
    for (const auto& [hi, outs] : outsPerHalf) {
        if (outs > 3 || (hi != lastHalf && outs != 3)) {
            v.push_back(Fmt("하프이닝 %d: 아웃 %d개", hi, outs));
        }
    }
    // 승패
    if (!box.tie && !box.called) {
        const int winner = finalScore[kHome] > finalScore[kAway] ? kHome : kAway;
        if (wins[static_cast<std::size_t>(winner)] != 1 || wins[static_cast<std::size_t>(1 - winner)] != 0) {
            v.push_back("승리 투수가 정확히 1명(승리 팀)이 아님");
        }
        if (losses[static_cast<std::size_t>(1 - winner)] != 1 || losses[static_cast<std::size_t>(winner)] != 0) {
            v.push_back("패전 투수가 정확히 1명(패배 팀)이 아님");
        }
    } else if (box.tie && wins[0] + wins[1] + losses[0] + losses[1] != 0) {
        v.push_back("무승부인데 승패 투수가 있음");
    }
    return v;
}

} // namespace kbu::match
