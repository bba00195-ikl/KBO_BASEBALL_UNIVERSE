// 외국인 시장 (docs/30): 후보 목록에서 직접 계약, 다음 날 결정, 사용자 구단 자동 처리 끄기, 아시아쿼터 교체 연 1회
#include "kbu/persist/save.hpp"
#include "kbu/universe/roster.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <utility>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;

const std::filesystem::path kSrc = std::filesystem::path(KBU_SOURCE_DIR);
const std::filesystem::path kTestPack = kSrc / "data/packs/test_league";

std::filesystem::path TempFile(const char* name)
{
    const auto dir = std::filesystem::temp_directory_path() / "kbu_foreign_market_test";
    std::filesystem::create_directories(dir);
    std::filesystem::remove(dir / name); // 지난 실행의 저장 파일이 남아 있으면 지운다
    return dir / name;
}

struct Counts
{
    int regular = 0;
    int asia = 0;
};

Counts ForeignOf(const Universe& u, TeamId t)
{
    Counts c;
    for (PlayerId id : u.OrgPlayers(t)) {
        if (u.State().people[id.value].status != PlayerStatus::Active) {
            continue;
        }
        c.regular += u.Pack().players[id.value].origin == domain::Origin::Foreign ? 1 : 0;
        c.asia += u.Pack().players[id.value].origin == domain::Origin::AsiaQuota ? 1 : 0;
    }
    return c;
}

PlayerId FirstForeign(const Universe& u, TeamId t, domain::Origin o)
{
    for (PlayerId id : u.OrgPlayers(t)) {
        if (u.State().people[id.value].status == PlayerStatus::Active && u.Pack().players[id.value].origin == o) {
            return id;
        }
    }
    return {};
}

// 실제 KBO 팩: 후보가 무소속 외국인으로 들어 있고, 요구 연봉이 상한 안이다
TEST(ForeignMarket_Pack, RealCandidatesAreFreeAgents)
{
    auto r = Universe::Create(kSrc / "data/packs/kbo_2026", 3, 2027);
    ASSERT_TRUE(r.Ok()) << r.GetError().message;
    const Universe& u = *r.Value();
    const auto am = u.ForeignCandidates(false);
    const auto as = u.ForeignCandidates(true);
    EXPECT_GE(am.size(), 400u);
    EXPECT_GE(as.size(), 250u);
    const auto& E = u.TopRules().economy;
    for (const auto* v : {&am, &as}) {
        for (PlayerId id : *v) {
            const Person& p = u.State().people[id.value];
            EXPECT_FALSE(p.org.IsValid());
            const int ask = u.ForeignAsk(id);
            const bool asia = v == &as;
            EXPECT_GE(ask, asia ? 5 : 10);
            EXPECT_LE(ask, asia ? E.asiaMaxUsd : E.foreignNewMaxUsd);
            const int age = u.Age(id, 2027);
            EXPECT_GE(age, 24) << u.Pack().players[id.value].nameKo;
            EXPECT_LE(age, 34) << u.Pack().players[id.value].nameKo;
        }
    }
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// 사용자 구단이 계약을 직접 맡으면: 12/10 재계약은 결정 요청, 빈자리는 채우지 않음. AI 구단은 시즌 전에 다 채운다.
TEST(ForeignMarket_User, NoAutomationForUserTeam)
{
    auto a = Universe::Create(kTestPack, 41, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams().front();
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"contract", "user"}).Ok());
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 12, 11)).Ok());
    int asked = 0;
    for (const PendingDecision& d : u.State().decisions) {
        if (d.kind == "foreign_resign") {
            EXPECT_EQ(d.team, team);
            EXPECT_EQ(d.deadline, Date::FromYmd(2026, 12, 20));
            ++asked;
        }
    }
    // 12/10 이후 후보 목록은 목표 인원 이상 (가상 후보로 채움)
    EXPECT_GE(u.ForeignCandidates(false).size(), 200u);
    EXPECT_GE(u.ForeignCandidates(true).size(), 80u);
    // 재계약 결정: 하나는 거절, 하나는 협상, 나머지는 12/20 기한에 지금 규칙대로
    std::vector<PlayerId> waiting;
    for (const PendingDecision& d : u.State().decisions) {
        if (d.kind == "foreign_resign" && d.answer < 0) {
            waiting.push_back(d.player);
        }
    }
    if (!waiting.empty()) {
        auto r = u.UserCommandRun(team, "foreign-resign", {u.Pack().players[waiting[0].value].sourceId, "no"});
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        EXPECT_NE(u.State().people[waiting[0].value].org, team);
    }
    if (waiting.size() >= 2) {
        const PlayerId id = waiting[1];
        const std::string key = u.Pack().players[id.value].sourceId;
        const int ask = u.ForeignResignAsk(id);
        const int floor = u.ForeignResignFloor(id);
        ASSERT_LE(floor, ask);
        EXPECT_FALSE(u.UserCommandRun(team, "foreign-resign", {key, std::to_string(ask + 1)}).Ok()); // 요구액보다 많으면 수락으로
        if (floor > 1) { // 최저선 아래: 결렬, 결정은 그대로 남는다
            auto low = u.UserCommandRun(team, "foreign-resign", {key, std::to_string(floor - 1)});
            ASSERT_TRUE(low.Ok()) << low.GetError().message;
            EXPECT_NE(low.Value().find("결렬"), std::string::npos);
            EXPECT_FALSE(u.State().people[id.value].econ.contract.Active(2027));
        }
        auto ok = u.UserCommandRun(team, "foreign-resign", {key, std::to_string(floor)});
        ASSERT_TRUE(ok.Ok()) << ok.GetError().message;
        EXPECT_EQ(u.State().people[id.value].econ.contract.usdSalary, floor);
        EXPECT_TRUE(u.State().people[id.value].econ.contract.Active(2027));
    }
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2027, 3, 1)).Ok());
    for (const PendingDecision& d : u.State().decisions) {
        if (d.kind == "foreign_resign") {
            EXPECT_GE(d.answer, 0);
        }
    }
    // 사용자 구단: 자동 외국인 영입이 없다
    for (const Transaction& t : u.State().txns) {
        if (t.team == team && t.type == TxnType::Sign && u.Pack().players[t.player.value].origin != domain::Origin::Domestic) {
            ADD_FAILURE() << "사용자 구단 자동 외국인 영입: " << t.note;
        }
    }
    const auto& R = u.TopRules().roster;
    int filledTeams = 0;
    for (TeamId t : u.Pack().TopTeams()) {
        if (t == team) {
            continue;
        }
        const Counts c = ForeignOf(u, t);
        // 소속 정원이 꽉 찬 구단은 외국인을 더 들일 수 없다 (테스트 리그에는 그런 구단이 있다)
        const bool full = ContractedCount(u.State(), t, true) + 1 > R.contractedMax;
        EXPECT_LE(c.regular, R.foreignMax);
        EXPECT_LE(c.asia, R.asiaQuotaMax);
        if (!full) {
            EXPECT_EQ(c.regular, R.foreignMax) << u.Pack().teams[t.value].shortName;
            EXPECT_EQ(c.asia, R.asiaQuotaMax) << u.Pack().teams[t.value].shortName;
        }
        filledTeams += c.regular == R.foreignMax ? 1 : 0;
    }
    EXPECT_GT(filledTeams, 0);
    if (asked > 0) {
        const Counts c = ForeignOf(u, team);
        EXPECT_LT(c.regular + c.asia, R.foreignMax + R.asiaQuotaMax); // 하나는 포기했으니 빈자리가 남는다
    }
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// 직접 계약: 요구 연봉 미만·상한 초과·자리 없음은 거절, 제시는 다음 날 결정, 저장·불러오기에 남는다
TEST(ForeignMarket_User, OfferResolvesNextDay)
{
    auto a = Universe::Create(kTestPack, 43, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams().front();
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"contract", "user"}).Ok());
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 12, 12)).Ok());
    const auto pool = u.ForeignCandidates(false);
    ASSERT_FALSE(pool.empty());
    // 자리가 다 찼으면 거절된다: 한 명 내보내고 시작
    const PlayerId out = FirstForeign(u, team, domain::Origin::Foreign);
    if (out.IsValid()) {
        ASSERT_TRUE(u.UserCommandRun(team, "release", {u.Pack().players[out.value].sourceId}).Ok());
    }
    // 내보낸 선수와 같은 역할(투수/야수)의 후보
    PlayerId want;
    for (PlayerId id : u.ForeignCandidates(false)) {
        if (!out.IsValid() || u.Pack().players[id.value].role == u.Pack().players[out.value].role) {
            want = id;
            break;
        }
    }
    ASSERT_TRUE(want.IsValid());
    const std::string key = u.Pack().players[want.value].sourceId;
    const int ask = u.ForeignAsk(want);
    EXPECT_FALSE(u.UserCommandRun(team, "sign", {key}).Ok()); // 외국인은 제시로만
    EXPECT_FALSE(u.UserCommandRun(team, "foreign-offer", {key, std::to_string(ask - 1)}).Ok());
    EXPECT_FALSE(u.UserCommandRun(team, "foreign-offer", {key, std::to_string(u.TopRules().economy.foreignNewMaxUsd + 1)}).Ok());
    const int usd = std::min(u.ForeignCapLeft(team, false), ask + 20);
    auto r = u.UserCommandRun(team, "foreign-offer", {key, std::to_string(usd)});
    ASSERT_TRUE(r.Ok()) << r.GetError().message;
    EXPECT_EQ(std::as_const(u).User(team)->foreignOffers.size(), 1u);
    // 저장·불러오기 뒤에도 제시가 남아 있다
    const auto file = TempFile("offer.kbu");
    {
        auto sv = persist::SaveUniverse(u, file);
        ASSERT_TRUE(sv.Ok()) << sv.GetError().message;
    }
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << l.GetError().message;
    Universe& w = *l.Value();
    ASSERT_EQ(std::as_const(w).User(team)->foreignOffers.size(), 1u);
    EXPECT_EQ(std::as_const(w).User(team)->foreignOffers.front().usd, usd);
    EXPECT_EQ(w.State().people[want.value].status, PlayerStatus::FreeAgent); // 오늘은 아직 아님
    ASSERT_TRUE(w.AdvanceDays(1).Ok());
    EXPECT_TRUE(std::as_const(w).User(team)->foreignOffers.empty());
    const Person& p = w.State().people[want.value];
    ASSERT_EQ(p.status, PlayerStatus::Active); // 우리 구단이든 경쟁 구단이든 계약했다
    if (p.org == team) {
        EXPECT_EQ(p.econ.contract.usdSalary, usd);
    } else {
        EXPECT_GE(p.econ.contract.usdSalary, usd); // 더 높은 금액을 낸 구단
    }
    EXPECT_EQ(p.econ.contract.type, ContractType::Foreign);
    EXPECT_TRUE(w.CheckIntegrity(true).empty());
}

// 시즌 중 아시아쿼터 교체는 1회: 두 번째 제시는 거절
TEST(ForeignMarket_User, AsiaQuotaChangeOncePerSeason)
{
    auto a = Universe::Create(kTestPack, 47, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams().front();
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"contract", "user"}).Ok());
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2027, 5, 4)).Ok());
    ASSERT_TRUE(u.ForeignInSeasonChange(u.State().date));
    for (int round = 0; round < 2; ++round) {
        const PlayerId cur = FirstForeign(u, team, domain::Origin::AsiaQuota);
        if (cur.IsValid()) {
            ASSERT_TRUE(u.UserCommandRun(team, "release", {u.Pack().players[cur.value].sourceId}).Ok());
        }
        const auto pool = u.ForeignCandidates(true);
        ASSERT_FALSE(pool.empty());
        const PlayerId want = pool.front();
        auto r = u.UserCommandRun(team, "foreign-offer", {u.Pack().players[want.value].sourceId, std::to_string(u.ForeignAsk(want))});
        if (round == 0) {
            ASSERT_TRUE(r.Ok()) << r.GetError().message;
            ASSERT_TRUE(u.AdvanceDays(1).Ok());
            EXPECT_EQ(u.State().people[want.value].org, team); // 시즌 중 AI 는 경쟁하지 않는다
            EXPECT_EQ(u.ForeignChangesLeft(team, true), 0);
            // 시즌 중 계약은 남은 달수만큼만 준다 (5월: 5/7)
            EXPECT_LT(u.State().people[want.value].econ.contract.SalaryFor(2027),
                      static_cast<Money>(u.ForeignAsk(want) * u.Economy().usdKrw));
        } else {
            EXPECT_FALSE(r.Ok());
        }
    }
    EXPECT_EQ(u.ForeignChangesLeft(team, false), u.TopRules().economy.foreignChangesMax); // 일반 외국인 교체는 그대로
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// 같은 시드면 외국인 시장 결과가 같다 (결정론)
TEST(ForeignMarket_Ai, Deterministic)
{
    auto run = [](std::uint64_t seed) {
        auto a = Universe::Create(kTestPack, seed, 2026);
        KBU_ASSERT(a.Ok());
        Universe& u = *a.Value();
        KBU_ASSERT(u.AdvanceTo(Date::FromYmd(2027, 2, 25)).Ok());
        std::vector<std::string> out;
        for (const Transaction& t : u.State().txns) {
            if (t.type == TxnType::Sign && u.Pack().players[t.player.value].origin != domain::Origin::Domestic) {
                out.push_back(t.date.ToString() + " " + std::to_string(t.team.value) + " " + u.Pack().players[t.player.value].nameKo + " " + t.note);
            }
        }
        return out;
    };
    const auto x = run(53);
    const auto y = run(53);
    EXPECT_FALSE(x.empty());
    EXPECT_EQ(x, y);
}

} // namespace
