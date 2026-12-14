#include "kbu/season/season_lite.hpp"

#include "kbu/match/event_io.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <thread>

namespace kbu::season {

using namespace kbu::match;

std::uint64_t CombineHash(std::uint64_t h, std::uint64_t v)
{
    return random::Mix64(h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2)));
}

void LeagueTotals::Add(const BoxScore& box, const GameSummary& sum)
{
    ++games;
    runs += box.teams[0].runs + box.teams[1].runs;
    errors += box.teams[0].errors + box.teams[1].errors;
    for (const auto& b : box.batters) {
        pa += b.pa;
        ab += b.ab;
        h += b.h;
        d2 += b.d2;
        d3 += b.d3;
        hr += b.hr;
        bb += b.bb;
        ibb += b.ibb;
        hbp += b.hbp;
        so += b.so;
        sf += b.sf;
        sh += b.sh;
        sb += b.sb;
        cs += b.cs;
        gidp += b.gidp;
    }
    for (const auto& p : box.pitchers) {
        er += p.er;
        outs += p.outs;
    }
    pitches += sum.totalPitches;
    minutes += sum.durationMin;
    ties += box.tie ? 1 : 0;
    extraInnings += box.innings > 9 ? 1 : 0;
}

std::string LeagueTotals::Describe() const
{
    if (games == 0 || ab == 0 || pa == 0) {
        return "경기 없음\n";
    }
    const double tg = 2.0 * static_cast<double>(games);
    const double avg = static_cast<double>(h) / static_cast<double>(ab);
    const double obp = static_cast<double>(h + bb + ibb + hbp) / static_cast<double>(ab + bb + ibb + hbp + sf);
    const double slg = static_cast<double>(h + d2 + 2 * d3 + 3 * hr) / static_cast<double>(ab);
    const double era = outs > 0 ? 27.0 * static_cast<double>(er) / static_cast<double>(outs) : 0.0;
    char buf[1024];
    std::snprintf(buf, sizeof(buf),
                  "경기 %lld (무승부 %lld, 연장 %lld)\n"
                  "팀당 득점 %.2f | 타율 %.3f 출루율 %.3f 장타율 %.3f OPS %.3f | 평균자책 %.2f\n"
                  "삼진%% %.1f 볼넷%% %.1f 사구%% %.1f | 팀당 홈런 %.2f 2루타 %.2f 3루타 %.2f\n"
                  "팀당 도루 %.2f (성공률 %.0f%%) 병살 %.2f 희생번트 %.2f 실책 %.2f\n"
                  "경기당 투구 %.1f (팀당 %.1f) | 평균 경기 시간 %.0f분\n",
                  games, ties, extraInnings, static_cast<double>(runs) / tg, avg, obp, slg, obp + slg, era,
                  100.0 * static_cast<double>(so) / static_cast<double>(pa),
                  100.0 * static_cast<double>(bb + ibb) / static_cast<double>(pa),
                  100.0 * static_cast<double>(hbp) / static_cast<double>(pa), static_cast<double>(hr) / tg,
                  static_cast<double>(d2) / tg, static_cast<double>(d3) / tg, static_cast<double>(sb) / tg,
                  sb + cs > 0 ? 100.0 * static_cast<double>(sb) / static_cast<double>(sb + cs) : 0.0,
                  static_cast<double>(gidp) / tg, static_cast<double>(sh) / tg, static_cast<double>(errors) / tg,
                  static_cast<double>(pitches) / static_cast<double>(games), static_cast<double>(pitches) / tg,
                  minutes / static_cast<double>(games));
    return buf;
}

std::vector<ScheduledGame> MakeSchedule(const std::vector<TeamId>& teams, int gamesPerTeam)
{
    std::vector<TeamId> ring = teams;
    if (ring.size() % 2 == 1) {
        ring.push_back(TeamId{}); // 휴식 자리
    }
    const std::size_t n = ring.size();
    const std::size_t rounds = n - 1;
    const int perCycle = static_cast<int>(teams.size()) - 1;
    const int cycles = perCycle > 0 ? gamesPerTeam / perCycle : 0;
    std::vector<ScheduledGame> games;
    int day = 0;
    for (int c = 0; c < cycles; ++c) {
        std::vector<TeamId> r = ring;
        for (std::size_t round = 0; round < rounds; ++round, ++day) {
            for (std::size_t i = 0; i < n / 2; ++i) {
                TeamId a = r[i];
                TeamId b = r[n - 1 - i];
                if (!a.IsValid() || !b.IsValid()) {
                    continue;
                }
                const bool flip = ((round + i) % 2 == 1) != (c % 2 == 1);
                games.push_back(ScheduledGame{day, flip ? b : a, flip ? a : b});
            }
            // 0번 고정, 나머지 회전
            std::rotate(r.begin() + 1, r.end() - 1, r.end());
        }
    }
    return games;
}

SeasonRunner::SeasonRunner(const data::LoadedPack& pack, const rules::RuleSet& rs, const ModelParams& params)
    : pack(pack), rs(rs), params(params), model(pack, this->params), engine(pack, rs, model, this->params)
{
}

Result<GameSummary> SeasonRunner::PlayOne(const GameSetup& setup, IEventSink* sink) const
{
    return engine.Play(setup, sink);
}

namespace {

struct Appearance
{
    int day = 0;
    int pitches = 0;
};

struct GameOutput
{
    bool ok = false;
    std::string error;
    GameSummary summary;
    BoxScore box;
    std::uint64_t hash = 0;
    std::vector<std::string> issues;
};

} // namespace

Result<SeasonResult> SeasonRunner::Run(const SeasonConfig& cfg) const
{
    std::vector<TeamId> teamIds;
    for (const auto& t : pack.teams) {
        teamIds.push_back(t.id);
    }
    const auto schedule = MakeSchedule(teamIds, cfg.gamesPerTeam);
    std::map<std::uint32_t, int> teamGames;                      // 팀별 치른 경기 수 (로테이션)
    std::map<std::uint32_t, std::vector<Appearance>> pitcherLog; // 투수별 등판 기록
    std::map<std::uint32_t, TeamRecord> records;
    for (TeamId id : teamIds) {
        records[id.value].team = id;
    }

    auto unavailableFor = [&](TeamId team, int day) {
        std::vector<PlayerId> out;
        for (PlayerId id : pack.GetTeam(team).roster) {
            const auto it = pitcherLog.find(id.value);
            if (it == pitcherLog.end()) {
                continue;
            }
            const auto& apps = it->second;
            bool rest = false;
            bool yesterday = false;
            bool twoDaysAgo = false;
            for (const auto& a : apps) {
                const int ago = day - a.day;
                if (a.pitches >= 50 && ago <= 4) {
                    rest = true; // 선발급 투구 후 4일 휴식
                }
                if (ago == 1) {
                    yesterday = true;
                    rest = rest || a.pitches >= 30;
                }
                if (ago == 2) {
                    twoDaysAgo = true;
                }
            }
            if (rest || (yesterday && twoDaysAgo)) {
                out.push_back(id);
            }
        }
        return out;
    };

    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    const unsigned threads = cfg.threads > 0 ? static_cast<unsigned>(cfg.threads) : hw;

    SeasonResult result;
    std::size_t i = 0;
    while (i < schedule.size()) {
        const int day = schedule[i].day;
        std::size_t j = i;
        while (j < schedule.size() && schedule[j].day == day) {
            ++j;
        }
        // 하루치 경기 준비 (이전 날까지의 상태에만 의존 → 병렬 실행해도 결정론)
        std::vector<GameSetup> setups;
        for (std::size_t k = i; k < j; ++k) {
            const auto& g = schedule[k];
            GameSetup s;
            s.away.team = g.away;
            s.home.team = g.home;
            s.away.rotationSlot = teamGames[g.away.value] % 5;
            s.home.rotationSlot = teamGames[g.home.value] % 5;
            s.away.unavailable = unavailableFor(g.away, day);
            s.home.unavailable = unavailableFor(g.home, day);
            s.seed = random::DeriveSeed(cfg.seed, static_cast<std::uint64_t>(k));
            s.month = std::clamp(3 + day / 26, 3, 10);
            setups.push_back(std::move(s));
        }
        std::vector<GameOutput> outputs(setups.size());
        auto work = [&](std::size_t idx) {
            GameOutput& o = outputs[idx];
            EventLog log;
            BoxScoreBuilder builder;
            MultiSink sink;
            sink.Add(&builder);
            if (cfg.checkConsistency || cfg.hashEvents) {
                sink.Add(&log);
            }
            auto r = engine.Play(setups[idx], &sink);
            if (!r) {
                o.error = r.GetError().message;
                return;
            }
            o.ok = true;
            o.summary = r.Value();
            o.box = builder.Box();
            if (cfg.checkConsistency) {
                o.issues = CheckConsistency(o.box, log.events);
            }
            if (cfg.hashEvents) {
                o.hash = EventHash(log.events);
            }
        };
        if (threads <= 1 || setups.size() <= 1) {
            for (std::size_t k = 0; k < setups.size(); ++k) {
                work(k);
            }
        } else {
            std::vector<std::thread> pool;
            for (std::size_t k = 0; k < setups.size(); ++k) {
                pool.emplace_back(work, k);
                if (pool.size() >= threads) {
                    for (auto& t : pool) {
                        t.join();
                    }
                    pool.clear();
                }
            }
            for (auto& t : pool) {
                t.join();
            }
        }
        // 순서대로 병합
        for (std::size_t k = 0; k < outputs.size(); ++k) {
            const GameOutput& o = outputs[k];
            const std::size_t gameIndex = i + k;
            if (!o.ok) {
                return MakeError(ErrorCode::Internal,
                                 "경기 " + std::to_string(gameIndex) + " 실패: " + o.error);
            }
            for (const auto& issue : o.issues) {
                result.problems.push_back("경기 " + std::to_string(gameIndex) + ": " + issue);
            }
            result.hash = CombineHash(result.hash, o.hash);
            result.totals.Add(o.box, o.summary);
            ++result.gamesPlayed;
            const auto& g = schedule[gameIndex];
            ++teamGames[g.away.value];
            ++teamGames[g.home.value];
            TeamRecord& ra = records[g.away.value];
            TeamRecord& rh = records[g.home.value];
            const int a = o.summary.awayRuns;
            const int h = o.summary.homeRuns;
            ra.runsFor += a;
            ra.runsAgainst += h;
            rh.runsFor += h;
            rh.runsAgainst += a;
            if (o.summary.tie) {
                ++ra.ties;
                ++rh.ties;
            } else if (a > h) {
                ++ra.wins;
                ++rh.losses;
            } else {
                ++rh.wins;
                ++ra.losses;
            }
            for (const auto& u : o.summary.usage) {
                pitcherLog[u.pitcher.value].push_back(Appearance{day, u.pitches});
            }
        }
        i = j;
    }
    for (const auto& [id, rec] : records) {
        result.standings.push_back(rec);
    }
    std::stable_sort(result.standings.begin(), result.standings.end(),
                     [](const TeamRecord& a, const TeamRecord& b) { return a.WinPct() > b.WinPct(); });
    return result;
}

} // namespace kbu::season
