#pragma once

#include <compare>
#include <cstdint>
#include <limits>

namespace kbu {

// 강타입 ID. 내부 값은 데이터 팩 로드 시 부여되는 조밀 인덱스 (12 문서 §4.1).
template <typename Tag>
struct StrongId
{
    static constexpr std::uint32_t kInvalidValue = std::numeric_limits<std::uint32_t>::max();

    std::uint32_t value = kInvalidValue;

    constexpr StrongId() = default;
    constexpr explicit StrongId(std::uint32_t v) : value(v) {}

    constexpr bool IsValid() const { return value != kInvalidValue; }
    constexpr auto operator<=>(const StrongId&) const = default;
};

struct PlayerTag;
struct TeamTag;
struct StadiumTag;
struct GameTag;

using PlayerId = StrongId<PlayerTag>;
using TeamId = StrongId<TeamTag>;
using StadiumId = StrongId<StadiumTag>;
using GameId = StrongId<GameTag>; // 유니버스 안에서 순차 발급 (15 §3 S5)

} // namespace kbu
