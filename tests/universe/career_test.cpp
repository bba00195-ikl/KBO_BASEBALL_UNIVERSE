// 선수 생애 (15 §10): 성장·노화·부상·드래프트·군 복무·은퇴 — 한 해를 진행해 확인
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

struct YearFixture
{
    std::unique_ptr<Universe> start; // 2026-01-01
    std::unique_ptr<Universe> u;     // 2027-01-02 (드래프트 입단 후)
    YearFixture()
    {
        auto a = Universe::Create(kPack, 404, 2026);
        auto b = Universe::Create(kPack, 404, 2026);
        KBU_ASSERT(a.Ok() && b.Ok());
        start = std::move(a).Value();
        u = std::move(b).Value();
        auto st = u->AdvanceTo(Date::FromYmd(2027, 1, 2));
        KBU_ASSERT_MSG(st.Ok(), st.Ok() ? "" : st.GetError().message.c_str());
    }
};

const YearFixture& Year()
{
    static const YearFixture f;
    return f;
}

int CountTxn(const Universe& u, TxnType type, int year)
{
    int n = 0;
    for (const auto& t : u.State().txns) {
        n += (t.type == type && t.date.Year() == year) ? 1 : 0;
    }
    return n;
}

TEST(Career_Year, IntegrityAndRosterRulesHold)
{
    const auto& u = *Year().u;
    const auto problems = u.CheckIntegrity(true);
    EXPECT_TRUE(problems.empty()) << (problems.empty() ? "" : problems.front());
}

TEST(Career_Year, DraftClassJoinsTeams)
{
    const auto& u = *Year().u;
    const auto& D = u.TopRules().draft;
    // 11라운드 × 10구단 (지명 포기 없음 가정 하 상한)
    std::map<std::uint32_t, int> perTeam;
    int drafted = 0;
    for (std::size_t i = 0; i < u.State().people.size(); ++i) {
        const Person& p = u.State().people[i];
        if (p.draftYear != 2026 || p.draftRound <= 0) {
            continue;
        }
        ++drafted;
        ++perTeam[p.draftTeam.value];
        // 1월 1일 입단: 현역 소속 (군 입대·방출 제외)
        EXPECT_NE(p.status, PlayerStatus::Drafted) << i;
        EXPECT_LE(p.draftRound, D.rounds);
    }
    EXPECT_GT(drafted, 10 * (D.rounds - 2));
    EXPECT_LE(drafted, 10 * D.rounds);
    EXPECT_EQ(perTeam.size(), 10u);
    EXPECT_GT(CountTxn(u, TxnType::Join, 2027), 0); // 1월 1일 입단
}

TEST(Career_Year, MilitaryServiceCycle)
{
    const auto& u = *Year().u;
    const auto& M = u.TopRules().military;
    // 2026-06-15 전역 (초기 상무 1기수 20명)
    EXPECT_GE(CountTxn(u, TxnType::Discharge, 2026), 20);
    // 상무 합격 ≤ 모집 인원, 12월 입대
    const int accepted = CountTxn(u, TxnType::SangmuAccept, 2026);
    EXPECT_GT(accepted, 0);
    EXPECT_LE(accepted, M.sangmuSlotsPerYear);
    EXPECT_GT(CountTxn(u, TxnType::Enlist, 2026), 0);
    // 복무 중인 선수는 1군 등록·부상자 명단에 없다
    for (const Person& p : u.State().people) {
        if (p.status == PlayerStatus::Military) {
            EXPECT_FALSE(p.registered);
            EXPECT_GT(p.discharge, p.enlist);
        }
    }
}

TEST(Career_Year, InjuriesHappenAndHeal)
{
    const auto& u = *Year().u;
    int inGame = 0;
    int nonGame = 0;
    for (const auto& r : u.State().injuryLog) {
        (r.inGame ? inGame : nonGame) += 1;
        EXPECT_GE(r.def, 0);
        EXPECT_GT(r.until, r.start);
    }
    // 2027-01-02 시점 이번 해(2027) 기록만 메모리에 남을 수 있으므로 거래 기록으로도 확인
    EXPECT_GT(CountTxn(u, TxnType::IlPlace, 2026), 10);
    (void)inGame;
    (void)nonGame;
}

TEST(Career_Year, RetirementsAndAging)
{
    const auto& a = *Year().start;
    const auto& b = *Year().u;
    EXPECT_GT(CountTxn(b, TxnType::Retire, 2026), 0);
    // 나이대별 핵심 능력치 평균 변화: 젊은 선수는 오르고 노장은 내린다
    double youngDelta = 0.0;
    double oldDelta = 0.0;
    int young = 0;
    int old = 0;
    for (std::size_t i = 0; i < a.State().people.size(); ++i) {
        const Person& p0 = a.State().people[i];
        const Person& p1 = b.State().people[i];
        if (p0.status != PlayerStatus::Active || p1.status == PlayerStatus::Retired) {
            continue;
        }
        const PlayerId id(static_cast<std::uint32_t>(i));
        const bool pitcher = a.Pack().players[i].role == domain::RegisteredRole::Pitcher;
        double d = 0.0;
        if (pitcher) {
            d = (p1.basePit[0] + p1.basePit[2]) - (p0.basePit[0] + p0.basePit[2]);
        } else {
            d = (p1.baseBat[1] + p1.baseBat[3]) - (p0.baseBat[1] + p0.baseBat[3]);
        }
        const int age = a.Age(id, 2026);
        if (age <= 23) {
            youngDelta += d;
            ++young;
        } else if (age >= 34) {
            oldDelta += d;
            ++old;
        }
    }
    ASSERT_GT(young, 20);
    ASSERT_GT(old, 5);
    EXPECT_GT(youngDelta / young, 0.5);
    EXPECT_LT(oldDelta / old, 0.0);
}

TEST(Career_Year, RetiredPlayersLeaveRosters)
{
    const auto& u = *Year().u;
    for (std::size_t i = 0; i < u.State().people.size(); ++i) {
        const Person& p = u.State().people[i];
        if (p.status == PlayerStatus::Retired) {
            EXPECT_FALSE(p.registered);
            EXPECT_FALSE(p.org.IsValid()) << u.Pack().players[i].nameKo;
            EXPECT_EQ(p.retiredYear, 2026);
        }
    }
}

TEST(Career_Year, StaffAllRolesFilled)
{
    const auto& u = *Year().u;
    for (TeamId t : u.Pack().TopTeams()) {
        int active = 0;
        for (const Staff& s : u.State().staff) {
            active += (s.team == t && !s.retired) ? 1 : 0;
        }
        EXPECT_GE(active, 9) << u.Pack().GetTeam(t).nameKo;
    }
}

} // namespace
