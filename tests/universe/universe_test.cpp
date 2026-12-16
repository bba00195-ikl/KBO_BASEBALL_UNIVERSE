#include "kbu/match/event_io.hpp"
#include "kbu/persist/event_codec.hpp"
#include "kbu/persist/save.hpp"
#include "kbu/stats/stats.hpp"
#include "kbu/universe/universe.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <set>

namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;

const std::filesystem::path kPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league";

std::filesystem::path TempFile(const std::string& name)
{
    const auto dir = std::filesystem::temp_directory_path() / "kbu_tests";
    std::filesystem::create_directories(dir);
    const auto p = dir / name;
    std::error_code ec;
    std::filesystem::remove(p, ec);
    for (int i = 1; i <= 5; ++i) {
        std::filesystem::path b = p;
        b += ".bak" + std::to_string(i);
        std::filesystem::remove(b, ec);
    }
    return p;
}

std::unique_ptr<Universe> MakeUniverse(std::uint64_t seed)
{
    auto r = Universe::Create(kPack, seed, 2026);
    KBU_ASSERT_MSG(r.Ok(), r.Ok() ? "" : r.GetError().message.c_str());
    return std::move(r).Value();
}

// 한 시즌 전체를 한 번만 돌려 여러 테스트가 공유한다.
struct SeasonFixture
{
    std::unique_ptr<Universe> u;
    std::vector<std::string> notices;
    SeasonFixture()
    {
        u = MakeUniverse(2026);
        auto st = u->AdvanceTo(Date::FromYmd(2026, 12, 31));
        KBU_ASSERT_MSG(st.Ok(), st.Ok() ? "" : st.GetError().message.c_str());
        notices = u->Notices();
    }
};

const SeasonFixture& Season()
{
    static const SeasonFixture f;
    return f;
}

const SeasonArchive& TopArchive(const UniverseState& s, int year = 2026)
{
    for (const auto& a : s.archives) {
        if (a.league == 0 && a.year == year) {
            return a;
        }
    }
    KBU_ASSERT_MSG(false, "1군 시즌 보관 기록 없음");
    return s.archives.front();
}

std::size_t TopArchiveCount(const UniverseState& s)
{
    return static_cast<std::size_t>(
        std::count_if(s.archives.begin(), s.archives.end(), [](const SeasonArchive& a) { return a.league == 0; }));
}

TEST(Universe_Create, InitialState)
{
    auto u = MakeUniverse(1);
    const auto& s = u->State();
    EXPECT_EQ(s.date, Date::FromYmd(2026, 1, 1));
    EXPECT_EQ(s.phase, Phase::Preseason);
    ASSERT_EQ(s.seasons.size(), 2u); // 1군 + 퓨처스
    EXPECT_EQ(s.seasons[1].rulesetId, "KBO_FUTURES_2026");
    EXPECT_EQ(s.seasons[0].rulesetId, "KBO_2026");
    EXPECT_EQ(s.seasons[0].postseasonRulesetId, "KBO_2026_POSTSEASON");
    EXPECT_EQ(s.seasons[0].schedule.size(), 720u);
    EXPECT_TRUE(u->CheckIntegrity(true).empty());
}

TEST(Universe_Create, MissingPackFails)
{
    EXPECT_FALSE(Universe::Create(kPack / "nope", 1, 2026).Ok());
}

TEST(Universe_Season, FullSeasonCompletes)
{
    const auto& f = Season();
    const auto& s = f.u->State();
    EXPECT_EQ(s.phase, Phase::Offseason);
    ASSERT_EQ(s.archives.size(), 2u); // 1군 + 퓨처스
    const SeasonArchive& a = TopArchive(s);
    EXPECT_EQ(a.year, 2026);
    EXPECT_TRUE(a.champion.IsValid());
    ASSERT_EQ(a.standings.size(), 10u);
    int games = 0;
    for (const auto& r : a.standings) {
        EXPECT_EQ(r.Games(), 144);
        games += r.Games();
    }
    EXPECT_EQ(games, 1440);
    // 우천 취소가 있었고 모두 재편성되어 치러졌다
    EXPECT_GT(s.seasons[0].rainouts, 10);
    for (const auto& g : s.seasons[0].schedule) {
        EXPECT_EQ(g.status, league::GameStatus::Final) << g.id.value;
    }
    // 포스트시즌: 와일드카드부터 한국시리즈까지
    const auto& series = s.seasons[0].series;
    ASSERT_EQ(series.size(), 4u);
    for (const auto& x : series) {
        EXPECT_TRUE(x.done);
    }
    EXPECT_EQ(series[3].winner, a.champion);
    EXPECT_GE(series[3].winsHigher == 4 || series[3].winsLower == 4, true);
    // 시드 1위는 한국시리즈 직행
    EXPECT_EQ(series[3].higher, a.standings[0].team);
    EXPECT_TRUE(f.u->CheckIntegrity(true).empty());
}

TEST(Universe_Season, PostseasonGamesFollowHomePattern)
{
    const auto& s = Season().u->State();
    const auto& def = Season().u->Pack().leagues[0];
    for (const auto& g : s.games) {
        if (g.type != league::GameType::Postseason || g.league != 0) {
            continue;
        }
        std::size_t r = 0;
        while (def.postseason.rounds[r].id != g.roundId) {
            ++r;
        }
        const auto& ser = s.seasons[0].series[r];
        const auto& pat = def.postseason.rounds[r].homePattern;
        const std::size_t k = static_cast<std::size_t>(g.seriesGame - 1);
        const char c = k < pat.size() ? pat[k] : pat.back();
        EXPECT_EQ(g.home, c == 'H' ? ser.higher : ser.lower) << g.roundId << " " << g.seriesGame;
        EXPECT_GT(g.date, s.seasons[0].regularEnd);
    }
}

TEST(Universe_Season, PitchersRestBetweenStarts)
{
    // 선발급(80구 이상) 투구 후 3일 휴식 이하 재등판, 50구 이상 후 이틀 안 재등판, 같은 날 두 번 등판은 드물어야 한다 (1군·퓨처스 합산)
    const auto& s = Season().u->State();
    std::vector<const GameRecord*> games;
    for (const auto& g : s.games) {
        games.push_back(&g);
    }
    std::stable_sort(games.begin(), games.end(), [](const GameRecord* a, const GameRecord* b) { return a->date < b->date; });
    std::map<std::uint32_t, std::vector<std::pair<Date, int>>> log;
    for (const GameRecord* g : games) {
        for (const auto& u : g->usage) {
            log[u.pitcher.value].push_back({g->date, u.pitches});
        }
    }
    // 예외는 출전 가능 투수가 5명 미만일 때의 긴급 투입뿐이라 드물어야 한다
    int outings = 0;
    int violations = 0;
    std::string example;
    for (const auto& [id, v] : log) {
        outings += static_cast<int>(v.size());
        for (std::size_t i = 1; i < v.size(); ++i) {
            const int gap = v[i].first - v[i - 1].first;
            const bool bad = (v[i - 1].second >= 80 && gap <= 4) || (v[i - 1].second >= 50 && gap <= 2) || gap == 0;
            if (bad) {
                ++violations;
                if (example.empty()) {
                    example = Season().u->Pack().players[id].nameKo + " " + v[i - 1].first.ToString() + "(" +
                              std::to_string(v[i - 1].second) + "구) → " + v[i].first.ToString() + "(" +
                              std::to_string(v[i].second) + "구)";
                }
            }
        }
    }
    EXPECT_LT(violations * 200, outings) << violations << " / " << outings << " 예: " << example;
}

TEST(Universe_Stats, LeagueReportSane)
{
    const auto& u = *Season().u;
    const auto& a = TopArchive(u.State());
    const stats::SeasonReport rep = stats::BuildSeasonReport(a.regular, u.StatsParams());
    const auto& L = rep.league;
    // 득점 기대값: 무사 만루 > 무사 주자 없음 > 2사 주자 없음
    EXPECT_GT(L.runExpectancy[7], L.runExpectancy[0]);
    EXPECT_GT(L.runExpectancy[0], L.runExpectancy[16]);
    EXPECT_NEAR(L.runExpectancy[0], 0.5, 0.25);
    // 선형 가중치 순서: 홈런 > 3루타 > 2루타 > 단타 > 볼넷 > 0 > 아웃
    const auto lw = [&](match::PaResult r) { return L.linearWeights[static_cast<std::size_t>(r)]; };
    EXPECT_GT(lw(match::PaResult::HomeRun), lw(match::PaResult::Triple));
    EXPECT_GT(lw(match::PaResult::Double), lw(match::PaResult::Single));
    EXPECT_GT(lw(match::PaResult::Single), lw(match::PaResult::Walk));
    EXPECT_GT(lw(match::PaResult::Walk), 0.0);
    EXPECT_LT(lw(match::PaResult::Strikeout), 0.0);
    EXPECT_NEAR(L.lgWoba, L.lgObp, 1e-9);
    EXPECT_GT(L.runsPerWin, 8.0);
    EXPECT_LT(L.runsPerWin, 13.0);
    EXPECT_EQ(L.teamGames, 144);
    // WAR 합: 팀 경기 수 × (0.5 - 대체 승률) 근처
    double war = 0.0;
    for (const auto& p : rep.players) {
        war += p.war;
    }
    EXPECT_NEAR(war, 1440 * (0.5 - 0.294), 1440 * 0.206 * 0.15);
    // 평균 대비 타격 득점 합 ≈ 파크 보정만큼만 0에서 벗어남
    double bat = 0.0;
    for (const auto& p : rep.players) {
        bat += p.battingRuns;
    }
    EXPECT_NEAR(bat, 0.0, 40.0);
}

TEST(Universe_Stats, SplitsAddUp)
{
    const auto& book = TopArchive(Season().u->State()).regular;
    for (const auto& [k, l] : book.Lines()) {
        const auto& sp = l.batSplits;
        const int pa = l.bat.pa;
        if (pa == 0) {
            continue;
        }
        auto at = [&](stats::Split s) { return sp[static_cast<std::size_t>(s)].pa; };
        EXPECT_EQ(at(stats::Split::Home) + at(stats::Split::Away), pa);
        EXPECT_EQ(at(stats::Split::VsLeft) + at(stats::Split::VsRight), pa);
        EXPECT_EQ(at(stats::Split::Inning1To3) + at(stats::Split::Inning4To6) + at(stats::Split::Inning7To9) +
                      at(stats::Split::InningExtra),
                  pa);
        int months = 0;
        int counts = 0;
        for (std::size_t i = 0; i < 9; ++i) {
            months += sp[static_cast<std::size_t>(stats::Split::MonthFirst) + i].pa;
        }
        for (std::size_t i = 0; i < 12; ++i) {
            counts += sp[static_cast<std::size_t>(stats::Split::CountFirst) + i].pa;
        }
        EXPECT_EQ(months, pa);
        EXPECT_EQ(counts, pa);
        int hits = 0;
        for (std::size_t i = 0; i < 12; ++i) {
            hits += sp[static_cast<std::size_t>(stats::Split::CountFirst) + i].h;
        }
        EXPECT_EQ(hits, l.bat.h);
    }
}

TEST(Universe_Stats, FieldingOutsMatchPitchingOuts)
{
    const auto& book = TopArchive(Season().u->State()).regular;
    // 각 수비 위치(P~RF)의 수비 아웃 합 = 투수 아웃 합 (구단별)
    std::map<std::uint32_t, int> pitOuts;
    std::map<std::pair<std::uint32_t, std::size_t>, int> posOuts;
    for (const auto& [k, l] : book.Lines()) {
        pitOuts[l.team.value] += l.pit.outs;
        for (std::size_t i = 0; i < 9; ++i) {
            posOuts[{l.team.value, i}] += l.fld.outs[i];
        }
    }
    for (const auto& [team, outs] : pitOuts) {
        for (std::size_t i = 0; i < 9; ++i) {
            EXPECT_EQ((posOuts[{team, i}]), outs) << team << " pos " << i;
        }
    }
}

TEST(Universe_Stats, LeadersQualified)
{
    const auto& u = *Season().u;
    const stats::SeasonReport rep = stats::BuildSeasonReport(TopArchive(u.State()).regular, u.StatsParams());
    auto avg = stats::Leaders(rep, u.StatsParams(), "avg", 10);
    ASSERT_TRUE(avg.Ok());
    ASSERT_EQ(avg.Value().size(), 10u);
    for (std::size_t i = 1; i < avg.Value().size(); ++i) {
        EXPECT_GE(avg.Value()[i - 1].value, avg.Value()[i].value);
    }
    for (const auto& e : avg.Value()) {
        EXPECT_GE(rep.Find(e.player)->bat.pa, 144 * 3.1);
    }
    auto era = stats::Leaders(rep, u.StatsParams(), "era", 5);
    ASSERT_TRUE(era.Ok());
    ASSERT_FALSE(era.Value().empty());
    EXPECT_LE(era.Value()[0].value, era.Value().back().value);
    EXPECT_FALSE(stats::Leaders(rep, u.StatsParams(), "nope", 5).Ok());
    // 결승타: 승리 팀 경기 수보다 적고 0보다 크다
    auto gw = stats::Leaders(rep, u.StatsParams(), "gwrbi", 1);
    ASSERT_TRUE(gw.Ok());
    EXPECT_GT(gw.Value()[0].value, 3.0);
}

TEST(Persist_Codec, RoundTripKeepsHash)
{
    const auto& s = Season().u->State();
    std::size_t raw = 0;
    std::size_t packed = 0;
    for (std::size_t i = 0; i < s.games.size(); i += 37) {
        auto ev = persist::UnpackEvents(s.games[i].eventBlob);
        ASSERT_TRUE(ev.Ok()) << ev.GetError().message;
        EXPECT_EQ(match::EventHash(ev.Value()), s.games[i].eventHash);
        const std::string enc = persist::EncodeEvents(ev.Value());
        auto dec = persist::DecodeEvents(enc);
        ASSERT_TRUE(dec.Ok());
        EXPECT_EQ(match::EventsToJsonl(dec.Value()), match::EventsToJsonl(ev.Value()));
        raw += match::EventsToJsonl(ev.Value()).size();
        packed += s.games[i].eventBlob.size();
    }
    EXPECT_LT(packed * 10, raw); // JSONL 대비 1/10 미만
}

TEST(Persist_Codec, RejectsCorruption)
{
    const auto& g = Season().u->State().games.front();
    auto ev = persist::UnpackEvents(g.eventBlob);
    ASSERT_TRUE(ev.Ok());
    std::string enc = persist::EncodeEvents(ev.Value());
    EXPECT_FALSE(persist::DecodeEvents(enc.substr(0, enc.size() / 2)).Ok());
    EXPECT_FALSE(persist::DecodeEvents(enc + "x").Ok());
    std::string bad = enc;
    bad[0] = 99;
    EXPECT_FALSE(persist::DecodeEvents(bad).Ok());
    EXPECT_FALSE(persist::UnpackEvents("not zstd").Ok());
}

TEST(Persist_Save, SaveLoadRoundTrip)
{
    auto& u = *Season().u;
    const auto file = TempFile("roundtrip.kbu");
    // Season() 은 const 지만 저장은 지난 시즌 경기를 메모리에서 내린다 — 이 시즌 경기는 그대로라 안전
    ASSERT_TRUE(persist::SaveUniverse(const_cast<Universe&>(u), file).Ok());
    auto l = persist::LoadUniverse(file);
    ASSERT_TRUE(l.Ok()) << l.GetError().message;
    const auto& a = u.State();
    const auto& b = l.Value()->State();
    EXPECT_EQ(a.date, b.date);
    EXPECT_EQ(a.phase, b.phase);
    EXPECT_EQ(a.hash, b.hash);
    EXPECT_EQ(a.nextGameId, b.nextGameId);
    EXPECT_EQ(a.games.size(), b.games.size());
    ASSERT_EQ(b.people.size(), a.people.size());
    for (std::size_t i = 0; i < a.people.size(); ++i) {
        EXPECT_EQ(b.people[i].fatigue, a.people[i].fatigue);
        EXPECT_EQ(b.people[i].baseBat, a.people[i].baseBat);
        EXPECT_EQ(b.people[i].status, a.people[i].status);
        EXPECT_EQ(b.people[i].history.size(), a.people[i].history.size());
    }
    EXPECT_EQ(b.staff.size(), a.staff.size());
    EXPECT_EQ(b.nextTxnId, a.nextTxnId);
    ASSERT_EQ(b.archives.size(), a.archives.size());
    EXPECT_EQ(TopArchive(b).champion, TopArchive(a).champion);
    EXPECT_EQ(TopArchive(b).regular.Lines().size(), TopArchive(a).regular.Lines().size());
    EXPECT_EQ(l.Value()->Season(0)->regularBook.League().runs, u.Season(0)->regularBook.League().runs);
    EXPECT_EQ(l.Value()->Season(1)->regularBook.League().runs, u.Season(1)->regularBook.League().runs);
    EXPECT_EQ(l.Value()->Season(0)->phase, u.Season(0)->phase);
    EXPECT_TRUE(l.Value()->CheckIntegrity(true).empty());
    EXPECT_TRUE(persist::CheckDatabase(file, true).empty());
    // 지난 경기 단건 조회
    auto g = persist::LoadGame(file, a.games[5].id);
    ASSERT_TRUE(g.Ok());
    EXPECT_EQ(g.Value().eventHash, a.games[5].eventHash);
}

TEST(Persist_Save, ContinueAfterLoadMatchesUninterrupted)
{
    // A: 6/15 까지 → 저장 → 불러오기 → 이듬해 개막 후 4/30 까지
    // B: 끊지 않고 같은 날까지
    const Date mid = Date::FromYmd(2026, 6, 15);
    const Date end = Date::FromYmd(2027, 4, 30);
    const auto file = TempFile("continue.kbu");
    auto a = MakeUniverse(99);
    ASSERT_TRUE(a->AdvanceTo(mid, {8}).Ok());
    ASSERT_TRUE(persist::SaveUniverse(*a, file).Ok());
    auto la = persist::LoadUniverse(file);
    ASSERT_TRUE(la.Ok()) << la.GetError().message;
    {
        const Status st = la.Value()->AdvanceTo(end, {8});
        ASSERT_TRUE(st.Ok()) << st.GetError().message;
    }
    ASSERT_TRUE(persist::SaveUniverse(*la.Value(), file).Ok()); // 시즌을 넘긴 증분 저장

    auto b = MakeUniverse(99);
    ASSERT_TRUE(b->AdvanceTo(end, {1}).Ok()); // 스레드 수도 다르게

    EXPECT_EQ(la.Value()->State().hash, b->State().hash);
    EXPECT_EQ(la.Value()->State().nextGameId, b->State().nextGameId);
    const auto sa = la.Value()->Standings(0);
    const auto sb = b->Standings(0);
    ASSERT_EQ(sa.size(), sb.size());
    for (std::size_t i = 0; i < sa.size(); ++i) {
        EXPECT_EQ(sa[i].team, sb[i].team);
        EXPECT_EQ(sa[i].wins, sb[i].wins);
    }
    ASSERT_EQ(TopArchiveCount(la.Value()->State()), 1u);
    EXPECT_EQ(TopArchive(la.Value()->State()).hash, TopArchive(b->State()).hash);
    // 선수 상태도 같다 (성장·부상·거래가 모두 결정론)
    ASSERT_EQ(la.Value()->State().people.size(), b->State().people.size());
    for (std::size_t i = 0; i < b->State().people.size(); ++i) {
        EXPECT_EQ(la.Value()->State().people[i].basePit, b->State().people[i].basePit) << i;
        EXPECT_EQ(la.Value()->State().people[i].registered, b->State().people[i].registered) << i;
    }
    EXPECT_EQ(la.Value()->State().nextTxnId, b->State().nextTxnId);
    // 두 번 저장한 파일을 다시 불러와도 같다
    auto again = persist::LoadUniverse(file);
    ASSERT_TRUE(again.Ok()) << again.GetError().message;
    EXPECT_EQ(again.Value()->State().hash, b->State().hash);
    EXPECT_TRUE(persist::CheckDatabase(file, true).empty());
    // 백업 파일
    std::filesystem::path bak = file;
    bak += ".bak1";
    EXPECT_TRUE(std::filesystem::exists(bak));
}

TEST(Persist_Save, RepeatedSavesKeepRescheduledGames)
{
    // 우천 재편성 경기는 작은 ID 로 나중에 치러진다 — 같은 시즌에 여러 번 저장해도 빠지면 안 된다
    const auto file = TempFile("repeat.kbu");
    auto u = MakeUniverse(2026);
    for (const Date d : {Date::FromYmd(2026, 5, 20), Date::FromYmd(2026, 7, 31), Date::FromYmd(2026, 12, 31)}) {
        ASSERT_TRUE(u->AdvanceTo(d).Ok());
        ASSERT_TRUE(persist::SaveUniverse(*u, file).Ok());
        auto l = persist::LoadUniverse(file);
        ASSERT_TRUE(l.Ok()) << l.GetError().message;
        const auto problems = l.Value()->CheckIntegrity(true);
        EXPECT_TRUE(problems.empty()) << d.ToString() << ": " << (problems.empty() ? "" : problems.front());
        u = std::move(l).Value();
    }
    EXPECT_GT(u->State().seasons[0].rainouts, 0);
    for (const auto& r : u->Standings(0)) {
        EXPECT_EQ(r.Games(), 144);
    }
    for (const auto& r : TopArchive(u->State()).standings) {
        EXPECT_EQ(r.Games(), 144);
    }
}

TEST(Persist_Save, DifferentSeedDiffers)
{
    auto a = MakeUniverse(5);
    auto b = MakeUniverse(6);
    ASSERT_TRUE(a->AdvanceTo(Date::FromYmd(2026, 4, 5)).Ok());
    ASSERT_TRUE(b->AdvanceTo(Date::FromYmd(2026, 4, 5)).Ok());
    EXPECT_NE(a->State().hash, b->State().hash);
}

TEST(Persist_Save, LoadRejectsBadFiles)
{
    EXPECT_FALSE(persist::LoadUniverse(TempFile("missing.kbu")).Ok());
    const auto junk = TempFile("junk.kbu");
    {
        auto db = persist::Database::Open(junk, true);
        ASSERT_TRUE(db.Ok());
        ASSERT_TRUE(db.Value()->Exec("CREATE TABLE x(a);").Ok());
    }
    EXPECT_FALSE(persist::LoadUniverse(junk).Ok());

    // 경기 표를 읽지 못하면 "치른 경기 없음"으로 넘어가지 않고 실패해야 한다
    const auto broken = TempFile("broken.kbu");
    auto u = MakeUniverse(7);
    ASSERT_TRUE(u->AdvanceTo(Date::FromYmd(2026, 4, 5)).Ok());
    ASSERT_TRUE(persist::SaveUniverse(*u, broken).Ok());
    ASSERT_TRUE(persist::LoadUniverse(broken).Ok());
    {
        auto db = persist::Database::Open(broken, false);
        ASSERT_TRUE(db.Ok());
        ASSERT_TRUE(db.Value()->Exec("DROP TABLE game;").Ok());
    }
    EXPECT_FALSE(persist::LoadUniverse(broken).Ok());
}

Status DummyMigration(persist::Database& db)
{
    return db.Exec("CREATE TABLE added_by_migration(x INTEGER);");
}

Status FailingMigration(persist::Database&)
{
    return MakeError(ErrorCode::Internal, "의도한 실패");
}

TEST(Persist_Migration, AppliesInOrderAndRollsBack)
{
    const auto file = TempFile("migrate.kbu");
    auto dbr = persist::Database::Open(file, true);
    ASSERT_TRUE(dbr.Ok());
    auto& db = *dbr.Value();
    ASSERT_TRUE(db.Exec("CREATE TABLE schema_version(version INTEGER); INSERT INTO schema_version VALUES (0);").Ok());
    const std::vector<persist::Migration> list = {{0, "dummy", DummyMigration}, {1, "fail", FailingMigration}};
    // 0 → 1 성공
    ASSERT_TRUE(persist::RunMigrations(db, 1, list).Ok());
    EXPECT_EQ(db.SchemaVersion().Value(), 1);
    EXPECT_TRUE(db.Exec("SELECT x FROM added_by_migration;").Ok());
    // 1 → 2 실패는 되돌린다
    EXPECT_FALSE(persist::RunMigrations(db, 2, list).Ok());
    EXPECT_EQ(db.SchemaVersion().Value(), 1);
    // 마이그레이션이 없는 버전
    EXPECT_FALSE(persist::RunMigrations(db, 5, {}).Ok());
    // 프로그램보다 새 버전
    EXPECT_FALSE(persist::RunMigrations(db, 0, list).Ok());
}

} // namespace
