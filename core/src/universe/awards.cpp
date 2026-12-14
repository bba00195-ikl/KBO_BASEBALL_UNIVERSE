#include "kbu/detmath/detmath.hpp"
#include "kbu/universe/universe.hpp"

#include <algorithm>
#include <map>
#include <set>

// 시상 (15 §12.3, 5단계 M4): 개인 타이틀, MVP·신인상(기자단 투표 시뮬), 골든글러브, 수비상, 한국시리즈 MVP.
namespace kbu::universe {

using calendar::Date;
using domain::Position;
using stats::PlayerReport;

namespace {

constexpr std::size_t Pi(Position p)
{
    return domain::PositionIndex(p);
}

// 투표 시뮬레이션: 투표자마다 점수 + 개인 편차로 순위를 매기고 순위별 배점을 더한다.
std::vector<std::pair<int, std::size_t>> Vote(const std::vector<double>& scores, int voters, double sd,
                                              const std::vector<int>& points, random::Rng& rng)
{
    std::vector<int> total(scores.size(), 0);
    std::vector<std::pair<double, std::size_t>> ballot(scores.size());
    for (int v = 0; v < voters; ++v) {
        for (std::size_t i = 0; i < scores.size(); ++i) {
            ballot[i] = {scores[i] + rng.Normal(0.0, sd), i};
        }
        std::sort(ballot.begin(), ballot.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        for (std::size_t r = 0; r < points.size() && r < ballot.size(); ++r) {
            total[ballot[r].second] += points[r];
        }
    }
    std::vector<std::pair<int, std::size_t>> out;
    for (std::size_t i = 0; i < scores.size(); ++i) {
        out.emplace_back(total[i], i);
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    return out;
}

} // namespace

std::string_view AwardTypeKo(AwardType t)
{
    switch (t) {
    case AwardType::Mvp: return "MVP";
    case AwardType::Rookie: return "신인상";
    case AwardType::GoldenGlove: return "골든글러브";
    case AwardType::Defense: return "수비상";
    case AwardType::Title: return "타이틀";
    case AwardType::KsMvp: return "한국시리즈 MVP";
    case AwardType::AllStarMvp: return "올스타전 MVP";
    case AwardType::HrDerby: return "홈런 더비 우승";
    case AwardType::Count: break;
    }
    return "?";
}

std::string_view TitleKo(std::string_view key)
{
    static const std::map<std::string_view, std::string_view> m = {
        {"avg", "타율"}, {"hr", "홈런"}, {"rbi", "타점"}, {"h", "안타"}, {"r", "득점"}, {"sb", "도루"}, {"obp", "출루율"},
        {"slg", "장타율"}, {"w", "다승"}, {"era", "평균자책점"}, {"so_p", "탈삼진"}, {"sv", "세이브"}, {"hld", "홀드"}, {"wpct", "승률"},
    };
    const auto it = m.find(key);
    return it == m.end() ? key : it->second;
}

void Universe::GiveAward(AwardRecord a)
{
    if (a.player.IsValid()) {
        Person& p = state.people[a.player.value];
        if (a.type != AwardType::Title || a.league == 0) {
            p.morale = std::min(100, p.morale + static_cast<int>(leagueParams.p.awardMoraleBonus));
        }
        if (a.league == 0 && a.team.IsValid() && a.team.value < state.finance.size()) {
            state.finance[a.team.value].popularity =
                std::min(100.0, state.finance[a.team.value].popularity + leagueParams.p.awardPopularity);
        }
    }
    state.awards.push_back(std::move(a));
}

// 시즌 종료 시상 (league 0: 전 부문, 그 외: 개인 타이틀만)
void Universe::SeasonAwards(const LeagueSeason& ls)
{
    const LeagueParams& P = leagueParams.p;
    const stats::SeasonReport rep = stats::BuildSeasonReport(ls.regularBook, statsParams);
    const int year = ls.year;
    const int teamGames = std::max(1, rep.league.teamGames);
    random::Rng rng = RngFor("awards", Date::FromYmd(year, 12, 1), static_cast<std::uint64_t>(ls.league));
    auto teamOf = [&](const PlayerReport& r) { return r.teams.empty() ? TeamId{} : r.teams.back(); };
    auto name = [&](PlayerId id) { return pack.players[id.value].nameKo; };

    // 1. 개인 타이틀 (공동 수상 포함)
    std::map<std::uint32_t, int> titles;
    const char* titleKeys[] = {"avg", "hr", "rbi", "h", "r", "sb", "obp", "slg", "w", "era", "so_p", "sv", "hld"};
    std::string titleLine;
    for (const char* key : titleKeys) {
        auto top = stats::Leaders(rep, statsParams, key, 5);
        if (!top || top.Value().empty() || top.Value().front().value <= 0.0) {
            continue;
        }
        const double best = top.Value().front().value;
        for (const stats::LeaderEntry& e : top.Value()) {
            if (e.value != best) {
                break;
            }
            const PlayerReport* r = rep.Find(e.player);
            AwardRecord a;
            a.year = year;
            a.league = ls.league;
            a.type = AwardType::Title;
            a.key = key;
            a.player = e.player;
            a.team = r != nullptr ? teamOf(*r) : TeamId{};
            a.value = e.value;
            GiveAward(a);
            ++titles[e.player.value];
            if (ls.league == 0) {
                titleLine += " " + std::string(TitleKo(key)) + " " + name(e.player);
            }
        }
    }
    // 승률 (10승 이상)
    {
        const PlayerReport* best = nullptr;
        for (const PlayerReport& r : rep.players) {
            if (r.pit.w >= 10 && (best == nullptr || r.pit.w * (best->pit.w + best->pit.l) > best->pit.w * (r.pit.w + r.pit.l))) {
                best = &r;
            }
        }
        if (best != nullptr) {
            AwardRecord a{year, ls.league, AwardType::Title, "wpct", best->player, teamOf(*best),
                          static_cast<double>(best->pit.w) / std::max(1, best->pit.w + best->pit.l), 0};
            GiveAward(a);
            ++titles[best->player.value];
        }
    }
    if (ls.league != 0) {
        return;
    }
    notices.push_back(std::to_string(year) + " 개인 타이틀:" + titleLine);

    // 팀 순위 (MVP 가산)
    std::map<std::uint32_t, int> rank;
    {
        const auto it = state.prevSeasonOrder.find(0);
        if (it != state.prevSeasonOrder.end()) {
            for (std::size_t r = 0; r < it->second.size(); ++r) {
                rank[it->second[r].value] = static_cast<int>(r) + 1;
            }
        }
    }
    const double midRank = (static_cast<double>(pack.TopTeams().size()) + 1.0) / 2.0;
    const std::vector<int> mvpPoints = {8, 4, 3, 2, 1}; // 1~5위 배점 (KBO 2016~ 방식, 가정)

    // 2. MVP
    {
        std::vector<const PlayerReport*> cand;
        std::vector<double> score;
        for (const PlayerReport& r : rep.players) {
            if (r.war < 2.0) {
                continue;
            }
            const TeamId t = teamOf(r);
            double s = r.war + P.mvpTitleBonus * titles[r.player.value];
            if (rank.count(t.value)) {
                s += P.mvpTeamRankCoef * (midRank - rank[t.value]);
            }
            cand.push_back(&r);
            score.push_back(s);
        }
        if (!cand.empty()) {
            const auto res = Vote(score, static_cast<int>(P.mvpVoters), P.voteNoiseSd, mvpPoints, rng);
            const PlayerReport& w = *cand[res.front().second];
            GiveAward({year, 0, AwardType::Mvp, "", w.player, teamOf(w), w.war, res.front().first});
            notices.push_back(std::to_string(year) + " MVP: " + name(w.player) + " (" + pack.teams[teamOf(w).value].shortName + ", " +
                              std::to_string(res.front().first) + "점)");
        }
    }
    // 3. 신인상: 입단 N년 이내, 이전 시즌까지 누적 타석·투구 아웃 이하, 국내 선수
    {
        std::vector<const PlayerReport*> cand;
        std::vector<double> score;
        for (const PlayerReport& r : rep.players) {
            const domain::Player& pl = pack.players[r.player.value];
            const Person& p = state.people[r.player.value];
            if (pl.origin != domain::Origin::Domestic || pl.entryYear <= 0 ||
                year - pl.entryYear + 1 > static_cast<int>(P.rookieMaxServiceYears)) {
                continue;
            }
            int priorPa = 0;
            int priorOuts = 0;
            for (const SeasonSummary& s : p.history) {
                if (s.level == 0 && s.year < year) {
                    priorPa += s.pa;
                    priorOuts += s.outs;
                }
            }
            // 유니버스 시작 전 기록이 없으므로 이전 등록일수로도 거른다 (가정, 15 §23)
            const int priorService = p.serviceDays - p.serviceThisSeason;
            if (priorPa > P.rookieMaxPriorPa || priorOuts > P.rookieMaxPriorOuts || priorService > 60) {
                continue;
            }
            if (r.bat.pa < 100 && r.pit.outs < 90) {
                continue;
            }
            cand.push_back(&r);
            score.push_back(r.war);
        }
        if (!cand.empty()) {
            const auto res = Vote(score, static_cast<int>(P.mvpVoters), P.voteNoiseSd * 0.6, mvpPoints, rng);
            const PlayerReport& w = *cand[res.front().second];
            GiveAward({year, 0, AwardType::Rookie, "", w.player, teamOf(w), w.war, res.front().first});
            notices.push_back(std::to_string(year) + " 신인상: " + name(w.player) + " (" + pack.teams[teamOf(w).value].shortName + ")");
        }
    }
    // 4. 골든글러브 (투수·포수·1루·2루·3루·유격·외야 3·지명)
    std::string ggLine;
    {
        struct Slot
        {
            const char* key;
            std::vector<Position> pos;
            int winners;
        };
        const Slot slots[] = {
            {"P", {Position::Pitcher}, 1},       {"C", {Position::Catcher}, 1},
            {"1B", {Position::FirstBase}, 1},    {"2B", {Position::SecondBase}, 1},
            {"3B", {Position::ThirdBase}, 1},    {"SS", {Position::Shortstop}, 1},
            {"OF", {Position::LeftField, Position::CenterField, Position::RightField}, 3},
            {"DH", {Position::DesignatedHitter}, 1},
        };
        const double minPa = teamGames * statsParams.qualifyPaPerTeamGame;
        for (const Slot& sl : slots) {
            std::vector<const PlayerReport*> cand;
            std::vector<double> score;
            for (const PlayerReport& r : rep.players) {
                int g = 0;
                for (Position p : sl.pos) {
                    g += r.fld.games[Pi(p)];
                }
                double s = 0.0;
                if (sl.pos.front() == Position::Pitcher) {
                    const bool starter = r.pit.outs >= 3.0 * teamGames * P.ggPitcherMinIpShare;
                    const bool closer = r.pit.sv >= 30;
                    if (!starter && !closer) {
                        continue;
                    }
                    s = r.pitcherWar + (closer ? 1.5 : 0.0) + 0.08 * r.pit.w;
                } else if (sl.pos.front() == Position::DesignatedHitter) {
                    if (g < teamGames * P.ggDhMinPaShare || r.bat.pa < minPa * P.ggDhMinPaShare) {
                        continue;
                    }
                    s = r.batterWar + (r.wrcPlus - 100.0) / 15.0;
                } else {
                    if (g < teamGames * P.ggMinGamesShare) {
                        continue;
                    }
                    s = r.batterWar + (r.wrcPlus - 100.0) / 25.0 + 0.05 * r.bat.hr;
                }
                cand.push_back(&r);
                score.push_back(s);
            }
            if (cand.empty()) {
                continue;
            }
            std::vector<int> pts(static_cast<std::size_t>(sl.winners), 1); // 투표자는 정원만큼 1표씩
            const auto res = Vote(score, static_cast<int>(P.mvpVoters) * 2 + 100, P.voteNoiseSd, pts, rng); // 투표인단 약 350명 (가정)
            for (int k = 0; k < sl.winners && k < static_cast<int>(res.size()); ++k) {
                const PlayerReport& w = *cand[res[static_cast<std::size_t>(k)].second];
                GiveAward({year, 0, AwardType::GoldenGlove, sl.key, w.player, teamOf(w), score[res[static_cast<std::size_t>(k)].second],
                           res[static_cast<std::size_t>(k)].first});
                ggLine += " " + std::string(sl.key) + " " + name(w.player);
            }
        }
        notices.push_back(std::to_string(year) + " 골든글러브:" + ggLine);
    }
    // 5. 수비상 (9개 포지션, 투표 75% + 수비 기록 25%)
    {
        const Position posList[] = {Position::Pitcher,   Position::Catcher,   Position::FirstBase,
                                    Position::SecondBase, Position::ThirdBase, Position::Shortstop,
                                    Position::LeftField,  Position::CenterField, Position::RightField};
        for (Position pos : posList) {
            std::vector<const PlayerReport*> cand;
            std::vector<double> rep1;
            std::vector<double> oaa;
            for (const PlayerReport& r : rep.players) {
                const double need = pos == Position::Pitcher ? 3.0 * teamGames * statsParams.qualifyIpPerTeamGame // 투수: 규정 이닝
                                                             : 27.0 * teamGames * P.defenseMinInningsShare;
                if (r.fld.outs[Pi(pos)] < need) {
                    continue;
                }
                cand.push_back(&r);
                rep1.push_back(pack.players[r.player.value].PositionSkill(pos));
                oaa.push_back(r.fld.oaa[Pi(pos)]);
            }
            if (cand.empty()) {
                continue;
            }
            auto z = [](std::vector<double> v) {
                double m = 0.0;
                for (double x : v) {
                    m += x;
                }
                m /= static_cast<double>(v.size());
                double sd = 0.0;
                for (double x : v) {
                    sd += (x - m) * (x - m);
                }
                sd = std::max(1e-6, detmath::Sqrt(sd / static_cast<double>(v.size())));
                for (double& x : v) {
                    x = (x - m) / sd;
                }
                return v;
            };
            const auto zr = z(rep1);
            const auto zo = z(oaa);
            std::vector<double> voteScore(cand.size());
            for (std::size_t i = 0; i < cand.size(); ++i) {
                voteScore[i] = 0.6 * zr[i] + 0.4 * zo[i];
            }
            const auto res = Vote(voteScore, static_cast<int>(P.mvpVoters), P.voteNoiseSd, {1}, rng);
            std::vector<int> votes(cand.size(), 0);
            int totalVotes = 0;
            for (const auto& [v, i] : res) {
                votes[i] = v;
                totalVotes += v;
            }
            std::size_t best = 0;
            double bestScore = -1e9;
            for (std::size_t i = 0; i < cand.size(); ++i) {
                const double s = P.defenseVoteShare * votes[i] / std::max(1, totalVotes) + (1.0 - P.defenseVoteShare) * (zo[i] + 3.0) / 6.0;
                if (s > bestScore) {
                    bestScore = s;
                    best = i;
                }
            }
            GiveAward({year, 0, AwardType::Defense, std::string(domain::kPositionKeys[Pi(pos)]), cand[best]->player,
                       teamOf(*cand[best]), bestScore, votes[best]});
        }
    }
    // 6. 한국시리즈 MVP: 우승 구단 선수 중 포스트시즌 WAR 최고 (시리즈별 기록 미분리 — 가정)
    if (ls.champion.IsValid()) {
        const stats::SeasonReport post = stats::BuildSeasonReport(ls.postseasonBook, statsParams);
        const PlayerReport* best = nullptr;
        for (const PlayerReport& r : post.players) {
            if (std::find(r.teams.begin(), r.teams.end(), ls.champion) == r.teams.end()) {
                continue;
            }
            if (best == nullptr || r.war > best->war) {
                best = &r;
            }
        }
        if (best != nullptr) {
            GiveAward({year, 0, AwardType::KsMvp, "", best->player, ls.champion, best->war, 0});
            notices.push_back(std::to_string(year) + " 한국시리즈 MVP: " + name(best->player));
        }
    }
}

} // namespace kbu::universe
