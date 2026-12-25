// kbu club-pace: 다이아몬드 클럽 보상 속도 자동 시험 (docs/31 §8·§10).
// 사람 대신 자동 플레이어가 경기·팩 열기·보상 받기·편성을 하며 게임 시간을 센다.
// 시간: 3이닝 경기 4분, 9이닝 경기 12분 (§8: 승부처만 기준 9이닝 한 판 약 12분). 팩 열기·메뉴 시간은 뺀다.
// 경기는 실제 엔진으로 돌린다 (직접 플레이로 치고 결과는 엔진 그대로, 난이도 올스타).
//   kbu club-pace [--hours 300] [--seed 1] [--team kbo:team_lotte] [--every 10] [--buy 1]

#include "kbu/cards/club_game.hpp"
#include "kbu/cards/club_league.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/cards/club_market.hpp"
#include "kbu/cards/club_reward.hpp"
#include "kbu/cards/packs.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/random/rng.hpp"
#include "kbu/rules/ruleset.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace kbu::cli {

namespace {

std::string PaceOpt(const std::map<std::string, std::string>& o, const char* k, const char* def)
{
    const auto it = o.find(k);
    return it == o.end() ? def : it->second;
}

const char* const kOrgs[] = {"kbo:team_kia", "kbo:team_lg", "kbo:team_hanwha", "kbo:team_kiwoom", "kbo:team_nc",
                             "kbo:team_samsung", "kbo:team_lotte", "kbo:team_doosan", "kbo:team_ssg", "kbo:team_kt"};

struct Marks
{
    double nineSpecial = -1;
    double firstEpic = -1;
    double firstLegend = -1;
    double score70 = -1;
    double score75 = -1;
    double score80 = -1;
    std::map<int, double> xp; // XP 길 단계 → 시간
};

} // namespace

int CmdClubPace(const std::map<std::string, std::string>& opts)
{
    using namespace kbu::cards;
    const double hours = std::stod(PaceOpt(opts, "hours", "300"));
    const std::uint64_t seed = std::stoull(PaceOpt(opts, "seed", "1"));
    const std::string team = PaceOpt(opts, "team", "kbo:team_lotte");
    const double every = std::stod(PaceOpt(opts, "every", "10"));
    const bool buy = PaceOpt(opts, "buy", "1") != "0";
    const std::string packDir = PaceOpt(opts, "pack", "data/packs/kbo_2026");

    auto packR = data::LoadPack(packDir);
    if (!packR) {
        std::fprintf(stderr, "데이터 팩 오류: %s\n", packR.GetError().message.c_str());
        return 3;
    }
    const data::LoadedPack& pack = packR.Value();
    auto rs = rules::ResolveRuleSet(pack, "KBO_2026");
    auto mp = match::LoadModelParams(pack);
    auto cat = Catalog::Load(packDir);
    if (!rs || !mp || !cat) {
        std::fprintf(stderr, "규정·보정·카드 목록을 읽지 못함\n");
        return 3;
    }
    auto seasonR = LoadSeason(packDir, cat.Value());
    if (!seasonR) {
        std::fprintf(stderr, "시즌 보상표 오류: %s\n", seasonR.GetError().message.c_str());
        return 3;
    }
    const Catalog& catalog = cat.Value();
    const Season& season = seasonR.Value();
    auto clubR = StartClub(catalog, team, "자동", 0x18212B, "", seed);
    if (!clubR) {
        std::fprintf(stderr, "클럽 시작 오류: %s\n", clubR.GetError().message.c_str());
        return 3;
    }
    Club club = std::move(clubR).Value();
    const Track* xpTrack = nullptr;
    for (const Track& t : season.tracks) {
        if (t.kind == "xp") {
            xpTrack = &t;
            break;
        }
    }

    double minutes = 0;
    long long games = 0;
    long long wins = 0;
    long long quick = 0;
    long long challenge = 0;
    std::int64_t coinsEarned = 0;
    std::int64_t coinsSpent = 0;
    long long packsOpened = 0;
    long long packsBought = 0;
    Marks marks;

    auto openAll = [&] {
        bool any = true;
        while (any) {
            any = false;
            for (auto it = club.packs.begin(); it != club.packs.end(); ++it) {
                if (it->second > 0) {
                    const std::string id = it->first;
                    if (OpenPack(catalog, club, id)) {
                        ++packsOpened;
                        any = true;
                    } else {
                        club.packs[id] = 0; // 못 여는 팩은 버린다
                    }
                    break;
                }
            }
        }
    };
    auto claimAll = [&] {
        for (const Track& t : season.tracks) {
            for (int s = 0; s < static_cast<int>(t.steps.size()); ++s) {
                if (StepReady(club, t, s)) {
                    const auto& ch = t.steps[static_cast<size_t>(s)].choice;
                    (void)ClaimStep(club, t, s, ch.empty() ? std::string_view{} : std::string_view(ch.front()));
                }
            }
        }
        for (const Collection& c : season.collections) {
            (void)RegisterAll(club, c);
            for (int k = 0; k < static_cast<int>(c.tiers.size()); ++k) {
                if (TierReady(club, season, c, k)) {
                    (void)ClaimTier(club, season, c, k);
                }
            }
        }
    };
    auto check = [&](double h) {
        int special = 0;
        for (const std::string& id : club.lineup.order) {
            const Card* c = catalog.Find(id);
            special += c && c->tier >= Tier::Special ? 1 : 0;
        }
        if (marks.nineSpecial < 0 && special >= 9) {
            marks.nineSpecial = h;
        }
        for (const auto& [id, n] : club.owned) {
            const Card* c = catalog.Find(id);
            if (n > 0 && c && c->tier >= Tier::Epic && marks.firstEpic < 0) {
                marks.firstEpic = h;
            }
            if (n > 0 && c && c->tier >= Tier::Legendary && marks.firstLegend < 0) {
                marks.firstLegend = h;
            }
        }
        const double score = TeamScore(catalog, club.lineup);
        if (marks.score70 < 0 && score >= 70) marks.score70 = h;
        if (marks.score75 < 0 && score >= 75) marks.score75 = h;
        if (marks.score80 < 0 && score >= 80) marks.score80 = h;
        for (const int x : {100000, 200000, 300000, 400000, 500000}) {
            if (club.xp >= x && !marks.xp.count(x)) {
                marks.xp[x] = h;
            }
        }
    };

    openAll();
    claimAll();
    openAll();
    club.lineup = AutoLineup(catalog, club);
    check(0);
    std::printf("보상 속도 시험: 시드 %llu, 시작 구단 %s, %.0f시간, 상점 팩 사기 %s\n", static_cast<unsigned long long>(seed), team.c_str(), hours,
                buy ? "예" : "아니오");
    std::printf("%6s %6s %5s %9s %8s %6s %5s %5s %5s\n", "시간", "경기", "승률", "XP", "코인", "팀점수", "스페셜+", "에픽", "레전");
    double nextReport = every;
    const rules::RuleSet full = rs.Value();
    while (minutes < hours * 60) {
        const double score = TeamScore(catalog, club.lineup);
        // 도전 길: 아직 안 깬 단계 중 상대가 내 점수 +2 이하인 가장 쉬운 곳. 없으면 빠른 도전
        std::string org;
        int stage = 0;
        for (const char* o : kOrgs) {
            const int s = NextStage(club, o);
            const auto it = club.cleared.find(o);
            const int done = it == club.cleared.end() ? 0 : it->second;
            if (s > done && ChallengeTarget(s) <= score + 2 && (stage == 0 || s < stage)) {
                org = o;
                stage = s;
            }
        }
        const bool isChallenge = stage > 0;
        const Opponent opp = MakeOpponent(catalog, isChallenge ? org : kOrgs[games % 10], isChallenge ? ChallengeTarget(stage) : std::round(score),
                                          random::DeriveSeed(seed, static_cast<std::uint64_t>(games) * 7 + 3));
        CardSide away{isChallenge ? org : kOrgs[games % 10], opp.lineup, static_cast<int>(games % 5)};
        CardSide home{club.startTeam, club.lineup, club.rotationSlot};
        auto game = MakeClubGame(pack, catalog, away, home, "", random::DeriveSeed(seed, static_cast<std::uint64_t>(games) + 1000));
        if (!game) {
            std::fprintf(stderr, "경기 만들기 오류: %s\n", game.GetError().message.c_str());
            return 4;
        }
        rules::RuleSet r = full;
        if (!isChallenge) {
            r.game.regulationInnings = 3;
            r.game.maxInnings = 5;
        }
        match::StatisticalModel model(game.Value().pack, mp.Value());
        match::MatchEngine engine(game.Value().pack, r, model, mp.Value());
        match::EventLog log;
        auto sum = engine.Play(game.Value().setup, &log);
        if (!sum) {
            std::fprintf(stderr, "경기 오류: %s\n", sum.GetError().message.c_str());
            return 4;
        }
        const bool won = sum.Value().homeRuns > sum.Value().awayRuns;
        const std::int64_t before = club.coins;
        FinishGame(club, isChallenge ? GameKind::Challenge : GameKind::Quick, org, stage, won, false, true);
        coinsEarned += club.coins - before;
        RecordGame(club, catalog, season, won);
        minutes += isChallenge ? 12.0 : 4.0;
        ++games;
        wins += won ? 1 : 0;
        (isChallenge ? challenge : quick) += 1;
        claimAll();
        if (buy) { // 상점 일반 팩: 코인이 넉넉하면 산다
            const PackKind* normal = FindPack("normal");
            while (normal && normal->price > 0 && club.coins >= normal->price * 2 && BuyPack(club, "normal").Ok()) {
                coinsSpent += normal->price;
                ++packsBought;
            }
        }
        openAll();
        RefreshOwnMissions(club, catalog, season);
        claimAll();
        openAll();
        club.lineup = AutoLineup(catalog, club);
        check(minutes / 60);
        if (minutes / 60 >= nextReport) {
            int special = 0, epic = 0, legend = 0;
            for (const auto& [id, n] : club.owned) {
                const Card* c = catalog.Find(id);
                if (n > 0 && c) {
                    special += c->tier >= Tier::Special ? 1 : 0;
                    epic += c->tier == Tier::Epic ? 1 : 0;
                    legend += c->tier == Tier::Legendary ? 1 : 0;
                }
            }
            std::printf("%6.0f %6lld %4.0f%% %9lld %8lld %6.1f %5d %5d %5d\n", minutes / 60, games, 100.0 * static_cast<double>(wins) / static_cast<double>(games),
                        static_cast<long long>(club.xp), static_cast<long long>(club.coins), TeamScore(catalog, club.lineup), special, epic, legend);
            nextReport += every;
        }
    }
    auto when = [](double h) { return h < 0 ? std::string("못 닿음") : (std::to_string(static_cast<int>(h * 10 + 0.5) / 10) + "." + std::to_string(static_cast<int>(h * 10 + 0.5) % 10) + "시간"); };
    std::printf("\n경기 %lld (빠른 도전 %lld, 도전 길 %lld), 승률 %.1f%%, 번 코인 %lld, 팩 산 코인 %lld, 연 팩 %lld (산 팩 %lld)\n", games, quick, challenge,
                100.0 * static_cast<double>(wins) / static_cast<double>(games), static_cast<long long>(coinsEarned), static_cast<long long>(coinsSpent), packsOpened, packsBought);
    std::printf("목표 (docs/31 §8)              결과\n");
    std::printf("선발 9명 모두 스페셜 이상 (~10시간)  %s\n", when(marks.nineSpecial).c_str());
    std::printf("첫 에픽 카드 (~15시간)             %s\n", when(marks.firstEpic).c_str());
    std::printf("팀 점수 80 (~40시간)               %s\n", when(marks.score80).c_str());
    std::printf("(참고) 팀 점수 70 %s, 75 %s, 첫 레전더리 %s\n", when(marks.score70).c_str(), when(marks.score75).c_str(), when(marks.firstLegend).c_str());
    for (const int x : {100000, 200000, 300000, 400000, 500000}) {
        const auto it = marks.xp.find(x);
        std::printf("XP 길 %d: %s\n", x, it == marks.xp.end() ? "못 닿음" : when(it->second).c_str());
    }
    if (xpTrack) {
        int got = 0;
        for (int s = 0; s < static_cast<int>(xpTrack->steps.size()); ++s) {
            got += StepClaimed(club, *xpTrack, s) ? 1 : 0;
        }
        std::printf("XP 길 받은 칸 %d / %zu\n", got, xpTrack->steps.size());
    }
    for (const Track& t : season.tracks) {
        if (t.kind != "xp") {
            std::printf("프로그램 %s: %lld / %d 점\n", t.nameKo.c_str(), static_cast<long long>(TrackPoints(club, t)), t.maxPoints);
        }
    }
    return 0;
}

} // namespace kbu::cli

// ── 첫 미니시즌 한 바퀴 (2026-12-24): 새 클럽으로 리그 하나를 실제 엔진으로 끝까지 치고, 받은 미니시즌 미션 보상을 정리한다 ──
// 내 경기는 올스타 직접 플레이로 친 것으로 센다 (결과는 엔진 그대로). --runs 만큼 시드를 바꿔 되풀이한다.
namespace kbu::cli {

// kbu club-prices: 카드마다 이적시장 값 (탭으로 나눈 표). 값은 구단 시드마다 다르므로 시드 여럿의 첫날 평균
int CmdClubPrices(const std::map<std::string, std::string>& opts)
{
    using namespace kbu::cards;
    const int seeds = std::max(1, std::stoi(PaceOpt(opts, "seeds", "200")));
    auto cat = Catalog::Load(PaceOpt(opts, "pack", "data/packs/kbo_2026"));
    if (!cat) {
        std::fprintf(stderr, "카드 목록을 읽지 못함\n");
        return 3;
    }
    std::printf("card\tbase\tbuy\tsell\tquick\n");
    for (const Card& c : cat.Value().Cards()) {
        if (!Tradable(c)) {
            std::printf("%s\t0\t0\t0\t0\n", c.id.c_str());
            continue;
        }
        double buy = 0;
        double sell = 0;
        for (int s = 1; s <= seeds; ++s) {
            const OrderBook b = BookOf(c, static_cast<std::uint64_t>(s) * 7919U, 0);
            buy += static_cast<double>(b.BestSell());
            sell += static_cast<double>(AfterFee(b.BestBuy()));
        }
        std::printf("%s\t%lld\t%lld\t%lld\t%lld\n", c.id.c_str(), static_cast<long long>(BaseValue(c)),
                    static_cast<long long>(RoundPrice(std::llround(buy / seeds))), static_cast<long long>(RoundPrice(std::llround(sell / seeds))),
                    static_cast<long long>(QuickSellValue(c.tier)));
    }
    return 0;
}

int CmdClubMini(const std::map<std::string, std::string>& opts)
{
    using namespace kbu::cards;
    const std::uint64_t seed0 = std::stoull(PaceOpt(opts, "seed", "1"));
    const int runs = std::stoi(PaceOpt(opts, "runs", "1"));
    const std::string team = PaceOpt(opts, "team", "kbo:team_lotte");
    const int length = std::stoi(PaceOpt(opts, "length", "9"));
    const int innings = std::stoi(PaceOpt(opts, "innings", "3"));
    const bool forceWin = PaceOpt(opts, "win", "0") != "0"; // 내 경기는 모두 이긴 것으로 (점수만 바꾸고 기록은 엔진 그대로)
    const std::string packDir = PaceOpt(opts, "pack", "data/packs/kbo_2026");
    auto packR = data::LoadPack(packDir);
    auto cat = Catalog::Load(packDir);
    if (!packR || !cat) {
        std::fprintf(stderr, "데이터 팩·카드 목록을 읽지 못함\n");
        return 3;
    }
    const data::LoadedPack& pack = packR.Value();
    auto rs = rules::ResolveRuleSet(pack, "KBO_2026");
    auto mp = match::LoadModelParams(pack);
    if (!rs || !mp) {
        std::fprintf(stderr, "규정·보정을 읽지 못함\n");
        return 3;
    }
    const Catalog& catalog = cat.Value();
    auto seasonR = LoadSeason(packDir, catalog);
    if (!seasonR) {
        std::fprintf(stderr, "시즌 보상표 오류: %s\n", seasonR.GetError().message.c_str());
        return 3;
    }
    const Season& season = seasonR.Value();
    const Track* xpTrack = season.FindTrack("xp1");
    const LeagueSim sim{pack, catalog, rs.Value(), mp.Value()};
    const auto& list = MiniMissions();
    std::vector<int> hit(list.size(), 0);   // 미션별 달성한 판 수
    std::vector<int> times(list.size(), 0); // 미션별 받은 번 수 합
    double sumXp = 0, sumCoins = 0, sumPacks = 0, sumGames = 0;
    for (int run = 0; run < runs; ++run) {
        const std::uint64_t seed = seed0 + static_cast<std::uint64_t>(run);
        auto clubR = StartClub(catalog, team, "자동", 0x18212B, "", seed);
        if (!clubR) {
            std::fprintf(stderr, "클럽 시작 오류: %s\n", clubR.GetError().message.c_str());
            return 3;
        }
        Club club = std::move(clubR).Value();
        club.difficulty = 2;
        RefreshOwnMissions(club, catalog, season);
        if (auto s = StartLeague(club, catalog, length, innings); !s) {
            std::fprintf(stderr, "리그 시작 오류: %s\n", s.GetError().message.c_str());
            return 3;
        }
        const auto xp0 = club.xp;
        const auto coins0 = club.coins;
        int games = 0, wins = 0, losses = 0;
        std::int64_t gameXp = 0, gameCoins = 0, missionXp = 0, missionCoins = 0, programXp = 0;
        std::map<std::string, int> missionPacks;
        std::vector<int> got(list.size(), 0);
        while (club.league.active && games < 80) {
            const auto m = NextLeagueMatch(club.league);
            if (!m) {
                break;
            }
            auto game = MakeClubGame(pack, catalog, LeagueSide(club.league, club, m->away), LeagueSide(club.league, club, m->home),
                                     LeagueStadium(club, *m), m->seed);
            if (!game) {
                std::fprintf(stderr, "경기 만들기 오류: %s\n", game.GetError().message.c_str());
                return 3;
            }
            match::StatisticalModel model(game.Value().pack, mp.Value());
            match::MatchEngine engine(game.Value().pack, LeagueRules(club.league, rs.Value(), m->postseason), model, mp.Value());
            match::EventLog log;
            auto r = engine.Play(game.Value().setup, &log);
            if (!r) {
                std::fprintf(stderr, "경기 오류: %s\n", r.GetError().message.c_str());
                return 3;
            }
            const match::BoxScore box = match::BuildBoxScore(log.events);
            const bool home = m->home == 0;
            if (forceWin) {
                match::GameSummary& g = r.Value();
                int& my = home ? g.homeRuns : g.awayRuns;
                const int other = home ? g.awayRuns : g.homeRuns;
                my = std::max(my, other + 1);
                g.tie = false;
            }
            const int mine = home ? r.Value().homeRuns : r.Value().awayRuns;
            const int theirs = home ? r.Value().awayRuns : r.Value().homeRuns;
            wins += mine > theirs ? 1 : 0;
            losses += mine < theirs ? 1 : 0;
            auto out = FinishLeagueGame(club, sim, r.Value(), false, true, &box);
            if (!out) {
                std::fprintf(stderr, "리그 경기 오류: %s\n", out.GetError().message.c_str());
                return 3;
            }
            for (const Gain& g : RecordGame(club, catalog, season, mine > theirs)) { // 화면처럼 프로그램 점수도 (점수 1점 = XP 200)
                programXp += static_cast<std::int64_t>(g.points) * kProgramXpPerPoint;
            }
            gameXp += out.Value().game.xp;
            gameCoins += out.Value().game.coins;
            for (const MiniGot& g : out.Value().missions) {
                const MiniMission& ms = list[static_cast<std::size_t>(g.mission)];
                got[static_cast<std::size_t>(g.mission)] += g.times;
                missionXp += ms.reward.xp * g.times;
                missionCoins += ms.reward.coins * g.times;
                if (!ms.reward.pack.empty()) {
                    missionPacks[ms.reward.pack] += ms.reward.packCount * g.times;
                }
            }
            ++games;
        }
        int packs = 0;
        for (const auto& [id, n] : missionPacks) {
            packs += n;
        }
        for (std::size_t i = 0; i < list.size(); ++i) {
            hit[i] += got[i] > 0 ? 1 : 0;
            times[i] += got[i];
        }
        sumXp += static_cast<double>(club.xp - xp0);
        sumCoins += static_cast<double>(club.coins - coins0);
        sumPacks += packs;
        sumGames += games;
        if (runs == 1 || run == 0) {
            const char* placeKo[] = {"", "우승", "준우승", "3위", "4위", "5위"};
            std::printf("== 시드 %llu · %s · %d경기 %d이닝 · %d경기 %d승 %d패 · 최종 %s\n", static_cast<unsigned long long>(seed), team.c_str(), length, innings,
                        games, wins, losses, club.league.place <= 5 ? placeKo[club.league.place] : (std::to_string(club.league.place) + "위").c_str());
            std::printf("기록: 안타 %d · 장타 %d · 홈런 %d · 삼진 %d · 세이브 %d · 도루 %d · 타점 %d\n", MiniCount(club, MiniStat::Hits, true),
                        MiniCount(club, MiniStat::ExtraBase, true), MiniCount(club, MiniStat::HomeRuns, true), MiniCount(club, MiniStat::Strikeouts, true),
                        MiniCount(club, MiniStat::Saves, true), MiniCount(club, MiniStat::Steals, true), MiniCount(club, MiniStat::Rbi, true));
            for (std::size_t i = 0; i < list.size(); ++i) {
                if (got[i] > 0) {
                    const GameReward& rw = list[i].reward;
                    std::printf("  달성 %-28s ×%d  →", MiniMissionName(list[i]).c_str(), got[i]);
                    if (!rw.pack.empty()) std::printf(" %s %d개", rw.pack.c_str(), rw.packCount * got[i]);
                    if (rw.xp > 0) std::printf(" XP %lld", static_cast<long long>(rw.xp * got[i]));
                    if (rw.coins > 0) std::printf(" 코인 %lld", static_cast<long long>(rw.coins * got[i]));
                    std::printf("\n");
                }
            }
            std::printf("미션 보상: XP %lld · 코인 %lld · 팩", static_cast<long long>(missionXp), static_cast<long long>(missionCoins));
            for (const auto& [id, n] : missionPacks) std::printf(" %s %d", id.c_str(), n);
            std::printf("\n경기 보상: XP %lld · 코인 %lld\n프로그램 점수 XP: %lld\n합계: XP %lld · 코인 %lld\n", static_cast<long long>(gameXp), static_cast<long long>(gameCoins),
                        static_cast<long long>(programXp), static_cast<long long>(club.xp - xp0), static_cast<long long>(club.coins - coins0));
            if (xpTrack) {
                int step = 0;
                for (const auto& st : xpTrack->steps) {
                    if (club.xp >= st.need) ++step;
                }
                const long long next = step < static_cast<int>(xpTrack->steps.size()) ? static_cast<long long>(xpTrack->steps[static_cast<std::size_t>(step)].need) : 0;
                std::printf("XP 보상 길: 지금 XP %lld (시작 %lld) → %d / %d칸, 다음 칸 %lld\n", static_cast<long long>(club.xp), static_cast<long long>(xp0),
                            step, static_cast<int>(xpTrack->steps.size()), next);
            }
        }
    }
    if (runs > 1) {
        std::printf("\n== %d판 평균: 경기 %.1f · XP %.0f · 코인 %.0f · 미션 팩 %.1f개\n", runs, sumGames / runs, sumXp / runs, sumCoins / runs, sumPacks / runs);
        for (std::size_t i = 0; i < list.size(); ++i) {
            std::printf("  %-30s 달성 %3d / %d판 (받은 번 수 평균 %.2f)\n", MiniMissionName(list[i]).c_str(), hit[i], runs, static_cast<double>(times[i]) / runs);
        }
    }
    return 0;
}

} // namespace kbu::cli
