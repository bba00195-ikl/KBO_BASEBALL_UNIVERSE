#include "kbu/cards/club_showdown.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/play_model.hpp"
#include "kbu/rules/ruleset.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <set>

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
        EXPECT_TRUE(p.Ok());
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

const ShowdownDef& Starter()
{
    const ShowdownDef* d = FindShowdown("starter");
    EXPECT_NE(d, nullptr);
    return *d;
}

Club NewClub(std::uint64_t seed = 11)
{
    auto club = StartClub(E().catalog, "kbo:team_lg", "시험 클럽", 0x18212B, "kbo:stadium_jamsil", seed);
    EXPECT_TRUE(club.Ok());
    return std::move(club).Value();
}

// 관문 경기 한 판 (자동). 내가 홈, 상대는 치지 않는다
match::GameSummary PlayStage(const Club& club, int stage, std::uint64_t seed, match::EventLog* log)
{
    const ShowdownDef& def = Starter();
    const ShowdownStage& st = def.stages[static_cast<std::size_t>(stage)];
    const Opponent opp = ShowdownOpponent(E().catalog, def, stage);
    CardSide away{"kbo:team_doosan", opp.lineup, 0};
    CardSide home{club.startTeam, ShowdownLineup(E().catalog, club), 0};
    home.boost = club.showdown.perks;
    auto game = MakeClubGame(E().pack, E().catalog, away, home, "kbo:stadium_jamsil", seed);
    EXPECT_TRUE(game.Ok()) << (game.Ok() ? "" : game.GetError().message);
    rules::RuleSet rs = E().rules;
    rs.game.homeBatsOnly = true;
    rs.game.outsLimit = st.outs;
    rs.game.runTarget = ShowdownNeed(club, def);
    rs.game.regulationInnings = std::min(9, (st.outs + 2) / 3);
    rs.game.maxInnings = (st.outs + 2) / 3;
    rs.game.extraInningRunner = false;
    match::StatisticalModel model(game.Value().pack, E().params);
    match::MatchEngine engine(game.Value().pack, rs, model, E().params);
    auto r = engine.Play(game.Value().setup, log);
    EXPECT_TRUE(r.Ok()) << (r.Ok() ? "" : r.GetError().message);
    return r.Ok() ? r.Value() : match::GameSummary{};
}

} // namespace

// 상대: 수비 9자리와 투수가 모두 라이브 에픽 이상이고, 그 관문 보스가 선발
TEST(Cards_Showdown, OpponentIsLiveEpic)
{
    const ShowdownDef& def = Starter();
    for (int s = 0; s < static_cast<int>(def.stages.size()); ++s) {
        const Opponent o = ShowdownOpponent(E().catalog, def, s);
        EXPECT_TRUE(o.full) << s;
        std::set<std::string> spots;
        for (std::size_t i = 0; i < 9; ++i) {
            const Card* c = E().catalog.Find(o.lineup.order[i]);
            ASSERT_NE(c, nullptr);
            EXPECT_TRUE(ShowdownOppCard(*c)) << c->id;
            EXPECT_TRUE(c->CanPlay(o.lineup.spot[i])) << c->id << " " << o.lineup.spot[i];
            spots.insert(o.lineup.spot[i]);
        }
        EXPECT_EQ(spots.size(), 9u);
        EXPECT_EQ(o.lineup.rotation[0], def.stages[static_cast<std::size_t>(s)].boss);
        for (const auto& id : o.lineup.rotation) {
            if (!id.empty()) {
                EXPECT_TRUE(ShowdownOppCard(*E().catalog.Find(id))) << id;
            }
        }
        for (const auto& id : o.lineup.bullpen) {
            if (!id.empty()) {
                EXPECT_TRUE(ShowdownOppCard(*E().catalog.Find(id))) << id;
            }
        }
    }
}

// 새 판: 자리마다 베이스 기본 선수, 드래프트 5번. 후보는 5장, 같은 판이면 같고, 상대 야수·내 타선과 겹치지 않는다
TEST(Cards_Showdown, StartAndDraft)
{
    Club club = NewClub();
    StartShowdown(E().catalog, club, Starter());
    const ShowdownRun& run = club.showdown;
    ASSERT_TRUE(run.active);
    EXPECT_EQ(run.picks, 5);
    for (std::size_t k = 0; k < 9; ++k) {
        const Card* c = E().catalog.Find(run.spot[k]);
        ASSERT_NE(c, nullptr) << k;
        EXPECT_EQ(c->tier, Tier::Base) << c->id;
        EXPECT_TRUE(c->CanPlay(kFieldSpots[k])) << c->id;
    }
    const Opponent opp = ShowdownOpponent(E().catalog, Starter(), 0);
    std::set<std::string> oppIds(opp.lineup.order.begin(), opp.lineup.order.end());
    for (int round = 0; round < 5; ++round) {
        const auto a = ShowdownChoices(E().catalog, club);
        const auto b = ShowdownChoices(E().catalog, club);
        ASSERT_EQ(a.size(), 5u);
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].card, b[i].card);
            EXPECT_FALSE(club.showdown.drafted[static_cast<std::size_t>(a[i].spot)]);
            EXPECT_TRUE(a[i].card->CanPlay(kFieldSpots[static_cast<std::size_t>(a[i].spot)]));
            EXPECT_FALSE(oppIds.contains(a[i].card->id));
            EXPECT_NE(a[i].card->tier, Tier::Base);
        }
        ASSERT_TRUE(ShowdownDraft(E().catalog, club, round % 5));
    }
    EXPECT_EQ(club.showdown.picks, 0);
    EXPECT_TRUE(ShowdownChoices(E().catalog, club).empty());
    int drafted = 0;
    for (bool d : club.showdown.drafted) {
        drafted += d ? 1 : 0;
    }
    EXPECT_EQ(drafted, 5);
    EXPECT_GT(ShowdownScore(E().catalog, club), 0.0);
}

// 저장했다 읽어도 판이 그대로
TEST(Cards_Showdown, SaveAndLoad)
{
    Club club = NewClub();
    StartShowdown(E().catalog, club, Starter());
    ShowdownDraft(E().catalog, club, 2);
    club.showdown.perks.emplace_back("POW", 5);
    club.showdown.bonus = 3;
    club.showdown.choosing = true;
    const auto file = std::filesystem::temp_directory_path() / "kbu_showdown_test.kbc";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    const ShowdownRun& a = club.showdown;
    const ShowdownRun& b = back.Value().showdown;
    EXPECT_TRUE(b.active);
    EXPECT_EQ(a.seed, b.seed);
    EXPECT_EQ(a.spot, b.spot);
    EXPECT_EQ(a.drafted, b.drafted);
    EXPECT_EQ(a.picks, b.picks);
    EXPECT_EQ(a.draws, b.draws);
    EXPECT_EQ(a.perks, b.perks);
    EXPECT_EQ(a.bonus, b.bonus);
    EXPECT_TRUE(b.choosing);
    EXPECT_EQ(back.Value().showdowns, 1);
    std::filesystem::remove(file);
}

// 관문 이기면 보상 고르기 → 다음 관문, 지면 바로 다음 관문. 보스 첫 승리에 보스 카드, 판이 끝난다
TEST(Cards_Showdown, StagesAndBoss)
{
    Club club = NewClub();
    StartShowdown(E().catalog, club, Starter());
    const ShowdownDef& def = Starter();
    auto r0 = FinishShowdownGame(club, def, 1, false);
    EXPECT_TRUE(r0.won);
    EXPECT_TRUE(club.showdown.choosing);
    const auto offers = ShowdownOffers(club);
    ASSERT_EQ(offers.size(), 3u);
    EXPECT_EQ(offers[2].kind, ShowdownPrize::Bonus);
    ShowdownTake(club, 2); // 보너스 +1
    EXPECT_EQ(club.showdown.bonus, 1);
    EXPECT_EQ(club.showdown.stage, 1);
    auto r1 = FinishShowdownGame(club, def, 0, false); // 2관문 짐
    EXPECT_FALSE(r1.won);
    EXPECT_FALSE(club.showdown.choosing);
    EXPECT_EQ(club.showdown.stage, 2);
    FinishShowdownGame(club, def, 3, false);
    ShowdownTake(club, 1); // 혜택
    EXPECT_FALSE(club.showdown.perks.empty());
    FinishShowdownGame(club, def, 3, false);
    ShowdownTake(club, 0); // 드래프트 1번 (처음 5번은 안 뽑은 채)
    EXPECT_EQ(club.showdown.picks, 6);
    EXPECT_EQ(club.showdown.stage, 4);
    EXPECT_EQ(ShowdownNeed(club, def), 2); // 보스 3점 - 보너스 1
    const std::string boss = def.stages.back().boss;
    const int had = club.owned[boss];
    auto fin = FinishShowdownGame(club, def, 2, true);
    EXPECT_TRUE(fin.won);
    EXPECT_TRUE(fin.final);
    EXPECT_TRUE(fin.firstClear);
    EXPECT_TRUE(fin.runOver);
    EXPECT_EQ(fin.clearCard, boss);
    EXPECT_EQ(club.owned[boss], had + 1);
    EXPECT_FALSE(club.showdown.active);
    EXPECT_EQ(ShowdownClears(club, def), 1);
    // 두 번째 승리는 카드 없이 반복 보상
    StartShowdown(E().catalog, club, def);
    club.showdown.stage = 4;
    auto again = FinishShowdownGame(club, def, 3, false);
    EXPECT_FALSE(again.firstClear);
    EXPECT_TRUE(again.clearCard.empty());
    EXPECT_EQ(club.owned[boss], had + 1);
}

// 엔진: 상대는 치지 않고, 아웃 한도 안에서 끝나며, 목표 점수에 닿으면 바로 끝난다. 같은 시드면 같은 경기
TEST(Cards_Showdown, EngineHomeBatsOnly)
{
    Club club = NewClub();
    StartShowdown(E().catalog, club, Starter());
    for (int s = 0; s < 5; ++s) {
        ShowdownDraft(E().catalog, club, 0);
    }
    const ShowdownDef& def = Starter();
    for (int stage : {0, 2, 4}) {
        club.showdown.stage = stage;
        const int outs = def.stages[static_cast<std::size_t>(stage)].outs;
        const int need = ShowdownNeed(club, def);
        int wins = 0;
        const int kGames = 60;
        for (int g = 0; g < kGames; ++g) {
            match::EventLog log;
            const auto sum = PlayStage(club, stage, 500 + static_cast<std::uint64_t>(g), &log);
            EXPECT_EQ(sum.awayRuns, 0);
            EXPECT_LE(sum.innings, (outs + 2) / 3);
            EXPECT_LE(sum.homeRuns, need + 3); // 끝내기 타석의 득점까지만
            int totalOuts = 0;
            bool awayBatted = false;
            for (const auto& e : log.events) {
                if (e.type == match::EventType::Out) {
                    ++totalOuts;
                }
                if (e.type == match::EventType::PitchThrown && e.snap.half == match::Half::Top) {
                    awayBatted = true;
                }
            }
            EXPECT_FALSE(awayBatted);
            EXPECT_LE(totalOuts, outs);
            if (sum.homeRuns < need) {
                EXPECT_EQ(totalOuts, outs) << "목표를 못 냈으면 아웃을 다 쓴다";
            }
            wins += sum.homeRuns >= need ? 1 : 0;
        }
        std::printf("[쇼다운] %d관문 %d아웃 %d점: 자동 %d/%d 승\n", stage + 1, outs, need, wins, kGames);
    }
    match::EventLog a;
    match::EventLog b;
    PlayStage(club, 4, 9, &a);
    PlayStage(club, 4, 9, &b);
    EXPECT_EQ(a.events.size(), b.events.size());
}

