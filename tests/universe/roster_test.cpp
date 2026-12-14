// 로스터 규정 검증기 (15 §9): 규정 ID 별 통과/실패, 거래 관문 (S6)
#include "kbu/universe/roster.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league";

class RosterRulesTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto r = Universe::Create(kPack, 11, 2026);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        u = std::move(r).Value();
        team = u->Pack().TopTeams()[0];
        other = u->Pack().TopTeams()[1];
    }

    Person& P(PlayerId id) { return u->MutableState().people[id.value]; }
    const domain::Player& Pl(PlayerId id) const { return u->Pack().players[id.value]; }

    ValidationResult Check(const Transaction& t, Date d, bool dh = false) const
    {
        const RosterView v{u->Pack(), u->State(), u->TopRules(), d, dh};
        return Validate(t, v);
    }

    static Transaction Txn(TxnType type, PlayerId p, TeamId t, int value = 0)
    {
        Transaction x;
        x.type = type;
        x.player = p;
        x.team = t;
        x.value = value;
        return x;
    }

    // 조건에 맞는 소속 선수 하나
    template <class F> PlayerId Find(TeamId t, F&& pred)
    {
        for (PlayerId id : u->OrgPlayers(t)) {
            if (pred(u->GetPerson(id), Pl(id))) {
                return id;
            }
        }
        return PlayerId{};
    }

    // 정식·건강·미등록 국내 선수
    PlayerId Free(TeamId t)
    {
        return Find(t, [](const Person& p, const domain::Player& pl) {
            return p.status == PlayerStatus::Active && !p.developmental && !p.registered && !p.il.active &&
                   pl.origin == domain::Origin::Domestic && p.injury.def < 0;
        });
    }

    void ClearRegistrations(TeamId t)
    {
        for (PlayerId id : u->OrgPlayers(t)) {
            P(id).registered = false;
            P(id).lastDeregistered = Date();
        }
    }

    std::unique_ptr<Universe> u;
    TeamId team;
    TeamId other;
    const Date kDay = Date::FromYmd(2026, 6, 10);
};

TEST_F(RosterRulesTest, ActiveMaxAndExpandedEntry)
{
    const auto& R = u->TopRules().roster;
    ClearRegistrations(team);
    int n = 0;
    for (PlayerId id : u->OrgPlayers(team)) {
        const Person& p = u->GetPerson(id);
        if (n < R.activeMax && p.status == PlayerStatus::Active && !p.developmental &&
            Pl(id).origin == domain::Origin::Domestic) {
            P(id).registered = true;
            ++n;
        }
    }
    ASSERT_EQ(n, R.activeMax);
    const PlayerId extra = Free(team);
    ASSERT_TRUE(extra.IsValid());
    const auto r = Check(Txn(TxnType::Register, extra, team), kDay);
    EXPECT_FALSE(r.Ok());
    EXPECT_EQ(r.ruleId, "roster.activeMax");
    // 더블헤더 특별 엔트리, 확대 엔트리 기간에는 통과
    EXPECT_TRUE(Check(Txn(TxnType::Register, extra, team), kDay, true).Ok());
    EXPECT_TRUE(Check(Txn(TxnType::Register, extra, team), Date::FromMmdd(2026, R.expandedStartMmdd)).Ok());
    const EntryLimits l = ComputeEntryLimits(R, Date::FromMmdd(2026, R.expandedStartMmdd), true);
    EXPECT_EQ(l.active, R.activeMax + R.expandedExtra + R.doubleheaderExtra);
    EXPECT_EQ(l.gameEligible, R.gameEligibleMax + R.expandedExtra + R.doubleheaderExtra);
}

TEST_F(RosterRulesTest, ReregisterWaitingPeriod)
{
    const auto& R = u->TopRules().roster;
    ClearRegistrations(team);
    const PlayerId id = Free(team);
    P(id).lastDeregistered = kDay.AddDays(-(R.reregisterDays - 1));
    auto r = Check(Txn(TxnType::Register, id, team), kDay);
    EXPECT_EQ(r.ruleId, "roster.reregisterDays");
    P(id).lastDeregistered = kDay.AddDays(-R.reregisterDays);
    EXPECT_TRUE(Check(Txn(TxnType::Register, id, team), kDay).Ok());
}

TEST_F(RosterRulesTest, StatusChecks)
{
    ClearRegistrations(team);
    const PlayerId id = Free(team);
    // 다른 구단 등록 시도
    EXPECT_EQ(Check(Txn(TxnType::Register, id, other), kDay).ruleId, "status.org");
    // 이미 등록
    P(id).registered = true;
    EXPECT_EQ(Check(Txn(TxnType::Register, id, team), kDay).ruleId, "status.registered");
    P(id).registered = false;
    // 부상 중
    P(id).injury.def = 0;
    P(id).injury.start = kDay.AddDays(-1);
    P(id).injury.until = kDay.AddDays(5);
    EXPECT_EQ(Check(Txn(TxnType::Register, id, team), kDay).ruleId, "status.injured");
    // 퓨처스 팀은 1군 등록 대상이 아님
    TeamId futures;
    for (const auto& t : u->Pack().teams) {
        if (t.level == domain::TeamLevel::Futures) {
            futures = t.id;
        }
    }
    EXPECT_EQ(Check(Txn(TxnType::Register, id, futures), kDay).ruleId, "status.team");
}

TEST_F(RosterRulesTest, DevelopmentalPlayers)
{
    const auto& R = u->TopRules().roster;
    const PlayerId dev = Find(team, [](const Person& p, const domain::Player&) { return p.developmental; });
    ASSERT_TRUE(dev.IsValid());
    EXPECT_EQ(Check(Txn(TxnType::Register, dev, team), kDay).ruleId, "roster.developmentalConvertMmdd");
    const Date before = Date::FromMmdd(2026, R.developmentalConvertMmdd).AddDays(-1);
    EXPECT_EQ(Check(Txn(TxnType::DevelopmentalConvert, dev, team), before).ruleId, "roster.developmentalConvertMmdd");
    const Date after = Date::FromMmdd(2026, R.developmentalConvertMmdd);
    const auto r = Check(Txn(TxnType::DevelopmentalConvert, dev, team), after);
    if (ContractedCount(u->State(), team, false) < R.contractedMax) {
        EXPECT_TRUE(r.Ok()) << r.Describe();
    } else {
        EXPECT_EQ(r.ruleId, "roster.contractedMax");
    }
}

TEST_F(RosterRulesTest, ForeignLimits)
{
    const auto& R = u->TopRules().roster;
    ClearRegistrations(team);
    // 다른 구단·독립 구단의 외국인 투수를 이 구단 소속으로 옮겨 하나씩 등록
    std::vector<PlayerId> foreignPitchers;
    for (std::size_t i = 0; i < u->Pack().players.size(); ++i) {
        const PlayerId id(static_cast<std::uint32_t>(i));
        if (Pl(id).origin == domain::Origin::Foreign && Pl(id).role == domain::RegisteredRole::Pitcher &&
            u->GetPerson(id).status == PlayerStatus::Active) {
            foreignPitchers.push_back(id);
        }
    }
    ASSERT_GT(static_cast<int>(foreignPitchers.size()), R.foreignSamePositionMax);
    int registered = 0;
    for (PlayerId id : foreignPitchers) {
        P(id).org = team;
        P(id).registered = false;
        P(id).il.active = false;
        P(id).injury.def = -1;
        P(id).lastDeregistered = Date();
        const auto r = Check(Txn(TxnType::Register, id, team), kDay);
        if (!r.Ok()) {
            EXPECT_EQ(registered, R.foreignSamePositionMax);
            EXPECT_EQ(r.ruleId, "roster.foreignSamePositionMax");
            break;
        }
        P(id).registered = true;
        ++registered;
    }
    EXPECT_EQ(registered, R.foreignSamePositionMax);
}

TEST_F(RosterRulesTest, InjuredListFlow)
{
    const auto& R = u->TopRules().roster;
    ClearRegistrations(team);
    const PlayerId id = Free(team);
    P(id).registered = true;
    EXPECT_EQ(Check(Txn(TxnType::IlPlace, id, team, R.ilShortDays), kDay).ruleId, "status.injured");
    P(id).injury.def = 0;
    P(id).injury.start = kDay;
    P(id).injury.until = kDay.AddDays(20);
    EXPECT_EQ(Check(Txn(TxnType::IlPlace, id, team, 7), kDay).ruleId, "roster.ilShortDays");
    u->MutableState().date = kDay;
    Transaction place = Txn(TxnType::IlPlace, id, team, R.ilMidDays);
    place.date = kDay;
    const auto r = u->ApplyTransaction(place);
    ASSERT_TRUE(r.Ok()) << r.Describe();
    EXPECT_TRUE(u->GetPerson(id).il.active);
    EXPECT_FALSE(u->GetPerson(id).registered);
    // 최소 기간 전 복귀 불가
    EXPECT_EQ(Check(Txn(TxnType::IlActivate, id, team), kDay.AddDays(R.ilMidDays - 1)).ruleId, "roster.ilMidDays");
    // 기간이 지나도 부상 중이면 불가, 다 나으면 가능
    EXPECT_EQ(Check(Txn(TxnType::IlActivate, id, team), kDay.AddDays(R.ilMidDays)).ruleId, "status.injured");
    EXPECT_TRUE(Check(Txn(TxnType::IlActivate, id, team), kDay.AddDays(21)).Ok());
    // 연장 1회까지
    P(id).il.extensions = R.ilExtensions;
    EXPECT_EQ(Check(Txn(TxnType::IlExtend, id, team), kDay).ruleId, "roster.ilExtensions");
}

TEST_F(RosterRulesTest, ContractedMaxOnSigning)
{
    const auto& R = u->TopRules().roster;
    // 자유계약 선수 하나 만들기
    const PlayerId fa = Free(other);
    P(fa).status = PlayerStatus::FreeAgent;
    P(fa).org = TeamId{};
    int need = R.contractedMax - ContractedCount(u->State(), team, true);
    // 정원까지 채운다 (다른 구단 선수를 옮겨서)
    for (PlayerId id : u->OrgPlayers(other)) {
        if (need <= 0) {
            break;
        }
        Person& p = P(id);
        if (p.status == PlayerStatus::Active && !p.developmental && id != fa) {
            p.org = team;
            p.registered = false;
            --need;
        }
    }
    ASSERT_EQ(ContractedCount(u->State(), team, true), R.contractedMax);
    EXPECT_EQ(Check(Txn(TxnType::Sign, fa, team), kDay).ruleId, "roster.contractedMax");
    EXPECT_TRUE(Check(Txn(TxnType::Sign, fa, other), kDay).Ok());
}

TEST_F(RosterRulesTest, SangmuAgeIsAssumedRule)
{
    const auto& M = u->TopRules().military;
    const PlayerId id = Find(team, [](const Person& p, const domain::Player& pl) {
        return p.military == data::MilitaryStatus::Pending && pl.origin == domain::Origin::Domestic;
    });
    ASSERT_TRUE(id.IsValid());
    const int birthYear = Pl(id).birthYear;
    // 나이 범위 밖 날짜로 판정
    const Date young = Date::FromYmd(birthYear + M.sangmuMinAge - 1, 12, 31).AddDays(-1);
    const Date old = Date::FromYmd(birthYear + M.sangmuMaxAge + 2, 12, 31);
    const auto a = Check(Txn(TxnType::SangmuApply, id, team), young);
    EXPECT_EQ(a.ruleId, "military.sangmuMinAge");
    EXPECT_TRUE(a.assumed);
    EXPECT_NE(a.Describe().find("가정 규정"), std::string::npos);
    EXPECT_EQ(Check(Txn(TxnType::SangmuApply, id, team), old).ruleId, "military.sangmuMaxAge");
}

TEST_F(RosterRulesTest, SecondDraftExcludesRecentEntries)
{
    const auto& D = u->TopRules().draft;
    const PlayerId id = Find(other, [](const Person& p, const domain::Player& pl) {
        return p.status == PlayerStatus::Active && !p.developmental && pl.origin == domain::Origin::Domestic &&
               pl.entryYear > 0;
    });
    ASSERT_TRUE(id.IsValid());
    Transaction t = Txn(TxnType::SecondDraft, id, team);
    t.team2 = other;
    const int recent = Pl(id).entryYear + D.secondDraftExcludeYears - 1;
    EXPECT_EQ(Check(t, Date::FromYmd(recent, 11, 19)).ruleId, "draft.secondDraftExcludeYears");
    // 원 소속이 아닌 구단에서 지명 불가
    t.team2 = team;
    EXPECT_EQ(Check(t, Date::FromYmd(recent + 5, 11, 19)).ruleId, "status.org");
}

TEST_F(RosterRulesTest, GatewayRecordsOnlyValidTransactions)
{
    ClearRegistrations(team);
    const std::uint32_t before = u->State().nextTxnId;
    const std::size_t txns = u->State().txns.size();
    const PlayerId id = Free(team);
    u->MutableState().date = kDay;
    Transaction bad = Txn(TxnType::Register, id, other);
    bad.date = kDay;
    EXPECT_FALSE(u->ApplyTransaction(bad).Ok());
    EXPECT_EQ(u->State().nextTxnId, before);
    EXPECT_EQ(u->State().txns.size(), txns);
    Transaction good = Txn(TxnType::Register, id, team);
    good.date = kDay;
    ASSERT_TRUE(u->ApplyTransaction(good).Ok());
    EXPECT_EQ(u->State().nextTxnId, before + 1);
    ASSERT_EQ(u->State().txns.size(), txns + 1);
    EXPECT_EQ(u->State().txns.back().type, TxnType::Register);
    EXPECT_TRUE(u->GetPerson(id).registered);
    EXPECT_EQ(u->GetPerson(id).registeredSince, kDay);
}

} // namespace
