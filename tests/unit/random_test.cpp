#include "kbu/random/rng.hpp"

#include "../golden_values.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <set>
#include <vector>

namespace {

using kbu::random::Rng;

TEST(Random_Rng, SameSeedSameSequence)
{
    Rng a(12345);
    Rng b(12345);
    for (int i = 0; i < 1000; ++i) {
        EXPECT_EQ(a.NextU64(), b.NextU64());
    }
}

TEST(Random_Rng, DifferentSeedsDiffer)
{
    Rng a(1);
    Rng b(2);
    EXPECT_NE(a.NextU64(), b.NextU64());
}

// 알고리즘이 바뀌지 않았는지 확인하는 기준값. 바뀌면 모든 결정론 기준값이 깨진다.
TEST(Random_Rng, GoldenFirstValues)
{
    Rng rng(42);
    std::uint64_t first = rng.NextU64();
    EXPECT_EQ(first, KBU_RNG_GOLDEN_FIRST) << std::hex << "실제 값: 0x" << first;
}

TEST(Random_Rng, Double01InRangeAndMeanHalf)
{
    Rng rng(7);
    double sum = 0.0;
    constexpr int kN = 200000;
    for (int i = 0; i < kN; ++i) {
        const double x = rng.NextDouble01();
        ASSERT_GE(x, 0.0);
        ASSERT_LT(x, 1.0);
        sum += x;
    }
    EXPECT_NEAR(sum / kN, 0.5, 0.005);
}

TEST(Random_Rng, NextBelowUniform)
{
    Rng rng(99);
    std::array<int, 7> counts{};
    constexpr int kN = 70000;
    for (int i = 0; i < kN; ++i) {
        const auto v = rng.NextBelow(7);
        ASSERT_LT(v, 7u);
        ++counts[v];
    }
    for (int c : counts) {
        EXPECT_NEAR(c, kN / 7.0, kN / 7.0 * 0.05);
    }
}

TEST(Random_Rng, NormalMoments)
{
    Rng rng(2024);
    constexpr int kN = 200000;
    double sum = 0.0;
    double sumSq = 0.0;
    for (int i = 0; i < kN; ++i) {
        const double x = rng.Normal(10.0, 3.0);
        sum += x;
        sumSq += x * x;
    }
    const double mean = sum / kN;
    const double var = sumSq / kN - mean * mean;
    EXPECT_NEAR(mean, 10.0, 0.05);
    EXPECT_NEAR(std::sqrt(var), 3.0, 0.05);
}

TEST(Random_Rng, TruncNormalRespectsBounds)
{
    Rng rng(5);
    for (int i = 0; i < 10000; ++i) {
        const double x = rng.TruncNormal(0.0, 5.0, -1.0, 2.0);
        ASSERT_GE(x, -1.0);
        ASSERT_LE(x, 2.0);
    }
}

TEST(Random_Rng, CategoricalProportions)
{
    Rng rng(11);
    const std::vector<double> w{1.0, 0.0, 3.0};
    std::array<int, 3> counts{};
    constexpr int kN = 40000;
    for (int i = 0; i < kN; ++i) {
        ++counts[rng.Categorical(w)];
    }
    EXPECT_EQ(counts[1], 0);
    EXPECT_NEAR(counts[0] / static_cast<double>(kN), 0.25, 0.01);
}

TEST(Random_Seeds, DeriveSeedDeterministicAndDistinct)
{
    using kbu::random::DeriveSeed;
    EXPECT_EQ(DeriveSeed(100, "pitch"), DeriveSeed(100, "pitch"));
    EXPECT_NE(DeriveSeed(100, "pitch"), DeriveSeed(100, "swing"));
    EXPECT_NE(DeriveSeed(100, 1), DeriveSeed(100, 2));
    EXPECT_NE(DeriveSeed(100, 1), DeriveSeed(101, 1));
}

// 한 스트림의 사용량이 다른 스트림 결과에 영향을 주지 않아야 한다 (06 §2.2).
TEST(Random_StreamSet, StreamsAreIndependent)
{
    using kbu::random::Stream;
    kbu::random::StreamSet a(777);
    kbu::random::StreamSet b(777);
    for (int i = 0; i < 50; ++i) {
        a.Get(Stream::Pitch).NextU64(); // a 에서만 투구 스트림 소비
    }
    EXPECT_EQ(a.Get(Stream::Fielding).NextU64(), b.Get(Stream::Fielding).NextU64());
    std::set<std::uint64_t> firsts;
    kbu::random::StreamSet c(777);
    for (int s = 0; s < static_cast<int>(Stream::Count); ++s) {
        firsts.insert(c.Get(static_cast<Stream>(s)).NextU64());
    }
    EXPECT_EQ(firsts.size(), static_cast<std::size_t>(Stream::Count));
}

} // namespace
