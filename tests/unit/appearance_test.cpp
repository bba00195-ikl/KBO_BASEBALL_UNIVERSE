// 외형 데이터 (20 §3.3)
#include "kbu/data/pack.hpp"
#include "kbu/domain/appearance.hpp"
#include "kbu/domain/uniform.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <tuple>

namespace {

using namespace kbu;
using namespace kbu::domain;

const std::filesystem::path kPacks = std::filesystem::path(KBU_SOURCE_DIR) / "data/packs";

Player MakePlayer(const std::string& id)
{
    Player p;
    p.sourceId = id;
    p.heightCm = 183;
    p.weightKg = 85;
    return p;
}

TEST(Data_Appearance, GeneratedLookIsStableAndInRange)
{
    const AppearanceData none;
    std::set<std::tuple<int, int, int, int, int>> looks;
    for (int i = 0; i < 1000; ++i) {
        Player p = MakePlayer("gen:player_" + std::to_string(i));
        p.origin = i % 10 == 0 ? Origin::Foreign : Origin::Domestic;
        const PlayerLook a = MakePlayerLook(p, none);
        const PlayerLook b = MakePlayerLook(p, none);
        EXPECT_EQ(a.facePreset, b.facePreset);
        EXPECT_EQ(a.releaseHeightCm, b.releaseHeightCm);
        EXPECT_TRUE(a.facePreset >= 0 && a.facePreset < kFacePresets);
        EXPECT_TRUE(a.hairStyle >= 0 && a.hairStyle < kHairStyles);
        EXPECT_TRUE(a.skinTone >= 0 && a.skinTone < kSkinTones);
        EXPECT_TRUE(a.beardStyle >= 0 && a.beardStyle < kBeardStyles);
        EXPECT_GT(a.releaseHeightCm, 120.0);
        EXPECT_LT(a.releaseHeightCm, 215.0);
        looks.insert({a.facePreset, a.skinTone, a.hairStyle, a.beardStyle, static_cast<int>(a.stance)});
    }
    EXPECT_GT(looks.size(), 800u); // 서로 구별된다
}

TEST(Data_Appearance, OverrideReplacesOnlyGivenFields)
{
    const Player p = MakePlayer("kbo:x");
    AppearanceData data;
    PlayerLookOverride o;
    o.playerId = "kbo:x";
    o.throwSlot = ThrowSlot::Submarine;
    o.faceAsset = "face_x";
    data.players.push_back(o);
    const PlayerLook base = MakePlayerLook(p, {});
    const PlayerLook look = MakePlayerLook(p, data);
    EXPECT_EQ(look.throwSlot, ThrowSlot::Submarine);
    EXPECT_EQ(look.faceAsset, "face_x");
    EXPECT_EQ(look.hairStyle, base.hairStyle);
    EXPECT_LT(look.armAngleDeg, 0.0);
    EXPECT_LT(look.releaseHeightCm, 100.0);
}

TEST(Data_Appearance, KboUniformNumbers)
{
    for (const char* s : {"0", "00", "02", "09", "2", "20", "130", "199"}) {
        EXPECT_EQ(domain::UniformText(domain::ParseUniform(s)), s);
    }
    for (const char* s : {"", "x", "002", "200", "010", "-1"}) {
        EXPECT_EQ(domain::ParseUniform(s), -1) << s;
    }
    EXPECT_EQ(domain::UniformText(0), "");
    const auto r = data::LoadPack(kPacks / "kbo_2026");
    ASSERT_TRUE(r.Ok()) << r.GetError().message;
    std::map<std::string, std::string> number;
    for (std::size_t i = 0; i < r.Value().players.size(); ++i) {
        number[r.Value().players[i].sourceId] = domain::UniformText(r.Value().careers[i].uniformNumber);
    }
    EXPECT_EQ(number["kbo:p990201"], "58"); // 하현승
    EXPECT_EQ(std::count_if(number.begin(), number.end(), [](const auto& n) { return n.second == "02"; }), 1);
    EXPECT_EQ(std::count_if(number.begin(), number.end(), [](const auto& n) { return n.second == "00"; }), 2);
}

TEST(Data_Appearance, KboPackLoads)
{
    const auto r = data::LoadPack(kPacks / "kbo_2026");
    ASSERT_TRUE(r.Ok()) << r.GetError().message;
    const auto& pack = r.Value();
    for (const TeamId t : pack.TopTeams()) {
        EXPECT_NE(pack.appearance.FindKit(pack.GetTeam(t).sourceId), nullptr) << pack.GetTeam(t).nameKo;
    }
    EXPECT_GE(pack.appearance.players.size(), 15u);
    for (const auto& o : pack.appearance.players) {
        EXPECT_TRUE(pack.FindPlayer(o.playerId).has_value()) << o.playerId;
    }
}

TEST(Data_Appearance, TestLeagueHasNoAppearanceFile)
{
    const auto r = data::LoadPack(kPacks / "test_league");
    ASSERT_TRUE(r.Ok());
    EXPECT_TRUE(r.Value().appearance.players.empty());
}

TEST(Data_Appearance, RejectsBadValues)
{
    const auto dir = std::filesystem::temp_directory_path() / "kbu_appearance_test";
    std::filesystem::remove_all(dir);
    std::filesystem::copy(kPacks / "test_league", dir);
    auto load = [&](const char* text) {
        std::ofstream(dir / "appearance.json", std::ios::binary) << text;
        return data::LoadPack(dir);
    };
    EXPECT_TRUE(load(R"({"players":[],"teamKits":[]})").Ok());
    EXPECT_FALSE(load(R"({"players":[{"id":"nobody"}],"teamKits":[]})").Ok());
    EXPECT_FALSE(load(R"({"players":[],"teamKits":[{"team":"nobody","primary":"#000000","secondary":"#000000","accent":"#000000"}]})").Ok());
    const std::string team = data::LoadPack(kPacks / "test_league").Value().teams[0].sourceId;
    const std::string bad =
        R"({"players":[],"teamKits":[{"team":")" + team + R"(","primary":"red","secondary":"#000000","accent":"#000000"}]})";
    EXPECT_FALSE(load(bad.c_str()).Ok());
    std::filesystem::remove_all(dir);
}

} // namespace
