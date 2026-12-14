#include "kbu/league/standings.hpp"

#include <algorithm>
#include <map>

namespace kbu::league {

namespace {

double Pct(int w, int l)
{
    return w + l == 0 ? 0.0 : static_cast<double>(w) / static_cast<double>(w + l);
}

bool SamePct(const StandingRow& a, const StandingRow& b)
{
    // 정수 비교로 같은 승률 판정 (a.w / (a.w+a.l) == b.w / (b.w+b.l))
    const long long da = a.wins + a.losses;
    const long long db = b.wins + b.losses;
    if (da == 0 || db == 0) {
        return da == db;
    }
    return static_cast<long long>(a.wins) * db == static_cast<long long>(b.wins) * da;
}

bool BetterPct(const StandingRow& a, const StandingRow& b)
{
    const long long da = a.wins + a.losses;
    const long long db = b.wins + b.losses;
    if (da == 0 || db == 0) {
        return da != 0 && db == 0 ? a.wins > 0 : false;
    }
    return static_cast<long long>(a.wins) * db > static_cast<long long>(b.wins) * da;
}

// 동률 그룹 안의 상대 전적
struct HeadToHead
{
    int w = 0, l = 0, runs = 0;
};

// X가 남은 경기에서 a승(나머지 패) 할 때 최저 승률 > Y가 b패(나머지 승) 할 때 최고 승률?
bool Clinched(const StandingRow& x, int rx, int a, const StandingRow& y, int ry, int b)
{
    const int xw = x.wins + a;
    const int xl = x.losses + (rx - a);
    const int yw = y.wins + (ry - b);
    const int yl = y.losses + b;
    return static_cast<long long>(xw) * (yw + yl) > static_cast<long long>(yw) * (xw + xl);
}

// X가 Y를 확실히 앞서기 위해 필요한 (X 승 + Y 패) 최소 수. 불가능하면 -1.
int MagicVs(const StandingRow& x, int rx, const StandingRow& y, int ry)
{
    for (int m = 0; m <= rx + ry; ++m) {
        bool all = true;
        bool any = false;
        for (int a = 0; a <= m; ++a) {
            const int b = m - a;
            if (a > rx || b > ry) {
                continue;
            }
            any = true;
            if (!Clinched(x, rx, a, y, ry, b)) {
                all = false;
                break;
            }
        }
        if (any && all) {
            return m;
        }
    }
    return -1;
}

} // namespace

std::vector<StandingRow> ComputeStandings(const StandingsInput& in)
{
    std::map<std::uint32_t, StandingRow> rows;
    for (TeamId t : in.teams) {
        rows[t.value].team = t;
    }
    std::vector<GameOutcome> games = in.games;
    std::sort(games.begin(), games.end(), [](const GameOutcome& a, const GameOutcome& b) {
        return a.date < b.date || (a.date == b.date && a.id < b.id);
    });
    std::map<std::uint32_t, std::vector<char>> results; // 'W','L','T' 시간순
    std::map<std::pair<std::uint32_t, std::uint32_t>, HeadToHead> h2h;
    for (const auto& g : games) {
        auto& a = rows[g.away.value];
        auto& h = rows[g.home.value];
        a.runsFor += g.awayRuns;
        a.runsAgainst += g.homeRuns;
        h.runsFor += g.homeRuns;
        h.runsAgainst += g.awayRuns;
        auto& ah = h2h[{g.away.value, g.home.value}];
        auto& ha = h2h[{g.home.value, g.away.value}];
        ah.runs += g.awayRuns;
        ha.runs += g.homeRuns;
        if (g.tie) {
            ++a.ties;
            ++h.ties;
            ++a.awayT;
            ++h.homeT;
            results[g.away.value].push_back('T');
            results[g.home.value].push_back('T');
        } else if (g.awayRuns > g.homeRuns) {
            ++a.wins;
            ++h.losses;
            ++a.awayW;
            ++h.homeL;
            ++ah.w;
            ++ha.l;
            results[g.away.value].push_back('W');
            results[g.home.value].push_back('L');
        } else {
            ++h.wins;
            ++a.losses;
            ++h.homeW;
            ++a.awayL;
            ++ha.w;
            ++ah.l;
            results[g.home.value].push_back('W');
            results[g.away.value].push_back('L');
        }
    }
    std::vector<StandingRow> out;
    for (TeamId t : in.teams) {
        StandingRow r = rows[t.value];
        r.pct = Pct(r.wins, r.losses);
        const auto& res = results[t.value];
        for (std::size_t i = res.size() > 10 ? res.size() - 10 : 0; i < res.size(); ++i) {
            r.last10W += res[i] == 'W';
            r.last10L += res[i] == 'L';
            r.last10T += res[i] == 'T';
        }
        if (!res.empty()) {
            const char last = res.back();
            int n = 0;
            for (auto it = res.rbegin(); it != res.rend() && *it == last; ++it) {
                ++n;
            }
            r.streak = std::to_string(n) + (last == 'W' ? "승" : last == 'L' ? "패" : "무");
        }
        out.push_back(r);
    }

    auto prevIndex = [&](TeamId t) {
        const auto& order = in.prevSeasonOrder.empty() ? in.teams : in.prevSeasonOrder;
        for (std::size_t i = 0; i < order.size(); ++i) {
            if (order[i] == t) {
                return static_cast<int>(i);
            }
        }
        return static_cast<int>(order.size());
    };
    // 1) 승률 내림차순 (정수 비교), 2) 같은 승률 그룹은 동률 규칙
    std::stable_sort(out.begin(), out.end(), [](const StandingRow& a, const StandingRow& b) { return BetterPct(a, b); });
    for (std::size_t i = 0; i < out.size();) {
        std::size_t j = i + 1;
        while (j < out.size() && SamePct(out[i], out[j])) {
            ++j;
        }
        if (j - i > 1) {
            std::vector<TeamId> group;
            for (std::size_t k = i; k < j; ++k) {
                group.push_back(out[k].team);
            }
            auto groupH2H = [&](TeamId t) {
                HeadToHead s;
                for (TeamId o : group) {
                    if (o == t) {
                        continue;
                    }
                    const auto it = h2h.find({t.value, o.value});
                    if (it != h2h.end()) {
                        s.w += it->second.w;
                        s.l += it->second.l;
                        s.runs += it->second.runs;
                    }
                }
                return s;
            };
            std::stable_sort(out.begin() + static_cast<std::ptrdiff_t>(i), out.begin() + static_cast<std::ptrdiff_t>(j),
                             [&](const StandingRow& a, const StandingRow& b) {
                                 for (auto tb : in.rule.tiebreakers) {
                                     switch (tb) {
                                     case domain::Tiebreaker::HeadToHeadWinPct: {
                                         const auto ha = groupH2H(a.team);
                                         const auto hb = groupH2H(b.team);
                                         const long long l = static_cast<long long>(ha.w) * (hb.w + hb.l);
                                         const long long r = static_cast<long long>(hb.w) * (ha.w + ha.l);
                                         if (l != r) {
                                             return l > r;
                                         }
                                         break;
                                     }
                                     case domain::Tiebreaker::HeadToHeadRuns: {
                                         const int ra = groupH2H(a.team).runs;
                                         const int rb = groupH2H(b.team).runs;
                                         if (ra != rb) {
                                             return ra > rb;
                                         }
                                         break;
                                     }
                                     case domain::Tiebreaker::PrevSeasonRank: {
                                         const int pa = prevIndex(a.team);
                                         const int pb = prevIndex(b.team);
                                         if (pa != pb) {
                                             return pa < pb;
                                         }
                                         break;
                                     }
                                     case domain::Tiebreaker::RunDifferential: {
                                         const int da = a.runsFor - a.runsAgainst;
                                         const int db = b.runsFor - b.runsAgainst;
                                         if (da != db) {
                                             return da > db;
                                         }
                                         break;
                                     }
                                     }
                                 }
                                 return a.team < b.team;
                             });
        }
        i = j;
    }
    // 3) 순위결정전 결과: 진 팀이 이긴 팀보다 앞이면 자리를 바꾼다.
    for (const auto& tb : in.tiebreaks) {
        std::size_t wi = out.size();
        std::size_t li = out.size();
        for (std::size_t k = 0; k < out.size(); ++k) {
            wi = out[k].team == tb.winner ? k : wi;
            li = out[k].team == tb.loser ? k : li;
        }
        if (wi < out.size() && li < out.size() && li < wi) {
            std::swap(out[wi], out[li]);
        }
    }
    // 게임차, 표시 순위
    for (std::size_t k = 0; k < out.size(); ++k) {
        const auto& lead = out.front();
        out[k].gamesBehind =
            ((lead.wins - out[k].wins) + (out[k].losses - lead.losses)) / 2.0;
        out[k].displayRank = static_cast<int>(k) + 1;
        if (k > 0 && SamePct(out[k], out[k - 1])) {
            out[k].displayRank = out[k - 1].displayRank;
        }
    }
    // 매직·트래직넘버 (무승부 없는 남은 경기 가정)
    if (in.gamesPerTeam > 0 && out.size() >= 2) {
        auto remaining = [&](const StandingRow& r) { return std::max(0, in.gamesPerTeam - r.Games()); };
        int magic = 0;
        for (std::size_t k = 1; k < out.size(); ++k) {
            const int m = MagicVs(out[0], remaining(out[0]), out[k], remaining(out[k]));
            magic = m < 0 ? -1 : (magic < 0 ? -1 : std::max(magic, m));
        }
        out[0].magicNumber = magic;
        const std::size_t spots = static_cast<std::size_t>(in.postseasonSpots);
        if (spots > 0 && spots < out.size()) {
            const StandingRow& cut = out[spots - 1];
            for (std::size_t k = spots; k < out.size(); ++k) {
                out[k].tragicNumber = MagicVs(cut, remaining(cut), out[k], remaining(out[k]));
            }
        }
    }
    return out;
}

std::vector<TiebreakNeed> FindTiebreakGames(const std::vector<StandingRow>& rows, const domain::StandingsRule& rule,
                                            const std::vector<TiebreakResult>& done)
{
    std::vector<TiebreakNeed> out;
    for (int rank : rule.tiebreakGameRanks) {
        const std::size_t i = static_cast<std::size_t>(rank - 1);
        if (i + 1 >= rows.size() || !SamePct(rows[i], rows[i + 1])) {
            continue;
        }
        bool played = false;
        for (const auto& d : done) {
            played = played || ((d.winner == rows[i].team && d.loser == rows[i + 1].team) ||
                                (d.winner == rows[i + 1].team && d.loser == rows[i].team));
        }
        if (!played) {
            out.push_back(TiebreakNeed{rank, rows[i].team, rows[i + 1].team});
        }
    }
    return out;
}

} // namespace kbu::league
