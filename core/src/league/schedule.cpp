#include "kbu/league/schedule.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <map>

namespace kbu::league {

using calendar::Date;

namespace {

// h경기를 길이 L 이하의 시리즈로 고르게 나눈다 (큰 시리즈 먼저).
std::deque<int> SplitSeries(int h, int L)
{
    std::deque<int> out;
    if (h <= 0) {
        return out;
    }
    const int k = (h + L - 1) / L;
    const int base = h / k;
    const int extra = h % k;
    for (int i = 0; i < k; ++i) {
        out.push_back(base + (i < extra ? 1 : 0));
    }
    return out;
}

struct Series
{
    TeamId home;
    TeamId away;
    int size = 0;
};

bool IsBlocked(Date d, const rules::SeasonRules& r, Date asbStart, Date asbEnd)
{
    if (r.restWeekday >= 0 && static_cast<int>(d.GetWeekday()) == r.restWeekday) {
        return true;
    }
    return d >= asbStart && d < asbEnd;
}

// d 부터 시작하는 연속 경기 가능 일수 (휴식 요일·올스타 브레이크 전까지, 최대 limit)
int BlockLength(Date d, const rules::SeasonRules& r, Date asbStart, Date asbEnd, int limit)
{
    int n = 0;
    while (n < limit && !IsBlocked(d.AddDays(n), r, asbStart, asbEnd)) {
        ++n;
    }
    return n;
}

// 원형 방식으로 만든 한 주기의 라운드 (각 라운드 = 서로 겹치지 않는 대진 목록)
std::vector<std::vector<std::pair<TeamId, TeamId>>> CircleRounds(const std::vector<TeamId>& teams)
{
    std::vector<TeamId> r = teams;
    if (r.size() % 2 == 1) {
        r.push_back(TeamId{}); // 휴식 자리
    }
    const std::size_t m = r.size();
    std::vector<std::vector<std::pair<TeamId, TeamId>>> out;
    for (std::size_t round = 0; round + 1 < m; ++round) {
        std::vector<std::pair<TeamId, TeamId>> rs;
        for (std::size_t i = 0; i < m / 2; ++i) {
            const TeamId a = r[i];
            const TeamId b = r[m - 1 - i];
            if (a.IsValid() && b.IsValid()) {
                rs.emplace_back((round + i) % 2 == 1 ? b : a, (round + i) % 2 == 1 ? a : b);
            }
        }
        out.push_back(std::move(rs));
        std::rotate(r.begin() + 1, r.end() - 1, r.end());
    }
    return out;
}

// 홈·원정 연속 길이 제한 (docs/15: 시리즈 배정). 같은 두 팀의 같은 길이 시리즈끼리 홈만 맞바꾸므로
// 날짜·상대·팀당 홈 경기 수는 그대로다. 연속 2시리즈까지는 벌점이 없고 그보다 길수록 크게 준다.
void BalanceHomeStreaks(std::vector<std::vector<Series>>& rounds, random::Rng& rng)
{
    auto cost = [&](TeamId team) {
        int total = 0;
        int run = 0;
        bool last = false;
        for (const auto& rs : rounds) {
            for (const auto& s : rs) {
                if (s.home != team && s.away != team) {
                    continue;
                }
                const bool home = s.home == team;
                run = run > 0 && home == last ? run + 1 : 1;
                last = home;
                total += run > 2 ? (run - 2) * (run - 2) * (run - 2) : 0;
            }
        }
        return total;
    };
    std::vector<Series*> all;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<Series*>> byPair;
    for (auto& rs : rounds) {
        for (auto& s : rs) {
            all.push_back(&s);
            byPair[{std::min(s.home.value, s.away.value), std::max(s.home.value, s.away.value)}].push_back(&s);
        }
    }
    if (all.empty()) {
        return;
    }
    const int tries = static_cast<int>(all.size()) * 60;
    for (int i = 0; i < tries; ++i) {
        Series* a = all[rng.NextBelow(static_cast<std::uint32_t>(all.size()))];
        const auto& same = byPair[{std::min(a->home.value, a->away.value), std::max(a->home.value, a->away.value)}];
        Series* b = same[rng.NextBelow(static_cast<std::uint32_t>(same.size()))];
        if (a->home == b->home || a->size != b->size) {
            continue;
        }
        const TeamId x = a->home;
        const TeamId y = a->away;
        const int before = cost(x) + cost(y);
        std::swap(a->home, a->away);
        std::swap(b->home, b->away);
        if (cost(x) + cost(y) > before) { // 같은 벌점은 받아들여 막다른 곳에서 빠져나온다
            std::swap(a->home, a->away);
            std::swap(b->home, b->away);
        }
    }
}
} // namespace

PairPlan MakePairPlan(const std::vector<TeamId>& teams, const std::vector<std::vector<TeamId>>& divisions,
                      int gamesPerTeam, int gamesVsOtherDivision)
{
    PairPlan plan;
    const int n = static_cast<int>(teams.size());
    if (n < 2) {
        plan.error = "팀이 2개 이상 필요";
        return plan;
    }
    std::map<std::uint32_t, int> divOf;
    for (std::size_t d = 0; d < divisions.size(); ++d) {
        for (TeamId t : divisions[d]) {
            divOf[t.value] = static_cast<int>(d);
        }
    }
    for (TeamId t : teams) {
        int same = 0;
        int other = 0;
        for (TeamId o : teams) {
            if (o == t) {
                continue;
            }
            (divisions.empty() || divOf[o.value] == divOf[t.value] ? same : other) += 1;
        }
        const int rest = gamesPerTeam - other * gamesVsOtherDivision;
        if (same == 0 || rest < 0 || rest % same != 0) {
            plan.error = "팀당 경기 수(" + std::to_string(gamesPerTeam) + ")를 상대 팀에 균등 배분할 수 없음";
            return plan;
        }
        for (TeamId o : teams) {
            if (o != t) {
                const bool sameDiv = divisions.empty() || divOf[o.value] == divOf[t.value];
                plan.games[{std::min(t.value, o.value), std::max(t.value, o.value)}] =
                    sameDiv ? rest / same : gamesVsOtherDivision;
            }
        }
    }
    return plan;
}

int PairPlan::Games(TeamId a, TeamId b) const
{
    const auto it = games.find({std::min(a.value, b.value), std::max(a.value, b.value)});
    return it == games.end() ? 0 : it->second;
}

Result<std::vector<ScheduledGame>> GenerateRegularSchedule(const std::vector<TeamId>& teams,
                                                            const rules::SeasonRules& rules, int year, int league,
                                                            std::uint64_t seed, std::uint32_t& nextGameId,
                                                            const std::vector<std::vector<TeamId>>& divisions)
{
    const int n = static_cast<int>(teams.size());
    const PairPlan plan = MakePairPlan(teams, divisions, rules.gamesPerTeam, rules.gamesVsOtherDivision);
    if (!plan.error.empty()) {
        return MakeError(ErrorCode::InvalidArgument, "일정 생성: " + plan.error);
    }
    const int L = std::max(1, rules.seriesLength);

    // 팀 쌍별 홈 시리즈 목록
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::deque<int>> homeSeries;
    std::size_t maxSeriesPerPair = 0;
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            const int perPair = plan.Games(teams[static_cast<std::size_t>(i)], teams[static_cast<std::size_t>(j)]);
            int hi = perPair / 2;
            int hj = perPair / 2;
            if (perPair % 2 == 1) {
                ((i + j) % 2 == 0 ? hi : hj) += 1;
            }
            auto si = SplitSeries(hi, L);
            auto sj = SplitSeries(hj, L);
            maxSeriesPerPair = std::max(maxSeriesPerPair, si.size() + sj.size());
            homeSeries[{teams[static_cast<std::size_t>(i)].value, teams[static_cast<std::size_t>(j)].value}] = si;
            homeSeries[{teams[static_cast<std::size_t>(j)].value, teams[static_cast<std::size_t>(i)].value}] = sj;
        }
    }

    random::Rng rng(random::DeriveSeed(seed, "schedule"));
    std::vector<std::vector<Series>> rounds;
    // 대진 하나에 시리즈 배정 (홈 목록이 비었으면 홈·원정을 바꿔 본다)
    auto take = [&](TeamId home, TeamId away, std::vector<Series>& rs) {
        auto* list = &homeSeries[{home.value, away.value}];
        if (list->empty()) {
            std::swap(home, away);
            list = &homeSeries[{home.value, away.value}];
        }
        if (!list->empty()) {
            rs.push_back(Series{home, away, list->front()});
            list->pop_front();
        }
    };
    const bool twoEqualDivisions = divisions.size() == 2 && divisions[0].size() == divisions[1].size();
    if (twoEqualDivisions) {
        // 지구 2개: 같은 지구 라운드(두 지구 동시)와 지구 간 라운드(A[i] - B[(i+r)%k])를 따로 만들어 섞는다
        const auto& A = divisions[0];
        const auto& B = divisions[1];
        const std::size_t k = A.size();
        const auto ra = CircleRounds(A);
        const auto rb = CircleRounds(B);
        std::vector<std::vector<Series>> pool;
        for (std::size_t c = 0; c < maxSeriesPerPair; ++c) {
            for (std::size_t r = 0; r < ra.size(); ++r) {
                std::vector<Series> rs;
                for (const auto* src : {&ra[r], &rb[r]}) {
                    for (const auto& [h, a] : *src) {
                        take(c % 2 == 1 ? a : h, c % 2 == 1 ? h : a, rs);
                    }
                }
                if (!rs.empty()) {
                    pool.push_back(std::move(rs));
                }
            }
            for (std::size_t r = 0; r < k; ++r) {
                std::vector<Series> rs;
                for (std::size_t i = 0; i < k; ++i) {
                    const TeamId a = A[i];
                    const TeamId b = B[(i + r) % k];
                    take((c + i) % 2 == 0 ? a : b, (c + i) % 2 == 0 ? b : a, rs);
                }
                if (!rs.empty()) {
                    pool.push_back(std::move(rs));
                }
            }
        }
        for (std::size_t q = pool.size(); q > 1; --q) {
            std::swap(pool[q - 1], pool[rng.NextBelow(static_cast<std::uint32_t>(q))]);
        }
        rounds = std::move(pool);
    }
    // 원형 방식 라운드 (주기마다 홈·원정 교대)
    std::vector<TeamId> ring = teams;
    if (ring.size() % 2 == 1) {
        ring.push_back(TeamId{}); // 휴식 자리
    }
    const std::size_t m = ring.size();
    for (std::size_t c = 0; c < (twoEqualDivisions ? 0 : maxSeriesPerPair); ++c) {
        std::vector<TeamId> r = ring;
        std::vector<std::vector<Series>> cycleRounds;
        for (std::size_t round = 0; round + 1 < m; ++round) {
            std::vector<Series> rs;
            for (std::size_t i = 0; i < m / 2; ++i) {
                TeamId a = r[i];
                TeamId b = r[m - 1 - i];
                if (!a.IsValid() || !b.IsValid()) {
                    continue;
                }
                const bool flip = ((round + i) % 2 == 1) != (c % 2 == 1);
                TeamId home = flip ? b : a;
                TeamId away = flip ? a : b;
                auto* list = &homeSeries[{home.value, away.value}];
                if (list->empty()) {
                    std::swap(home, away);
                    list = &homeSeries[{home.value, away.value}];
                }
                if (list->empty()) {
                    continue;
                }
                rs.push_back(Series{home, away, list->front()});
                list->pop_front();
            }
            if (!rs.empty()) {
                cycleRounds.push_back(std::move(rs));
            }
            std::rotate(r.begin() + 1, r.end() - 1, r.end());
        }
        // 주기 안 라운드 순서를 섞어 매 주기 같은 순서가 되지 않게 한다.
        for (std::size_t k = cycleRounds.size(); k > 1; --k) {
            std::swap(cycleRounds[k - 1], cycleRounds[rng.NextBelow(static_cast<std::uint32_t>(k))]);
        }
        for (auto& cr : cycleRounds) {
            rounds.push_back(std::move(cr));
        }
    }

    const Date opening = Date::FromMmdd(year, rules.openingDayMmdd);
    const Date asbStart = Date::FromMmdd(year, rules.allStarBreakMmdd);
    const Date asbEnd = asbStart.AddDays(rules.allStarBreakDays);
    auto roundSize = [](const std::vector<Series>& rs) {
        int s = 0;
        for (const auto& x : rs) {
            s = std::max(s, x.size);
        }
        return s;
    };
    // 짧은 시리즈(2연전)는 시즌 뒤로 모아 빈 날 없이 잇는다. 한 주 6일 = 3연전 2번 또는 2연전 3번
    std::stable_partition(rounds.begin(), rounds.end(), [&](const std::vector<Series>& rs) { return roundSize(rs) >= L; });
    // 개막 주말처럼 첫 블록이 시리즈 길이보다 짧으면, 그 블록에 들어가는 짧은 라운드를 맨 앞으로 옮긴다.
    {
        const int first = BlockLength(opening, rules, asbStart, asbEnd, L);
        if (first > 0 && first < L) {
            for (std::size_t k = 0; k < rounds.size(); ++k) {
                if (roundSize(rounds[k]) <= first) {
                    std::rotate(rounds.begin(), rounds.begin() + static_cast<std::ptrdiff_t>(k),
                                rounds.begin() + static_cast<std::ptrdiff_t>(k) + 1);
                    break;
                }
            }
        }
    }

    random::Rng homeRng(random::DeriveSeed(seed, "schedule-home"));
    BalanceHomeStreaks(rounds, homeRng);

    std::vector<ScheduledGame> games;
    Date d = opening;
    for (const auto& rs : rounds) {
        const int need = roundSize(rs);
        int guard = 0;
        for (;;) {
            if (++guard > 400) {
                return MakeError(ErrorCode::Internal, "일정 생성: 날짜 배정 실패");
            }
            if (IsBlocked(d, rules, asbStart, asbEnd)) {
                d = d.AddDays(1);
                continue;
            }
            const int block = BlockLength(d, rules, asbStart, asbEnd, L);
            if (block >= need) {
                for (const auto& s : rs) {
                    for (int k = 0; k < s.size; ++k) {
                        ScheduledGame g;
                        g.id = GameId(nextGameId++);
                        g.league = league;
                        g.date = d.AddDays(k);
                        g.originalDate = g.date;
                        g.away = s.away;
                        g.home = s.home;
                        games.push_back(g);
                    }
                }
                d = d.AddDays(need);
                break;
            }
            d = d.AddDays(block); // 블록이 짧으면 다음 블록으로
        }
    }
    std::stable_sort(games.begin(), games.end(), [](const ScheduledGame& a, const ScheduledGame& b) {
        return a.date < b.date || (a.date == b.date && a.id < b.id);
    });
    // 날짜 순으로 ID 재부여 (ID 순서 = 경기 순서)
    std::uint32_t base = nextGameId - static_cast<std::uint32_t>(games.size());
    for (auto& g : games) {
        g.id = GameId(base++);
    }
    auto problems = ValidateRegularSchedule(games, teams, rules.gamesPerTeam, divisions, rules.gamesVsOtherDivision);
    if (!problems.empty()) {
        return MakeError(ErrorCode::Internal, "일정 생성 검증 실패: " + problems.front());
    }
    return games;
}

std::vector<std::string> ValidateRegularSchedule(const std::vector<ScheduledGame>& games,
                                                 const std::vector<TeamId>& teams, int gamesPerTeam,
                                                 const std::vector<std::vector<TeamId>>& divisions,
                                                 int gamesVsOtherDivision)
{
    std::vector<std::string> out;
    const int n = static_cast<int>(teams.size());
    const PairPlan plan = MakePairPlan(teams, divisions, gamesPerTeam, gamesVsOtherDivision);
    if (!plan.error.empty()) {
        out.push_back(plan.error);
        return out;
    }
    std::map<std::uint32_t, int> total;
    std::map<std::uint32_t, int> homeCount;
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> pair;
    std::map<std::pair<std::uint32_t, std::int32_t>, int> perDay;
    for (const auto& g : games) {
        if (g.type != GameType::Regular) {
            continue;
        }
        if (g.away == g.home) {
            out.push_back("같은 팀끼리 경기: " + std::to_string(g.id.value));
        }
        ++total[g.away.value];
        ++total[g.home.value];
        ++homeCount[g.home.value];
        ++pair[{std::min(g.away.value, g.home.value), std::max(g.away.value, g.home.value)}];
        for (TeamId t : {g.away, g.home}) {
            if (g.resumed) {
                break; // 서스펜디드 재개 경기는 그날 정규 경기와 별도
            }
            if (++perDay[{t.value, g.date.Days()}] > (g.doubleheader > 0 ? 2 : 1)) {
                out.push_back("같은 날 중복 출전: 팀 " + std::to_string(t.value) + " " + g.date.ToString());
            }
        }
    }
    for (TeamId t : teams) {
        if (total[t.value] != gamesPerTeam) {
            out.push_back("팀 " + std::to_string(t.value) + " 경기 수 " + std::to_string(total[t.value]) + " ≠ " +
                          std::to_string(gamesPerTeam));
        }
        const int h = homeCount[t.value];
        if (std::abs(2 * h - gamesPerTeam) > n) {
            out.push_back("팀 " + std::to_string(t.value) + " 홈 경기 불균형: " + std::to_string(h));
        }
    }
    for (std::size_t i = 0; i < teams.size(); ++i) {
        for (std::size_t j = i + 1; j < teams.size(); ++j) {
            const auto key = std::make_pair(std::min(teams[i].value, teams[j].value),
                                            std::max(teams[i].value, teams[j].value));
            if (pair[key] != plan.Games(teams[i], teams[j])) {
                out.push_back("상대 경기 수 불일치: " + std::to_string(key.first) + "-" + std::to_string(key.second));
            }
        }
    }
    return out;
}

void ReschedulePostponed(std::vector<ScheduledGame>& games, std::size_t index, const rules::SeasonRules& rules,
                         Date regularEnd)
{
    ScheduledGame& g = games[index];
    const Date d = g.date;
    auto busy = [&](TeamId t, Date day, std::size_t except) {
        for (std::size_t k = 0; k < games.size(); ++k) {
            const auto& o = games[k];
            if (k != except && o.status != GameStatus::Postponed && o.date == day && (o.away == t || o.home == t)) {
                return true;
            }
        }
        return false;
    };
    // ① 토요일 → 일요일 더블헤더
    const int year = d.Year();
    if (g.type == GameType::Regular && d.GetWeekday() == calendar::Weekday::Sat &&
        d >= Date::FromMmdd(year, rules.doubleheaderStartMmdd) && d <= Date::FromMmdd(year, rules.doubleheaderEndMmdd)) {
        const Date sunday = d.AddDays(1);
        for (auto& o : games) {
            if (o.type == GameType::Regular && o.status == GameStatus::Scheduled && o.date == sunday &&
                o.doubleheader == 0 && o.away == g.away && o.home == g.home) {
                bool recent = false; // 같은 팀 2주 연속 더블헤더 금지
                for (const auto& p : games) {
                    if (p.doubleheader > 0 && p.date == sunday.AddDays(-7) &&
                        (p.away == g.away || p.home == g.away || p.away == g.home || p.home == g.home)) {
                        recent = true;
                    }
                }
                if (!recent) {
                    g.date = sunday;
                    g.doubleheader = 1;
                    g.status = GameStatus::Scheduled;
                    o.doubleheader = 2;
                    return;
                }
                break;
            }
        }
    }
    // ② 잔여 일정
    Date day = std::max(regularEnd, d).AddDays(1);
    for (int guard = 0; guard < 400; ++guard, day = day.AddDays(1)) {
        if (rules.restWeekday >= 0 && static_cast<int>(day.GetWeekday()) == rules.restWeekday &&
            !rules.makeupOnRestDay) {
            continue;
        }
        if (!busy(g.away, day, index) && !busy(g.home, day, index)) {
            g.date = day;
            g.doubleheader = 0;
            g.status = GameStatus::Scheduled;
            return;
        }
    }
    KBU_ASSERT_MSG(day.Days() < 0, "잔여 일정 편성 실패");
}

} // namespace kbu::league
