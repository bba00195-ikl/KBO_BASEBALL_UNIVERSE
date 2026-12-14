#include "kbu/league/postseason.hpp"

#include "kbu/base/assert.hpp"

#include <algorithm>

namespace kbu::league {

namespace {

struct Participant
{
    TeamId team;
    int seed = 0;
    bool known = false;
};

Participant Resolve(const domain::BracketSlot& slot, const domain::PostseasonFormat& format,
                    const std::vector<TeamId>& seeds, const std::vector<SeriesState>& series,
                    const std::vector<std::vector<TeamId>>& divisions)
{
    Participant p;
    if (slot.kind == domain::BracketSlot::Kind::DivisionSeed) {
        // 지구 안 순위 = 리그 전체 순위(seeds)에서 그 지구 팀만 골라낸 순서. 시드 번호는 리그 전체 순위.
        if (static_cast<std::size_t>(slot.division) >= divisions.size()) {
            return p;
        }
        const auto& members = divisions[static_cast<std::size_t>(slot.division)];
        int rank = 0;
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            if (std::find(members.begin(), members.end(), seeds[i]) != members.end() && ++rank == slot.seed) {
                p.team = seeds[i];
                p.seed = static_cast<int>(i) + 1;
                p.known = true;
                break;
            }
        }
        return p;
    }
    if (slot.kind == domain::BracketSlot::Kind::Seed) {
        const auto i = static_cast<std::size_t>(slot.seed - 1);
        if (i < seeds.size()) {
            p.team = seeds[i];
            p.seed = slot.seed;
            p.known = true;
        }
        return p;
    }
    for (std::size_t r = 0; r < format.rounds.size() && r < series.size(); ++r) {
        if (format.rounds[r].id == slot.roundId && series[r].done) {
            p.team = series[r].winner;
            p.seed = series[r].winner == series[r].higher ? series[r].higherSeed : series[r].lowerSeed;
            p.known = true;
        }
    }
    return p;
}

void Fill(const domain::PostseasonRound& round, const domain::PostseasonFormat& format,
          const std::vector<TeamId>& seeds, std::vector<SeriesState>& series, std::size_t r,
          const std::vector<std::vector<TeamId>>& divisions)
{
    SeriesState& s = series[r];
    if (s.ready) {
        return;
    }
    const Participant a = Resolve(round.slotA, format, seeds, series, divisions);
    const Participant b = Resolve(round.slotB, format, seeds, series, divisions);
    if (!a.known || !b.known) {
        return;
    }
    const bool aHigher = a.seed <= b.seed;
    s.higher = aHigher ? a.team : b.team;
    s.lower = aHigher ? b.team : a.team;
    s.higherSeed = aHigher ? a.seed : b.seed;
    s.lowerSeed = aHigher ? b.seed : a.seed;
    s.winsHigher = round.higherStartWins;
    s.winsLower = 0;
    s.ready = true;
}

} // namespace

std::vector<SeriesState> InitBracket(const domain::PostseasonFormat& format, const std::vector<TeamId>& seeds,
                                     const std::vector<std::vector<TeamId>>& divisions)
{
    std::vector<SeriesState> series(format.rounds.size());
    ResolveParticipants(format, seeds, series, divisions);
    return series;
}

void ResolveParticipants(const domain::PostseasonFormat& format, const std::vector<TeamId>& seeds,
                         std::vector<SeriesState>& series, const std::vector<std::vector<TeamId>>& divisions)
{
    for (std::size_t r = 0; r < format.rounds.size(); ++r) {
        Fill(format.rounds[r], format, seeds, series, r, divisions);
    }
}

TeamId HomeTeamForGame(const domain::PostseasonRound& round, const SeriesState& s, int gameIndex)
{
    KBU_ASSERT(!round.homePattern.empty());
    const auto k = static_cast<std::size_t>(gameIndex);
    const char c = k < round.homePattern.size() ? round.homePattern[k] : round.homePattern.back();
    return c == 'H' ? s.higher : s.lower;
}

void RecordSeriesGame(const domain::PostseasonRound& round, SeriesState& s, TeamId winner)
{
    KBU_ASSERT(s.ready && !s.done);
    ++s.gamesPlayed;
    if (!winner.IsValid()) {
        ++s.ties;
        if (round.tieAdvancesHigher) {
            s.done = true;
            s.winner = s.higher;
        }
        return;
    }
    if (winner == s.higher) {
        ++s.winsHigher;
    } else {
        KBU_ASSERT(winner == s.lower);
        ++s.winsLower;
    }
    if (s.winsHigher >= round.winsNeeded) {
        s.done = true;
        s.winner = s.higher;
    } else if (s.winsLower >= round.winsNeeded) {
        s.done = true;
        s.winner = s.lower;
    }
}

TeamId Champion(const std::vector<SeriesState>& series)
{
    if (series.empty() || !series.back().done) {
        return TeamId{};
    }
    return series.back().winner;
}

} // namespace kbu::league
