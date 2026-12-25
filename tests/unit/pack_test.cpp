#include "kbu/data/pack.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <set>

namespace {

const std::filesystem::path kTestPack = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs/test_league";

TEST(Data_LoadPack, LoadsTestLeague)
{
    auto result = kbu::data::LoadPack(kTestPack);
    ASSERT_TRUE(result.Ok()) << result.GetError().message;
    const auto& pack = result.Value();
    EXPECT_EQ(pack.manifest.packId, "test");
    // 1군 10 + 퓨처스 10 + 군 팀 + 독립 구단
    EXPECT_EQ(pack.teams.size(), 22u);
    EXPECT_EQ(pack.stadiums.size(), 22u);
    EXPECT_EQ(pack.players.size(), 769u);
    EXPECT_EQ(pack.pitchTypes.size(), 17u); // KBO Prime 최종 구종 체계 (docs/02 §2.3)
    EXPECT_EQ(pack.leagues.size(), 2u);
    EXPECT_NE(pack.FindRuleSet("KBO_2026"), nullptr);
    EXPECT_NE(pack.FindRuleSet("KBO_FUTURES_2026"), nullptr);
    EXPECT_FALSE(pack.injuries.empty());
    ASSERT_EQ(pack.TopTeams().size(), 10u);
    for (const kbu::TeamId tid : pack.TopTeams()) {
        const auto& team = pack.GetTeam(tid);
        EXPECT_EQ(team.roster.size(), 28u) << team.nameKo;
        int pitchers = 0;
        int catchers = 0;
        for (auto pid : team.roster) {
            const auto& p = pack.GetPlayer(pid);
            pitchers += p.CanPitch() ? 1 : 0;
            catchers += p.primaryPosition == kbu::domain::Position::Catcher ? 1 : 0;
        }
        EXPECT_EQ(pitchers, 13) << team.nameKo;
        EXPECT_EQ(catchers, 2) << team.nameKo;
    }
}

// 테스트 팩 능력치 분포가 설계(평균 50 근처)와 맞는지 확인 (09 §3.3 4-3).
TEST(Data_LoadPack, AttributeDistributionCenteredNear50)
{
    auto result = kbu::data::LoadPack(kTestPack);
    ASSERT_TRUE(result.Ok());
    double sum = 0.0;
    int n = 0;
    // 1군 구단 선수 기준 (퓨처스·군·독립 구단 선수는 의도적으로 낮다)
    for (const kbu::TeamId tid : result.Value().TopTeams()) {
        for (auto pid : result.Value().GetTeam(tid).roster) {
            const auto& p = result.Value().GetPlayer(pid);
            if (p.role == kbu::domain::RegisteredRole::Fielder) {
                sum += p.Bat(kbu::domain::BatAttr::ConR);
                ++n;
            }
        }
    }
    EXPECT_NEAR(sum / n, 50.0, 3.0);
}

class BrokenPackTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        dir = std::filesystem::temp_directory_path() / "kbu_broken_pack_test";
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        for (const auto& entry : std::filesystem::directory_iterator(kTestPack)) {
            std::filesystem::copy_file(entry.path(), dir / entry.path().filename());
        }
    }
    void TearDown() override { std::filesystem::remove_all(dir); }

    void Overwrite(const char* file, const std::string& text)
    {
        std::ofstream out(dir / file, std::ios::binary | std::ios::trunc);
        out << text;
    }

    std::filesystem::path dir;
};

TEST_F(BrokenPackTest, RejectsWrongSchemaVersion)
{
    Overwrite("manifest.json",
              R"({"packId":"x","name":"x","version":"1","schemaVersion":99,"license":"fictional"})");
    auto result = kbu::data::LoadPack(dir);
    ASSERT_FALSE(result.Ok());
    EXPECT_NE(result.GetError().message.find("스키마"), std::string::npos);
}

TEST_F(BrokenPackTest, RejectsMalformedJson)
{
    Overwrite("teams.json", "{ not json");
    auto result = kbu::data::LoadPack(dir);
    ASSERT_FALSE(result.Ok());
    EXPECT_EQ(result.GetError().code, kbu::ErrorCode::ParseError);
}

TEST_F(BrokenPackTest, RejectsUnknownRosterPlayer)
{
    Overwrite("teams.json", R"({"teams":[{"id":"t","nameKo":"t","shortName":"t","homeStadium":"test:stadium_stars",
        "manager":{"aggression":0.5,"buntTendency":0.5,"quickHook":0.5,"starterPitchLimit":100},
        "roster":["nobody"]}]})");
    auto result = kbu::data::LoadPack(dir);
    ASSERT_FALSE(result.Ok());
    EXPECT_NE(result.GetError().message.find("nobody"), std::string::npos);
}

TEST_F(BrokenPackTest, RejectsRuleSetCycle)
{
    Overwrite("rulesets.json", R"({"rulesets":[{"id":"A","extends":"B","values":{}},
        {"id":"B","extends":"A","values":{}}]})");
    auto result = kbu::data::LoadPack(dir);
    ASSERT_FALSE(result.Ok());
    EXPECT_NE(result.GetError().message.find("순환"), std::string::npos);
}

} // namespace
