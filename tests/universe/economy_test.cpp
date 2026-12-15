// 경제와 거래 (15 §11, 5단계 M3): 계약·연봉 협상·FA·트레이드·샐러리캡·재정을 한 해 진행해 확인
#include "kbu/persist/save.hpp"
#include "kbu/universe/roster.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <map>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league";

struct EconFixture
{
    std::unique_ptr<Universe> u; // 2027-02-05 (연봉 협상·FA 시장 종료 후)
    EconFixture()
    {
        auto a = Universe::Create(kPack, 515, 2026);
        KBU_ASSERT(a.Ok());
        u = std::move(a).Value();
        auto st = u->AdvanceTo(Date::FromYmd(2027, 2, 5));
        KBU_ASSERT_MSG(st.Ok(), st.Ok() ? "" : st.GetError().message.c_str());
    }
};

const EconFixture& Econ()
{
    static const EconFixture f;
    return f;
}

int CountTxn(const Universe& u, TxnType type)
{
    int n = 0;
    for (const auto& t : u.State().txns) {
        n += t.type == type ? 1 : 0;
    }
    return n;
}

bool IsTop(const Universe& u, TeamId t)
{
    return t.IsValid() && u.Pack().teams[t.value].level == domain::TeamLevel::First;
}

TEST(Economy_Create, EveryContractedPlayerHasContract)
{
    auto a = Universe::Create(kPack, 7, 2026);
    ASSERT_TRUE(a.Ok());
    const Universe& u = *a.Value();
    ASSERT_EQ(u.State().finance.size(), u.Pack().teams.size());
    for (std::size_t i = 0; i < u.State().people.size(); ++i) {
        const Person& p = u.State().people[i];
        if (p.status != PlayerStatus::Active || !IsTop(u, p.org)) {
            continue;
        }
        EXPECT_TRUE(p.econ.contract.Active(2026)) << u.Pack().players[i].nameKo;
        EXPECT_EQ(p.econ.contract.team, p.org);
        if (u.Pack().players[i].origin == domain::Origin::Domestic) {
            EXPECT_GE(p.econ.contract.SalaryFor(2026), u.MinSalary(2026));
        } else {
            EXPECT_GT(p.econ.contract.usdSalary, 0);
        }
    }
}

TEST(Economy_Year, IntegrityHolds)
{
    const auto problems = Econ().u->CheckIntegrity(true);
    EXPECT_TRUE(problems.empty()) << (problems.empty() ? "" : problems.front());
}

TEST(Economy_Year, SalaryNegotiationsCompleteByDeadline)
{
    const Universe& u = *Econ().u;
    int checked = 0;
    for (std::size_t i = 0; i < u.State().people.size(); ++i) {
        const Person& p = u.State().people[i];
        if (p.status != PlayerStatus::Active || !IsTop(u, p.org)) {
            continue;
        }
        ++checked;
        EXPECT_TRUE(p.econ.contract.Active(2027)) << u.Pack().players[i].nameKo;
        EXPECT_EQ(p.econ.demand, 0) << "협상 미종료: " << u.Pack().players[i].nameKo;
        if (u.Pack().players[i].origin == domain::Origin::Domestic) {
            EXPECT_GE(p.econ.contract.SalaryFor(2027), u.MinSalary(2027));
        }
    }
    EXPECT_GT(checked, 200);
    EXPECT_GT(CountTxn(u, TxnType::SalaryContract), 100);
}

TEST(Economy_Year, FreeAgencyRunsWithinRules)
{
    const Universe& u = *Econ().u;
    EXPECT_GT(CountTxn(u, TxnType::FaFile), 0);
    EXPECT_GT(CountTxn(u, TxnType::FaSign), 0);
    std::map<std::uint32_t, int> external;
    const auto& txns = u.State().txns;
    for (std::size_t i = 0; i < txns.size(); ++i) {
        const auto& t = txns[i];
        if (t.type == TxnType::FaSign) {
            // 계약 뒤 방출·은퇴했으면 계약이 지워진다 (예: 1월 전역 복귀 정원 정리)
            bool left = false;
            for (std::size_t k = i + 1; k < txns.size(); ++k) {
                left = left || (txns[k].player == t.player &&
                                (txns[k].type == TxnType::Release || txns[k].type == TxnType::Retire));
            }
            const Person& p = u.State().people[t.player.value];
            EXPECT_EQ(p.econ.contract.type, left ? ContractType::None : ContractType::FreeAgent)
                << u.Pack().players[t.player.value].nameKo << " (선수 " << t.player.value << ")";
            EXPECT_GE(p.econ.faCount, 1);
            if (t.team != t.team2) {
                ++external[t.team.value];
            }
        }
        if (t.type == TxnType::FaFile) {
            // FA 자격: 신청 당시 필요한 시즌 수를 채웠다 (신청 직후 기준점이 바뀌므로 등급만 확인)
            EXPECT_NE(u.State().people[t.player.value].econ.faGrade, FaGrade::None);
        }
    }
    for (const auto& [team, n] : external) {
        EXPECT_LE(n, u.TopRules().economy.faIntakeMax) << u.Pack().teams[team].nameKo;
    }
    // 시장 종료 뒤 FA 신청 상태가 남은 선수는 없다
    for (const Person& p : u.State().people) {
        EXPECT_FALSE(p.econ.faFiled);
    }
}

TEST(Economy_Year, LedgerBalancesAndHasRevenue)
{
    const Universe& u = *Econ().u;
    for (TeamId t : u.Pack().TopTeams()) {
        const TeamFinance* f = u.Finance(t);
        ASSERT_NE(f, nullptr);
        ASSERT_FALSE(f->history.empty());
        const SeasonLedger& last = f->history.back();
        EXPECT_EQ(last.year, 2026);
        EXPECT_GT(last.sum[static_cast<std::size_t>(LedgerCat::Tickets)], 0);
        EXPECT_GT(last.sum[static_cast<std::size_t>(LedgerCat::Broadcast)], 0);
        EXPECT_LT(last.sum[static_cast<std::size_t>(LedgerCat::Payroll)], 0);
        EXPECT_GT(last.attendance, 0);
        EXPECT_EQ(f->current.opening, last.opening + last.Net());
    }
}

TEST(Economy_Year, CapPayrollExcludesForeignAndBoundedByPayroll)
{
    const Universe& u = *Econ().u;
    for (TeamId t : u.Pack().TopTeams()) {
        const Money cap = u.CapPayroll(t, 2027);
        Money domestic = 0;
        for (PlayerId id : u.OrgPlayers(t)) {
            const Person& p = u.GetPerson(id);
            const Contract& c = p.econ.contract;
            if (p.status == PlayerStatus::Active && u.Pack().players[id.value].origin == domain::Origin::Domestic && c.Active(2027)) {
                domestic += std::max(c.SalaryFor(2027), c.Total() / std::max(1, c.Years())) + c.bonusTotal / std::max(1, c.Years()) + c.optionMax;
            }
        }
        EXPECT_GT(cap, 0);
        EXPECT_LE(cap, domestic) << u.Pack().teams[t.value].nameKo;
    }
}

TEST(Economy_Scouting, DeterministicPerTeamAndExactForOwn)
{
    const Universe& u = *Econ().u;
    const auto top = u.Pack().TopTeams();
    int differs = 0;
    int checked = 0;
    for (std::size_t i = 0; i < u.State().people.size() && checked < 50; ++i) {
        const Person& p = u.State().people[i];
        if (p.status != PlayerStatus::Active || !IsTop(u, p.org)) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        ++checked;
        EXPECT_DOUBLE_EQ(u.ScoutedOverall(p.org, id, 2027), u.Overall(id));
        const TeamId other = top[0] == p.org ? top[1] : top[0];
        const double a = u.ScoutedOverall(other, id, 2027);
        EXPECT_DOUBLE_EQ(a, u.ScoutedOverall(other, id, 2027)); // 결정론
        differs += a != u.Overall(id) ? 1 : 0;
    }
    EXPECT_GT(differs, checked / 2);
}

TEST(Economy_Trade, ValidatorRejectsForeignAndAfterDeadline)
{
    const Universe& u = *Econ().u;
    const auto top = u.Pack().TopTeams();
    PlayerId foreign;
    PlayerId domestic;
    for (PlayerId id : u.OrgPlayers(top[0])) {
        const Person& p = u.GetPerson(id);
        if (p.status != PlayerStatus::Active) {
            continue;
        }
        if (u.Pack().players[id.value].origin != domain::Origin::Domestic) {
            foreign = id;
        } else {
            domestic = id;
        }
    }
    ASSERT_TRUE(foreign.IsValid() && domestic.IsValid());
    Transaction t;
    t.type = TxnType::Trade;
    t.team = top[1];
    t.team2 = top[0];
    t.player = foreign;
    t.date = Date::FromYmd(2027, 5, 1);
    EXPECT_FALSE(u.ValidateTransaction(t).Ok());
    t.player = domestic;
    EXPECT_TRUE(u.ValidateTransaction(t).Ok());
    t.date = Date::FromYmd(2027, 8, 15); // 7월 31일 마감 이후
    EXPECT_FALSE(u.ValidateTransaction(t).Ok());
    t.date = Date::FromYmd(2027, 5, 1);
    t.team2 = top[1]; // 소속 구단이 아닌 곳에서 이적 불가
    EXPECT_FALSE(u.ValidateTransaction(t).Ok());
}

TEST(Economy_Rules, MinSalaryFollowsYearRuleSet)
{
    const Universe& u = *Econ().u;
    EXPECT_EQ(u.MinSalary(2026), 3000);
    EXPECT_EQ(u.MinSalary(2027), 3300);
    EXPECT_GT(u.MinSalary(2040), u.MinSalary(2028)); // 미래 연도: 직전 규정 + 물가 조정
    EXPECT_GT(u.CapLower(2027), 0);
    EXPECT_EQ(u.CapLower(2026), 0); // 하한은 2027 신설
}

TEST(Economy_Save, RoundTripKeepsEconomy)
{
    const Universe& u = *Econ().u;
    const auto dir = std::filesystem::temp_directory_path() / "kbu_tests";
    std::filesystem::create_directories(dir);
    const auto file = dir / "economy_roundtrip.kbu";
    std::filesystem::remove(file);
    ASSERT_TRUE(persist::SaveUniverse(const_cast<Universe&>(u), file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << (l.Ok() ? "" : l.GetError().message);
    const Universe& v = *l.Value();
    ASSERT_EQ(v.State().finance.size(), u.State().finance.size());
    for (TeamId t : u.Pack().TopTeams()) {
        EXPECT_EQ(v.Finance(t)->balance, u.Finance(t)->balance);
        EXPECT_EQ(v.Finance(t)->history.size(), u.Finance(t)->history.size());
        EXPECT_EQ(v.Payroll(t, 2027), u.Payroll(t, 2027));
        EXPECT_EQ(v.CapPayroll(t, 2027), u.CapPayroll(t, 2027));
    }
    EXPECT_EQ(v.State().pickTrades.size(), u.State().pickTrades.size());
    EXPECT_EQ(v.State().nextTradeId, u.State().nextTradeId);
    for (std::size_t i = 0; i < u.State().people.size(); i += 7) {
        EXPECT_EQ(v.State().people[i].econ.contract.Total(), u.State().people[i].econ.contract.Total());
        EXPECT_EQ(v.State().people[i].econ.faCount, u.State().people[i].econ.faCount);
    }
}

} // namespace
