#include "kbu/stats/stats.hpp"

#include "kbu/base/assert.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

namespace kbu::stats {

using namespace kbu::match;
using domain::Position;

namespace {

double Div(double a, double b)
{
    return b == 0.0 ? 0.0 : a / b;
}

constexpr std::size_t PI(Position p)
{
    return domain::PositionIndex(p);
}

constexpr int R(PaResult r)
{
    return static_cast<int>(r);
}

bool IsAtBat(PaResult r)
{
    switch (r) {
    case PaResult::Walk:
    case PaResult::IntentionalWalk:
    case PaResult::HitByPitch:
    case PaResult::SacrificeFly:
    case PaResult::SacrificeBunt:
    case PaResult::CatcherInterference: return false;
    default: return true;
    }
}

bool IsHitResult(PaResult r)
{
    return r == PaResult::Single || r == PaResult::Double || r == PaResult::Triple || r == PaResult::HomeRun;
}

// 수비수가 타구를 아웃으로 처리했는가 (야수선택·병살·희생 포함, 실책·안타 제외)
bool Converted(PaResult r)
{
    return r == PaResult::Out || r == PaResult::DoublePlay || r == PaResult::SacrificeFly ||
           r == PaResult::SacrificeBunt || r == PaResult::FieldersChoice;
}

int StateIndex(const EventSnapshot& s)
{
    const int outs = std::clamp(s.outs, 0, 2);
    return outs * 8 + (s.bases[0].IsValid() ? 1 : 0) + (s.bases[1].IsValid() ? 2 : 0) + (s.bases[2].IsValid() ? 4 : 0);
}

int BattingIndex(const EventSnapshot& s)
{
    return s.half == Half::Top ? kAway : kHome;
}

int BattingScore(const EventSnapshot& s)
{
    return s.half == Half::Top ? s.scoreAway : s.scoreHome;
}

SplitLine PaSplit(PaResult r, int rbi)
{
    SplitLine l;
    l.pa = 1;
    l.ab = IsAtBat(r) ? 1 : 0;
    l.h = IsHitResult(r) ? 1 : 0;
    l.d2 = r == PaResult::Double ? 1 : 0;
    l.d3 = r == PaResult::Triple ? 1 : 0;
    l.hr = r == PaResult::HomeRun ? 1 : 0;
    l.bb = (r == PaResult::Walk || r == PaResult::IntentionalWalk) ? 1 : 0;
    l.hbp = r == PaResult::HitByPitch ? 1 : 0;
    l.so = r == PaResult::Strikeout ? 1 : 0;
    l.sf = r == PaResult::SacrificeFly ? 1 : 0;
    l.rbi = rbi;
    return l;
}

struct Alignment
{
    std::array<PlayerId, 9> order{};
    std::array<Position, 9> pos{};
    PlayerId pitcher;

    PlayerId At(Position p) const
    {
        if (p == Position::Pitcher) {
            return pitcher;
        }
        for (std::size_t i = 0; i < 9; ++i) {
            if (pos[i] == p) {
                return order[i];
            }
        }
        return PlayerId{};
    }
};

} // namespace

// ---------- 기본 집계 ----------

void BattingStats::Add(const BatterLine& l)
{
    g += 1;
    pa += l.pa, ab += l.ab, r += l.r, h += l.h, d2 += l.d2, d3 += l.d3, hr += l.hr, rbi += l.rbi;
    bb += l.bb, ibb += l.ibb, hbp += l.hbp, so += l.so, sf += l.sf, sh += l.sh, ci += l.ci, gidp += l.gidp;
    roe += l.roe, fc += l.fc, sb += l.sb, cs += l.cs;
}

void BattingStats::Add(const BattingStats& o)
{
    g += o.g, gs += o.gs, pa += o.pa, ab += o.ab, r += o.r, h += o.h, d2 += o.d2, d3 += o.d3, hr += o.hr;
    rbi += o.rbi, bb += o.bb, ibb += o.ibb, hbp += o.hbp, so += o.so, sf += o.sf, sh += o.sh, ci += o.ci;
    gidp += o.gidp, roe += o.roe, fc += o.fc, sb += o.sb, cs += o.cs, gwrbi += o.gwrbi;
}

double BattingStats::Avg() const
{
    return Div(h, ab);
}
double BattingStats::Obp() const
{
    return Div(h + bb + ibb + hbp, ab + bb + ibb + hbp + sf);
}
double BattingStats::Slg() const
{
    return Div(TotalBases(), ab);
}
double BattingStats::Babip() const
{
    return Div(h - hr, ab - so - hr + sf);
}

void PitchingStats::Add(const PitcherLine& x)
{
    g += 1;
    gs += x.starter ? 1 : 0;
    w += x.win, l += x.loss, sv += x.save, hld += x.hold, bs += x.blownSave;
    outs += x.outs, bf += x.bf, pitches += x.pitches, strikes += x.strikes, h += x.h, r += x.r, er += x.er;
    bb += x.bb, ibb += x.ibb, hbp += x.hbp, so += x.so, hr += x.hr, wp += x.wp, bk += x.bk;
}

void PitchingStats::Add(const PitchingStats& o)
{
    g += o.g, gs += o.gs, w += o.w, l += o.l, sv += o.sv, hld += o.hld, bs += o.bs, cg += o.cg, sho += o.sho;
    outs += o.outs, bf += o.bf, pitches += o.pitches, strikes += o.strikes, h += o.h, r += o.r, er += o.er;
    bb += o.bb, ibb += o.ibb, hbp += o.hbp, so += o.so, hr += o.hr, wp += o.wp, bk += o.bk;
}

std::string PitchingStats::IpText() const
{
    const int rem = outs % 3;
    return std::to_string(outs / 3) + (rem == 0 ? "" : rem == 1 ? " 1/3" : " 2/3");
}
double PitchingStats::Era() const
{
    return Div(27.0 * er, outs);
}
double PitchingStats::Whip() const
{
    return Div(3.0 * (h + bb + ibb), outs);
}
double PitchingStats::KPct() const
{
    return Div(100.0 * so, bf);
}
double PitchingStats::BbPct() const
{
    return Div(100.0 * (bb + ibb), bf);
}

void FieldingStats::Add(const FieldingStats& o)
{
    for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
        games[i] += o.games[i];
        outs[i] += o.outs[i];
        chances[i] += o.chances[i];
        oaa[i] += o.oaa[i];
    }
    po += o.po, a += o.a, e += o.e;
}

int FieldingStats::TotalOuts() const
{
    int s = 0;
    for (std::size_t i = 0; i + 1 < domain::kPositionCount; ++i) { // DH 제외
        s += outs[i];
    }
    return s;
}

double FieldingStats::TotalOaa() const
{
    double s = 0.0;
    for (double v : oaa) {
        s += v;
    }
    return s;
}

Position FieldingStats::MainPosition() const
{
    std::size_t best = PI(Position::DesignatedHitter);
    int most = 0;
    for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
        if (outs[i] > most) {
            most = outs[i];
            best = i;
        }
    }
    return static_cast<Position>(best + 1);
}

std::string SplitName(std::size_t i)
{
    static const char* fixed[] = {"홈", "원정", "대 좌", "대 우", "득점권", "주자 없음", "1~3회", "4~6회", "7~9회", "연장"};
    const std::size_t month = static_cast<std::size_t>(Split::MonthFirst);
    const std::size_t count = static_cast<std::size_t>(Split::CountFirst);
    if (i < month) {
        return fixed[i];
    }
    if (i < count) {
        return std::to_string(i - month + 3) + "월";
    }
    const std::size_t c = i - count;
    return std::to_string(c / 3) + "-" + std::to_string(c % 3);
}

void SplitLine::Add(const SplitLine& o)
{
    pa += o.pa, ab += o.ab, h += o.h, d2 += o.d2, d3 += o.d3, hr += o.hr, bb += o.bb, hbp += o.hbp, so += o.so;
    sf += o.sf, rbi += o.rbi;
}
double SplitLine::Avg() const
{
    return Div(h, ab);
}
double SplitLine::Obp() const
{
    return Div(h + bb + hbp, ab + bb + hbp + sf);
}
double SplitLine::Slg() const
{
    return Div(h + d2 + 2 * d3 + 3 * hr, ab);
}

void LeagueAccum::Add(const LeagueAccum& o)
{
    for (int s = 0; s < kBaseOutStates; ++s) {
        reRuns[static_cast<std::size_t>(s)] += o.reRuns[static_cast<std::size_t>(s)];
        reCount[static_cast<std::size_t>(s)] += o.reCount[static_cast<std::size_t>(s)];
    }
    for (std::size_t r = 0; r < kPaResultCount; ++r) {
        for (std::size_t s = 0; s < kBaseOutStates; ++s) {
            preState[r][s] += o.preState[r][s];
        }
        for (std::size_t s = 0; s <= kBaseOutStates; ++s) {
            postState[r][s] += o.postState[r][s];
        }
        runsOnPlay[r] += o.runsOnPlay[r];
        count[r] += o.count[r];
    }
    for (std::size_t k = 0; k < kAdvanceKeys; ++k) {
        advOpp[k] += o.advOpp[k];
        advBases[k] += o.advBases[k];
        advOuts[k] += o.advOuts[k];
    }
    games += o.games;
    runs += o.runs;
    outs += o.outs;
}

// ---------- 경기 → 기록 ----------

GameStats BuildGameStats(const data::LoadedPack& pack, const std::vector<GameEvent>& events, const BoxScore& box,
                         int month)
{
    GameStats gs;
    gs.month = month;
    std::map<std::pair<std::uint32_t, std::uint32_t>, PlayerLine> lines;
    auto line = [&](PlayerId p, int team) -> PlayerLine& {
        const TeamId t = box.teams[static_cast<std::size_t>(team)].team;
        PlayerLine& l = lines[{p.value, t.value}];
        l.player = p;
        l.team = t;
        return l;
    };

    // 박스스코어 기본 기록
    for (const auto& b : box.batters) {
        line(b.player, b.team).bat.Add(b);
    }
    std::array<int, 2> pitchersUsed{};
    for (const auto& p : box.pitchers) {
        ++pitchersUsed[static_cast<std::size_t>(p.team)];
    }
    for (const auto& p : box.pitchers) {
        PlayerLine& l = line(p.player, p.team);
        l.pit.Add(p);
        if (p.starter && pitchersUsed[static_cast<std::size_t>(p.team)] == 1 && box.finished) {
            l.pit.cg += 1;
            const int opp = 1 - p.team;
            l.pit.sho += box.teams[static_cast<std::size_t>(opp)].runs == 0 ? 1 : 0;
        }
    }
    for (const auto& f : box.fielders) {
        PlayerLine& l = line(f.player, f.team);
        l.fld.po += f.po;
        l.fld.a += f.a;
        l.fld.e += f.e;
    }

    // 이벤트 기반: 수비 위치·수비 이닝·OAA, 상황별, 득점 기대값, 주루, 결승타
    std::array<Alignment, 2> al{};
    std::set<std::tuple<std::uint32_t, int, std::size_t>> fieldedAt; // (선수, 팀, 위치) 출장 표시
    auto markAlignment = [&](int team) {
        const Alignment& a = al[static_cast<std::size_t>(team)];
        auto mark = [&](PlayerId p, Position pos) {
            if (p.IsValid() && fieldedAt.insert({p.value, team, PI(pos)}).second) {
                line(p, team).fld.games[PI(pos)] += 1;
            }
        };
        mark(a.pitcher, Position::Pitcher);
        for (std::size_t i = 0; i < 9; ++i) {
            mark(a.order[i], a.pos[i]);
        }
    };

    struct PendingBall
    {
        bool active = false;
        int team = 0;
        PlayerId fielder;
        Position pos = Position::Pitcher;
        double expected = 0.0;
    } ball;

    EventSnapshot pre{};
    bool havePre = false;
    std::vector<const GameEvent*> playEvents; // 마지막 투구 이후의 주자 이동·아웃·득점
    struct PaStart
    {
        int state = 0;
        int scoreAt = 0;
    };
    std::vector<PaStart> halfPas;
    std::array<PlayerId, 2> goAhead{};

    for (const GameEvent& e : events) {
        switch (e.type) {
        case EventType::LineupSet: {
            const auto& d = std::get<LineupData>(e.data);
            Alignment& a = al[static_cast<std::size_t>(d.team)];
            a.order = d.order;
            a.pos = d.positions;
            a.pitcher = d.pitcher;
            for (PlayerId p : d.order) {
                line(p, d.team).bat.gs = 1;
            }
            markAlignment(d.team);
            break;
        }
        case EventType::Substitution: {
            const auto& d = std::get<SubstitutionData>(e.data);
            Alignment& a = al[static_cast<std::size_t>(d.team)];
            const auto slot = static_cast<std::size_t>(d.battingSlot);
            switch (d.kind) {
            case SubKind::PinchHitter:
            case SubKind::PinchRunner:
            case SubKind::Defensive:
                if (d.battingSlot >= 0) {
                    a.order[slot] = d.in;
                    if (d.kind == SubKind::Defensive) {
                        a.pos[slot] = d.position; // 더블 스위치: 원래 투수 타순에 새 야수
                    }
                    if (d.kind == SubKind::PinchHitter && d.position == Position::Pitcher) {
                        a.pos[slot] = Position::Pitcher; // 투수가 지명타자 타순으로 (DH 소멸)
                    }
                }
                break;
            case SubKind::Pitcher:
                a.pitcher = d.in;
                if (d.battingSlot >= 0) {
                    a.order[slot] = d.in;
                    a.pos[slot] = Position::Pitcher; // 더블 스위치면 나간 야수의 타순
                }
                break;
            case SubKind::PositionSwitch: {
                std::size_t slotB = 9;
                for (std::size_t i = 0; i < 9; ++i) {
                    slotB = a.pos[i] == d.position ? i : slotB;
                }
                if (d.battingSlot >= 0 && slotB < 9) {
                    if (a.pos[slot] == Position::DesignatedHitter) {
                        a.order[slotB] = a.pitcher;
                        a.pos[slotB] = Position::Pitcher;
                        a.pos[slot] = d.position;
                    } else {
                        std::swap(a.pos[slot], a.pos[slotB]);
                    }
                }
                break;
            }
            }
            markAlignment(d.team);
            break;
        }
        case EventType::InningStart:
            halfPas.clear();
            havePre = false;
            playEvents.clear();
            break;
        case EventType::PitchThrown:
            pre = e.snap;
            havePre = true;
            playEvents.clear();
            break;
        case EventType::BattedBall: {
            const auto& d = std::get<BattedBallData>(e.data);
            ball = PendingBall{};
            if (d.fieldable) {
                const int fieldTeam = 1 - BattingIndex(e.snap);
                ball.active = true;
                ball.team = fieldTeam;
                ball.pos = d.responsibleFielder;
                ball.fielder = al[static_cast<std::size_t>(fieldTeam)].At(d.responsibleFielder);
                ball.expected = d.expectedOut;
            }
            break;
        }
        case EventType::Out: {
            const int fieldTeam = 1 - BattingIndex(e.snap);
            const Alignment& a = al[static_cast<std::size_t>(fieldTeam)];
            for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
                const PlayerId p = a.At(static_cast<Position>(i + 1));
                if (p.IsValid()) {
                    line(p, fieldTeam).fld.outs[i] += 1;
                }
            }
            ++gs.league.outs;
            if (!havePre) {
                pre = e.snap;
                havePre = true;
            }
            playEvents.push_back(&e);
            break;
        }
        case EventType::RunnerAdvance:
            if (!havePre) {
                pre = e.snap;
                havePre = true;
            }
            playEvents.push_back(&e);
            break;
        case EventType::Run: {
            if (!havePre) {
                pre = e.snap;
                havePre = true;
            }
            playEvents.push_back(&e);
            const auto& d = std::get<RunData>(e.data);
            const int team = BattingIndex(e.snap);
            const int lead = team == kAway ? e.snap.scoreAway - e.snap.scoreHome : e.snap.scoreHome - e.snap.scoreAway;
            if (lead == 1) {
                goAhead[static_cast<std::size_t>(team)] = d.rbi ? d.batter : PlayerId{};
            }
            break;
        }
        case EventType::PlateAppearanceEnd: {
            const auto& d = std::get<PlateAppearanceEndData>(e.data);
            if (!havePre) {
                pre = e.snap;
            }
            const int batTeam = BattingIndex(e.snap);
            const int fieldTeam = 1 - batTeam;
            const int r = R(d.result);
            // 수비 기여
            if (ball.active && ball.fielder.IsValid()) {
                FieldingStats& f = line(ball.fielder, ball.team).fld;
                f.chances[PI(ball.pos)] += 1;
                f.oaa[PI(ball.pos)] += (Converted(d.result) ? 1.0 : 0.0) - ball.expected;
            }
            ball = PendingBall{};
            // 상황별 기록
            const domain::Player& batter = pack.GetPlayer(d.batter);
            const domain::Player& pitcher = pack.GetPlayer(d.pitcher);
            const bool pitcherLeft = pitcher.throws == domain::Hand::Left;
            const bool batterLeft = batter.bats == domain::BatSide::Left ||
                                    (batter.bats == domain::BatSide::Switch && !pitcherLeft);
            const SplitLine sl = PaSplit(d.result, d.rbi);
            std::vector<std::size_t> keys;
            const bool risp = pre.bases[1].IsValid() || pre.bases[2].IsValid();
            const bool empty = !pre.bases[0].IsValid() && !pre.bases[1].IsValid() && !pre.bases[2].IsValid();
            if (risp) {
                keys.push_back(static_cast<std::size_t>(Split::RunnersInScoringPosition));
            }
            if (empty) {
                keys.push_back(static_cast<std::size_t>(Split::BasesEmpty));
            }
            const int inn = e.snap.inning;
            keys.push_back(static_cast<std::size_t>(inn <= 3   ? Split::Inning1To3
                                                    : inn <= 6 ? Split::Inning4To6
                                                    : inn <= 9 ? Split::Inning7To9
                                                               : Split::InningExtra));
            if (month >= 3 && month <= 11) {
                keys.push_back(static_cast<std::size_t>(Split::MonthFirst) + static_cast<std::size_t>(month - 3));
            }
            const int balls = std::clamp(e.snap.balls, 0, 3);
            const int strikes = std::clamp(e.snap.strikes, 0, 2);
            keys.push_back(static_cast<std::size_t>(Split::CountFirst) + static_cast<std::size_t>(balls * 3 + strikes));
            PlayerLine& bl = line(d.batter, batTeam);
            PlayerLine& pl = line(d.pitcher, fieldTeam);
            for (std::size_t k : keys) {
                bl.batSplits[k].Add(sl);
                pl.pitSplits[k].Add(sl);
            }
            bl.batSplits[static_cast<std::size_t>(batTeam == kHome ? Split::Home : Split::Away)].Add(sl);
            pl.pitSplits[static_cast<std::size_t>(fieldTeam == kHome ? Split::Home : Split::Away)].Add(sl);
            bl.batSplits[static_cast<std::size_t>(pitcherLeft ? Split::VsLeft : Split::VsRight)].Add(sl);
            pl.pitSplits[static_cast<std::size_t>(batterLeft ? Split::VsLeft : Split::VsRight)].Add(sl);
            // 득점 기대값·선형 가중치
            const int preIdx = StateIndex(pre);
            const int postIdx = e.snap.outs >= 3 ? kBaseOutStates : StateIndex(e.snap);
            const int runs = BattingScore(e.snap) - BattingScore(pre);
            const auto ri = static_cast<std::size_t>(r);
            gs.league.preState[ri][static_cast<std::size_t>(preIdx)] += 1;
            gs.league.postState[ri][static_cast<std::size_t>(postIdx)] += 1;
            gs.league.runsOnPlay[ri] += runs;
            gs.league.count[ri] += 1;
            bl.paByResult[ri] += 1;
            halfPas.push_back(PaStart{preIdx, BattingScore(pre)});
            // 주루: 안타 때 1·2루 주자의 추가 진루
            if (d.result == PaResult::Single || d.result == PaResult::Double) {
                for (int b = 1; b <= 2; ++b) {
                    const PlayerId runner = pre.bases[static_cast<std::size_t>(b - 1)];
                    if (!runner.IsValid()) {
                        continue;
                    }
                    const int key = (d.result == PaResult::Double ? 4 : 0) + (b - 1) * 2 + (pre.outs == 2 ? 1 : 0);
                    const int standard = std::min(4, b + (d.result == PaResult::Double ? 2 : 1));
                    int dest = b;
                    bool out = false;
                    for (const GameEvent* pe : playEvents) {
                        if (pe->type == EventType::RunnerAdvance) {
                            const auto& ad = std::get<RunnerAdvanceData>(pe->data);
                            dest = ad.runner == runner ? std::max(dest, ad.to) : dest;
                        } else if (pe->type == EventType::Run) {
                            dest = std::get<RunData>(pe->data).runner == runner ? 4 : dest;
                        } else if (pe->type == EventType::Out) {
                            out = out || std::get<OutData>(pe->data).player == runner;
                        }
                    }
                    PlayerLine& rl = line(runner, batTeam);
                    const auto k = static_cast<std::size_t>(key);
                    rl.advOpp[k] += 1;
                    gs.league.advOpp[k] += 1;
                    if (out) {
                        rl.advOuts[k] += 1;
                        gs.league.advOuts[k] += 1;
                    } else {
                        rl.advBases[k] += dest - standard;
                        gs.league.advBases[k] += dest - standard;
                    }
                }
            }
            havePre = false;
            playEvents.clear();
            break;
        }
        case EventType::InningEnd:
            if (e.snap.outs >= 3) {
                const int total = BattingScore(e.snap);
                for (const auto& p : halfPas) {
                    gs.league.reRuns[static_cast<std::size_t>(p.state)] += total - p.scoreAt;
                    gs.league.reCount[static_cast<std::size_t>(p.state)] += 1;
                }
            }
            halfPas.clear();
            break;
        default: break;
        }
    }

    // 결승타
    if (!box.tie && box.finished) {
        const int winner = box.teams[kHome].runs > box.teams[kAway].runs ? kHome : kAway;
        const PlayerId p = goAhead[static_cast<std::size_t>(winner)];
        if (p.IsValid()) {
            line(p, winner).bat.gwrbi += 1;
        }
    }

    gs.league.games = 1;
    gs.league.runs = box.teams[0].runs + box.teams[1].runs;
    for (int t = 0; t < 2; ++t) {
        TeamAccum& ta = gs.teams[static_cast<std::size_t>(t)];
        ta.team = box.teams[static_cast<std::size_t>(t)].team;
        TeamSplit& s = t == kHome ? ta.home : ta.away;
        s.g = 1;
        s.runsFor = box.teams[static_cast<std::size_t>(t)].runs;
        s.runsAgainst = box.teams[static_cast<std::size_t>(1 - t)].runs;
    }
    for (auto& [k, l] : lines) {
        gs.players.push_back(l);
    }
    return gs;
}

// ---------- 시즌 누적 ----------

void SeasonStatBook::AddGame(const GameStats& g)
{
    for (const PlayerLine& p : g.players) {
        PlayerLine& l = lines[{p.player.value, p.team.value}];
        l.player = p.player;
        l.team = p.team;
        l.bat.Add(p.bat);
        l.pit.Add(p.pit);
        l.fld.Add(p.fld);
        for (std::size_t i = 0; i < kSplitCount; ++i) {
            l.batSplits[i].Add(p.batSplits[i]);
            l.pitSplits[i].Add(p.pitSplits[i]);
        }
        for (std::size_t i = 0; i < kPaResultCount; ++i) {
            l.paByResult[i] += p.paByResult[i];
        }
        for (std::size_t i = 0; i < kAdvanceKeys; ++i) {
            l.advOpp[i] += p.advOpp[i];
            l.advBases[i] += p.advBases[i];
            l.advOuts[i] += p.advOuts[i];
        }
    }
    league.Add(g.league);
    for (const TeamAccum& t : g.teams) {
        TeamAccum& a = teams[t.team.value];
        a.team = t.team;
        a.home.g += t.home.g, a.home.runsFor += t.home.runsFor, a.home.runsAgainst += t.home.runsAgainst;
        a.away.g += t.away.g, a.away.runsFor += t.away.runsFor, a.away.runsAgainst += t.away.runsAgainst;
    }
}

void SeasonStatBook::Clear()
{
    lines.clear();
    league = LeagueAccum{};
    teams.clear();
}

// ---------- 계수 ----------

Result<StatsParams> LoadStatsParams(const data::LoadedPack& pack)
{
    StatsParams p;
    p.positionalRuns = {0.0, 12.5, -12.5, 2.5, 2.5, 7.5, -7.5, 2.5, -7.5, -17.5};
    struct Bind
    {
        const char* key;
        double* field;
    };
    std::vector<Bind> binds = {
        {"replacementWinPct", &p.replacementWinPct},
        {"positionPlayerWarShare", &p.positionPlayerWarShare},
        {"runsPerWinMult", &p.runsPerWinMult},
        {"runsPerWinAdd", &p.runsPerWinAdd},
        {"fieldingRunsPerOut", &p.fieldingRunsPerOut},
        {"extraBaseRuns", &p.extraBaseRuns},
        {"baserunningOutRuns", &p.baserunningOutRuns},
        {"sbRuns", &p.sbRuns},
        {"csRunsBase", &p.csRunsBase},
        {"fipHr", &p.fipHr},
        {"fipBb", &p.fipBb},
        {"fipK", &p.fipK},
        {"parkRegression", &p.parkRegression},
        {"qualifyPaPerTeamGame", &p.qualifyPaPerTeamGame},
        {"qualifyIpPerTeamGame", &p.qualifyIpPerTeamGame},
    };
    std::vector<std::string> posKeys;
    for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
        posKeys.push_back("posRuns_" + std::string(domain::kPositionKeys[i]));
    }
    for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
        binds.push_back({posKeys[i].c_str(), &p.positionalRuns[i]});
    }
    for (const auto& [key, value] : pack.statsParams) {
        bool found = false;
        for (const Bind& b : binds) {
            if (key == b.key) {
                *b.field = value;
                found = true;
            }
        }
        if (!found) {
            return MakeError(ErrorCode::ValidationError, "stats_params.json: 알 수 없는 키 " + key);
        }
    }
    if (p.replacementWinPct <= 0.0 || p.replacementWinPct >= 0.5 || p.positionPlayerWarShare <= 0.0 ||
        p.positionPlayerWarShare >= 1.0 || p.parkRegression < 0.0 || p.parkRegression > 1.0) {
        return MakeError(ErrorCode::ValidationError, "stats_params.json: 값 범위 오류");
    }
    return p;
}

// ---------- 시즌 리포트 ----------

const PlayerReport* SeasonReport::Find(PlayerId id) const
{
    const auto it = std::lower_bound(players.begin(), players.end(), id,
                                     [](const PlayerReport& r, PlayerId v) { return r.player < v; });
    return it != players.end() && it->player == id ? &*it : nullptr;
}

SeasonReport BuildSeasonReport(const SeasonStatBook& book, const StatsParams& P)
{
    SeasonReport rep;
    LeagueReport& L = rep.league;
    const LeagueAccum& A = book.League();

    // 득점 기대값과 선형 가중치
    for (std::size_t s = 0; s < kBaseOutStates; ++s) {
        L.runExpectancy[s] = Div(A.reRuns[s], A.reCount[s]);
    }
    auto re = [&](std::size_t s) { return s >= kBaseOutStates ? 0.0 : L.runExpectancy[s]; };
    int totalPa = 0;
    double lwSum = 0.0;
    for (std::size_t r = 0; r < kPaResultCount; ++r) {
        double v = static_cast<double>(A.runsOnPlay[r]);
        for (std::size_t s = 0; s <= kBaseOutStates; ++s) {
            v += A.postState[r][s] * re(s);
        }
        for (std::size_t s = 0; s < kBaseOutStates; ++s) {
            v -= A.preState[r][s] * re(s);
        }
        L.linearWeights[r] = Div(v, A.count[r]);
        totalPa += A.count[r];
        lwSum += v;
    }
    L.totalPa = totalPa;
    L.totalOuts = A.outs;
    const double lwMean = Div(lwSum, totalPa);
    // wOBA: 아웃 결과 평균 대비 가중치 → 리그 출루율에 맞춰 척도 조정
    double outV = 0.0;
    int outN = 0;
    for (PaResult r : {PaResult::Strikeout, PaResult::Out, PaResult::DoublePlay, PaResult::FieldersChoice}) {
        outV += L.linearWeights[static_cast<std::size_t>(R(r))] * A.count[static_cast<std::size_t>(R(r))];
        outN += A.count[static_cast<std::size_t>(R(r))];
    }
    const double lwOut = Div(outV, outN);
    BattingStats lgBat;
    PitchingStats lgPit;
    for (const auto& [k, l] : book.Lines()) {
        lgBat.Add(l.bat);
        lgPit.Add(l.pit);
    }
    const PaResult wobaEvents[] = {PaResult::Walk, PaResult::HitByPitch, PaResult::Single,
                                   PaResult::Double, PaResult::Triple, PaResult::HomeRun};
    auto wobaRaw = [&](const BattingStats& b, const std::array<double, kPaResultCount>& w) {
        const double num = w[R(PaResult::Walk)] * b.bb + w[R(PaResult::HitByPitch)] * b.hbp +
                           w[R(PaResult::Single)] * b.Singles() + w[R(PaResult::Double)] * b.d2 +
                           w[R(PaResult::Triple)] * b.d3 + w[R(PaResult::HomeRun)] * b.hr;
        return Div(num, b.ab + b.bb + b.sf + b.hbp);
    };
    std::array<double, kPaResultCount> raw{};
    for (PaResult r : wobaEvents) {
        raw[static_cast<std::size_t>(R(r))] = L.linearWeights[static_cast<std::size_t>(R(r))] - lwOut;
    }
    L.lgObp = Div(lgBat.h + lgBat.bb + lgBat.hbp, lgBat.ab + lgBat.bb + lgBat.hbp + lgBat.sf);
    const double lgRaw = wobaRaw(lgBat, raw);
    L.wobaScale = lgRaw > 0.0 ? L.lgObp / lgRaw : 1.0;
    for (std::size_t r = 0; r < kPaResultCount; ++r) {
        L.wobaWeights[r] = raw[r] * L.wobaScale;
    }
    L.lgWoba = wobaRaw(lgBat, L.wobaWeights);
    L.lgRunsPerPa = Div(A.runs, totalPa);
    L.lgEra = lgPit.Era();
    L.lgRa9 = Div(27.0 * lgPit.r, lgPit.outs);
    const double fipRawLg =
        Div(P.fipHr * lgPit.hr + P.fipBb * (lgPit.bb + lgPit.hbp) - P.fipK * lgPit.so, lgPit.outs / 3.0);
    L.fipConstant = L.lgEra - fipRawLg;
    const double innings = A.outs / 3.0;
    L.runsPerOut = Div(A.runs, A.outs);
    L.runsPerWin = 9.0 * Div(A.runs, innings) * P.runsPerWinMult + P.runsPerWinAdd;
    L.teamGames = book.Teams().empty() ? 0 : static_cast<int>(2 * A.games / static_cast<int>(book.Teams().size()));

    // 파크 팩터 (홈 경기 득실 / 원정 경기 득실, 회귀)
    for (const auto& [id, t] : book.Teams()) {
        const double home = Div(t.home.runsFor + t.home.runsAgainst, t.home.g);
        const double road = Div(t.away.runsFor + t.away.runsAgainst, t.away.g);
        const double pf = road > 0.0 && home > 0.0 ? home / road : 1.0;
        L.parkFactor[id] = 1.0 + (pf - 1.0) * (1.0 - P.parkRegression);
    }
    auto pfOf = [&](TeamId t) {
        const auto it = L.parkFactor.find(t.value);
        return it == L.parkFactor.end() ? 1.0 : it->second;
    };

    // 선수별 합산 (구단 순서 = 구단 ID 순; 시즌 중 이적 시 여러 행)
    std::map<std::uint32_t, PlayerReport> reps;
    std::map<std::uint32_t, double> pfBatWeight; // PA 가중 파크 팩터 합
    std::map<std::uint32_t, double> pfPitWeight; // 아웃 가중
    std::map<std::uint32_t, PlayerLine> merged;
    for (const auto& [k, l] : book.Lines()) {
        PlayerReport& pr = reps[l.player.value];
        pr.player = l.player;
        pr.teams.push_back(l.team);
        pr.bat.Add(l.bat);
        pr.pit.Add(l.pit);
        pr.fld.Add(l.fld);
        for (std::size_t i = 0; i < kSplitCount; ++i) {
            pr.batSplits[i].Add(l.batSplits[i]);
            pr.pitSplits[i].Add(l.pitSplits[i]);
        }
        pfBatWeight[l.player.value] += pfOf(l.team) * l.bat.pa;
        pfPitWeight[l.player.value] += pfOf(l.team) * l.pit.outs;
        PlayerLine& m = merged[l.player.value];
        for (std::size_t i = 0; i < kAdvanceKeys; ++i) {
            m.advOpp[i] += l.advOpp[i];
            m.advBases[i] += l.advBases[i];
            m.advOuts[i] += l.advOuts[i];
        }
    }

    // 주루 기준값
    const double runCs = -(2.0 * L.runsPerOut + P.csRunsBase);
    const double lgWsb = Div(lgBat.sb * P.sbRuns + lgBat.cs * runCs, lgBat.Singles() + lgBat.bb + lgBat.hbp);
    std::array<double, kAdvanceKeys> advMean{};
    for (std::size_t k = 0; k < kAdvanceKeys; ++k) {
        advMean[k] = Div(A.advBases[k] * P.extraBaseRuns - A.advOuts[k] * P.baserunningOutRuns, A.advOpp[k]);
    }

    // 1차: 평균 대비 득점
    double sumPosRuns = 0.0;
    for (auto& [id, pr] : reps) {
        const BattingStats& b = pr.bat;
        const double pa = b.pa;
        const double pf = pa > 0 ? pfBatWeight[id] / pa : 1.0;
        if (b.pa > 0) {
            pr.woba = wobaRaw(b, L.wobaWeights);
            const double wraa = Div(pr.woba - L.lgWoba, L.wobaScale) * pa;
            const double parkAdj = (L.lgRunsPerPa - pf * L.lgRunsPerPa) * pa;
            pr.battingRuns = wraa + parkAdj;
            pr.wrcPlus = L.lgRunsPerPa > 0.0 ? 100.0 * (Div(pr.battingRuns, pa) + L.lgRunsPerPa) / L.lgRunsPerPa : 0.0;
        }
        const PlayerLine& m = merged[id];
        double ubr = 0.0;
        for (std::size_t k = 0; k < kAdvanceKeys; ++k) {
            ubr += m.advBases[k] * P.extraBaseRuns - m.advOuts[k] * P.baserunningOutRuns - m.advOpp[k] * advMean[k];
        }
        const double wsb = b.sb * P.sbRuns + b.cs * runCs - lgWsb * (b.Singles() + b.bb + b.hbp);
        pr.baserunningRuns = wsb + ubr;
        double oaaNonPitcher = 0.0;
        for (std::size_t i = 1; i < domain::kPositionCount; ++i) {
            oaaNonPitcher += pr.fld.oaa[i];
        }
        pr.fieldingRuns = oaaNonPitcher * P.fieldingRunsPerOut;
        for (std::size_t i = 1; i < domain::kPositionCount; ++i) {
            pr.positionalRuns += pr.fld.outs[i] / 4374.0 * P.positionalRuns[i];
        }
        if (b.pa > 0 || pr.fld.TotalOuts() > 0) {
            sumPosRuns += pr.battingRuns + pr.baserunningRuns + pr.fieldingRuns + pr.positionalRuns;
        }
    }

    // 대체 수준과 리그 보정
    const double teamGamesTotal = 2.0 * A.games;
    const double totalWar = teamGamesTotal * (0.5 - P.replacementWinPct);
    const double replPerPa = Div(totalWar * P.positionPlayerWarShare * L.runsPerWin, totalPa);
    const double replPerOut = Div(totalWar * (1.0 - P.positionPlayerWarShare) * L.runsPerWin, lgPit.outs);
    const double lgAdjPerPa = -Div(sumPosRuns, totalPa);
    (void)lwMean;
    for (auto& [id, pr] : reps) {
        const double pa = pr.bat.pa;
        if (pr.bat.pa > 0 || pr.fld.TotalOuts() > 0) {
            pr.leagueAdjRuns = lgAdjPerPa * pa;
            pr.replacementRuns = replPerPa * pa;
            pr.batterWar = (pr.battingRuns + pr.baserunningRuns + pr.fieldingRuns + pr.positionalRuns +
                            pr.leagueAdjRuns + pr.replacementRuns) /
                           L.runsPerWin;
        }
        const PitchingStats& p = pr.pit;
        if (p.outs > 0) {
            const double ip = p.outs / 3.0;
            pr.fip = (P.fipHr * p.hr + P.fipBb * (p.bb + p.hbp) - P.fipK * p.so) / ip + L.fipConstant;
            const double pf = pfPitWeight[id] / p.outs;
            const double fipr9 = (pr.fip + (L.lgRa9 - L.lgEra)) / pf;
            pr.pitchingRuns = (L.lgRa9 - fipr9) * ip / 9.0;
            pr.pitcherWar = (pr.pitchingRuns + replPerOut * p.outs) / L.runsPerWin;
        }
        pr.war = pr.batterWar + pr.pitcherWar;
        rep.players.push_back(pr);
    }
    return rep;
}

// ---------- 리더보드 ----------

Result<std::vector<LeaderEntry>> Leaders(const SeasonReport& rep, const StatsParams& P, std::string_view stat,
                                         std::size_t limit)
{
    const double minPa = rep.league.teamGames * P.qualifyPaPerTeamGame;
    const double minOuts = 3.0 * rep.league.teamGames * P.qualifyIpPerTeamGame;
    struct Def
    {
        std::string_view key;
        bool batting;
        bool rate;   // 규정 적용
        bool ascend; // 낮을수록 좋음
        double (*get)(const PlayerReport&);
    };
    static const Def defs[] = {
        {"avg", true, true, false, [](const PlayerReport& r) { return r.bat.Avg(); }},
        {"obp", true, true, false, [](const PlayerReport& r) { return r.bat.Obp(); }},
        {"slg", true, true, false, [](const PlayerReport& r) { return r.bat.Slg(); }},
        {"ops", true, true, false, [](const PlayerReport& r) { return r.bat.Ops(); }},
        {"woba", true, true, false, [](const PlayerReport& r) { return r.woba; }},
        {"wrc+", true, true, false, [](const PlayerReport& r) { return r.wrcPlus; }},
        {"hr", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.hr); }},
        {"rbi", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.rbi); }},
        {"h", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.h); }},
        {"r", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.r); }},
        {"sb", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.sb); }},
        {"bb", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.bb + r.bat.ibb); }},
        {"so", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.so); }},
        {"gwrbi", true, false, false, [](const PlayerReport& r) { return static_cast<double>(r.bat.gwrbi); }},
        {"war", true, false, false, [](const PlayerReport& r) { return r.batterWar; }},
        {"era", false, true, true, [](const PlayerReport& r) { return r.pit.Era(); }},
        {"whip", false, true, true, [](const PlayerReport& r) { return r.pit.Whip(); }},
        {"fip", false, true, true, [](const PlayerReport& r) { return r.fip; }},
        {"w", false, false, false, [](const PlayerReport& r) { return static_cast<double>(r.pit.w); }},
        {"sv", false, false, false, [](const PlayerReport& r) { return static_cast<double>(r.pit.sv); }},
        {"hld", false, false, false, [](const PlayerReport& r) { return static_cast<double>(r.pit.hld); }},
        {"so_p", false, false, false, [](const PlayerReport& r) { return static_cast<double>(r.pit.so); }},
        {"ip", false, false, false, [](const PlayerReport& r) { return r.pit.Ip(); }},
        {"war_p", false, false, false, [](const PlayerReport& r) { return r.pitcherWar; }},
    };
    const Def* def = nullptr;
    for (const Def& d : defs) {
        def = d.key == stat ? &d : def;
    }
    if (def == nullptr) {
        return MakeError(ErrorCode::InvalidArgument, "알 수 없는 기록 부문: " + std::string(stat));
    }
    std::vector<LeaderEntry> out;
    for (const PlayerReport& r : rep.players) {
        if (def->batting) {
            if (r.bat.pa == 0 || (def->rate && r.bat.pa < minPa)) {
                continue;
            }
        } else {
            if (r.pit.g == 0 || (def->rate && r.pit.outs < minOuts)) {
                continue;
            }
        }
        out.push_back(LeaderEntry{r.player, def->get(r)});
    }
    std::stable_sort(out.begin(), out.end(), [&](const LeaderEntry& a, const LeaderEntry& b) {
        return def->ascend ? a.value < b.value : a.value > b.value;
    });
    if (out.size() > limit) {
        out.resize(limit);
    }
    return out;
}

} // namespace kbu::stats
