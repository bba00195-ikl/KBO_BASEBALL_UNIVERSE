#include "kbu/domain/attributes.hpp"

namespace kbu::domain {
namespace {

template <typename Enum, std::size_t N>
std::optional<Enum> FindKey(const std::array<std::string_view, N>& keys, std::string_view key)
{
    for (std::size_t i = 0; i < N; ++i) {
        if (keys[i] == key) {
            return static_cast<Enum>(i);
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<Position> ParsePosition(std::string_view key)
{
    for (std::size_t i = 0; i < kPositionCount; ++i) {
        if (kPositionKeys[i] == key) {
            return static_cast<Position>(i + 1);
        }
    }
    return std::nullopt;
}

std::optional<BatAttr> ParseBatAttr(std::string_view key)
{
    return FindKey<BatAttr>(kBatAttrKeys, key);
}

std::optional<PitAttr> ParsePitAttr(std::string_view key)
{
    return FindKey<PitAttr>(kPitAttrKeys, key);
}

std::optional<HiddenAttr> ParseHiddenAttr(std::string_view key)
{
    return FindKey<HiddenAttr>(kHiddenAttrKeys, key);
}

} // namespace kbu::domain
