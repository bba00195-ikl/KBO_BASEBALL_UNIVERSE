#pragma once

#include "kbu/domain/entities.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// 외형 데이터 (20 §3.3). 3D 화면만 쓰고 경기 판정에는 쓰지 않는다.
// 팩의 appearance.json 은 "아는 것"만 적는다. 나머지는 선수 ID 에서 결정론적으로 만들어,
// 신인·외국인처럼 게임 중에 새로 생긴 선수도 저장 파일 변경 없이 항상 같은 외형을 갖는다.
namespace kbu::domain {

enum class ThrowSlot : std::uint8_t
{
    Overhand,
    ThreeQuarter,
    Sidearm,
    Submarine,
};

enum class BatStance : std::uint8_t
{
    Square,
    Open,
    Closed,
    Crouch,
    LegKick,
};

// 생성할 때 고르는 프리셋 수 (UE 쪽 에셋 목록과 맞춘다)
inline constexpr int kFacePresets = 48;
inline constexpr int kHairStyles = 12;
inline constexpr int kBeardStyles = 5; // 0 = 없음
inline constexpr int kSkinTones = 10;  // 0 밝음 ~ 9 어두움

struct PlayerLook
{
    std::string faceAsset; // 개별 제작 얼굴의 에셋 키 (비어 있으면 facePreset 사용)
    int facePreset = 0;
    int skinTone = 3;
    int hairStyle = 0;
    int beardStyle = 0;
    double build = 0.0;          // 체격: 키 대비 몸무게 (-1 마름 ~ +1 큼)
    double shoulderScale = 1.0;
    double legScale = 1.0;
    ThrowSlot throwSlot = ThrowSlot::ThreeQuarter;
    double armAngleDeg = 45.0;   // 팔 각도 (0 = 수평, 90 = 수직, 음수 = 언더)
    double releaseHeightCm = 180.0;
    double releaseSideCm = 50.0; // 투수판 중앙에서 던지는 팔 쪽으로
    BatStance stance = BatStance::Square;
    double batAngleDeg = 45.0;
};

// 팩에 적힌 선수별 값 (있는 것만 생성값을 덮어쓴다)
struct PlayerLookOverride
{
    std::string playerId; // sourceId
    std::optional<std::string> faceAsset;
    std::optional<int> facePreset;
    std::optional<int> skinTone;
    std::optional<int> hairStyle;
    std::optional<int> beardStyle;
    std::optional<ThrowSlot> throwSlot;
    std::optional<BatStance> stance;
};

struct TeamKit
{
    std::string teamId; // sourceId
    std::uint32_t primary = 0x1F3A5F;   // 0xRRGGBB
    std::uint32_t secondary = 0xFFFFFF;
    std::uint32_t accent = 0x808080;
};

struct AppearanceData
{
    std::vector<PlayerLookOverride> players; // playerId 오름차순
    std::vector<TeamKit> kits;               // teamId 오름차순

    const PlayerLookOverride* FindPlayer(std::string_view sourceId) const;
    const TeamKit* FindKit(std::string_view sourceId) const;
};

std::string_view ThrowSlotKey(ThrowSlot s);
std::optional<ThrowSlot> ParseThrowSlot(std::string_view key);
std::string_view BatStanceKey(BatStance s);
std::optional<BatStance> ParseBatStance(std::string_view key);

// 선수 외형: sourceId 로 생성한 값 + 팩에 적힌 값
PlayerLook MakePlayerLook(const Player& player, const AppearanceData& data);

} // namespace kbu::domain
