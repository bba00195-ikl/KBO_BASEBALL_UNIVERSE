#include "kbu/detmath/detmath.hpp"
#include "kbu/random/rng.hpp"

#include "../golden_values.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstdint>

namespace {

using namespace kbu::detmath;

void ExpectClose(double actual, double expected, double relTol = 1e-12)
{
    const double scale = std::fabs(expected) > 1.0 ? std::fabs(expected) : 1.0;
    EXPECT_LE(std::fabs(actual - expected), relTol * scale) << "actual=" << actual << " expected=" << expected;
}

TEST(Detmath_Exp, MatchesStdWithinTolerance)
{
    for (double x = -50.0; x <= 50.0; x += 0.0137) {
        ExpectClose(Exp(x) / std::exp(x), 1.0);
    }
    EXPECT_EQ(Exp(0.0), 1.0);
    EXPECT_EQ(Exp(-1000.0), 0.0);
    EXPECT_TRUE(std::isinf(Exp(1000.0)));
}

TEST(Detmath_Log, MatchesStdWithinTolerance)
{
    for (double x = 1e-6; x < 1e6; x *= 1.0173) {
        ExpectClose(Log(x), std::log(x));
    }
    EXPECT_EQ(Log(1.0), 0.0);
    EXPECT_TRUE(std::isnan(Log(-1.0)));
}

TEST(Detmath_Trig, SinCosMatchStd)
{
    for (double x = -100.0; x <= 100.0; x += 0.0123) {
        ExpectClose(Sin(x), std::sin(x), 1e-13);
        ExpectClose(Cos(x), std::cos(x), 1e-13);
    }
}

TEST(Detmath_Trig, AtanAndAtan2MatchStd)
{
    for (double x = -50.0; x <= 50.0; x += 0.0071) {
        ExpectClose(Atan(x), std::atan(x), 1e-14);
    }
    for (double y = -3.0; y <= 3.0; y += 0.37) {
        for (double x = -3.0; x <= 3.0; x += 0.29) {
            ExpectClose(Atan2(y, x), std::atan2(y, x), 1e-14);
        }
    }
}

TEST(Detmath_Pow, MatchesStd)
{
    for (double x = 0.01; x < 100.0; x *= 1.31) {
        for (double y = -4.0; y <= 4.0; y += 0.45) {
            ExpectClose(Pow(x, y) / std::pow(x, y), 1.0, 1e-13);
        }
    }
    EXPECT_EQ(Pow(-2.0, 3.0), -8.0 * (Pow(-2.0, 3.0) / -8.0)); // 부호 확인
    EXPECT_LT(Pow(-2.0, 3.0), 0.0);
    EXPECT_GT(Pow(-2.0, 2.0), 0.0);
}

TEST(Detmath_Sigmoid, LogitRoundTrip)
{
    for (double p = 0.001; p < 1.0; p += 0.0137) {
        ExpectClose(Sigmoid(Logit(p)), p, 1e-13);
    }
}

// 플랫폼·컴파일러가 바뀌어도 비트 단위로 같은 결과가 나와야 한다 (08 R1).
// 기준값이 바뀌면 결정론이 깨진 것이므로 원인을 찾기 전에는 갱신하지 않는다.
TEST(Detmath_Golden, BitExactHash)
{
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    auto mix = [&hash](double v) {
        hash ^= std::bit_cast<std::uint64_t>(v);
        hash *= 0x100000001B3ULL;
    };
    for (int i = 0; i < 2000; ++i) {
        const double x = -20.0 + 0.0213 * i;
        mix(Exp(x));
        mix(Log(0.001 + 0.537 * i));
        mix(Sin(x));
        mix(Cos(x));
        mix(Atan2(x, 1.5));
        mix(Pow(1.0 + 0.01 * i, 1.7));
    }
    EXPECT_EQ(hash, KBU_DETMATH_GOLDEN_HASH) << std::hex << "실제 해시: 0x" << hash;
}

} // namespace
