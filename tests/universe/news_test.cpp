#include "kbu/persist/save.hpp"
#include "kbu/universe/news.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

// 통산 기록 순위와 구단 새 소식 (docs/20 7-9)
namespace {

using namespace kbu;
using namespace kbu::universe;
using calendar::Date;

const std::filesystem::path kData = std::filesystem::path(KBU_SOURCE_DIR) / "data";

std::string Text(const NewsDesk& d)
{
    std::string out;
    for (const NewsItem& n : d.Items()) {
        out += n.date.ToString() + "|" + std::to_string(static_cast<int>(n.kind)) + std::to_string(n.weight) + "|" + n.title + "|" + n.body + "\n";
    }
    return out;
}

// 시험 리그의 첫 타자와 첫 투수에게 기록 직전의 통산을 준다
std::shared_ptr<RealHistory> NearRecords(const Universe& u, PlayerId& batter, PlayerId& pitcher)
{
    auto real = std::make_shared<RealHistory>();
    const TeamId t = u.Pack().TopTeams()[0];
    for (const PlayerId id : u.OrgPlayers(t)) {
        if (!u.GetPerson(id).registered) {
            continue;
        }
        const bool arm = u.Pack().players[id.value].role == domain::RegisteredRole::Pitcher;
        CareerLine& c = real->players[id.value];
        if (arm) {
            c.pit.g = 499;
            c.pit.so = 999;
            pitcher = id;
        } else {
            c.bat.pa = 5000;
            c.bat.g = 1499;
            c.bat.h = 1999;
            batter = id;
        }
    }
    real->others.push_back({"옛 타자", "삼성", {}});
    real->others.back().line.bat.h = 2003;
    for (int i = 0; i < 12; ++i) {
        real->others.push_back({"옛 선수 " + std::to_string(i), "삼성", {}});
        real->others.back().line.bat.h = 1500 + i;
    }
    real->season["hr"] = {{"옛 거포", "삼성", 1, 1990}};
    return real;
}

TEST(News, RealHistoryFile)
{
    const auto pack = data::LoadPack(kData / "packs/kbo_2026");
    ASSERT_TRUE(pack.Ok());
    const auto real = LoadRealHistory(kData / "records/kbo_history.json", pack.Value());
    ASSERT_TRUE(real.Ok()) << real.GetError().message;
    EXPECT_GT(real.Value().players.size(), 600U);
    EXPECT_GT(real.Value().others.size(), 300U);
    const auto choi = pack.Value().FindPlayer("kbo:p75847"); // 최정
    ASSERT_TRUE(choi.has_value());
    EXPECT_EQ(RecordValue(real.Value().players.at(choi->value), RecordStat::HomeRuns), 538);
    EXPECT_EQ(real.Value().season.at("hr").front().value, 56);
    EXPECT_EQ(real.Value().season.at("hr").front().name, "이승엽");
    for (const char* key : {"h", "hr", "r", "rbi", "sb", "w", "so_p", "sv", "hld"}) {
        ASSERT_EQ(real.Value().season.count(key), 1U) << key;
        EXPECT_GE(real.Value().season.at(key).size(), 10U) << key;
    }
    EXPECT_FALSE(LoadRealHistory(kData / "records/none.json", pack.Value()).Ok());
    EXPECT_EQ(RecordText(RecordStat::Outs, 3000), "1000이닝");
}

// 구장을 새로 만들거나 홈구장을 바꿔도 예전 저장은 열리고, 선수 자료가 바뀌면 막는다
TEST(Save, StadiumChangeKeepsOldSaves)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "kbu_stadium_change";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy(kData / "packs/kbo_2026", root / "old", fs::copy_options::recursive);
    auto edit = [&](const char* dir, const char* name, const std::string& from, const std::string& to) {
        std::ifstream in(root / dir / name, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const auto at = text.find(from);
        ASSERT_NE(at, std::string::npos);
        text.replace(at, from.size(), to);
        std::ofstream(root / dir / name, std::ios::binary) << text;
    };
    edit("old", "teams.json", "\"homeStadium\": \"kbo:stadium_new_jamsil\"", "\"homeStadium\": \"kbo:stadium_jamsil\"");
    fs::copy(root / "old", root / "new", fs::copy_options::recursive);
    edit("new", "teams.json", "\"homeStadium\": \"kbo:stadium_jamsil\"", "\"homeStadium\": \"kbo:stadium_new_jamsil\"");
    edit("new", "stadiums.json", "{", "{ ");
    EXPECT_NE(persist::PackContentHash(root / "old"), persist::PackContentHash(root / "new"));
    EXPECT_EQ(persist::PackWorldHash(root / "old"), persist::PackWorldHash(root / "new"));

    const fs::path file = root / "a.kbu";
    auto made = Universe::Create(root / "old", 7, 0);
    ASSERT_TRUE(made.Ok());
    ASSERT_TRUE(persist::SaveUniverse(*made.Value(), file).Ok());
    persist::LoadOptions opt;
    opt.packDir = root / "new";
    {
        const auto moved = persist::LoadUniverse(file, opt);
        ASSERT_TRUE(moved.Ok()) << moved.GetError().message;
        const TeamId lg = moved.Value()->Pack().TopTeams()[0];
        EXPECT_EQ(moved.Value()->Pack().GetStadium(moved.Value()->Pack().GetTeam(lg).homeStadium).sourceId, "kbo:stadium_new_jamsil");
    }
    edit("new", "players.json", "{", "{ ");
    EXPECT_FALSE(persist::LoadUniverse(file, opt).Ok());
    fs::remove_all(root);
}

TEST(News, RealSeasonsFile)
{
    const auto pack = data::LoadPack(kData / "packs/kbo_2026");
    ASSERT_TRUE(pack.Ok());
    const auto r = LoadRealSeasons(kData / "records/kbo_years.json", pack.Value());
    ASSERT_TRUE(r.Ok()) << r.GetError().message;
    const RealSeasons& real = r.Value();
    ASSERT_EQ(real.batters.size(), 45U); // 1982~2026
    ASSERT_EQ(real.pitchers.size(), 45U);
    auto best = [&](const std::vector<RealSeasons::Line>& list, RecordStat s) {
        return *std::max_element(list.begin(), list.end(), [s](const auto& a, const auto& b) { return RecordValue(a.line, s) < RecordValue(b.line, s); });
    };
    const auto lee = best(real.batters.at(2003), RecordStat::HomeRuns);
    EXPECT_EQ(real.people[lee.person].name, "이승엽");
    EXPECT_EQ(lee.line.bat.hr, 56);
    EXPECT_EQ(real.teams[lee.team], "삼성");
    EXPECT_TRUE(lee.runs);
    EXPECT_FALSE(real.batters.at(1982).front().runs);
    EXPECT_EQ(real.people[best(real.pitchers.at(1983), RecordStat::Wins).person].name, "장명부");
    for (const auto& [year, list] : real.batters) {
        EXPECT_GT(list.size(), 100U) << year;
    }
    // 선수의 연도별 합이 통산 자료와 같다
    const auto history = LoadRealHistory(kData / "records/kbo_history.json", pack.Value());
    ASSERT_TRUE(history.Ok());
    int same = 0;
    for (const auto& [id, line] : history.Value().players) {
        CareerLine sum;
        const bool arm = line.pit.g > 0;
        for (const auto& l : real.Of(PlayerId(id), arm)) {
            sum.bat.Add(l.line.bat);
            sum.pit.Add(l.line.pit);
        }
        same += arm ? sum.pit.w == line.pit.w && sum.pit.outs == line.pit.outs && sum.pit.so == line.pit.so : sum.bat.h == line.bat.h && sum.bat.hr == line.bat.hr;
    }
    EXPECT_GE(same, static_cast<int>(history.Value().players.size()) * 98 / 100);
}

// 하루씩 반영해도, 나중에 한꺼번에 반영해도, 저장을 불러와 반영해도 같은 소식이 나온다
TEST(News, DailyAndBatchAgree)
{
    auto r = Universe::Create(kData / "packs/test_league", 77, 2026);
    ASSERT_TRUE(r.Ok());
    Universe& u = *r.Value();
    PlayerId batter;
    PlayerId pitcher;
    const auto real = NearRecords(u, batter, pitcher);
    NewsDesk daily(real);
    daily.Update(u);
    std::vector<NewsItem> preview;
    while (u.State().date < Date::FromYmd(2026, 12, 20)) {
        NewsDesk before = daily;
        const std::size_t n = u.State().games.size();
        ASSERT_TRUE(u.AdvanceTo(u.State().date.AddDays(1)).Ok());
        daily.Update(u);
        if (preview.empty() && u.State().games.size() > n && u.State().games[n].league == 0) {
            const GameRecord& g = u.State().games[n];
            preview = before.Preview(u, g, u.GameEvents(g).Value());
        }
    }
    NewsDesk batch(real);
    batch.Update(u);
    EXPECT_EQ(Text(daily), Text(batch));
    const auto file = std::filesystem::temp_directory_path() / "kbu_tests" / "news.kbu";
    std::filesystem::create_directories(file.parent_path());
    std::filesystem::remove(file); // 예전 시험의 저장 (다른 세계에는 덮어쓰지 않는다)
    const Status saved = persist::SaveUniverse(u, file);
    ASSERT_TRUE(saved.Ok()) << saved.GetError().message;
    const auto again = persist::LoadUniverse(file);
    ASSERT_TRUE(again.Ok());
    NewsDesk loaded(real);
    loaded.Update(*again.Value());
    EXPECT_EQ(Text(daily), Text(loaded));
    std::ofstream(file.parent_path() / "news.txt", std::ios::binary) << Text(daily); // 눈으로 볼 때

    // 통산 = 실제 기록 + 올해
    const stats::SeasonReport rep = stats::BuildSeasonReport(u.Season(0)->regularBook, u.StatsParams());
    for (const auto& [id, line] : real->players) {
        const stats::PlayerReport* now = rep.Find(PlayerId(id));
        EXPECT_EQ(RecordValue(daily.Career(PlayerId(id)), RecordStat::Hits), line.bat.h + (now != nullptr ? now->bat.h : 0));
        EXPECT_EQ(RecordValue(daily.Career(PlayerId(id)), RecordStat::Strikeouts), line.pit.so + (now != nullptr ? now->pit.so : 0));
    }
    auto has = [&](const std::string& part) {
        return std::any_of(daily.Items().begin(), daily.Items().end(), [&](const NewsItem& n) { return n.title.find(part) != std::string::npos; });
    };
    EXPECT_TRUE(has("통산 2000안타 달성"));
    EXPECT_TRUE(has("통산 1500경기 출장 달성"));
    EXPECT_TRUE(has("통산 1000탈삼진 달성"));
    EXPECT_TRUE(has("KBO 통산 최다 안타 신기록"));
    EXPECT_TRUE(has("KBO 한 시즌 최다 홈런 신기록"));
    EXPECT_TRUE(has("정규시즌 1위 확정"));
    EXPECT_TRUE(has("한국시리즈 우승"));
    EXPECT_TRUE(has("연승"));
    EXPECT_TRUE(has(", MVP"));
    EXPECT_TRUE(has("신인 드래프트에서"));

    // 순위: 많은 순, 같은 값은 같은 순위
    const auto top = daily.CareerTop(u, RecordStat::Hits, 20);
    ASSERT_EQ(top.size(), 20U);
    for (std::size_t i = 1; i < top.size(); ++i) {
        EXPECT_GE(top[i - 1].value, top[i].value);
        EXPECT_EQ(top[i - 1].value == top[i].value, top[i - 1].rank == top[i].rank);
    }
    EXPECT_TRUE(std::any_of(top.begin(), top.end(), [](const RecordRank& k) { return k.name == "옛 타자" && !k.player.IsValid(); }));
    const auto hr = daily.SeasonTop(u, RecordStat::HomeRuns, 5);
    ASSERT_EQ(hr.size(), 5U);
    EXPECT_EQ(hr.front().year, 2026);
    for (const RecordChase& c : daily.Chases(u, u.Pack().TopTeams()[0])) {
        EXPECT_GT(c.goal, c.value);
    }

    // 미리 보기는 그 경기 소식만 내고, 정식으로 반영한 것과 같다
    for (const NewsItem& p : preview) {
        EXPECT_TRUE(std::any_of(daily.Items().begin(), daily.Items().end(), [&](const NewsItem& n) { return n.title == p.title && n.game == p.game; })) << p.title;
    }

    // 해가 바뀌면: 올해 달성은 지난해 달성으로 남고, 통산은 그대로 이어진다
    const int hits = RecordValue(daily.Career(batter), RecordStat::Hits);
    const std::size_t count = daily.Achievements().size();
    ASSERT_TRUE(u.AdvanceTo(Date::FromYmd(2027, 1, 10)).Ok());
    daily.Update(u);
    EXPECT_EQ(RecordValue(daily.Career(batter), RecordStat::Hits), hits);
    EXPECT_EQ(daily.Achievements().size(), count);
    EXPECT_TRUE(std::all_of(daily.Achievements().begin(), daily.Achievements().end(), [](const Achievement& a) { return a.year == 2026; }));

    // 지난겨울 거래는 저장소에서 다시 읽어 보여 준다
    ASSERT_TRUE(persist::SaveUniverse(u, file).Ok());
    const auto deals = persist::LoadDeals(file, Date::FromYmd(2026, 11, 1));
    ASSERT_TRUE(deals.Ok());
    EXPECT_FALSE(deals.Value().empty());
    EXPECT_TRUE(std::all_of(deals.Value().begin(), deals.Value().end(), [](const Transaction& t) { return t.date >= Date::FromYmd(2026, 11, 1); }));
}

} // namespace
