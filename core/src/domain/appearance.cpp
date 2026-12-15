#include "kbu/domain/appearance.hpp"

#include "kbu/detmath/detmath.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <array>

namespace kbu::domain {
namespace {

constexpr std::array<std::string_view, 4> kSlotKeys = {"overhand", "three_quarter", "sidearm", "submarine"};
constexpr std::array<std::string_view, 5> kStanceKeys = {"square", "open", "closed", "crouch", "leg_kick"};

template <typename Enum, std::size_t N>
std::optional<Enum> ParseKey(const std::array<std::string_view, N>& keys, std::string_view key)
{
    for (std::size_t i = 0; i < N; ++i) {
        if (keys[i] == key) {
            return static_cast<Enum>(i);
        }
    }
    return std::nullopt;
}

} // namespace

std::string_view ThrowSlotKey(ThrowSlot s)
{
    return kSlotKeys[static_cast<std::size_t>(s)];
}

std::optional<ThrowSlot> ParseThrowSlot(std::string_view key)
{
    return ParseKey<ThrowSlot>(kSlotKeys, key);
}

std::string_view BatStanceKey(BatStance s)
{
    return kStanceKeys[static_cast<std::size_t>(s)];
}

std::optional<BatStance> ParseBatStance(std::string_view key)
{
    return ParseKey<BatStance>(kStanceKeys, key);
}

const PlayerLookOverride* AppearanceData::FindPlayer(std::string_view sourceId) const
{
    const auto it = std::lower_bound(players.begin(), players.end(), sourceId,
                                     [](const PlayerLookOverride& p, std::string_view id) { return p.playerId < id; });
    return it != players.end() && it->playerId == sourceId ? &*it : nullptr;
}

const TeamKit* AppearanceData::FindKit(std::string_view sourceId) const
{
    const auto it = std::lower_bound(kits.begin(), kits.end(), sourceId,
                                     [](const TeamKit& k, std::string_view id) { return k.teamId < id; });
    return it != kits.end() && it->teamId == sourceId ? &*it : nullptr;
}

PlayerLook MakePlayerLook(const Player& player, const AppearanceData& data)
{
    namespace dm = kbu::detmath;
    // 경기·유니버스 난수와 무관한 별도 난수 (선수 ID 만으로 정해진다)
    random::Rng rng(random::DeriveSeed(random::Fnv1a64(player.sourceId), "appearance"));
    PlayerLook look;
    look.facePreset = static_cast<int>(rng.NextBelow(static_cast<std::uint32_t>(kFacePresets)));
    look.hairStyle = static_cast<int>(rng.NextBelow(static_cast<std::uint32_t>(kHairStyles)));
    const double skin = rng.NextDouble01();
    look.skinTone = player.origin == Origin::Foreign ? static_cast<int>(skin * kSkinTones) : 2 + static_cast<int>(skin * 3.0);
    const bool beard = rng.Bernoulli(player.origin == Origin::Foreign ? 0.6 : 0.15);
    const int beardKind = 1 + static_cast<int>(rng.NextBelow(static_cast<std::uint32_t>(kBeardStyles - 1)));
    look.beardStyle = beard ? beardKind : 0;

    const double h = player.heightCm / 100.0;
    look.build = dm::Clamp((player.weightKg / (h * h) - 25.5) / 5.0, -1.0, 1.0);
    look.shoulderScale = dm::Clamp(rng.Normal(1.0 + 0.04 * look.build, 0.02), 0.92, 1.1);
    look.legScale = dm::Clamp(rng.Normal(1.0, 0.015), 0.95, 1.05);

    const double slot = rng.NextDouble01();
    look.throwSlot = slot < 0.35 ? ThrowSlot::Overhand : ThrowSlot::ThreeQuarter;
    const double angleNoise = rng.Normal(0.0, 4.0);
    const double stance = rng.NextDouble01();
    look.stance = stance < 0.4    ? BatStance::Square
                  : stance < 0.65 ? BatStance::Open
                  : stance < 0.72 ? BatStance::Closed
                  : stance < 0.82 ? BatStance::Crouch
                                  : BatStance::LegKick;
    look.batAngleDeg = dm::Clamp(rng.Normal(50.0, 12.0), 15.0, 80.0);

    if (const PlayerLookOverride* o = data.FindPlayer(player.sourceId)) {
        look.faceAsset = o->faceAsset.value_or(look.faceAsset);
        look.facePreset = o->facePreset.value_or(look.facePreset);
        look.skinTone = o->skinTone.value_or(look.skinTone);
        look.hairStyle = o->hairStyle.value_or(look.hairStyle);
        look.beardStyle = o->beardStyle.value_or(look.beardStyle);
        look.throwSlot = o->throwSlot.value_or(look.throwSlot);
        look.stance = o->stance.value_or(look.stance);
    }

    // 팔 각도와 릴리스 지점: 어깨(키의 약 80%, 투구 동작으로 낮아짐) + 팔 길이
    const double base = look.throwSlot == ThrowSlot::Overhand       ? 62.0
                        : look.throwSlot == ThrowSlot::ThreeQuarter ? 42.0
                        : look.throwSlot == ThrowSlot::Sidearm      ? 5.0
                                                                    : -35.0;
    look.armAngleDeg = base + dm::Clamp(angleNoise, -10.0, 10.0);
    const double shoulder = player.heightCm * (look.throwSlot == ThrowSlot::Submarine ? 0.55 : 0.72);
    const double arm = player.heightCm * 0.36;
    look.releaseHeightCm = shoulder + arm * dm::Sin(look.armAngleDeg * dm::kDegToRad);
    look.releaseSideCm = 15.0 + arm * dm::Cos(look.armAngleDeg * dm::kDegToRad);
    return look;
}

} // namespace kbu::domain
