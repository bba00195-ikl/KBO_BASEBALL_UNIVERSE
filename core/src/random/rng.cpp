#include "kbu/random/rng.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/detmath/detmath.hpp"

#include <limits>
#include <utility>

namespace kbu::random {
namespace {

constexpr std::uint64_t Rotl(std::uint64_t x, int k)
{
    return (x << k) | (x >> (64 - k));
}

std::uint64_t SplitMixNext(std::uint64_t& state)
{
    state += 0x9E3779B97F4A7C15ULL;
    return Mix64(state);
}

template <std::size_t... I>
std::array<Rng, sizeof...(I)> MakeStreams(std::uint64_t gameSeed, std::index_sequence<I...>)
{
    return {Rng(DeriveSeed(gameSeed, StreamName(static_cast<Stream>(I))))...};
}

} // namespace

std::uint64_t Mix64(std::uint64_t x)
{
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

std::uint64_t Fnv1a64(std::string_view text)
{
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (char c : text) {
        hash ^= static_cast<std::uint8_t>(c);
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

std::uint64_t DeriveSeed(std::uint64_t parent, std::string_view label)
{
    return Mix64(Mix64(parent) ^ Fnv1a64(label));
}

std::uint64_t DeriveSeed(std::uint64_t parent, std::uint64_t index)
{
    return Mix64(Mix64(parent) ^ Mix64(index + 0x632BE59BD9B4E019ULL));
}

Rng::Rng(std::uint64_t seed)
{
    std::uint64_t state = seed;
    for (auto& word : s) {
        word = SplitMixNext(state);
    }
}

std::uint64_t Rng::NextU64()
{
    const std::uint64_t result = Rotl(s[1] * 5, 7) * 9;
    const std::uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = Rotl(s[3], 45);
    return result;
}

double Rng::NextDouble01()
{
    return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0);
}

std::uint32_t Rng::NextBelow(std::uint32_t n)
{
    KBU_ASSERT(n > 0);
    const std::uint64_t range = n;
    const std::uint64_t limit = std::numeric_limits<std::uint64_t>::max() -
                                (std::numeric_limits<std::uint64_t>::max() % range);
    std::uint64_t r = NextU64();
    while (r >= limit) {
        r = NextU64();
    }
    return static_cast<std::uint32_t>(r % range);
}

double Rng::Uniform(double lo, double hi)
{
    return lo + (hi - lo) * NextDouble01();
}

bool Rng::Bernoulli(double p)
{
    return NextDouble01() < p;
}

double Rng::Normal(double mean, double sd)
{
    if (hasSpare) {
        hasSpare = false;
        return mean + sd * spare;
    }
    double u = 0.0;
    double v = 0.0;
    double q = 0.0;
    do {
        u = NextDouble01() * 2.0 - 1.0;
        v = NextDouble01() * 2.0 - 1.0;
        q = u * u + v * v;
    } while (q >= 1.0 || q == 0.0);
    const double mult = detmath::Sqrt(-2.0 * detmath::Log(q) / q);
    spare = v * mult;
    hasSpare = true;
    return mean + sd * (u * mult);
}

double Rng::TruncNormal(double mean, double sd, double lo, double hi)
{
    KBU_ASSERT(lo <= hi);
    for (int attempt = 0; attempt < 32; ++attempt) {
        const double x = Normal(mean, sd);
        if (x >= lo && x <= hi) {
            return x;
        }
    }
    return detmath::Clamp(mean, lo, hi);
}

std::size_t Rng::Categorical(std::span<const double> weights)
{
    double total = 0.0;
    for (double w : weights) {
        KBU_ASSERT(w >= 0.0);
        total += w;
    }
    KBU_ASSERT(total > 0.0);
    double u = NextDouble01() * total;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (u < weights[i]) {
            return i;
        }
        u -= weights[i];
    }
    // 부동소수점 누적 오차로 끝까지 온 경우: 마지막 양수 가중치
    for (std::size_t i = weights.size(); i-- > 0;) {
        if (weights[i] > 0.0) {
            return i;
        }
    }
    return 0;
}

std::string_view StreamName(Stream stream)
{
    switch (stream) {
    case Stream::Pitch:
        return "pitch";
    case Stream::Swing:
        return "swing";
    case Stream::BattedBall:
        return "batted_ball";
    case Stream::Fielding:
        return "fielding";
    case Stream::Running:
        return "running";
    case Stream::AI:
        return "ai";
    case Stream::Injury:
        return "injury";
    case Stream::Weather:
        return "weather";
    case Stream::Count:
        break;
    }
    return "invalid";
}

StreamSet::StreamSet(std::uint64_t gameSeed)
    : streams(MakeStreams(gameSeed, std::make_index_sequence<static_cast<std::size_t>(Stream::Count)>{}))
{
}

Rng& StreamSet::Get(Stream stream)
{
    KBU_ASSERT(stream != Stream::Count);
    return streams[static_cast<std::size_t>(stream)];
}

} // namespace kbu::random
