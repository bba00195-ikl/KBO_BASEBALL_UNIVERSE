// 규정 검증기 완전성 (15 §1.2 완료 조건 6): roster_test.cpp 에서 다루지 않은 규정 ID 마다 위반·통과 케이스
#include "kbu/universe/roster.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;

const std::filesystem::path kSrc = std::filesystem::path(KBU_SOURCE_DIR);

class RuleCoverage : public ::testing::Test
{
protected:
    void Make(const char* pack, int year)
    {
        auto r = Universe::Create(kSrc / pack, 11, year);
        ASSERT_TRUE(r.Ok()) << r.GetError().message;
        u = std::move(r).Value();
        team = u->Pack().TopTeams()[0];
        other = u->Pack().TopTeams()[1];
        day = Date::FromYmd(year, 6, 10);
    }

    Person& P(PlayerId id) { return u->MutableState().people[id.value]; }
    const domain::Player& Pl(PlayerId id) const { return u->Pack().players[id.value]; }

    ValidationResult Check(const Transaction& t, Date d) const
    {
        const RosterView v{u->Pack(), u->State(), u->TopRules(), d, false};
        return Validate(t, v);
    }

    static Transaction Txn(TxnType type, PlayerId p, TeamId t, int value = 0, TeamId t2 = TeamId{})
    {
        Transaction x;
        x.type = type;
        x.player = p;
        x.team = t;
        x.value = value;
        x.team2 = t2;
        return x;
    }

    template <class F> PlayerId Find(TeamId t, F&& pred)
    {
        for (PlayerId id : u->OrgPlayers(t)) {
            if (pred(u->GetPerson(id), Pl(id))) {
                return id;
            }
        }
        return PlayerId{};
    }

    PlayerId Domestic(TeamId t)
    {
        return Find(t, [](const Person& p, const domain::Player& pl) {
            return p.status == PlayerStatus::Active && !p.developmental && !p.registered && !p.il.active &&
                   pl.origin == domain::Origin::Domestic && p.injury.def < 0;
        });
    }

    std::unique_ptr<Universe> u;
    TeamId team;
    TeamId other;
    Date day;
};

TEST_F(RuleCoverage, StatusRules)
{
    Make("data/packs/test_league", 2026);
    const PlayerId id = Domestic(team);
    ASSERT_TRUE(id.IsValid());
    // status.player: 없는 선수
    const PlayerId ghost(static_cast<std::uint32_t>(u->State().people.size() + 5));
    EXPECT_EQ(Check(Txn(TxnType::Register, ghost, team), day).ruleId, "status.player");
    // status.il: 부상자 명단이 아닌 선수의 해제·연장
    EXPECT_EQ(Check(Txn(TxnType::IlActivate, id, team), day).ruleId, "status.il");
    EXPECT_EQ(Check(Txn(TxnType::IlExtend, id, team), day).ruleId, "status.il");
    // status.developmental: 정식 선수의 육성 전환 시도
    EXPECT_EQ(Check(Txn(TxnType::DevelopmentalConvert, id, team), day).ruleId, "status.developmental");
    // status.drafted: 현역 선수를 지명·입단 처리
    EXPECT_EQ(Check(Txn(TxnType::Draft, id, team, 1), day).ruleId, "status.drafted");
    EXPECT_EQ(Check(Txn(TxnType::Join, id, team), day).ruleId, "status.drafted");
    // status.freeAgent: 현역 선수와 자유계약, FA 신청 안 한 자유계약 선수의 FA 계약
    EXPECT_EQ(Check(Txn(TxnType::Sign, id, team), day).ruleId, "status.freeAgent");
    // status.overseas: 해외 진출 선수가 아닌데 복귀
    EXPECT_EQ(Check(Txn(TxnType::OverseasReturn, id, team), day).ruleId, "status.overseas");
    // status.retire: 복무 중 은퇴 불가, 현역은 가능
    EXPECT_TRUE(Check(Txn(TxnType::Retire, id, team), day).Ok());
    P(id).status = PlayerStatus::Military;
    EXPECT_EQ(Check(Txn(TxnType::Retire, id, team), day).ruleId, "status.retire");
    // status.military: 복무 중이 아닌 선수 전역, 지원 안 한 선수 상무 합격
    P(id).status = PlayerStatus::Active;
    EXPECT_EQ(Check(Txn(TxnType::Discharge, id, team), day).ruleId, "status.military");
    P(id).military = data::MilitaryStatus::Pending;
    P(id).sangmuApplied = false;
    EXPECT_EQ(Check(Txn(TxnType::SangmuAccept, id, team), day).ruleId, "status.military");
    P(id).sangmuApplied = true;
    EXPECT_TRUE(Check(Txn(TxnType::SangmuAccept, id, team), day).Ok());
    // status.hallOfFame: 현역은 대상 아님, 은퇴 선수는 가능, 이미 헌액이면 불가
    EXPECT_EQ(Check(Txn(TxnType::HallOfFame, id, team), day).ruleId, "status.hallOfFame");
    P(id).status = PlayerStatus::Retired;
    EXPECT_TRUE(Check(Txn(TxnType::HallOfFame, id, team), day).Ok());
    P(id).hallOfFame = true;
    EXPECT_EQ(Check(Txn(TxnType::HallOfFame, id, team), day).ruleId, "status.hallOfFame");
}

TEST_F(RuleCoverage, InjuredListLongTermMinimum)
{
    Make("data/packs/test_league", 2026);
    const auto& R = u->TopRules().roster;
    const PlayerId id = Domestic(team);
    P(id).il.active = true;
    P(id).il.days = R.ilLongDays;
    P(id).il.earliestReturn = day.AddDays(5);
    EXPECT_EQ(Check(Txn(TxnType::IlActivate, id, team), day).ruleId, "roster.ilLongDays");
    EXPECT_TRUE(Check(Txn(TxnType::IlActivate, id, team), day.AddDays(5)).Ok());
}

TEST_F(RuleCoverage, NumberRetirement)
{
    Make("data/packs/test_league", 2026);
    const PlayerId id = Domestic(team);
    EXPECT_EQ(Check(Txn(TxnType::RetireNumber, id, team, 0), day).ruleId, "status.numberRetired");
    EXPECT_TRUE(Check(Txn(TxnType::RetireNumber, id, team, 77), day).Ok());
    u->MutableState().retiredNumbers[team.value].push_back(77);
    EXPECT_EQ(Check(Txn(TxnType::RetireNumber, id, team, 77), day).ruleId, "status.numberRetired");
}

TEST_F(RuleCoverage, DraftRoundsAndSangmuSlots)
{
    Make("data/packs/test_league", 2026);
    const auto& D = u->TopRules().draft;
    const PlayerId id = Domestic(other);
    P(id).status = PlayerStatus::Drafted;
    P(id).org = TeamId{};
    EXPECT_EQ(Check(Txn(TxnType::Draft, id, team, 0), day).ruleId, "draft.rounds");
    EXPECT_EQ(Check(Txn(TxnType::Draft, id, team, D.rounds * 64 + 1), day).ruleId, "draft.rounds");
    EXPECT_TRUE(Check(Txn(TxnType::Draft, id, team, 1), day).Ok());
    // military.sangmuSlotsPerYear: 상무 입대(value 1)는 합격자만
    const PlayerId m = Domestic(team);
    P(m).military = data::MilitaryStatus::Pending;
    P(m).sangmuAccepted = false;
    EXPECT_EQ(Check(Txn(TxnType::Enlist, m, team, 1), day).ruleId, "military.sangmuSlotsPerYear");
    EXPECT_TRUE(Check(Txn(TxnType::Enlist, m, team, 0), day).Ok()); // 일반 입대
    P(m).sangmuAccepted = true;
    EXPECT_TRUE(Check(Txn(TxnType::Enlist, m, team, 1), day).Ok());
}

TEST_F(RuleCoverage, EconomyRules)
{
    Make("data/packs/test_league", 2026);
    const auto& E = u->TopRules().economy;
    const PlayerId id = Domestic(team);
    // economy.minSalary
    EXPECT_EQ(Check(Txn(TxnType::SalaryContract, id, team, E.minSalary - 1), day).ruleId, "economy.minSalary");
    EXPECT_TRUE(Check(Txn(TxnType::SalaryContract, id, team, E.minSalary), day).Ok());
    // economy.tradeDeadlineMmdd: 마감 다음 날 실패, 시즌 전 통과
    const PlayerId tr = Domestic(other);
    const Date deadline = Date::FromMmdd(2026, E.tradeDeadlineMmdd);
    EXPECT_EQ(Check(Txn(TxnType::Trade, tr, team, 0, other), deadline.AddDays(1)).ruleId, "economy.tradeDeadlineMmdd");
    EXPECT_TRUE(Check(Txn(TxnType::Trade, tr, team, 0, other), deadline).Ok());
    // status.freeAgent (FA 미신청) → economy.faIntakeMax (외부 FA 영입 한도)
    P(tr).status = PlayerStatus::FreeAgent;
    P(tr).econ.faFiled = false;
    EXPECT_EQ(Check(Txn(TxnType::FaSign, tr, team, 0, other), day).ruleId, "status.freeAgent");
    P(tr).econ.faFiled = true;
    ASSERT_LT(ContractedCount(u->State(), team, true), u->TopRules().roster.contractedMax);
    ASSERT_GT(u->State().finance.size(), team.value);
    u->MutableState().finance[team.value].faSignedThisWinter = E.faIntakeMax;
    EXPECT_EQ(Check(Txn(TxnType::FaSign, tr, team, 0, other), day).ruleId, "economy.faIntakeMax");
    EXPECT_TRUE(Check(Txn(TxnType::FaSign, tr, other, 0, other), day).Ok()); // 원 소속 잔류는 한도 밖
    u->MutableState().finance[team.value].faSignedThisWinter = 0;
    EXPECT_TRUE(Check(Txn(TxnType::FaSign, tr, team, 0, other), day).Ok());
}

// 외국인·아시아쿼터 한도: 실제 KBO 팩 (구단마다 외국인 3 + 아시아쿼터 1)
TEST_F(RuleCoverage, ForeignAndAsiaQuota)
{
    Make("data/packs/kbo_2026", 2027);
    const auto& R = u->TopRules().roster;
    for (PlayerId id : u->OrgPlayers(team)) {
        P(id).registered = false;
    }
    auto prep = [&](PlayerId id) {
        P(id).org = team;
        P(id).status = PlayerStatus::Active;
        P(id).registered = false;
        P(id).developmental = false;
        P(id).il.active = false;
        P(id).injury.def = -1;
        P(id).lastDeregistered = Date();
    };
    auto of = [&](TeamId t, domain::Origin o) {
        std::vector<PlayerId> v;
        for (PlayerId id : u->OrgPlayers(t)) {
            if (Pl(id).origin == o && u->GetPerson(id).status == PlayerStatus::Active) {
                v.push_back(id);
            }
        }
        return v;
    };
    // 자기 구단 외국인 3명 등록은 통과
    const auto own = of(team, domain::Origin::Foreign);
    ASSERT_EQ(static_cast<int>(own.size()), R.foreignMax);
    for (PlayerId id : own) {
        prep(id);
        const auto r = Check(Txn(TxnType::Register, id, team), day);
        ASSERT_TRUE(r.Ok()) << r.Describe();
        P(id).registered = true;
    }
    // 4번째 외국인 → roster.foreignMax
    const PlayerId extra = of(other, domain::Origin::Foreign).front();
    prep(extra);
    EXPECT_EQ(Check(Txn(TxnType::Register, extra, team), day).ruleId, "roster.foreignMax");
    // 아시아쿼터 1명 통과, 2번째 → roster.asiaQuotaMax
    const auto asia = of(team, domain::Origin::AsiaQuota);
    ASSERT_EQ(asia.size(), 1u);
    prep(asia[0]);
    ASSERT_TRUE(Check(Txn(TxnType::Register, asia[0], team), day).Ok());
    P(asia[0]).registered = true;
    const PlayerId asia2 = of(other, domain::Origin::AsiaQuota).front();
    prep(asia2);
    EXPECT_EQ(Check(Txn(TxnType::Register, asia2, team), day).ruleId, "roster.asiaQuotaMax");
    // 외국인 트레이드 미지원 (가정): roster.foreignMax
    const PlayerId f2 = of(other, domain::Origin::Foreign).back();
    EXPECT_EQ(Check(Txn(TxnType::Trade, f2, team, 0, other), day).ruleId, "roster.foreignMax");
}

} // namespace
