#include "kbu/season/responsiveness.hpp"

#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <set>
#include <thread>

namespace kbu::season {
namespace {

using namespace kbu::match;
using domain::BatAttr;
using domain::PitAttr;
using domain::Player;

constexpr int kTestTeam = 0;

// 시험 팀 기준 집계 (타격 = 시험 팀, 투구·수비 = 시험 팀이 수비할 때 상대 타격)
struct Side
{
    double pa = 0, ab = 0, h = 0, d2 = 0, d3 = 0, hr = 0, bb = 0, hbp = 0, so = 0, sf = 0, sb = 0, errors = 0;
    double starterOuts = 0, starts = 0;

    void AddBat(const BatterLine& b)
    {
        pa += b.pa;
        ab += b.ab;
        h += b.h;
        d2 += b.d2;
        d3 += b.d3;
        hr += b.hr;
        bb += b.bb + b.ibb;
        hbp += b.hbp;
        so += b.so;
        sf += b.sf;
        sb += b.sb;
    }
    double Avg() const { return ab > 0 ? h / ab : 0; }
    double Obp() const { return (h + bb + hbp) / std::max(1.0, ab + bb + hbp + sf); }
    double Slg() const { return (h + d2 + 2 * d3 + 3 * hr) / std::max(1.0, ab); }
    double Babip() const { return (h - hr) / std::max(1.0, ab - so - hr + sf); }
    double KPct() const { return 100 * so / std::max(1.0, pa); }
    double BbPct() const { return 100 * bb / std::max(1.0, pa); }
    double HrPct() const { return 100 * hr / std::max(1.0, pa); }
};

struct Result2
{
    Side offense; // 시험 팀 타격
    Side defense; // 상대 타격 (시험 팀 투수·수비)
    double games = 0;
};

// 모든 능력치 50 리그
data::LoadedPack Neutral(const data::LoadedPack& src)
{
    data::LoadedPack pack = src;
    for (Player& p : pack.players) {
        p.bat.fill(50);
        p.pit.fill(50);
        for (auto& s : p.positionSkill) {
            s = s > 0 ? 50 : 0;
        }
        if (p.CanPitch()) {
            p.fastballKmh = 145.0;
            for (auto& a : p.arsenal) {
                a.proficiency = 50;
            }
        }
    }
    return pack;
}

void ApplyToTeam(data::LoadedPack& pack, TeamId team, const std::function<void(Player&)>& f)
{
    const auto& roster = pack.GetTeam(team).roster;
    const std::set<std::uint32_t> ids = [&] {
        std::set<std::uint32_t> s;
        for (PlayerId id : roster) {
            s.insert(id.value);
        }
        return s;
    }();
    for (Player& p : pack.players) {
        if (ids.count(p.id.value) != 0) {
            f(p);
        }
    }
}

Result2 Play(const data::LoadedPack& pack, const rules::RuleSet& rs, const ModelParams& params, int games,
             std::uint64_t seed, int threads)
{
    StatisticalModel model(pack, params);
    MatchEngine engine(pack, rs, model, params);
    const TeamId test = pack.teams[kTestTeam].id;
    std::vector<Result2> parts(static_cast<std::size_t>(games));
    auto work = [&](int g) {
        GameSetup s;
        const std::vector<TeamId> top = pack.TopTeams();
        const TeamId opp = top[1 + static_cast<std::size_t>(g) % (top.size() - 1)];
        const bool testHome = g % 2 == 1;
        s.away.team = testHome ? opp : test;
        s.home.team = testHome ? test : opp;
        s.away.rotationSlot = (g / 2) % 5;
        s.home.rotationSlot = (g / 2) % 5;
        s.seed = random::DeriveSeed(seed, static_cast<std::uint64_t>(g));
        BoxScoreBuilder box;
        auto r = engine.Play(s, &box);
        KBU_ASSERT(r.Ok());
        const int testSide = testHome ? kHome : kAway;
        Result2& out = parts[static_cast<std::size_t>(g)];
        out.games = 1;
        for (const auto& b : box.Box().batters) {
            (b.team == testSide ? out.offense : out.defense).AddBat(b);
        }
        out.defense.errors += box.Box().teams[static_cast<std::size_t>(testSide)].errors;
        for (const auto& p : box.Box().pitchers) {
            if (p.team == testSide && p.starter) {
                out.defense.starterOuts += p.outs;
                out.defense.starts += 1;
            }
        }
    };
    const unsigned n = threads > 0 ? static_cast<unsigned>(threads) : std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < n; ++t) {
        pool.emplace_back([&, t] {
            for (int g = static_cast<int>(t); g < games; g += static_cast<int>(n)) {
                work(g);
            }
        });
    }
    for (auto& th : pool) {
        th.join();
    }
    Result2 total;
    for (const auto& p : parts) { // 순서대로 합산 (결정론)
        total.games += p.games;
        for (Side* dst : {&total.offense, &total.defense}) {
            const Side& src = dst == &total.offense ? p.offense : p.defense;
            dst->pa += src.pa;
            dst->ab += src.ab;
            dst->h += src.h;
            dst->d2 += src.d2;
            dst->d3 += src.d3;
            dst->hr += src.hr;
            dst->bb += src.bb;
            dst->hbp += src.hbp;
            dst->so += src.so;
            dst->sf += src.sf;
            dst->sb += src.sb;
            dst->errors += src.errors;
            dst->starterOuts += src.starterOuts;
            dst->starts += src.starts;
        }
    }
    return total;
}

struct Experiment
{
    const char* attribute;
    const char* metric;
    int direction;
    std::function<void(Player&, int)> set;
    std::function<double(const Result2&)> measure;
};

void SetBat(Player& p, std::initializer_list<BatAttr> attrs, int v)
{
    if (p.role == domain::RegisteredRole::Pitcher) {
        return;
    }
    for (BatAttr a : attrs) {
        p.bat[static_cast<std::size_t>(a)] = static_cast<std::uint8_t>(v);
    }
}

void SetPit(Player& p, std::initializer_list<PitAttr> attrs, int v)
{
    if (!p.CanPitch()) {
        return;
    }
    for (PitAttr a : attrs) {
        p.pit[static_cast<std::size_t>(a)] = static_cast<std::uint8_t>(v);
    }
}

} // namespace

bool ResponseReport::AllPass() const
{
    for (const auto& r : rows) {
        if (!r.monotonic) {
            return false;
        }
    }
    for (const auto& e : extremes) {
        if (!e.within) {
            return false;
        }
    }
    return true;
}

std::string ResponseReport::Render() const
{
    std::string out;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "능력치 반응성 (수준별 %d경기, 시험 팀 1개, 나머지 능력치 50)\n", gamesPerLevel);
    out += buf;
    out += "능력치        지표              방향      20       35       50       65       80    판정\n";
    for (const auto& r : rows) {
        std::snprintf(buf, sizeof(buf), "%-12s  %-16s  %s  ", r.attribute.c_str(), r.metric.c_str(),
                      r.direction > 0 ? "증가" : "감소");
        out += buf;
        for (double v : r.values) {
            std::snprintf(buf, sizeof(buf), "%8.3f ", v);
            out += buf;
        }
        out += r.monotonic ? "  단조\n" : "  위반\n";
    }
    out += "\n극단값 (시험 팀 야수 전 타격 능력치)\n";
    for (const auto& e : extremes) {
        std::snprintf(buf, sizeof(buf), "%-18s 타율 %.3f OPS %.3f (허용 타율 %.3f~%.3f) %s\n", e.label.c_str(), e.avg,
                      e.ops, e.lo, e.hi, e.within ? "통과" : "미달");
        out += buf;
    }
    return out;
}

ResponseReport RunResponsiveness(const data::LoadedPack& src, const rules::RuleSet& rs, const ModelParams& params,
                                 int gamesPerLevel, std::uint64_t seed, int threads)
{
    const data::LoadedPack base = Neutral(src);
    const TeamId test = base.teams[kTestTeam].id;
    const std::vector<Experiment> experiments = {
        {"CON", "타율", +1, [](Player& p, int v) { SetBat(p, {BatAttr::ConL, BatAttr::ConR}, v); },
         [](const Result2& r) { return r.offense.Avg(); }},
        {"CON", "삼진%", -1, [](Player& p, int v) { SetBat(p, {BatAttr::ConL, BatAttr::ConR}, v); },
         [](const Result2& r) { return r.offense.KPct(); }},
        {"POW", "홈런%", +1, [](Player& p, int v) { SetBat(p, {BatAttr::PowL, BatAttr::PowR}, v); },
         [](const Result2& r) { return r.offense.HrPct(); }},
        {"POW", "순장타율", +1, [](Player& p, int v) { SetBat(p, {BatAttr::PowL, BatAttr::PowR}, v); },
         [](const Result2& r) { return r.offense.Slg() - r.offense.Avg(); }},
        {"EYE", "볼넷%", +1, [](Player& p, int v) { SetBat(p, {BatAttr::Eye}, v); },
         [](const Result2& r) { return r.offense.BbPct(); }},
        {"SPD", "BABIP", +1, [](Player& p, int v) { SetBat(p, {BatAttr::Spd}, v); },
         [](const Result2& r) { return r.offense.Babip(); }},
        {"STL", "팀당 도루", +1, [](Player& p, int v) { SetBat(p, {BatAttr::Stl}, v); },
         [](const Result2& r) { return r.offense.sb / r.games; }},
        {"STF", "상대 삼진%", +1, [](Player& p, int v) { SetPit(p, {PitAttr::Stf}, v); },
         [](const Result2& r) { return r.defense.KPct(); }},
        {"CTL", "상대 볼넷%", -1, [](Player& p, int v) { SetPit(p, {PitAttr::Ctl}, v); },
         [](const Result2& r) { return r.defense.BbPct(); }},
        {"STA", "선발 아웃 수", +1, [](Player& p, int v) { SetPit(p, {PitAttr::Sta}, v); },
         [](const Result2& r) { return r.defense.starterOuts / std::max(1.0, r.defense.starts); }},
        {"FLD_RANGE", "상대 BABIP", -1,
         [](Player& p, int v) { SetBat(p, {BatAttr::FldRange, BatAttr::FldReact}, v); },
         [](const Result2& r) { return r.defense.Babip(); }},
        {"FLD_HANDS", "팀당 실책", -1, [](Player& p, int v) { SetBat(p, {BatAttr::FldHands}, v); },
         [](const Result2& r) { return r.defense.errors / r.games; }},
    };

    ResponseReport report;
    report.gamesPerLevel = gamesPerLevel;
    for (const auto& ex : experiments) {
        ResponseRow row;
        row.attribute = ex.attribute;
        row.metric = ex.metric;
        row.direction = ex.direction;
        for (std::size_t i = 0; i < kResponseLevels.size(); ++i) {
            data::LoadedPack pack = base;
            const int level = kResponseLevels[i];
            ApplyToTeam(pack, test, [&](Player& p) { ex.set(p, level); });
            row.values[i] = ex.measure(Play(pack, rs, params, gamesPerLevel, seed, threads));
        }
        row.monotonic = true;
        for (std::size_t i = 1; i < row.values.size(); ++i) {
            const double d = (row.values[i] - row.values[i - 1]) * row.direction;
            row.monotonic = row.monotonic && d > 0.0;
        }
        report.rows.push_back(row);
    }
    // 극단값: 전 타격 능력치 99 / 1 (나머지 50 리그 상대)
    const std::initializer_list<BatAttr> hitting = {BatAttr::ConL, BatAttr::ConR, BatAttr::PowL, BatAttr::PowR,
                                                    BatAttr::Eye,  BatAttr::Dis,  BatAttr::Spd,  BatAttr::Lau};
    struct Ext
    {
        const char* label;
        int level;
        double lo, hi;
    };
    for (const Ext& e : {Ext{"전 능력치 99 타선", 99, 0.300, 0.420}, Ext{"전 능력치 1 타선", 1, 0.100, 0.230}}) {
        data::LoadedPack pack = base;
        ApplyToTeam(pack, test, [&](Player& p) { SetBat(p, hitting, e.level); });
        const Result2 r = Play(pack, rs, params, gamesPerLevel, seed, threads);
        ExtremeRow x;
        x.label = e.label;
        x.avg = r.offense.Avg();
        x.ops = r.offense.Obp() + r.offense.Slg();
        x.lo = e.lo;
        x.hi = e.hi;
        x.within = x.avg >= e.lo && x.avg <= e.hi;
        report.extremes.push_back(x);
    }
    return report;
}

} // namespace kbu::season
