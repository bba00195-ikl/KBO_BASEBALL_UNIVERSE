#include "kbu/cards/club_game.hpp"
#include "kbu/domain/uniform.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/rules/ruleset.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>

namespace {

using namespace kbu;
using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";

struct Env
{
    data::LoadedPack pack;
    Catalog catalog;
    rules::RuleSet rules;
    match::ModelParams params;
};

const Env& E()
{
    static const Env env = [] {
        Env e;
        auto p = data::LoadPack(kPack);
        EXPECT_TRUE(p.Ok()) << (p.Ok() ? "" : p.GetError().message);
        e.pack = std::move(p).Value();
        auto c = Catalog::Load(kPack);
        EXPECT_TRUE(c.Ok());
        e.catalog = std::move(c).Value();
        auto r = rules::ResolveRuleSet(e.pack, "KBO_2026");
        EXPECT_TRUE(r.Ok());
        e.rules = std::move(r).Value();
        auto m = match::LoadModelParams(e.pack);
        EXPECT_TRUE(m.Ok());
        e.params = m.Value();
        return e;
    }();
    return env;
}

// 모든 카드가 경기 선수로 바뀐다 (레전드 카드는 팩에 없는 선수라 카드 능력치로 만든다)
TEST(Cards_Game, EveryCardBecomesAPlayer)
{
    for (const Card& c : E().catalog.Cards()) {
        auto p = CardToPlayer(E().pack, c);
        ASSERT_TRUE(p.Ok()) << c.id << ": " << p.GetError().message;
        EXPECT_EQ(p.Value().CanPitch(), c.pitcher) << c.id;
        EXPECT_GT(p.Value().PositionSkill(p.Value().primaryPosition), 0) << c.id;
    }
}

// 카드 경기 선수에게 카드의 등번호가 붙는다 (과거 선수는 그 시즌 번호, 0 과 00 도 구분)
TEST(Cards_Game, PlayersWearCardNumbers)
{
    const auto Text = [](const char* id) {
        const Card* c = E().catalog.Find(id);
        return c != nullptr ? domain::UniformText(c->uniform) : std::string("없음");
    };
    EXPECT_EQ(Text("kbo:card:live27:p50204"), "9");    // 박지훈 LG
    EXPECT_EQ(Text("kbo:card:allstar:p75620"), "21");  // 윤석민 2011
    EXPECT_EQ(Text("kbo:card:veteran:p72133"), "33");  // 박용택 2018
    for (const Card& c : E().catalog.Cards()) {
        EXPECT_GT(c.uniform, 0) << c.id;
    }
    const Opponent a = MakeOpponent(E().catalog, "kbo:team_kia", 70.0, 1);
    const Opponent h = MakeOpponent(E().catalog, "kbo:team_lg", 70.0, 2);
    CardSide home{"kbo:team_lg", h.lineup, 0, "부산 갈매기"};
    home.shortName = "부산";
    auto g = MakeClubGame(E().pack, E().catalog, CardSide{"kbo:team_kia", a.lineup, 0}, home, "", 3);
    ASSERT_TRUE(g.Ok());
    const auto& mine = g.Value().pack.GetTeam(g.Value().setup.home.team);
    EXPECT_EQ(mine.nameKo, "부산 갈매기");
    EXPECT_EQ(mine.shortName, "부산"); // 점수판에는 약자
    const auto& pack = g.Value().pack;
    ASSERT_EQ(pack.careers.size(), pack.players.size());
    for (const auto* side : {&g.Value().setup.away, &g.Value().setup.home}) {
        for (const PlayerId id : side->roster) {
            const Card* c = E().catalog.Find(pack.GetPlayer(id).sourceId);
            ASSERT_NE(c, nullptr);
            EXPECT_EQ(pack.careers[id.value].uniformNumber, c->uniform) << c->id;
        }
    }
}

// 도전 길 상대: 단계마다 팀 점수가 목표에 가깝다 (55 → 85)
TEST(Cards_Game, OpponentHitsTargetScore)
{
    for (const char* team : {"kbo:team_kia", "kbo:team_kiwoom", "kbo:team_lotte"}) {
        for (int stage = 1; stage <= kChallengeStages; ++stage) {
            const double target = ChallengeTarget(stage);
            const Opponent o = MakeOpponent(E().catalog, team, target, 100 + stage);
            EXPECT_NEAR(o.score, target, 1.5) << team << " " << stage;
            Club c;
            c.lineup = o.lineup;
            for (const auto& id : o.lineup.order) c.owned[id] = 1;
            for (const auto& id : o.lineup.bench) c.owned[id] = 1;
            for (const auto& id : o.lineup.rotation) c.owned[id] = 1;
            for (const auto& id : o.lineup.bullpen) c.owned[id] = 1;
            const auto issues = CheckLineup(E().catalog, c);
            EXPECT_TRUE(issues.empty()) << team << " " << stage << ": " << (issues.empty() ? "" : issues.front());
        }
    }
    const Opponent a = MakeOpponent(E().catalog, "kbo:team_kt", 70.0, 9);
    const Opponent b = MakeOpponent(E().catalog, "kbo:team_kt", 70.0, 9);
    EXPECT_EQ(a.lineup.order, b.lineup.order);
}

// 카드 팀끼리 경기 한 판이 끝까지 가고, 같은 시드면 같은 경기 (결정론)
TEST(Cards_Game, CardTeamsPlayAFullGame)
{
    auto club = StartClub(E().catalog, "kbo:team_kia", "시험", 0x18212B, "kbo:stadium_gwangju", 3);
    ASSERT_TRUE(club.Ok());
    const Opponent opp = MakeOpponent(E().catalog, "kbo:team_kia", ChallengeTarget(1), 4);
    CardSide away{"kbo:team_kia", opp.lineup, 0};
    CardSide home{"kbo:team_kia", club.Value().lineup, 2};
    auto RunOnce = [&](match::EventLog& log, int innings) {
        auto game = MakeClubGame(E().pack, E().catalog, away, home, "kbo:stadium_gwangju", 77);
        EXPECT_TRUE(game.Ok()) << (game.Ok() ? "" : game.GetError().message);
        rules::RuleSet rs = E().rules;
        if (innings > 0) {
            rs.game.regulationInnings = innings;
            rs.game.maxInnings = innings + 2;
        }
        match::StatisticalModel model(game.Value().pack, E().params);
        match::MatchEngine engine(game.Value().pack, rs, model, E().params);
        auto r = engine.Play(game.Value().setup, &log);
        EXPECT_TRUE(r.Ok()) << (r.Ok() ? "" : r.GetError().message);
        const auto box = match::BuildBoxScore(log.events);
        EXPECT_TRUE(match::CheckConsistency(box, log.events).empty());
        return r.Ok() ? r.Value() : match::GameSummary{};
    };
    match::EventLog a;
    match::EventLog b;
    const auto ra = RunOnce(a, 0);
    const auto rb = RunOnce(b, 0);
    EXPECT_GE(ra.innings, 9);
    ASSERT_EQ(a.events.size(), b.events.size());
    EXPECT_EQ(ra.awayRuns, rb.awayRuns);
    EXPECT_EQ(ra.homeRuns, rb.homeRuns);
    match::EventLog q;
    const auto rq = RunOnce(q, 3); // 빠른 도전 3이닝
    EXPECT_GE(rq.innings, 3);
    EXPECT_LE(rq.innings, 5);
}

// 보상: 도전 길 첫 승리에만 팩, 자동 결과는 코인 50%, 진행이 저장된다
TEST(Cards_Game, RewardsAndProgress)
{
    Club club;
    club.coins = 0;
    const auto r1 = FinishGame(club, GameKind::Challenge, "kbo:team_lg", 1, true, false);
    EXPECT_TRUE(r1.firstClear);
    EXPECT_EQ(club.packs["normal"], 1);
    EXPECT_EQ(NextStage(club, "kbo:team_lg"), 2);
    const auto r2 = FinishGame(club, GameKind::Challenge, "kbo:team_lg", 1, true, true);
    EXPECT_FALSE(r2.firstClear);
    EXPECT_EQ(r2.coins, r1.coins / 2);
    EXPECT_EQ(club.packs["normal"], 1);
    FinishGame(club, GameKind::Quick, "", 0, false, false);
    EXPECT_EQ(club.games, 3);
    EXPECT_EQ(club.wins, 2);
    EXPECT_EQ(club.rotationSlot, 3);
}

} // namespace

// 난이도: 직접 플레이만 XP 배율, 자동 결과·관전은 그대로, 저장하고 다시 읽어도 남는다
TEST(Cards_Game, DifficultyRaisesDirectXp)
{
    EXPECT_EQ(std::string(DifficultyName(0)), "루키");
    EXPECT_EQ(std::string(DifficultyName(4)), "레전드");
    EXPECT_DOUBLE_EQ(DifficultyEase(2), 1.0); // 올스타 = 지금 판정
    EXPECT_LT(DifficultyEase(0), DifficultyEase(4));
    for (int d = 1; d < kDifficulties; ++d) {
        EXPECT_GE(DifficultyXpMult(d), DifficultyXpMult(d - 1));
    }
    auto made = StartClub(E().catalog, "kbo:team_kia", "시험", 0x18212B, "kbo:stadium_gwangju", 3);
    ASSERT_TRUE(made.Ok());
    Club club = made.Value();
    EXPECT_EQ(club.difficulty, 2);
    club.difficulty = 4;
    const auto base = RewardFor(GameKind::Quick, true, false, false, 0);
    const auto watched = FinishGame(club, GameKind::Quick, "", 0, true, false, false);
    EXPECT_EQ(watched.xp, base.xp);
    EXPECT_EQ(watched.difficultyXp, 0);
    const auto played = FinishGame(club, GameKind::Quick, "", 0, true, false, true);
    EXPECT_EQ(played.xp, static_cast<std::int64_t>(std::llround(base.xp * DifficultyXpMult(4))));
    EXPECT_EQ(played.difficultyXp, played.xp - base.xp);
    const auto autoGame = FinishGame(club, GameKind::Quick, "", 0, true, true, true);
    EXPECT_EQ(autoGame.difficultyXp, 0);

    const auto file = std::filesystem::temp_directory_path() / "kbu_club_difficulty.kbc";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    EXPECT_EQ(back.Value().difficulty, 4);
    std::filesystem::remove(file);
}
