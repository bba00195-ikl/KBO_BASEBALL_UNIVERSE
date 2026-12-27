// kbu — 5단계 유니버스 명령 (15 문서 §14.2)
//   kbu new       --out SAVE [--pack DIR] [--seed N] [--year Y]
//   kbu advance   --save SAVE (--days N | --to YYYY-MM-DD | --to-phase P | --seasons N) [--threads N]
//   kbu standings --save SAVE [--year Y]
//   kbu schedule  --save SAVE [--team T] [--date YYYY-MM-DD] [--days N]
//   kbu leaders   --save SAVE [--stat S] [--limit N] [--year Y] [--post]
//   kbu player    --save SAVE --id 선수 [--year Y] [--splits]
//   kbu box       --save SAVE --game ID [--log]
//   kbu export    --save SAVE --game ID --jsonl FILE
//   kbu check     --save SAVE [--full]
//   kbu rebuild-stats --save SAVE
//   kbu roster    --save SAVE --team T            (보유 선수: 1군·퓨처스·IL·군 복무·육성)
//   kbu txn       --save SAVE [--team T] [--player 선수] [--type TYPE] [--limit N]
//   kbu staff     --save SAVE [--team T]
//   (standings·schedule·leaders 는 --league N: 0 = 1군, 1 = 퓨처스)
#include "kbu/domain/uniform.hpp"
#include "kbu/domain/appearance.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/persist/save.hpp"
#include "kbu/stats/stats.hpp"
#include "kbu/universe/universe.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <set>
#include <sstream>
#include <map>
#include <optional>
#include <string>

namespace kbu::cli {

using calendar::Date;
using namespace kbu::universe;

namespace {

using Opts = std::map<std::string, std::string>;

std::string Get(const Opts& o, const std::string& k, const std::string& def = "")
{
    const auto it = o.find(k);
    return it == o.end() ? def : it->second;
}

long long Int(const Opts& o, const std::string& k, long long def)
{
    const auto it = o.find(k);
    return it == o.end() ? def : std::strtoll(it->second.c_str(), nullptr, 10);
}

int Fail(const std::string& msg, int code)
{
    std::fprintf(stderr, "%s\n", msg.c_str());
    return code;
}

std::unique_ptr<Universe> Open(const Opts& o, int& rc)
{
    const std::string save = Get(o, "save");
    if (save.empty()) {
        rc = Fail("--save 파일이 필요합니다", 1);
        return nullptr;
    }
    persist::LoadOptions lo;
    lo.packDir = Get(o, "pack");
    lo.allowPackChange = o.count("allow-pack-change") != 0;
    auto u = persist::LoadUniverse(save, lo);
    if (!u) {
        rc = Fail("불러오기 실패: " + u.GetError().message, 2);
        return nullptr;
    }
    rc = 0;
    return std::move(u).Value();
}

std::string TeamName(const Universe& u, TeamId t)
{
    return t.IsValid() ? u.Pack().GetTeam(t).nameKo : "-";
}

std::string PlayerName(const Universe& u, PlayerId p)
{
    return u.Pack().GetPlayer(p).nameKo;
}

void PrintStatus(const Universe& u)
{
    const auto& s = u.State();
    std::printf("날짜 %s (%s) | 단계 %.*s | 시즌 %d | 누적 해시 %016llx\n", s.date.ToString().c_str(),
                std::string(calendar::WeekdayKo(s.date.GetWeekday())).c_str(),
                static_cast<int>(PhaseName(s.phase).size()), PhaseName(s.phase).data(), s.year,
                static_cast<unsigned long long>(s.hash));
}

void PrintStandingsRows(const Universe& u, const std::vector<league::StandingRow>& rows)
{
    std::printf("%-4s %-14s %4s %4s %4s %4s %6s %6s %6s %6s %5s %6s\n", "순위", "구단", "경기", "승", "패", "무",
                "승률", "게임차", "득점", "실점", "연속", "최근10");
    for (const auto& r : rows) {
        char last10[16];
        std::snprintf(last10, sizeof(last10), "%d-%d-%d", r.last10W, r.last10T, r.last10L);
        std::string extra;
        if (r.magicNumber > 0) {
            extra = "  매직 " + std::to_string(r.magicNumber);
        } else if (r.magicNumber == 0) {
            extra = "  1위 확정";
        }
        if (r.tragicNumber > 0) {
            extra = "  트래직 " + std::to_string(r.tragicNumber);
        } else if (r.tragicNumber == 0) {
            extra = "  탈락";
        }
        std::printf("%-4d %-14s %4d %4d %4d %4d %6.3f %6.1f %6d %6d %5s %6s%s\n", r.displayRank,
                    TeamName(u, r.team).c_str(), r.Games(), r.wins, r.losses, r.ties, r.pct, r.gamesBehind, r.runsFor,
                    r.runsAgainst, r.streak.c_str(), last10, extra.c_str());
    }
}

int CmdNew(const Opts& o)
{
    const std::string out = Get(o, "out");
    if (out.empty()) {
        return Fail("--out 파일이 필요합니다", 1);
    }
    if (std::filesystem::exists(out) && o.count("force") == 0) {
        return Fail("이미 있는 파일입니다 (덮어쓰려면 --force): " + out, 1);
    }
    std::error_code ec;
    std::filesystem::remove(out, ec);
    auto u = Universe::Create(Get(o, "pack", "data/packs/kbo_2026"), static_cast<std::uint64_t>(Int(o, "seed", 2026)),
                              static_cast<int>(Int(o, "year", 0)));
    if (!u) {
        return Fail("유니버스 생성 실패: " + u.GetError().message, 2);
    }
    if (auto st = persist::SaveUniverse(*u.Value(), out); !st) {
        return Fail("저장 실패: " + st.GetError().message, 2);
    }
    std::printf("유니버스 생성: %s\n", out.c_str());
    PrintStatus(*u.Value());
    return 0;
}

int CmdAdvance(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    AdvanceOptions ao;
    ao.threads = static_cast<int>(Int(o, "threads", 0));
    const auto t0 = std::chrono::steady_clock::now();
    const std::string save = Get(o, "save");
    Status st = Status::Success();
    double saveSec = 0.0;
    if (o.count("seasons")) {
        // 장기 진행: 시즌(연도)마다 저장 (15 §5.3)
        const long long n = Int(o, "seasons", 1);
        for (long long i = 0; i < n && st.Ok(); ++i) {
            st = u->AdvanceSeasons(1, ao);
            for (const auto& msg : u->Notices()) {
                if (msg.find("시즌 종료") != std::string::npos || msg.find("순위결정전") != std::string::npos) {
                    std::printf("  %s\n", msg.c_str());
                }
            }
            if (st.Ok()) {
                const auto ts = std::chrono::steady_clock::now();
                st = persist::SaveUniverse(*u, save);
                saveSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - ts).count();
            }
        }
    } else {
        if (o.count("days")) {
            st = u->AdvanceDays(static_cast<int>(Int(o, "days", 1)), ao);
        } else if (o.count("to")) {
            const auto d = Date::Parse(Get(o, "to"));
            if (!d) {
                return Fail("--to 날짜 형식은 YYYY-MM-DD", 1);
            }
            st = u->AdvanceTo(*d, ao);
        } else if (o.count("to-phase")) {
            const auto p = ParsePhase(Get(o, "to-phase"));
            if (!p) {
                return Fail("--to-phase: preseason|regular|tiebreak|postseason|offseason", 1);
            }
            st = u->AdvanceToPhase(*p, ao);
        } else {
            return Fail("--days N | --to 날짜 | --to-phase 단계 | --seasons N 중 하나가 필요합니다", 1);
        }
        const bool verbose = o.count("verbose") != 0;
        for (const auto& msg : u->Notices()) {
            if (verbose || msg.find("우천") == std::string::npos) {
                std::printf("  %s\n", msg.c_str());
            }
        }
        if (st.Ok()) {
            const auto ts = std::chrono::steady_clock::now();
            st = persist::SaveUniverse(*u, save);
            saveSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - ts).count();
        }
    }
    if (!st) {
        return Fail("진행 실패: " + st.GetError().message, 3);
    }
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    PrintStatus(*u);
    std::printf("소요 %.1f초 (저장 %.1f초), 저장: %s\n", sec, saveSec, save.c_str());
    return 0;
}

const SeasonArchive* FindArchive(const Universe& u, int year, int league = 0)
{
    for (const auto& a : u.State().archives) {
        if (a.year == year && a.league == league) {
            return &a;
        }
    }
    return nullptr;
}

int LeagueOpt(const Universe& u, const Opts& o)
{
    const int l = static_cast<int>(Int(o, "league", 0));
    return l >= 0 && l < static_cast<int>(u.Pack().leagues.size()) ? l : 0;
}

std::optional<TeamId> FindTeamOpt(const Universe& u, const std::string& key)
{
    for (const auto& t : u.Pack().teams) {
        if (t.sourceId == key || t.shortName == key || t.nameKo == key || std::to_string(t.id.value) == key) {
            return t.id;
        }
    }
    return std::nullopt;
}

std::optional<PlayerId> FindPlayerOpt(const Universe& u, const std::string& key)
{
    auto pid = u.Pack().FindPlayer(key);
    if (!pid) {
        for (const auto& p : u.Pack().players) {
            if (p.nameKo == key || std::to_string(p.id.value) == key) {
                pid = p.id;
            }
        }
    }
    return pid;
}

int CmdStandings(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const int year = static_cast<int>(Int(o, "year", u->State().year));
    const int league = LeagueOpt(*u, o);
    if (year != u->State().year) {
        const SeasonArchive* a = FindArchive(*u, year, league);
        if (a == nullptr) {
            return Fail("해당 연도 기록 없음", 2);
        }
        std::printf("%d %s 최종 순위 (우승: %s)\n", year, u->Pack().leagues[static_cast<std::size_t>(league)].nameKo.c_str(),
                    TeamName(*u, a->champion).c_str());
        PrintStandingsRows(*u, a->standings);
        return 0;
    }
    PrintStatus(*u);
    const auto& ls = *u->Season(league);
    std::printf("[%s] 단계 %s\n", u->Pack().leagues[static_cast<std::size_t>(league)].nameKo.c_str(),
                std::string(PhaseName(ls.phase)).c_str());
    PrintStandingsRows(*u, u->Standings(league));
    if (!ls.series.empty()) {
        const auto& def = u->Pack().leagues[static_cast<std::size_t>(league)];
        std::printf("\n포스트시즌\n");
        for (std::size_t r = 0; r < ls.series.size(); ++r) {
            const auto& s = ls.series[r];
            if (!s.ready) {
                std::printf("  %-14s 대기\n", def.postseason.rounds[r].nameKo.c_str());
                continue;
            }
            std::printf("  %-14s %s(%d) %d - %d %s(%d)%s\n", def.postseason.rounds[r].nameKo.c_str(),
                        TeamName(*u, s.higher).c_str(), s.higherSeed, s.winsHigher, s.winsLower,
                        TeamName(*u, s.lower).c_str(), s.lowerSeed,
                        s.done ? (" → " + TeamName(*u, s.winner)).c_str() : "");
        }
    }
    std::printf("우천 취소 %d, 더블헤더 %d, 강우 콜드 %d, 노게임 %d, 서스펜디드 대기 %zu\n", ls.rainouts, ls.doubleheaders,
                ls.calledGames, ls.noGames, ls.suspended.size());
    return 0;
}

int CmdSchedule(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const auto& ls = *u->Season(LeagueOpt(*u, o));
    Date from = u->State().date;
    if (o.count("date")) {
        const auto d = Date::Parse(Get(o, "date"));
        if (!d) {
            return Fail("--date 형식은 YYYY-MM-DD", 1);
        }
        from = *d;
    }
    const int days = static_cast<int>(Int(o, "days", 7));
    const std::string team = Get(o, "team");
    std::vector<const league::ScheduledGame*> list;
    for (const auto& g : ls.schedule) {
        if (g.date < from || g.date >= from.AddDays(days)) {
            continue;
        }
        if (!team.empty()) {
            const auto& a = u->Pack().GetTeam(g.away);
            const auto& h = u->Pack().GetTeam(g.home);
            if (a.sourceId != team && a.shortName != team && h.sourceId != team && h.shortName != team) {
                continue;
            }
        }
        list.push_back(&g);
    }
    std::sort(list.begin(), list.end(), [](auto* a, auto* b) { return a->date < b->date || (a->date == b->date && a->id < b->id); });
    for (const auto* g : list) {
        std::string result = "예정";
        for (const auto& r : u->State().games) {
            if (r.id == g->id) {
                result = std::to_string(r.awayRuns) + ":" + std::to_string(r.homeRuns) + (r.tie ? " 무" : "") +
                         (r.innings > 9 ? " (" + std::to_string(r.innings) + "회)" : "");
            }
        }
        const char* type = g->type == league::GameType::Postseason ? g->roundId.c_str()
                           : g->type == league::GameType::Tiebreak ? "순위결정전"
                                                                   : "";
        std::printf("%s(%s) #%-5u %-12s @ %-12s %s %s%s\n", g->date.ToString().c_str(),
                    std::string(calendar::WeekdayKo(g->date.GetWeekday())).c_str(), g->id.value,
                    TeamName(*u, g->away).c_str(), TeamName(*u, g->home).c_str(), result.c_str(), type,
                    g->doubleheader > 0 ? (" DH" + std::to_string(g->doubleheader)).c_str() : "");
    }
    if (list.empty()) {
        std::printf("해당 기간 경기 없음\n");
    }
    return 0;
}

const stats::SeasonStatBook* BookFor(const Universe& u, int year, bool post, int league = 0)
{
    if (year == u.State().year) {
        const LeagueSeason* ls = u.Season(league);
        return ls == nullptr ? nullptr : (post ? &ls->postseasonBook : &ls->regularBook);
    }
    const SeasonArchive* a = FindArchive(u, year, league);
    return a == nullptr ? nullptr : (post ? &a->postseason : &a->regular);
}

int CmdLeaders(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const int year = static_cast<int>(Int(o, "year", u->State().year));
    const stats::SeasonStatBook* book = BookFor(*u, year, o.count("post") != 0, LeagueOpt(*u, o));
    if (book == nullptr) {
        return Fail("해당 연도 기록 없음", 2);
    }
    const stats::SeasonReport rep = stats::BuildSeasonReport(*book, u->StatsParams());
    const std::vector<std::string> stats =
        o.count("stat") ? std::vector<std::string>{Get(o, "stat")}
                        : std::vector<std::string>{"avg", "hr", "rbi", "ops", "sb", "war", "era", "w", "sv", "hld", "so_p", "war_p"};
    const std::size_t limit = static_cast<std::size_t>(Int(o, "limit", 5));
    std::printf("%d 시즌 리더보드 (규정 타석 %.0f, 규정 이닝 %.0f)\n", year,
                rep.league.teamGames * u->StatsParams().qualifyPaPerTeamGame,
                rep.league.teamGames * u->StatsParams().qualifyIpPerTeamGame);
    for (const auto& s : stats) {
        auto l = stats::Leaders(rep, u->StatsParams(), s, limit);
        if (!l) {
            return Fail(l.GetError().message, 1);
        }
        std::printf("[%s]\n", s.c_str());
        int rank = 1;
        for (const auto& e : l.Value()) {
            const auto* p = rep.Find(e.player);
            const bool rate = s == "avg" || s == "obp" || s == "slg" || s == "ops" || s == "woba";
            char val[32];
            std::snprintf(val, sizeof(val), rate ? "%.3f" : (s == "era" || s == "whip" || s == "fip" || s == "war" || s == "war_p" || s == "wrc+") ? "%.2f" : "%.0f", e.value);
            std::printf("  %2d. %-10s %-12s %s\n", rank++, PlayerName(*u, e.player).c_str(),
                        TeamName(*u, p->teams.back()).c_str(), val);
        }
    }
    return 0;
}

int CmdPlayer(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const std::string key = Get(o, "id");
    const auto pid = FindPlayerOpt(*u, key);
    if (!pid) {
        return Fail("선수를 찾을 수 없음: " + key, 1);
    }
    const auto& pl = u->Pack().GetPlayer(*pid);
    const Person& person = u->GetPerson(*pid);
    std::printf("%s (%s) %d년생 %d세 | %s | 소속 %s%s%s | 등번호 %s\n", pl.nameKo.c_str(), pl.sourceId.c_str(),
                pl.birthYear, u->Age(*pid, u->State().year), std::string(PlayerStatusKo(person.status)).c_str(),
                TeamName(*u, person.org).c_str(), person.registered ? " (1군)" : "",
                person.developmental ? " (육성)" : "", domain::UniformText(person.uniform).c_str());
    std::printf("OVR %d (가치 %.1f) | 컨디션 %+d 사기 %d 피로 %d | 1군 등록일수 %d (이번 시즌 %d)%s\n", u->Overall(*pid), u->PlayerValue(*pid),
                person.condition, person.morale, person.fatigue, person.serviceDays, person.serviceThisSeason,
                person.draftYear > 0 ? (" | " + std::to_string(person.draftYear) + " 드래프트 " +
                                        std::to_string(person.draftRound) + "라운드 " + std::to_string(person.draftPick) +
                                        "순위")
                                           .c_str()
                                     : "");
    if (IsInjured(person, u->State().date)) {
        std::printf("부상: %s (~%s)%s\n",
                    u->Pack().injuries[static_cast<std::size_t>(person.injury.def)].nameKo.c_str(),
                    person.injury.until.ToString().c_str(), person.il.active ? " [부상자 명단]" : "");
    }
    if (person.status == PlayerStatus::Military) {
        std::printf("군 복무: %s %s ~ %s\n",
                    person.military == data::MilitaryStatus::ServingSangmu ? "상무" : "일반",
                    person.enlist.ToString().c_str(), person.discharge.ToString().c_str());
    }
    if (o.count("attrs")) {
        std::printf("능력치 (기본/상한):");
        const bool pitcher = pl.role == domain::RegisteredRole::Pitcher;
        for (std::size_t k = 0; k < (pitcher ? domain::kPitAttrCount : domain::kBatAttrCount); ++k) {
            std::printf(" %s %d/%d", std::string(pitcher ? domain::kPitAttrKeys[k] : domain::kBatAttrKeys[k]).c_str(),
                        pitcher ? person.basePit[k] : person.baseBat[k], pitcher ? person.potPit[k] : person.potBat[k]);
        }
        if (pitcher) {
            std::printf(" 구속 %.1f/%.1f", person.baseVelo, person.potVelo);
        }
        std::printf("\n");
    }
    // 통산 = 보관 시즌 + 이번 시즌 (1군)
    std::vector<std::pair<int, const stats::SeasonStatBook*>> books;
    for (const auto& a : u->State().archives) {
        if (a.league == 0) {
            books.emplace_back(a.year, &a.regular);
        }
    }
    if (u->State().phase != Phase::Offseason || FindArchive(*u, u->State().year) == nullptr) {
        books.emplace_back(u->State().year, &u->Season(0)->regularBook);
    }
    stats::BattingStats careerBat;
    stats::PitchingStats careerPit;
    double careerWar = 0.0;
    std::printf("%-6s %-10s %4s %4s %5s %4s %4s %4s %5s %5s %5s %6s %6s\n", "연도", "구단", "경기", "타석", "타율",
                "홈런", "타점", "도루", "출루", "장타", "wRC+", "WAR", "평자");
    for (const auto& [year, book] : books) {
        const auto rep = stats::BuildSeasonReport(*book, u->StatsParams());
        const auto* r = rep.Find(*pid);
        if (r == nullptr) {
            continue;
        }
        careerBat.Add(r->bat);
        careerPit.Add(r->pit);
        careerWar += r->war;
        std::printf("%-6d %-10s %4d %4d %5.3f %4d %4d %4d %5.3f %5.3f %5.0f %6.2f %6s\n", year,
                    TeamName(*u, r->teams.back()).c_str(), std::max(r->bat.g, r->pit.g), r->bat.pa, r->bat.Avg(),
                    r->bat.hr, r->bat.rbi, r->bat.sb, r->bat.Obp(), r->bat.Slg(), r->wrcPlus, r->war,
                    r->pit.outs > 0 ? (std::to_string(r->pit.Era()).substr(0, 4)).c_str() : "-");
        if (r->pit.g > 0) {
            std::printf("       투수: %d경기 %d선발 %d승 %d패 %d세 %d홀 %s이닝 삼진 %d 볼넷 %d FIP %.2f\n", r->pit.g,
                        r->pit.gs, r->pit.w, r->pit.l, r->pit.sv, r->pit.hld, r->pit.IpText().c_str(), r->pit.so,
                        r->pit.bb + r->pit.ibb, r->fip);
        }
        if (r->bat.pa > 0) {
            std::printf("       WAR 구성: 타격 %.1f 주루 %.1f 수비 %.1f(OAA %.1f) 포지션 %.1f 리그 %.1f 대체 %.1f | 결승타 %d\n",
                        r->battingRuns, r->baserunningRuns, r->fieldingRuns, r->fld.TotalOaa(), r->positionalRuns,
                        r->leagueAdjRuns, r->replacementRuns, r->bat.gwrbi);
        }
        if (o.count("splits") && year == static_cast<int>(Int(o, "year", u->State().year))) {
            const auto& sp = r->bat.pa > 0 ? r->batSplits : r->pitSplits;
            std::printf("       상황별 (%s)\n", r->bat.pa > 0 ? "타격" : "피안타");
            for (std::size_t i = 0; i < stats::kSplitCount; ++i) {
                if (sp[i].pa == 0) {
                    continue;
                }
                std::printf("         %-8s 타석 %4d 타율 %.3f 출루 %.3f 장타 %.3f 홈런 %d\n", stats::SplitName(i).c_str(),
                            sp[i].pa, sp[i].Avg(), sp[i].Obp(), sp[i].Slg(), sp[i].hr);
            }
        }
    }
    std::printf("통산: 타석 %d 타율 %.3f 홈런 %d 타점 %d | %s이닝 %d승 평자 %.2f | WAR %.2f\n", careerBat.pa,
                careerBat.Avg(), careerBat.hr, careerBat.rbi, careerPit.IpText().c_str(), careerPit.w, careerPit.Era(),
                careerWar);
    return 0;
}

Result<GameRecord> FindGame(const Universe& u, const std::string& save, GameId id)
{
    for (const auto& g : u.State().games) {
        if (g.id == id) {
            return g;
        }
    }
    return persist::LoadGame(save, id);
}

int CmdBox(const Opts& o, bool exportJsonl)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    if (!o.count("game")) {
        return Fail("--game ID 가 필요합니다", 1);
    }
    auto g = FindGame(*u, Get(o, "save"), GameId(static_cast<std::uint32_t>(Int(o, "game", 0))));
    if (!g) {
        return Fail(g.GetError().message, 2);
    }
    auto ev = u->GameEvents(g.Value());
    if (!ev) {
        return Fail(ev.GetError().message, 2);
    }
    if (exportJsonl) {
        const std::string out = Get(o, "jsonl");
        if (out.empty()) {
            return Fail("--jsonl 파일이 필요합니다", 1);
        }
        FILE* f = nullptr;
        if (fopen_s(&f, out.c_str(), "wb") != 0 || f == nullptr) {
            return Fail("파일 쓰기 실패: " + out, 2);
        }
        const std::string text = match::EventsToJsonl(ev.Value());
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
        std::printf("경기 %u 이벤트 %zu개 → %s\n", g.Value().id.value, ev.Value().size(), out.c_str());
        return 0;
    }
    std::printf("%s 경기 #%u %s\n", g.Value().date.ToString().c_str(), g.Value().id.value, g.Value().roundId.c_str());
    if (o.count("log")) {
        std::printf("%s\n", match::RenderTextLog(u->Pack(), ev.Value()).c_str());
    }
    std::printf("%s\n", match::RenderBoxScore(u->Pack(), match::BuildBoxScore(ev.Value())).c_str());
    return 0;
}

int CmdCheck(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const bool full = o.count("full") != 0;
    auto problems = u->CheckIntegrity(full);
    for (const auto& p : persist::CheckDatabase(Get(o, "save"), full)) {
        problems.push_back(p);
    }
    PrintStatus(*u);
    if (problems.empty()) {
        std::printf("무결성 검사 통과 (%s)\n", full ? "정밀" : "빠른");
        return 0;
    }
    for (const auto& p : problems) {
        std::printf("위반: %s\n", p.c_str());
    }
    return 3;
}

int CmdRebuild(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc); // 불러오기 자체가 이벤트로 기록을 다시 만든다
    if (!u) {
        return rc;
    }
    std::vector<stats::SeasonStatBook> reg;
    std::vector<stats::SeasonStatBook> post;
    if (auto st = u->RebuildCurrentStats(reg, post); !st) {
        return Fail(st.GetError().message, 3);
    }
    for (std::size_t l = 0; l < reg.size(); ++l) {
        std::printf("[%s] 이번 시즌 %d경기(포스트시즌 %d) 이벤트에서 기록 재계산: 선수 행 %zu개, 득점 %d\n",
                    u->Pack().leagues[l].nameKo.c_str(), reg[l].Games(), post[l].Games(), reg[l].Lines().size(),
                    reg[l].League().runs);
    }
    const auto problems = u->CheckIntegrity(true);
    if (!problems.empty()) {
        for (const auto& p : problems) {
            std::printf("위반: %s\n", p.c_str());
        }
        return 3;
    }
    std::printf("저장된 캐시와 일치\n");
    return 0;
}

int CmdRoster(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const auto team = FindTeamOpt(*u, Get(o, "team"));
    if (!team) {
        return Fail("--team 구단이 필요합니다 (ID·약칭·이름)", 1);
    }
    PrintStatus(*u);
    const Date today = u->State().date;
    struct Row
    {
        int group;
        double value;
        PlayerId id;
    };
    std::vector<Row> rows;
    for (PlayerId id : u->OrgPlayers(*team)) {
        const Person& p = u->GetPerson(id);
        int g = 2; // 퓨처스
        if (p.status == PlayerStatus::Drafted) {
            g = 6;
        } else if (p.status == PlayerStatus::Military) {
            g = 5;
        } else if (p.registered) {
            g = 0;
        } else if (p.il.active) {
            g = 1;
        } else if (p.developmental) {
            g = 4;
        } else if (IsInjured(p, today)) {
            g = 3;
        }
        rows.push_back({g, u->PlayerValue(id), id});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        return a.group < b.group || (a.group == b.group && a.value > b.value);
    });
    const char* groupName[] = {"1군 등록", "부상자 명단", "퓨처스", "퓨처스 (부상)", "육성", "군 복무", "입단 예정"};
    int last = -1;
    int contracted = 0;
    for (const Row& r : rows) {
        if (r.group != last) {
            int n = 0;
            for (const Row& x : rows) {
                n += x.group == r.group ? 1 : 0;
            }
            std::printf("\n[%s] %d명\n", groupName[r.group], n);
            last = r.group;
        }
        const Person& p = u->GetPerson(r.id);
        const auto& pl = u->Pack().GetPlayer(r.id);
        contracted += (p.status == PlayerStatus::Active && !p.developmental) ? 1 : 0;
        std::string note;
        if (IsInjured(p, today)) {
            note = " 부상: " + u->Pack().injuries[static_cast<std::size_t>(p.injury.def)].nameKo + " ~" +
                   p.injury.until.ToString();
        }
        if (p.status == PlayerStatus::Military) {
            note = std::string(p.military == data::MilitaryStatus::ServingSangmu ? " 상무" : " 일반 복무") + " ~" +
                   p.discharge.ToString();
        }
        std::printf("  #%-3s %-10s %-2s %2d세 OVR %2d%s%s\n", domain::UniformText(p.uniform).c_str(), pl.nameKo.c_str(),
                    std::string(domain::kPositionKeys[domain::PositionIndex(pl.primaryPosition)]).c_str(),
                    u->Age(r.id, u->State().year), u->OverallOf(r.value), pl.origin != domain::Origin::Domestic ? " (외)" : "",
                    note.c_str());
    }
    std::printf("\n소속선수(정원 대상) %d명 / 정원 %d\n", contracted, u->TopRules().roster.contractedMax);
    return 0;
}

int CmdTxn(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    std::optional<TeamId> team;
    if (o.count("team")) {
        team = FindTeamOpt(*u, Get(o, "team"));
        if (!team) {
            return Fail("구단을 찾을 수 없음", 1);
        }
    }
    std::optional<PlayerId> player;
    if (o.count("player")) {
        player = FindPlayerOpt(*u, Get(o, "player"));
        if (!player) {
            return Fail("선수를 찾을 수 없음", 1);
        }
    }
    const std::string type = Get(o, "type");
    const std::size_t limit = static_cast<std::size_t>(Int(o, "limit", 50));
    std::vector<const Transaction*> list;
    for (const Transaction& t : u->State().txns) {
        if ((team && t.team != *team && t.team2 != *team) || (player && t.player != *player) ||
            (!type.empty() && TxnTypeName(t.type) != type)) {
            continue;
        }
        list.push_back(&t);
    }
    const std::size_t from = list.size() > limit ? list.size() - limit : 0;
    for (std::size_t i = from; i < list.size(); ++i) {
        const Transaction& t = *list[i];
        std::printf("%s #%-6u %-10s %-12s %-10s %s%s %s\n", t.date.ToString().c_str(), t.id,
                    std::string(TxnTypeKo(t.type)).c_str(), t.team.IsValid() ? TeamName(*u, t.team).c_str() : "-",
                    t.player.IsValid() ? PlayerName(*u, t.player).c_str() : "", t.value != 0 ? std::to_string(t.value).c_str() : "",
                    t.team2.IsValid() ? (" ← " + TeamName(*u, t.team2)).c_str() : "", t.note.c_str());
    }
    std::printf("(이번 시즌 거래 %zu건 중 %zu건 표시)\n", list.size(), list.size() - from);
    return 0;
}

int CmdStaff(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    std::optional<TeamId> team;
    if (o.count("team")) {
        team = FindTeamOpt(*u, Get(o, "team"));
    }
    for (const Staff& s : u->State().staff) {
        if (s.retired || (team && s.team != *team) || (!team && !s.team.IsValid())) {
            continue;
        }
        std::printf("%-12s %-14s %-8s %2d세 지도 %2d 전술 %2d 의무 %2d 평가 %2d 계약 %d%s\n", TeamName(*u, s.team).c_str(),
                    std::string(StaffRoleKo(s.role)).c_str(), s.name.c_str(), u->State().year - s.birthYear, s.teaching,
                    s.tactics, s.medical, s.evaluation, s.contractUntil, s.formerPlayer.IsValid() ? " (선수 출신)" : "");
    }
    return 0;
}

// 구단 재정 (5단계 M3): 전체 요약 또는 --team 장부 상세
int CmdFinance(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const int year = u->State().date.Month() >= 11 ? u->State().year + 1 : u->State().year;
    if (o.count("team")) {
        const auto team = FindTeamOpt(*u, Get(o, "team"));
        const TeamFinance* f = team ? u->Finance(*team) : nullptr;
        if (f == nullptr) {
            std::fprintf(stderr, "1군 구단이 아님\n");
            return 2;
        }
        std::printf("%s 재정 (%s) | 성향 %s | 인기도 %.1f\n", TeamName(*u, *team).c_str(), u->State().date.ToString().c_str(),
                    std::string(GmStyleKo(f->style)).c_str(), f->popularity);
        std::printf("  잔액 %s | 예산(연봉 한도) %s | 모기업 지원 %s\n", MoneyKo(f->balance).c_str(), MoneyKo(f->budget).c_str(),
                    MoneyKo(f->parentSupport).c_str());
        std::printf("  %d 연봉 총액 %s | 샐러리캡 산정 %s / 상한 %s / 하한 %s | 연속 초과 %d회\n", year,
                    MoneyKo(u->Payroll(*team, year)).c_str(), MoneyKo(u->CapPayroll(*team, year)).c_str(),
                    MoneyKo(u->CapUpper(year)).c_str(), MoneyKo(u->CapLower(year)).c_str(), f->capOverStreak);
        auto ledger = [&](const SeasonLedger& l, const char* title) {
            std::printf("  [%d %s] 기초 %s, 홈 관중 %lld명 (%d경기)\n", l.year, title, MoneyKo(l.opening).c_str(),
                        static_cast<long long>(l.attendance), l.homeGames);
            for (std::size_t k = 0; k < kLedgerCatCount; ++k) {
                if (l.sum[k] != 0) {
                    std::printf("    %-14s %s\n", std::string(LedgerCatKo(static_cast<LedgerCat>(k))).c_str(), MoneyKo(l.sum[k]).c_str());
                }
            }
            std::printf("    %-14s %s\n", "순이익", MoneyKo(l.Net()).c_str());
        };
        ledger(f->current, "올해");
        if (!f->history.empty()) {
            ledger(f->history.back(), "지난해");
        }
        return 0;
    }
    std::printf("%-12s %-6s %6s %16s %16s %16s %16s %10s\n", "구단", "성향", "인기", "잔액", "연봉 총액", "캡 산정", "예산", "관중(평균)");
    for (TeamId t : u->Pack().TopTeams()) {
        const TeamFinance* f = u->Finance(t);
        const SeasonLedger& l = f->current.homeGames > 0 || f->history.empty() ? f->current : f->history.back();
        std::printf("%-12s %-6s %6.1f %16s %16s %16s %16s %10lld\n", TeamName(*u, t).c_str(), std::string(GmStyleKo(f->style)).c_str(),
                    f->popularity, MoneyKo(f->balance).c_str(), MoneyKo(u->Payroll(t, year)).c_str(),
                    MoneyKo(u->CapPayroll(t, year)).c_str(), MoneyKo(f->budget).c_str(),
                    l.homeGames > 0 ? static_cast<long long>(l.attendance / l.homeGames) : 0LL);
    }
    std::printf("%d 샐러리캡 상한 %s, 하한 %s, 최저 연봉 %s\n", year, MoneyKo(u->CapUpper(year)).c_str(),
                MoneyKo(u->CapLower(year)).c_str(), MoneyKo(u->MinSalary(year)).c_str());
    return 0;
}

// 계약 목록: --team 구단 전체, 없으면 리그 연봉 상위 (--top)
int CmdContracts(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const int year = u->State().date.Month() >= 11 ? u->State().year + 1 : u->State().year;
    std::optional<TeamId> team;
    if (o.count("team")) {
        team = FindTeamOpt(*u, Get(o, "team"));
    }
    std::vector<std::pair<Money, PlayerId>> rows;
    for (std::size_t i = 0; i < u->State().people.size(); ++i) {
        const Person& p = u->State().people[i];
        const Contract& c = p.econ.contract;
        if (c.type == ContractType::None || (team && c.team != *team) || (p.status != PlayerStatus::Active && p.status != PlayerStatus::Military && p.status != PlayerStatus::Drafted)) {
            continue;
        }
        const Money s = c.Active(year) ? c.SalaryFor(year) : c.salary.empty() ? 0 : c.salary.back();
        rows.emplace_back(s, PlayerId(static_cast<std::uint32_t>(i)));
    }
    std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    const std::size_t limit = team ? rows.size() : static_cast<std::size_t>(Int(o, "top", 30));
    std::printf("%d 연봉%s\n", year, team ? (" — " + TeamName(*u, *team)).c_str() : " 상위");
    for (std::size_t k = 0; k < rows.size() && k < limit; ++k) {
        const PlayerId id = rows[k].second;
        const Person& p = u->GetPerson(id);
        const Contract& c = p.econ.contract;
        std::string kind = std::string(ContractTypeKo(c.type));
        if (c.Years() > 1) {
            kind += " " + std::to_string(c.startYear) + "~" + std::to_string(c.endYear) + " 총액 " + MoneyKo(c.Total());
        }
        if (c.usdSalary > 0) {
            kind += " ($" + std::to_string(c.usdSalary) + "만)";
        }
        std::printf("  %3zu. %-10s %-12s OVR %2d %2d세 %16s  %s\n", k + 1, u->Pack().players[id.value].nameKo.c_str(),
                    TeamName(*u, c.team).c_str(), u->Overall(id), u->Age(id, year), MoneyKo(rows[k].first).c_str(), kind.c_str());
    }
    return 0;
}

// 에디터 (15 §12.4): --file 변경.json 또는 --target --id --field --value 한 건
int CmdEdit(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    if (o.count("file")) {
        auto r = u->ApplyEditFile(Get(o, "file"));
        if (!r) {
            return Fail("편집 실패: " + r.GetError().message, 3);
        }
        std::printf("변경 %d건 적용\n", r.Value());
    } else {
        if (auto st = u->ApplyEdit(Get(o, "target"), Get(o, "id"), Get(o, "field"), Get(o, "value")); !st) {
            return Fail("편집 실패: " + st.GetError().message, 3);
        }
        const EditRecord& e = u->State().edits.back();
        std::printf("변경: %s %s: %s → %s\n", e.target.c_str(), e.field.c_str(), e.before.c_str(), e.after.c_str());
    }
    if (auto st = persist::SaveUniverse(*u, Get(o, "save")); !st) {
        return Fail("저장 실패: " + st.GetError().message, 3);
    }
    return 0;
}

// 사용자 구단 명령: --team T --do 명령 [--args "인자1 인자2 ..."]
int CmdUser(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    auto t = u->ResolveTeam(Get(o, "team"));
    if (!t) {
        return Fail(t.GetError().message, 1);
    }
    std::vector<std::string> args;
    std::stringstream ss(Get(o, "args"));
    for (std::string w; ss >> w;) {
        args.push_back(w);
    }
    auto r = u->UserCommandRun(TeamId(t.Value()), Get(o, "do"), args);
    for (const auto& msg : u->Notices()) {
        std::printf("  %s\n", msg.c_str());
    }
    if (!r) {
        return Fail("명령 실패: " + r.GetError().message, 3);
    }
    std::printf("%s\n", r.Value().c_str());
    if (auto st = persist::SaveUniverse(*u, Get(o, "save")); !st) {
        return Fail("저장 실패: " + st.GetError().message, 3);
    }
    return 0;
}

// 사용자 구단 위임 설정과 결정 대기 목록
int CmdDecisions(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    for (const UserControl& c : u->State().users) {
        std::printf("사용자 구단 %s — 위임: 로스터 %s, 계약 %s, 드래프트 %s, 경기 %s | 지명 목록 %zu명, 연봉 제시 %zu건, FA 제시 %zu건\n",
                    TeamName(*u, c.team).c_str(), c.aiRoster ? "AI" : "사용자", c.aiContract ? "AI" : "사용자",
                    c.aiDraft ? "AI" : "사용자", c.aiGame ? "AI" : "사용자", c.draftList.size(), c.offers.size(), c.faOffers.size());
    }
    int open = 0;
    for (const PendingDecision& d : u->State().decisions) {
        const char* st = d.answer < 0 ? "대기" : d.answer == 1 ? "수락" : "거절";
        std::printf("  #%u [%s] %s (기한 %s)\n", d.id, st, d.text.c_str(), d.deadline.ToString().c_str());
        open += d.answer < 0 ? 1 : 0;
    }
    std::printf("대기 중 결정 %d건\n", open);
    return 0;
}

// 시상·올스타·국제대회 내역 (5단계 M4)
int CmdAwards(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const auto& st = u->State();
    const int year = o.count("year") ? static_cast<int>(Int(o, "year", 0)) : 0;
    auto nm = [&](PlayerId id) { return id.IsValid() ? u->Pack().players[id.value].nameKo : std::string("-"); };
    auto tm = [&](TeamId t) { return t.IsValid() ? TeamName(*u, t) : std::string("-"); };
    std::set<int> years;
    for (const AwardRecord& a : st.awards) {
        if (year == 0 || a.year == year) {
            years.insert(a.year);
        }
    }
    for (int y : years) {
        std::printf("=== %d 시즌 시상 ===\n", y);
        for (int t = 0; t < static_cast<int>(AwardType::Count); ++t) {
            bool header = false;
            for (const AwardRecord& a : st.awards) {
                if (a.year != y || static_cast<int>(a.type) != t || a.league != 0) {
                    continue;
                }
                if (!header) {
                    std::printf("[%s]\n", std::string(AwardTypeKo(a.type)).c_str());
                    header = true;
                }
                std::string label = a.type == AwardType::Title ? std::string(TitleKo(a.key)) : a.key;
                char val[64];
                if (a.type == AwardType::Title) {
                    std::snprintf(val, sizeof val, a.value < 1.0 && a.value > 0.0 ? "%.3f" : "%.2f", a.value);
                    if (a.value >= 1.0 && a.value == static_cast<double>(static_cast<long long>(a.value))) {
                        std::snprintf(val, sizeof val, "%lld", static_cast<long long>(a.value));
                    }
                } else if (a.votes > 0) {
                    std::snprintf(val, sizeof val, "%d표/점", a.votes);
                } else {
                    std::snprintf(val, sizeof val, "%.1f", a.value);
                }
                std::printf("  %-10s %-10s %-12s %s\n", label.c_str(), nm(a.player).c_str(), tm(a.team).c_str(), val);
            }
        }
        for (const AllStarResult& x : st.allStars) {
            if (x.year == y) {
                std::printf("[올스타전] %d : %d\n", x.runs[0], x.runs[1]);
            }
        }
        for (const TournamentResult& r : st.tournaments) {
            if (r.year != y) {
                continue;
            }
            static const char* medal[] = {"메달 없음", "금메달", "은메달", "동메달"};
            std::printf("[국제대회 %s] %d승 %d패 %s, 대표 %zu명\n", r.id.c_str(), r.wins, r.losses, medal[r.medal], r.roster.size());
        }
    }
    if (years.empty()) {
        std::printf("시상 기록 없음\n");
    }
    return 0;
}

// 장기 능력치 분포 (15 §10): 현역 선수 핵심 능력치의 나이대별·전체 분포
// 오버롤 분포: 1군·퓨처스 구단 소속선수(육성 제외) 기준 구간 비율과 상위 선수
int CmdOvr(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    struct Row
    {
        int ovr;
        double value;
        PlayerId id;
    };
    std::vector<Row> rows;
    for (std::size_t i = 0; i < u->State().people.size(); ++i) {
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (!u->InOverallPopulation(id)) {
            continue;
        }
        rows.push_back({u->Overall(id), u->OverallKey(id), id});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.value > b.value; });
    const double n = static_cast<double>(std::max<std::size_t>(1, rows.size()));
    int band[5] = {};
    for (const Row& r : rows) {
        ++band[r.ovr >= 85 ? 0 : r.ovr >= 75 ? 1 : r.ovr >= 65 ? 2 : r.ovr >= 55 ? 3 : 4];
    }
    std::printf("오버롤 분포 (%s, 소속선수 %zu명)\n", u->State().date.ToString().c_str(), rows.size());
    const char* names[5] = {"85 이상", "75~84", "65~74", "55~64", "54 이하"};
    for (int b = 0; b < 5; ++b) {
        std::printf("  %-8s %4d명 %5.1f%%\n", names[b], band[b], 100.0 * band[b] / n);
    }
    const int top = static_cast<int>(Int(o, "top", 30));
    std::printf("상위 %d명\n", top);
    for (int k = 0; k < top && k < static_cast<int>(rows.size()); ++k) {
        const auto& pl = u->Pack().players[rows[static_cast<std::size_t>(k)].id.value];
        const Person& p = u->GetPerson(rows[static_cast<std::size_t>(k)].id);
        std::printf("  %3d. OVR %2d %-10s %-2s %s\n", k + 1, rows[static_cast<std::size_t>(k)].ovr, pl.nameKo.c_str(),
                    std::string(domain::kPositionKeys[domain::PositionIndex(pl.primaryPosition)]).c_str(),
                    TeamName(*u, p.org).c_str());
    }
    return 0;
}

// 선수 외형 내보내기 (docs/33 §4): 소속선수의 외형 생성값·OVR·구단을 한 줄에 하나씩 JSON 으로
int CmdLooks(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    const auto& pack = u->Pack();
    for (std::size_t i = 0; i < u->State().people.size() && i < pack.players.size(); ++i) {
        const PlayerId id(static_cast<std::uint32_t>(i));
        const auto& pl = pack.players[i];
        const Person& p = u->GetPerson(id);
        const auto look = domain::MakePlayerLook(pl, pack.appearance);
        std::printf("{\"id\":\"%s\",\"org\":\"%s\",\"inPop\":%s,\"ovr\":%d,\"faceAsset\":\"%s\",\"facePreset\":%d,"
                    "\"skinTone\":%d,\"hairStyle\":%d,\"beardStyle\":%d,\"build\":%.4f,\"shoulderScale\":%.4f,"
                    "\"legScale\":%.4f,\"throwSlot\":\"%s\",\"armAngleDeg\":%.2f,\"stance\":\"%s\"}\n",
                    pl.sourceId.c_str(), p.org.IsValid() ? pack.GetTeam(p.org).sourceId.c_str() : "",
                    u->InOverallPopulation(id) ? "true" : "false", u->Overall(id), look.faceAsset.c_str(),
                    look.facePreset, look.skinTone, look.hairStyle, look.beardStyle, look.build, look.shoulderScale,
                    look.legScale, std::string(domain::ThrowSlotKey(look.throwSlot)).c_str(), look.armAngleDeg,
                    std::string(domain::BatStanceKey(look.stance)).c_str());
    }
    return 0;
}

int CmdDist(const Opts& o)
{
    int rc = 0;
    auto u = Open(o, rc);
    if (!u) {
        return rc;
    }
    using domain::BatAttr;
    using domain::PitAttr;
    struct Bucket
    {
        std::vector<double> v;
    };
    std::map<std::string, Bucket> hit;
    std::map<std::string, Bucket> pit;
    std::vector<double> allHit;
    std::vector<double> allPit;
    int ages[60] = {};
    const int year = u->State().year;
    for (std::size_t i = 0; i < u->State().people.size(); ++i) {
        const Person& p = u->State().people[i];
        if (p.status != PlayerStatus::Active && p.status != PlayerStatus::Military) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        const int age = u->Age(id, year);
        ++ages[std::clamp(age, 0, 59)];
        const std::string band = age <= 22 ? "~22" : age <= 26 ? "23-26" : age <= 30 ? "27-30" : age <= 34 ? "31-34" : "35~";
        if (u->Pack().players[i].role == domain::RegisteredRole::Pitcher) {
            const double s = (p.basePit[static_cast<std::size_t>(PitAttr::Ctl)] + p.basePit[static_cast<std::size_t>(PitAttr::Stf)] +
                              p.basePit[static_cast<std::size_t>(PitAttr::Brk)]) / 3.0;
            pit[band].v.push_back(s);
            allPit.push_back(s);
        } else {
            const double s = (p.baseBat[static_cast<std::size_t>(BatAttr::ConR)] + p.baseBat[static_cast<std::size_t>(BatAttr::PowR)] +
                              p.baseBat[static_cast<std::size_t>(BatAttr::Eye)]) / 3.0;
            hit[band].v.push_back(s);
            allHit.push_back(s);
        }
    }
    auto summary = [](std::vector<double> v) {
        if (v.empty()) {
            return std::string("-");
        }
        std::sort(v.begin(), v.end());
        double sum = 0.0;
        for (double x : v) {
            sum += x;
        }
        const double mean = sum / static_cast<double>(v.size());
        double var = 0.0;
        for (double x : v) {
            var += (x - mean) * (x - mean);
        }
        const double sd = std::sqrt(var / static_cast<double>(v.size()));
        auto q = [&](double f) { return v[static_cast<std::size_t>(f * static_cast<double>(v.size() - 1))]; };
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%4zu명 평균 %5.1f 표준편차 %4.1f | 10%% %4.1f 50%% %4.1f 90%% %4.1f 최고 %4.1f",
                      v.size(), mean, sd, q(0.1), q(0.5), q(0.9), v.back());
        return std::string(buf);
    };
    std::printf("%d년 현역·복무 선수 핵심 능력치 (야수: 대우투 컨택트·파워·선구안, 투수: 제구·구위·변화구)\n", year);
    std::printf("야수 전체   %s\n", summary(allHit).c_str());
    for (const char* b : {"~22", "23-26", "27-30", "31-34", "35~"}) {
        std::printf("  %-8s  %s\n", b, summary(hit[b].v).c_str());
    }
    std::printf("투수 전체   %s\n", summary(allPit).c_str());
    for (const char* b : {"~22", "23-26", "27-30", "31-34", "35~"}) {
        std::printf("  %-8s  %s\n", b, summary(pit[b].v).c_str());
    }
    int total = 0;
    double ageSum = 0.0;
    for (int a = 0; a < 60; ++a) {
        total += ages[a];
        ageSum += a * ages[a];
    }
    std::printf("선수 %d명, 평균 나이 %.1f세\n", total, total > 0 ? ageSum / total : 0.0);
    return 0;
}

} // namespace

// 처리했으면 true
bool RunUniverseCommand(const std::string& cmd, const Opts& o, int& rc)
{
    if (cmd == "new") {
        rc = CmdNew(o);
    } else if (cmd == "advance") {
        rc = CmdAdvance(o);
    } else if (cmd == "standings") {
        rc = CmdStandings(o);
    } else if (cmd == "schedule") {
        rc = CmdSchedule(o);
    } else if (cmd == "leaders") {
        rc = CmdLeaders(o);
    } else if (cmd == "player") {
        rc = CmdPlayer(o);
    } else if (cmd == "box") {
        rc = CmdBox(o, false);
    } else if (cmd == "export") {
        rc = CmdBox(o, true);
    } else if (cmd == "check") {
        rc = CmdCheck(o);
    } else if (cmd == "rebuild-stats") {
        rc = CmdRebuild(o);
    } else if (cmd == "roster") {
        rc = CmdRoster(o);
    } else if (cmd == "txn") {
        rc = CmdTxn(o);
    } else if (cmd == "staff") {
        rc = CmdStaff(o);
    } else if (cmd == "ovr") {
        rc = CmdOvr(o);
    } else if (cmd == "looks") {
        rc = CmdLooks(o);
    } else if (cmd == "dist") {
        rc = CmdDist(o);
    } else if (cmd == "finance") {
        rc = CmdFinance(o);
    } else if (cmd == "contracts") {
        rc = CmdContracts(o);
    } else if (cmd == "awards") {
        rc = CmdAwards(o);
    } else if (cmd == "edit") {
        rc = CmdEdit(o);
    } else if (cmd == "cmd") {
        rc = CmdUser(o);
    } else if (cmd == "decisions") {
        rc = CmdDecisions(o);
    } else {
        return false;
    }
    return true;
}

} // namespace kbu::cli
