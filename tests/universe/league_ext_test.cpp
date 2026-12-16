// 리그 확장과 부가 기능 (15 §7.5, §12.3, §12.4, 5단계 M4):
// 시상·올스타·국제대회, 에디터 변경 기록, 사용자 구단, 양대 리그(지구), 승강제, 사용자 리그
#include "kbu/persist/save.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;
namespace fs = std::filesystem;

const fs::path kPack = fs::path(KBU_SOURCE_DIR) / "data/packs/test_league";

fs::path TempDir(const std::string& name)
{
    const fs::path d = fs::temp_directory_path() / "kbu_tests" / name;
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

std::string ReadText(const fs::path& f)
{
    std::ifstream in(f, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void WriteText(const fs::path& f, const std::string& s)
{
    std::ofstream out(f, std::ios::binary);
    out << s;
}

// test_league 를 복사해 1군 리그 정의만 바꾼 팩을 만든다
fs::path PackVariant(const std::string& name, const std::string& firstLeaguesJson, const std::string& promotionJson)
{
    const fs::path d = TempDir(name);
    fs::copy(kPack, d, fs::copy_options::recursive);
    std::string leagues = ReadText(d / "leagues.json");
    const auto a = leagues.find("  {\n   \"id\": \"test:league_first\"");
    const auto b = leagues.find("  {\n   \"id\": \"test:league_futures\"");
    KBU_ASSERT(a != std::string::npos && b != std::string::npos);
    leagues = leagues.substr(0, a) + firstLeaguesJson + leagues.substr(b);
    WriteText(d / "leagues.json", leagues);
    if (!promotionJson.empty()) {
        std::string lp = ReadText(d / "league_params.json");
        const auto pos = lp.find("\"tournaments\"");
        KBU_ASSERT(pos != std::string::npos);
        lp.insert(pos, promotionJson + ",\n  ");
        WriteText(d / "league_params.json", lp);
    }
    return d;
}

int CountTxn(const Universe& u, TxnType type)
{
    int n = 0;
    for (const auto& t : u.State().txns) {
        n += t.type == type ? 1 : 0;
    }
    return n;
}

struct SeasonFixture
{
    std::unique_ptr<Universe> u; // 2026 시즌 종료 (오프시즌)
    SeasonFixture()
    {
        auto a = Universe::Create(kPack, 404, 2026);
        KBU_ASSERT(a.Ok());
        u = std::move(a).Value();
        auto st = u->AdvanceToPhase(Phase::Offseason);
        KBU_ASSERT_MSG(st.Ok(), st.Ok() ? "" : st.GetError().message.c_str());
    }
};

const SeasonFixture& Season1()
{
    static const SeasonFixture f;
    return f;
}

// ---------- 시상·올스타 ----------

TEST(LeagueExt_Awards, AllCategoriesAwardedOnce)
{
    const Universe& u = *Season1().u;
    std::map<AwardType, int> n;
    std::set<std::string> titles;
    for (const AwardRecord& a : u.State().awards) {
        if (a.league != 0 || a.year != 2026) {
            continue;
        }
        ++n[a.type];
        if (a.type == AwardType::Title) {
            titles.insert(a.key);
        }
        ASSERT_TRUE(a.player.IsValid());
    }
    EXPECT_EQ(n[AwardType::Mvp], 1);
    EXPECT_LE(n[AwardType::Rookie], 1);
    EXPECT_EQ(n[AwardType::GoldenGlove], 10); // 투수·포수·내야 4·외야 3·지명
    EXPECT_GE(n[AwardType::Defense], 8);
    EXPECT_EQ(n[AwardType::KsMvp], 1);
    EXPECT_EQ(n[AwardType::AllStarMvp], 1);
    EXPECT_EQ(n[AwardType::HrDerby], 1);
    for (const char* k : {"avg", "hr", "rbi", "w", "era", "sv"}) {
        EXPECT_TRUE(titles.count(k)) << k;
    }
    // 한국시리즈 MVP 는 우승 구단 선수
    const LeagueSeason* ls = u.Season(0);
    ASSERT_NE(ls, nullptr);
    for (const AwardRecord& a : u.State().awards) {
        if (a.type == AwardType::KsMvp) {
            EXPECT_EQ(a.team, ls->champion);
        }
    }
}

TEST(LeagueExt_Awards, AllStarRostersFromBothGroups)
{
    const Universe& u = *Season1().u;
    ASSERT_EQ(u.State().allStars.size(), 1u);
    const AllStarResult& x = u.State().allStars.front();
    const auto groups = const_cast<Universe&>(u).LeagueSettings().allStarGroups; // 비어 있으면 반분
    (void)groups;
    std::set<std::uint32_t> seen;
    for (int g = 0; g < 2; ++g) {
        EXPECT_EQ(x.rosters[g].size(), static_cast<std::size_t>(u.LeagueSettings().p.allStarRosterSize));
        for (PlayerId id : x.rosters[g]) {
            EXPECT_TRUE(seen.insert(id.value).second) << "중복 선발";
        }
    }
    EXPECT_FALSE(x.runs[0] == x.runs[1] && x.runs[0] == 0);
}

TEST(LeagueExt_Awards, SaveRoundTripKeepsAwards)
{
    const Universe& u = *Season1().u;
    const auto file = TempDir("awards_rt") / "a.kbu";
    ASSERT_TRUE(persist::SaveUniverse(const_cast<Universe&>(u), file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << (l.Ok() ? "" : l.GetError().message);
    const Universe& v = *l.Value();
    ASSERT_EQ(v.State().awards.size(), u.State().awards.size());
    for (std::size_t i = 0; i < u.State().awards.size(); ++i) {
        EXPECT_EQ(v.State().awards[i].player, u.State().awards[i].player);
        EXPECT_EQ(v.State().awards[i].key, u.State().awards[i].key);
    }
    EXPECT_EQ(v.State().allStars.size(), u.State().allStars.size());
    EXPECT_EQ(v.State().tournaments.size(), u.State().tournaments.size());
    // 연도별 오버롤: 시즌이 끝날 때 현역 전원에게 한 줄씩
    std::size_t rows = 0;
    for (std::size_t i = 0; i < u.State().people.size(); ++i) {
        const auto& a = u.State().people[i].ovrHistory;
        const auto& b = v.State().people[i].ovrHistory;
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t k = 0; k < a.size(); ++k) {
            EXPECT_EQ(a[k].year, 2026);
            EXPECT_EQ(a[k].ovr, b[k].ovr);
            EXPECT_GE(a[k].ovr, 40);
            EXPECT_LE(a[k].ovr, 99);
        }
        EXPECT_LE(a.size(), 1u);
        rows += a.size();
    }
    EXPECT_GT(rows, 600u);
    const auto peek = persist::PeekSave(file);
    ASSERT_TRUE(peek.Ok());
    EXPECT_EQ(peek.Value().date, u.State().date.ToString());
    EXPECT_FALSE(persist::PeekSave(file.parent_path() / "none.kbu").Ok());
}

// ---------- 국제대회 ----------

TEST(LeagueExt_International, GoldMedalExemptsPendingPlayers)
{
    auto a = Universe::Create(kPack, 31, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    TournamentDef d;
    d.id = "TEST_GAMES";
    d.nameKo = "시험 대회";
    d.maxAge = 0;
    d.exemptionOnGold = true;
    d.opponents = {{"약팀 A", 10.0}, {"약팀 B", 10.0}, {"약팀 C", 10.0}}; // 반드시 금메달
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 9, 1)).Ok());
    u.RunTournamentForTest(d, Date::FromYmd(2026, 9, 1));
    ASSERT_FALSE(u.State().tournaments.empty());
    const TournamentResult& r = u.State().tournaments.back();
    EXPECT_EQ(r.medal, 1);
    EXPECT_EQ(static_cast<int>(r.roster.size()), static_cast<int>(u.LeagueSettings().p.intlRosterSize));
    std::map<std::uint32_t, int> perTeam;
    for (PlayerId id : r.roster) {
        const Person& p = u.State().people[id.value];
        EXPECT_EQ(p.military == data::MilitaryStatus::Pending, false) << "금메달 미필 선수는 특례";
        ++perTeam[p.org.value];
    }
    for (const auto& [t, n] : perTeam) {
        EXPECT_LE(n, static_cast<int>(u.LeagueSettings().p.intlTeamCap));
    }
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// ---------- 에디터 ----------

TEST(LeagueExt_Editor, ChangesAreRecordedAndSurviveReload)
{
    auto a = Universe::Create(kPack, 12, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const PlayerId pid(5);
    const std::string pname = u.Pack().players[pid.value].sourceId;
    const int before = u.State().people[pid.value].baseBat[static_cast<std::size_t>(domain::BatAttr::PowR)];
    ASSERT_TRUE(u.ApplyEdit("player", pname, "bat.POW_R", "88").Ok());
    EXPECT_EQ(u.State().people[pid.value].baseBat[static_cast<std::size_t>(domain::BatAttr::PowR)], 88);
    EXPECT_FALSE(u.ApplyEdit("player", pname, "bat.POW_R", "150").Ok()); // 범위 오류는 거부
    EXPECT_FALSE(u.ApplyEdit("player", pname, "bat.NOPE", "50").Ok());
    const std::string team = u.Pack().teams[0].sourceId;
    ASSERT_TRUE(u.ApplyEdit("team", team, "nameKo", "편집 구단").Ok());
    ASSERT_TRUE(u.ApplyEdit("rule", "", "roster.activeMax", "30").Ok());
    EXPECT_EQ(u.TopRules().roster.activeMax, 30);
    EXPECT_FALSE(u.ApplyEdit("rule", "", "roster.noSuchKey", "1").Ok()); // 알 수 없는 규정 키 → 되돌림
    EXPECT_EQ(u.TopRules().roster.activeMax, 30);
    EXPECT_EQ(CountTxn(u, TxnType::EditorChange), 3);
    // 변경 전·후 값이 기록된다
    bool found = false;
    for (const auto& e : u.State().edits) {
        if (e.field == "bat.POW_R") {
            EXPECT_EQ(e.before, std::to_string(before));
            EXPECT_EQ(e.after, "88");
            found = true;
        }
    }
    EXPECT_TRUE(found);
    const auto file = TempDir("editor") / "e.kbu";
    ASSERT_TRUE(persist::SaveUniverse(u, file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << (l.Ok() ? "" : l.GetError().message);
    Universe& v = *l.Value();
    EXPECT_EQ(v.Pack().teams[0].nameKo, "편집 구단");
    EXPECT_EQ(v.TopRules().roster.activeMax, 30);
    EXPECT_EQ(v.State().people[pid.value].baseBat[static_cast<std::size_t>(domain::BatAttr::PowR)], 88);
    ASSERT_TRUE(v.AdvanceDays(100).Ok());
    EXPECT_TRUE(v.CheckIntegrity(true).empty());
}

TEST(LeagueExt_Editor, EditFileAppliesInOrderAndStopsOnError)
{
    auto a = Universe::Create(kPack, 13, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const fs::path f = TempDir("editfile") / "c.json";
    const std::string p0 = u.Pack().players[3].sourceId;
    WriteText(f, "{\"changes\": [{\"target\": \"player\", \"id\": \"" + p0 + "\", \"field\": \"morale\", \"value\": 90},"
                 " {\"target\": \"player\", \"id\": \"" + p0 + "\", \"field\": \"nope\", \"value\": 1}]}");
    auto r = u.ApplyEditFile(f);
    EXPECT_FALSE(r.Ok());
    EXPECT_EQ(u.State().people[3].morale, 90); // 앞의 1건은 적용
    EXPECT_EQ(u.State().edits.size(), 1u);
}

// ---------- 사용자 구단 ----------

TEST(LeagueExt_User, DelegationAndCommands)
{
    auto a = Universe::Create(kPack, 21, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams().front();
    EXPECT_FALSE(u.UserCommandRun(team, "delegate", {"roster", "user"}).Ok()); // 사용자 구단 지정 전
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"roster", "user"}).Ok());
    EXPECT_TRUE(u.UserCommandRun(team, "delegate", {"game", "user"}).Ok()); // 6단계 M3: 경기 운영 사용자 가능
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"game", "ai"}).Ok());
    EXPECT_FALSE(u.AiHandles(team, 0));
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 5, 1)).Ok());
    // 등록 선수 1명 말소 → 다음 날 AI 가 다시 올리지 않는다 (엔트리 부족이 아니면)
    PlayerId off;
    for (PlayerId id : u.OrgPlayers(team)) {
        const Person& p = u.State().people[id.value];
        if (p.registered && u.Pack().players[id.value].role == domain::RegisteredRole::Fielder) {
            off = id;
        }
    }
    ASSERT_TRUE(off.IsValid());
    auto r = u.UserCommandRun(team, "deregister", {u.Pack().players[off.value].sourceId});
    ASSERT_TRUE(r.Ok()) << (r.Ok() ? "" : r.GetError().message);
    ASSERT_TRUE(u.AdvanceDays(3).Ok());
    EXPECT_FALSE(u.State().people[off.value].registered);
    // 트레이드 제안은 상대 AI 가 판단 (수락이든 거절이든 결과 문구, 정원·규정 위반 없음)
    const TeamId other = u.Pack().TopTeams().back();
    PlayerId mine;
    PlayerId theirs;
    for (PlayerId id : u.OrgPlayers(team)) {
        if (u.Pack().players[id.value].origin == domain::Origin::Domestic && u.State().people[id.value].status == PlayerStatus::Active && !mine.IsValid()) {
            mine = id;
        }
    }
    for (PlayerId id : u.OrgPlayers(other)) {
        if (u.Pack().players[id.value].origin == domain::Origin::Domestic && u.State().people[id.value].status == PlayerStatus::Active) {
            theirs = id;
        }
    }
    auto tr = u.UserCommandRun(team, "trade", {u.Pack().teams[other.value].sourceId, u.Pack().players[mine.value].sourceId,
                                               u.Pack().players[theirs.value].sourceId});
    EXPECT_TRUE(tr.Ok()) << (tr.Ok() ? "" : tr.GetError().message);
    EXPECT_GE(CountTxn(u, TxnType::UserCommand), 2); // 지정·위임 (말소는 말소 거래, 트레이드는 결과에 따라)
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// 지명을 직접 맡으면 지원자가 미리 공개되고 희망 순서대로 뽑는다. 공개해도 지원자는 AI 세계와 같다.
TEST(LeagueExt_User, DraftClassOpensEarlyForUser)
{
    auto a = Universe::Create(kPack, 21, 2026);
    auto b = Universe::Create(kPack, 21, 2026);
    ASSERT_TRUE(a.Ok() && b.Ok());
    Universe& u = *a.Value();
    Universe& v = *b.Value();
    const TeamId team = u.Pack().TopTeams().front();
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"draft", "user"}).Ok());
    const Date day = u.NextDraftDay();
    ASSERT_TRUE(u.AdvanceTo(day.AddDays(-5)).Ok());
    ASSERT_TRUE(v.AdvanceTo(day.AddDays(-5)).Ok());
    EXPECT_TRUE(v.DraftPool().empty());
    const std::vector<PlayerId> pool = u.DraftPool();
    ASSERT_FALSE(pool.empty());
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
    const auto file = TempDir("draftclass") / "d.kbu"; // 공개된 뒤 저장·불러오기
    ASSERT_TRUE(persist::SaveUniverse(u, file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << (l.Ok() ? "" : l.GetError().message);
    Universe& w = *l.Value();
    EXPECT_EQ(w.DraftPool().size(), pool.size());
    const PlayerId want = pool.back();
    const std::string key = w.Pack().players[want.value].sourceId;
    EXPECT_FALSE(w.UserCommandRun(team, "sign", {key}).Ok()); // 지명으로만
    ASSERT_TRUE(w.UserCommandRun(team, "draftlist", {key}).Ok());
    ASSERT_TRUE(w.AdvanceTo(day.AddDays(1)).Ok());
    ASSERT_TRUE(v.AdvanceTo(day.AddDays(1)).Ok());
    EXPECT_TRUE(w.DraftPool().empty());
    const Person& p = w.State().people[want.value];
    // 앞 순번 구단이 먼저 뽑았을 수 있다. 남아 있었다면 우리 1라운드 지명이다.
    if (p.draftTeam == team) {
        EXPECT_EQ(p.draftRound, 1);
    } else {
        EXPECT_TRUE(p.draftTeam.IsValid());
    }
    EXPECT_TRUE(std::as_const(w).User(team)->draftList.empty());
    ASSERT_EQ(w.Pack().players.size(), v.Pack().players.size());
    EXPECT_EQ(w.Pack().players[want.value].nameKo, v.Pack().players[want.value].nameKo);
    EXPECT_EQ(w.State().people[want.value].baseBat, v.State().people[want.value].baseBat);
    EXPECT_TRUE(w.CheckIntegrity(true).empty());
}

// 신인은 OVR 80 까지, 10년에 한 번꼴로 특급 신인 한 명
TEST(LeagueExt_Draft, OverallCapAndGenerationalProspect)
{
    int years = 0;
    int last = 0;
    for (int y = 2030; y < 2430; ++y) {
        if (Universe::GenerationalYear(7, y)) {
            EXPECT_TRUE(last == 0 || (y - last >= 5 && y - last <= 15)) << last << " " << y;
            last = y;
            ++years;
        }
    }
    EXPECT_EQ(years, 40);
    for (const bool special : {false, true}) {
        std::uint64_t seed = 1;
        while (Universe::GenerationalYear(seed, 2026) != special) {
            ++seed;
        }
        auto r = Universe::Create(kPack, seed, 2026);
        ASSERT_TRUE(r.Ok());
        Universe& u = *r.Value();
        const TeamId team = u.Pack().TopTeams().front();
        ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
        ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"draft", "user"}).Ok());
        ASSERT_TRUE(u.AdvanceTo(u.NextDraftDay().AddDays(-5)).Ok());
        int high = 0;
        int best = 0;
        for (const PlayerId id : u.DraftPool()) {
            best = std::max(best, u.Overall(id));
            high += u.Overall(id) > 80 ? 1 : 0;
        }
        EXPECT_EQ(high, special ? 1 : 0);
        EXPECT_TRUE(special ? best >= 88 : best <= 80) << best;
        EXPECT_TRUE(u.CheckIntegrity(true).empty());
    }
}

// 연봉 협상 중 제시, FA 는 제시로만 계약, 다음 해로 제시액이 넘어가지 않는다
TEST(LeagueExt_User, SalaryOfferAndFreeAgentRules)
{
    auto a = Universe::Create(kPack, 33, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    const TeamId team = u.Pack().TopTeams().front();
    ASSERT_TRUE(u.UserCommandRun(team, "control", {"on"}).Ok());
    ASSERT_TRUE(u.UserCommandRun(team, "delegate", {"contract", "user"}).Ok());
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 11, 15)).Ok());
    int filed = 0;
    for (std::size_t i = 0; i < u.State().people.size(); ++i) {
        const Person& p = u.State().people[i];
        if (p.status == PlayerStatus::FreeAgent && p.econ.faFiled) {
            ++filed;
            EXPECT_FALSE(u.UserCommandRun(team, "sign", {u.Pack().players[i].sourceId}).Ok());
        }
    }
    EXPECT_GT(filed, 0);
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 12, 2)).Ok());
    PlayerId talk;
    for (PlayerId id : u.OrgPlayers(team)) {
        const Person& p = u.State().people[id.value];
        if (p.econ.demand > p.econ.offer && !p.developmental && p.status == PlayerStatus::Active) {
            talk = id;
        }
    }
    ASSERT_TRUE(talk.IsValid());
    const Money demand = u.State().people[talk.value].econ.demand;
    ASSERT_TRUE(u.UserCommandRun(team, "offer", {u.Pack().players[talk.value].sourceId, std::to_string(demand)}).Ok());
    EXPECT_EQ(u.State().people[talk.value].econ.offer, demand);
    EXPECT_TRUE(std::as_const(u).User(team)->offers.empty());
    ASSERT_TRUE(u.AdvanceDays(1).Ok());
    EXPECT_EQ(u.State().people[talk.value].econ.contract.SalaryFor(2027), demand); // 요구액을 다 주면 다음 날 계약
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// ---------- 양대 리그 (지구) ----------

const char* kTwoDivisions = R"(  {
   "id": "test:league_first",
   "nameKo": "가상 프로야구 양대 리그",
   "level": "first",
   "rulesetPrefix": "KBO_",
   "postseasonRulesetSuffix": "_POSTSEASON",
   "teams": [
    "test:team_blue_hawks", "test:team_seagulls", "test:team_thunders", "test:team_stars", "test:team_phoenix",
    "test:team_blazes", "test:team_mariners", "test:team_mountaineers", "test:team_orcas", "test:team_falcons"
   ],
   "divisions": [
    {"nameKo": "드림리그", "teams": ["test:team_blue_hawks", "test:team_seagulls", "test:team_thunders", "test:team_stars", "test:team_phoenix"]},
    {"nameKo": "매직리그", "teams": ["test:team_blazes", "test:team_mariners", "test:team_mountaineers", "test:team_orcas", "test:team_falcons"]}
   ],
   "standings": {"tiebreakGameRanks": [], "tiebreakers": ["HEAD_TO_HEAD_WINPCT", "HEAD_TO_HEAD_RUNS", "PREV_SEASON_RANK"]},
   "postseason": {
    "rounds": [
     {"id": "D1", "nameKo": "드림리그 PO", "slots": ["div:0:1", "div:0:2"], "winsNeeded": 3, "higherStartWins": 0, "maxGames": 5,
      "tieAdvancesHigher": false, "homePattern": "HHAAH"},
     {"id": "D2", "nameKo": "매직리그 PO", "slots": ["div:1:1", "div:1:2"], "winsNeeded": 3, "higherStartWins": 0, "maxGames": 5,
      "tieAdvancesHigher": false, "homePattern": "HHAAH"},
     {"id": "KS", "nameKo": "한국시리즈", "slots": ["winner:D1", "winner:D2"], "winsNeeded": 4, "higherStartWins": 0, "maxGames": 7,
      "tieAdvancesHigher": false, "homePattern": "HHAAAHH"}
    ]
   }
  },
)";

TEST(LeagueExt_Leagues, TwoDivisionLeagueSeasonCompletes)
{
    const fs::path pack = PackVariant("two_div", kTwoDivisions, "");
    auto a = Universe::Create(pack, 55, 2026);
    ASSERT_TRUE(a.Ok()) << (a.Ok() ? "" : a.GetError().message);
    Universe& u = *a.Value();
    ASSERT_TRUE(u.AdvanceToPhase(Phase::Offseason).Ok());
    const LeagueSeason* ls = u.Season(0);
    ASSERT_NE(ls, nullptr);
    EXPECT_EQ(ls->divisions.size(), 2u);
    EXPECT_TRUE(ls->champion.IsValid());
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}

// ---------- 승강제 ----------

const char* kTwoTiers = R"(  {
   "id": "test:league_first",
   "nameKo": "1부 리그",
   "level": "first",
   "rulesetPrefix": "KBO_",
   "postseasonRulesetSuffix": "_POSTSEASON",
   "teams": ["test:team_blue_hawks", "test:team_seagulls", "test:team_thunders", "test:team_stars", "test:team_phoenix"],
   "standings": {"tiebreakGameRanks": [], "tiebreakers": ["HEAD_TO_HEAD_WINPCT", "HEAD_TO_HEAD_RUNS", "PREV_SEASON_RANK"]},
   "postseason": {"rounds": [{"id": "F1", "nameKo": "1부 결승", "slots": ["seed:1", "seed:2"], "winsNeeded": 4,
      "higherStartWins": 0, "maxGames": 7, "tieAdvancesHigher": false, "homePattern": "HHAAAHH"}]}
  },
  {
   "id": "test:league_second",
   "nameKo": "2부 리그",
   "level": "first",
   "rulesetPrefix": "KBO_",
   "postseasonRulesetSuffix": "_POSTSEASON",
   "teams": ["test:team_blazes", "test:team_mariners", "test:team_mountaineers", "test:team_orcas", "test:team_falcons"],
   "standings": {"tiebreakGameRanks": [], "tiebreakers": ["HEAD_TO_HEAD_WINPCT", "HEAD_TO_HEAD_RUNS", "PREV_SEASON_RANK"]},
   "postseason": {"rounds": [{"id": "F2", "nameKo": "2부 결승", "slots": ["seed:1", "seed:2"], "winsNeeded": 4,
      "higherStartWins": 0, "maxGames": 7, "tieAdvancesHigher": false, "homePattern": "HHAAAHH"}]}
  },
)";

TEST(LeagueExt_Leagues, PromotionSwapsBottomAndTop)
{
    const fs::path pack = PackVariant(
        "promotion", kTwoTiers,
        R"("promotion": [{"upper": "test:league_first", "lower": "test:league_second", "count": 1, "lowerBroadcastShare": 0.5}])");
    auto a = Universe::Create(pack, 66, 2026);
    ASSERT_TRUE(a.Ok()) << (a.Ok() ? "" : a.GetError().message);
    Universe& u = *a.Value();
    ASSERT_TRUE(u.AdvanceToPhase(Phase::Offseason).Ok());
    const auto standings1 = u.Standings(0);
    const auto standings2 = u.Standings(1);
    const TeamId relegated = standings1.back().team;
    const TeamId promoted = standings2.front().team;
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2027, 1, 2)).Ok());
    EXPECT_EQ(u.LeagueOf(relegated), 1);
    EXPECT_EQ(u.LeagueOf(promoted), 0);
    EXPECT_EQ(CountTxn(u, TxnType::LeagueChange), 2);
    const LeagueSeason* s0 = u.Season(0);
    ASSERT_NE(s0, nullptr);
    EXPECT_NE(std::find(s0->teams.begin(), s0->teams.end(), promoted), s0->teams.end());
    // 저장 후에도 소속 유지, 이어서 한 시즌 무결성
    const auto file = TempDir("promotion_save") / "p.kbu";
    ASSERT_TRUE(persist::SaveUniverse(u, file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << (l.Ok() ? "" : l.GetError().message);
    EXPECT_EQ(l.Value()->LeagueOf(promoted), 0);
    ASSERT_TRUE(l.Value()->AdvanceToPhase(Phase::Offseason).Ok());
    EXPECT_TRUE(l.Value()->CheckIntegrity(true).empty());
}

// ---------- 사용자 리그 ----------

TEST(LeagueExt_Leagues, UserLeagueCloneAndMoveTeams)
{
    const fs::path pack = PackVariant("user_league", kTwoTiers, "");
    auto a = Universe::Create(pack, 77, 2026);
    ASSERT_TRUE(a.Ok()) << (a.Ok() ? "" : a.GetError().message);
    Universe& u = *a.Value();
    ASSERT_TRUE(u.ApplyEdit("league", "", "create", "test:league_second|3부 리그").Ok());
    ASSERT_EQ(u.Pack().leagues.size(), 4u);
    const std::string newId = u.Pack().leagues.back().sourceId;
    // 2부 리그에서 2팀을 3부로 (다음 시즌부터)
    const TeamId t1 = u.Pack().leagues[1].teams[0];
    const TeamId t2 = u.Pack().leagues[1].teams[1];
    ASSERT_TRUE(u.ApplyEdit("league", newId, "addTeam", u.Pack().teams[t1.value].sourceId).Ok());
    ASSERT_TRUE(u.ApplyEdit("league", newId, "addTeam", u.Pack().teams[t2.value].sourceId).Ok());
    EXPECT_FALSE(u.ApplyEdit("league", newId, "addTeam", "test:team_military").Ok()); // 등급이 다름
    const auto file = TempDir("user_league_save") / "u.kbu";
    ASSERT_TRUE(persist::SaveUniverse(u, file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << (l.Ok() ? "" : l.GetError().message);
    Universe& v = *l.Value();
    ASSERT_EQ(v.Pack().leagues.size(), 4u);
    ASSERT_TRUE(v.AdvanceTo(Date::FromYmd(2027, 1, 2)).Ok());
    const LeagueSeason* s3 = v.Season(3);
    ASSERT_NE(s3, nullptr);
    EXPECT_EQ(s3->teams.size(), 2u);
    ASSERT_TRUE(v.AdvanceToPhase(Phase::Offseason).Ok());
    EXPECT_TRUE(v.Season(3)->champion.IsValid());
    EXPECT_TRUE(v.CheckIntegrity(true).empty());
}

// ---------- 월간 성적 반영 (15 §24) ----------

TEST(LeagueExt_Form, MonthlyFormIsZeroSumAndMovesPlayers)
{
    auto a = Universe::Create(kPack, 88, 2026);
    ASSERT_TRUE(a.Ok());
    Universe& u = *a.Value();
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 7, 31)).Ok());
    const std::vector<Person> before = u.State().people;
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2026, 8, 2)).Ok()); // 8월 1일 처리 뒤: 7월 성적 반영 (같은 날 월간 성장은 평균 0 노이즈 + 젊은 선수 상승 → 30세 이상만 본다)
    double sum = 0.0;
    int moved = 0;
    int n = 0;
    for (std::size_t i = 0; i < before.size(); ++i) {
        const auto k = static_cast<std::size_t>(domain::BatAttr::Eye);
        const int d = u.State().people[i].baseBat[k] - before[i].baseBat[k];
        if (u.Pack().players[i].role == domain::RegisteredRole::Pitcher || before[i].status != PlayerStatus::Active ||
            u.Age(PlayerId(static_cast<std::uint32_t>(i)), 2026) < 30) {
            continue;
        }
        ++n;
        sum += d;
        moved += d != 0 ? 1 : 0;
    }
    ASSERT_GT(n, 40);
    EXPECT_GT(moved, 5);                        // 성적에 따라 실제로 움직인다
    EXPECT_LT(std::abs(sum / moved), 0.6);      // 오르고 내림이 대체로 균형 (리그 전체가 부풀지 않음)
    EXPECT_TRUE(u.CheckIntegrity(true).empty());
}
} // namespace
