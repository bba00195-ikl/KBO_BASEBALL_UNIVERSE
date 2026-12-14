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

} // namespace

Result<std::vector<ScheduledGame>> GenerateRegularSchedule(const std::vector<TeamId>& teams,
                                                            const rules::SeasonRules& rules, int year, int league,
                                                            std::uint64_t seed, std::uint32_t& nextGameId)
{
    const int n = static_cast<int>(teams.size());
    if (n < 2) {
        return MakeError(ErrorCode::InvalidArgument, "일정 생성: 팀이 2개 이상 필요");
    }
    const int opponents = n - 1;
    if (rules.gamesPerTeam % opponents != 0) {
        return MakeError(ErrorCode::InvalidArgument,
                         "일정 생성: 팀당 경기 수(" + std::to_string(rules.gamesPerTeam) + ")가 상대 팀 수(" +
                             std::to_string(opponents) + ")로 나누어떨어지지 않음");
    }
    const int perPair = rules.gamesPerTeam / opponents;
    const int L = std::max(1, rules.seriesLength);

    // 팀 쌍별 홈 시리즈 목록
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::deque<int>> homeSeries;
    std::size_t maxSeriesPerPair = 0;
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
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

    // 원형 방식 라운드 (주기마다 홈·원정 교대)
    std::vector<TeamId> ring = teams;
    if (ring.size() % 2 == 1) {
        ring.push_back(TeamId{}); // 휴식 자리
    }
    const std::size_t m = ring.size();
    random::Rng rng(random::DeriveSeed(seed, "schedule"));
    std::vector<std::vector<Series>> rounds;
    for (std::size_t c = 0; c < maxSeriesPerPair; ++c) {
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
                d = d.AddDays(std::min(L, block));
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
    auto problems = ValidateRegularSchedule(games, teams, rules.gamesPerTeam);
    if (!problems.empty()) {
        return MakeError(ErrorCode::Internal, "일정 생성 검증 실패: " + problems.front());
    }
    return games;
}

std::vector<std::string> ValidateRegularSchedule(const std::vector<ScheduledGame>& games,
                                                 const std::vector<TeamId>& teams, int gamesPerTeam)
{
    std::vector<std::string> out;
    const int n = static_cast<int>(teams.size());
    const int perPair = n > 1 ? gamesPerTeam / (n - 1) : 0;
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
            if (pair[key] != perPair) {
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
