#include "kbu/cards/club_market.hpp"
#include "kbu/cards/club_reward.hpp"
#include "kbu/cards/packs.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

using namespace kbu;
using namespace kbu::cards;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/kbo_2026";

const Catalog& Cat()
{
    static const Catalog c = [] {
        auto r = Catalog::Load(kPack);
        EXPECT_TRUE(r.Ok());
        return std::move(r).Value();
    }();
    return c;
}

const Season& S()
{
    static const Season s = [] {
        auto r = LoadSeason(kPack, Cat());
        EXPECT_TRUE(r.Ok()) << (r.Ok() ? "" : r.GetError().message);
        return std::move(r).Value();
    }();
    return s;
}

Club Fresh()
{
    auto c = StartClub(Cat(), "kbo:team_lotte", "부산 갈매기", 0x18212B, "", 11);
    EXPECT_TRUE(c.Ok());
    return std::move(c).Value();
}

// 시즌 1 보상표가 문서와 같다 (docs/31 §17, §7.1, §7.2)
TEST(Cards_Reward, SeasonMatchesTables)
{
    ASSERT_EQ(S().tracks.size(), 13u); // XP 길 1 + 시리즈 2 + 구단 10
    const Track* xp = S().FindTrack("xp1");
    ASSERT_NE(xp, nullptr);
    EXPECT_EQ(xp->maxPoints, 500000);
    ASSERT_EQ(xp->steps.size(), 40u); // 더쇼 26 1st Inning 처럼 40칸
    EXPECT_EQ(xp->steps.back().choice.size(), 2u);
    int cards = 0;
    std::int64_t coins = 0;
    for (std::size_t i = 0; i < xp->steps.size(); ++i) {
        const RewardStep& s = xp->steps[i];
        if (i > 0) {
            EXPECT_GT(s.need, xp->steps[i - 1].need); // XP 가 늘어나는 순서
        }
        const int kinds = (s.prize.card.empty() ? 0 : 1) + (s.prize.pack.empty() ? 0 : 1) + (s.prize.coins > 0 ? 1 : 0) + (s.choice.empty() ? 0 : 1);
        EXPECT_EQ(kinds, 1) << s.need; // 빈칸 없이 한 칸에 보상 하나
        if (!s.prize.pack.empty()) {
            EXPECT_NE(FindPack(s.prize.pack), nullptr) << s.prize.pack;
            EXPECT_NE(s.prize.pack, "chase1"); // Chase 팩은 길에서 뺐다
        }
        cards += s.prize.card.empty() ? 0 : 1;
        coins += s.prize.coins;
    }
    EXPECT_EQ(cards, 6);      // 원년 3 + 새 유니폼 3, 보스는 따로
    EXPECT_EQ(coins, 7750);   // 더쇼 스텁 합과 같다
    EXPECT_EQ(xp->steps[4].need, 22500);
    EXPECT_EQ(Cat().Find(xp->steps[4].prize.card)->nameKo, "박민");
    EXPECT_EQ(xp->steps[24].need, 200000);
    EXPECT_EQ(Cat().Find(xp->steps[24].prize.card)->nameKo, "비벤스");
    for (const char* id : {"prog:original82", "prog:newuniform27"}) {
        const Track* t = S().FindTrack(id);
        ASSERT_NE(t, nullptr);
        int full = 0;
        for (const Mission& m : t->missions) {
            full += m.points * m.times;
        }
        EXPECT_EQ(full, 100) << id; // 미션을 다 하면 딱 100점
        EXPECT_EQ(t->steps.size(), 6u);
    }
    for (const Track& t : S().tracks) {
        if (t.kind == "team") {
            EXPECT_FALSE(t.steps[3].prize.card.empty()) << t.id; // 타자 주장
            EXPECT_FALSE(t.steps[5].prize.card.empty()) << t.id; // 투수 주장
        }
    }
    ASSERT_EQ(S().collections.size(), 15u); // 구단 10 + 드림·나눔·전체 + 원년 + 새 유니폼
    const Collection* lotte = S().FindCollection("live:kbo:team_lotte");
    ASSERT_NE(lotte, nullptr);
    EXPECT_GT(lotte->cards.size(), 40u);
    ASSERT_EQ(lotte->tiers.size(), 6u); // 10·20·30·40·50장 코인 + 전부
    EXPECT_EQ(lotte->tiers[0].need, 10);
    EXPECT_EQ(lotte->tiers[0].coins, 100);
    EXPECT_EQ(lotte->tiers[4].coins, 500);
    EXPECT_EQ(Cat().Find(lotte->tiers.back().card)->nameKo, "전준호");
    EXPECT_EQ(Cat().Find(S().FindCollection("live:all")->tiers[0].card)->nameKo, "이승엽");
    EXPECT_EQ(S().FindCollection("original82")->tiers.size(), 3u);
    EXPECT_EQ(CollectionNeed(S(), *S().FindCollection("newuniform27")), 25);
}

// XP 길: XP 가 차면 받고, 두 번 못 받고, 보스는 둘 중 하나만
TEST(Cards_Reward, XpPathClaims)
{
    Club club = Fresh();
    const Track& xp = *S().FindTrack("xp1");
    EXPECT_FALSE(StepReady(club, xp, 0));
    EXPECT_FALSE(ClaimStep(club, xp, 0).Ok());
    club.xp = 3000;
    const int normal = club.packs["normal"];
    ASSERT_TRUE(ClaimStep(club, xp, 0).Ok()); // 3,000 일반 팩
    EXPECT_EQ(club.packs["normal"], normal + 1);
    EXPECT_FALSE(ClaimStep(club, xp, 0).Ok());
    EXPECT_FALSE(StepReady(club, xp, 4));
    club.xp = 22500;
    auto got = ClaimStep(club, xp, 4);
    ASSERT_TRUE(got.Ok());
    EXPECT_EQ(Cat().Find(got.Value())->nameKo, "박민");
    EXPECT_EQ(club.owned[got.Value()], 1);
    const std::int64_t coins = club.coins;
    ASSERT_TRUE(ClaimStep(club, xp, 3).Ok()); // 17,500 코인 500
    EXPECT_EQ(club.coins, coins + 500);
    club.xp = 500000;
    const int last = static_cast<int>(xp.steps.size()) - 1;
    EXPECT_FALSE(ClaimStep(club, xp, last, "kbo:card:live27:p62404").Ok()); // 보스가 아닌 카드
    auto boss = ClaimStep(club, xp, last, xp.steps[static_cast<std::size_t>(last)].choice[1]);
    ASSERT_TRUE(boss.Ok());
    EXPECT_EQ(Cat().Find(boss.Value())->nameKo, "벡");
    EXPECT_FALSE(StepReady(club, xp, last));
    EXPECT_FALSE(StepClaimed(club, xp, last + 1));
}

// 시리즈 프로그램: 이기면 점수, 시리즈 카드를 선발에 넣으면 더, 모으기 미션은 카드를 얻으면
TEST(Cards_Reward, SeriesProgramPoints)
{
    Club club = Fresh();
    const Track& prog = *S().FindTrack("prog:newuniform27");
    RecordGame(club, Cat(), S(), false);
    EXPECT_EQ(TrackPoints(club, prog), 0);
    for (int i = 0; i < 7; ++i) {
        RecordGame(club, Cat(), S(), true);
    }
    EXPECT_EQ(TrackPoints(club, prog), 20); // 아무 경기 이기기는 5번까지 4점
    ASSERT_TRUE(StepReady(club, prog, 0));
    auto first = ClaimStep(club, prog, 0);
    ASSERT_TRUE(first.Ok());
    EXPECT_EQ(Cat().Find(first.Value())->nameKo, "함덕주");

    // 함덕주를 타순 첫 자리에 넣고 이기면 5점 더
    club.lineup.order[0] = first.Value();
    RecordGame(club, Cat(), S(), true);
    EXPECT_EQ(TrackPoints(club, prog), 25);

    // 새 유니폼 카드 4장을 가지면 15점
    int added = 0;
    for (const Card& c : Cat().Cards()) {
        if (c.series == "newuniform27" && added < 3 && club.owned[c.id] == 0) {
            club.owned[c.id] = 1;
            ++added;
        }
    }
    RefreshOwnMissions(club, Cat(), S());
    EXPECT_EQ(TrackPoints(club, prog), 40);
    RefreshOwnMissions(club, Cat(), S()); // 다시 세도 두 번 주지 않는다
    EXPECT_EQ(TrackPoints(club, prog), 40);
}

// 구단 프로그램: 이기면 그 구단 카드를 넣은 장수의 절반. 60점 타자 주장
TEST(Cards_Reward, TeamProgramCaptain)
{
    Club club = Fresh();
    const Track& lotte = *S().FindTrack("team:kbo:team_lotte");
    const Track& kia = *S().FindTrack("team:kbo:team_kia");
    RecordGame(club, Cat(), S(), true);
    const auto pts = TrackPoints(club, lotte);
    EXPECT_GE(pts, 4); // 롯데 카드 8~10장 → 이기면 4~5점
    EXPECT_LE(pts, 5);
    EXPECT_EQ(TrackPoints(club, kia), 0); // 롯데 카드만 넣었으니 KIA 는 그대로
    while (TrackPoints(club, lotte) < 60) {
        RecordGame(club, Cat(), S(), true);
    }
    const auto coins = club.coins;
    ASSERT_TRUE(ClaimStep(club, lotte, 0).Ok());
    EXPECT_EQ(club.coins, coins + 500);
    auto cap = ClaimStep(club, lotte, 3);
    ASSERT_TRUE(cap.Ok());
    EXPECT_EQ(Cat().Find(cap.Value())->series, "captain");
    EXPECT_EQ(Cat().Find(cap.Value())->nameKo, "조성환");
}

// 컬렉션: 구단 카드를 다 가지면 레전드, 구단 다섯을 채우면 드림, 둘을 채우면 전체
TEST(Cards_Reward, CollectionsChain)
{
    Club club = Fresh();
    const Collection& lotte = *S().FindCollection("live:kbo:team_lotte");
    const Collection& dream = *S().FindCollection("live:dream");
    const Collection& all = *S().FindCollection("live:all");
    EXPECT_LT(CollectionHave(club, S(), lotte), CollectionNeed(S(), lotte));
    const int last = static_cast<int>(lotte.tiers.size()) - 1;
    EXPECT_FALSE(ClaimTier(club, S(), lotte, last).Ok());
    club.lineup = {}; // 편성에 든 카드도 모두 등록할 수 있게
    for (const std::string& id : lotte.cards) {
        club.owned[id] = 1;
    }
    EXPECT_FALSE(TierReady(club, S(), lotte, last)); // 가지기만 해서는 완성이 아니다
    EXPECT_EQ(RegisterAll(club, lotte), CollectionNeed(S(), lotte));
    ASSERT_TRUE(TierReady(club, S(), lotte, last));
    auto got = ClaimTier(club, S(), lotte, last);
    ASSERT_TRUE(got.Ok());
    EXPECT_EQ(Cat().Find(got.Value())->nameKo, "전준호");
    EXPECT_FALSE(ClaimTier(club, S(), lotte, last).Ok());
    EXPECT_EQ(club.progress.count("got:col:live:kbo:team_lotte:0"), 1u); // 예전 저장과 같은 자리에 적는다
    EXPECT_EQ(CollectionHave(club, S(), dream), 1);
    for (const Collection& c : S().collections) {
        for (const std::string& id : c.cards) {
            if (c.tab == "live") {
                club.owned[id] = 1;
            }
        }
        (void)RegisterAll(club, c);
    }
    EXPECT_EQ(CollectionHave(club, S(), dream), 5);
    EXPECT_EQ(CollectionHave(club, S(), all), 2);
    auto top = ClaimTier(club, S(), all, 0);
    ASSERT_TRUE(top.Ok());
    EXPECT_EQ(Cat().Find(top.Value())->ovr, 99);
    EXPECT_GE(ReadyCount(club, S()), 11); // 구단 9 + 드림 + 나눔 (롯데·전체는 받음)
}

// 구단 컬렉션 중간 보상: 10장마다 코인, 한 번씩만
TEST(Cards_Reward, TeamCollectionCoins)
{
    Club club = Fresh();
    club.lineup = {};
    const Collection& lotte = *S().FindCollection("live:kbo:team_lotte");
    for (const std::string& id : lotte.cards) {
        club.owned.erase(id);
    }
    for (int i = 0; i < 9; ++i) {
        club.owned[lotte.cards[static_cast<std::size_t>(i)]] = 3; // 같은 카드 여러 장은 한 장
    }
    EXPECT_EQ(RegisterAll(club, lotte), 9);
    EXPECT_FALSE(ClaimTier(club, S(), lotte, 0).Ok());
    club.owned[lotte.cards[9]] = 1;
    EXPECT_EQ(RegisterAll(club, lotte), 1);
    const auto coins = club.coins;
    auto got = ClaimTier(club, S(), lotte, 0);
    ASSERT_TRUE(got.Ok());
    EXPECT_TRUE(got.Value().empty());
    EXPECT_EQ(club.coins, coins + 100);
    EXPECT_FALSE(ClaimTier(club, S(), lotte, 0).Ok());
    EXPECT_FALSE(ClaimTier(club, S(), lotte, 1).Ok()); // 20장은 아직
    EXPECT_EQ(club.coins, coins + 100);

    // 코인 칸이 없던 때 레전드 카드를 받은 저장: 또 받지 않는다
    for (const std::string& id : lotte.cards) {
        club.owned[id] = 1;
    }
    (void)RegisterAll(club, lotte);
    club.progress["got:col:live:kbo:team_lotte:0"] = 1;
    EXPECT_TRUE(TierClaimed(club, lotte, static_cast<int>(lotte.tiers.size()) - 1));
    EXPECT_TRUE(TierReady(club, S(), lotte, 1));
}

// 등록한 카드는 보관함에서 사라지고 팔 수 없다. 편성의 마지막 한 장은 등록하지 못한다
TEST(Cards_Reward, RegisterTakesCard)
{
    Club club = Fresh();
    const Collection& lotte = *S().FindCollection("live:kbo:team_lotte");
    const std::string used = club.lineup.order[0];
    EXPECT_EQ(club.owned[used], 1);
    EXPECT_FALSE(RegisterCard(club, lotte, used).Ok());
    club.owned[used] = 2;
    ASSERT_TRUE(RegisterCard(club, lotte, used).Ok());
    EXPECT_EQ(club.owned[used], 1);
    EXPECT_TRUE(Registered(club, used));
    EXPECT_EQ(CollectionHave(club, S(), lotte), 1);
    club.owned[used] = 2;
    EXPECT_FALSE(RegisterCard(club, lotte, used).Ok()); // 두 번은 안 된다

    std::string free;
    for (const std::string& id : lotte.cards) {
        if (club.owned.count(id) == 0) {
            free = id;
            break;
        }
    }
    EXPECT_FALSE(RegisterCard(club, lotte, free).Ok()); // 없는 카드
    club.owned[free] = 1;
    ASSERT_TRUE(RegisterCard(club, lotte, free).Ok());
    EXPECT_EQ(club.owned.count(free), 0u);
    EXPECT_FALSE(SellNow(Cat(), club, free).Ok());
    EXPECT_FALSE(QuickSell(Cat(), club, free, 1).Ok());
}

// 보상으로 받은 카드는 No Sell. 같은 카드를 팩·시장에서 또 얻으면 그 장만 팔 수 있다
TEST(Cards_Reward, RewardCardsAreNoSell)
{
    for (const Track& t : S().tracks) {
        for (const RewardStep& s : t.steps) {
            if (!s.prize.card.empty()) {
                EXPECT_FALSE(Cat().Find(s.prize.card)->sellable) << s.prize.card;
            }
            for (const std::string& id : s.choice) {
                EXPECT_FALSE(Cat().Find(id)->sellable) << id;
            }
        }
    }
    Club club = Fresh();
    const std::string boss = "kbo:card:live27:p68220"; // 쇼다운 보스 곽빈: 팩에서도 나온다
    club.owned.erase(boss);
    GrantCard(club, boss);
    EXPECT_EQ(SellableCount(club, boss), 0);
    EXPECT_FALSE(SellNow(Cat(), club, boss).Ok());
    EXPECT_FALSE(PlaceOrder(Cat(), club, boss, false, RangeOf(Cat().Find(boss)->tier).high).Ok());
    EXPECT_FALSE(QuickSell(Cat(), club, boss, 1).Ok());
    for (const ExchangeOffer& o : ExchangeOffers(S())) {
        if (!o.card.empty()) {
            EXPECT_FALSE(Exchange(Cat(), club, o, {{boss, 1}}).Ok());
        }
    }
    club.owned[boss] = 2; // 시장에서 한 장 더
    EXPECT_EQ(SellableCount(club, boss), 1);
    EXPECT_TRUE(SellNow(Cat(), club, boss).Ok());
    EXPECT_FALSE(SellNow(Cat(), club, boss).Ok());
    // 등록에는 쓸 수 있고, No Sell 카드가 먼저 나간다
    club.owned[boss] = 2;
    ASSERT_TRUE(RegisterCard(club, *S().FindCollection("live:kbo:team_doosan"), boss).Ok());
    EXPECT_EQ(SellableCount(club, boss), 1);
}

// 받은 보상과 점수가 저장·불러오기 뒤에도 남는다
TEST(Cards_Reward, ProgressIsSaved)
{
    Club club = Fresh();
    for (int i = 0; i < 3; ++i) {
        RecordGame(club, Cat(), S(), true);
    }
    club.xp = 20000;
    ASSERT_TRUE(ClaimStep(club, *S().FindTrack("xp1"), 0).Ok());
    const auto file = std::filesystem::temp_directory_path() / "kbu_reward_test.kbc";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    ASSERT_TRUE(back.Ok());
    EXPECT_EQ(back.Value().progress, club.progress);
    EXPECT_TRUE(StepClaimed(back.Value(), *S().FindTrack("xp1"), 0));
    std::filesystem::remove(file);
}

// 8칸 XP 길 때 저장한 "받음"은 같은 보상 칸으로 옮겨 온다 (박민 0번 → 2만 2천 5백, 보스 7번 → 50만)
TEST(Cards_Reward, OldXpPathSaveMoves)
{
    Club club = Fresh();
    club.progress["got:xp1:0"] = 1;
    club.progress["got:xp1:7"] = 1;
    const auto file = std::filesystem::temp_directory_path() / "kbu_reward_old_test.kbc";
    ASSERT_TRUE(SaveClub(file, club).Ok());
    auto back = LoadClub(file);
    std::filesystem::remove(file);
    ASSERT_TRUE(back.Ok());
    const Track& xp = *S().FindTrack("xp1");
    EXPECT_FALSE(StepClaimed(back.Value(), xp, 0)); // 새 0번(3,000 일반 팩)은 아직
    EXPECT_TRUE(StepClaimed(back.Value(), xp, 4));  // 박민
    EXPECT_TRUE(StepClaimed(back.Value(), xp, static_cast<int>(xp.steps.size()) - 1));
}

} // namespace
