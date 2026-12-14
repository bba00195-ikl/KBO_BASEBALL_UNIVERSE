#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// 결정론적 난수 (06 §2.2, 12 §4.2, 13 문서 R4).
namespace kbu::random {

// SplitMix64 최종 혼합 함수 (시드 파생용).
std::uint64_t Mix64(std::uint64_t x);
// FNV-1a 64비트 문자열 해시 (플랫폼 독립).
std::uint64_t Fnv1a64(std::string_view text);
// 부모 시드와 라벨로 하위 시드를 만든다. 같은 입력 = 같은 출력.
std::uint64_t DeriveSeed(std::uint64_t parent, std::string_view label);
std::uint64_t DeriveSeed(std::uint64_t parent, std::uint64_t index);

// xoshiro256** 생성기.
class Rng
{
public:
    explicit Rng(std::uint64_t seed);

    std::uint64_t NextU64();
    // [0, 1) 균등 분포, 53비트 정밀도.
    double NextDouble01();
    // [0, n) 정수, 편향 없음. n > 0.
    std::uint32_t NextBelow(std::uint32_t n);
    double Uniform(double lo, double hi);
    bool Bernoulli(double p);
    // 정규 분포 (Marsaglia polar 방식, detmath 사용).
    double Normal(double mean, double sd);
    // [lo, hi] 로 잘린 정규 분포. 거절 표본 후 실패 시 경계로 자름.
    double TruncNormal(double mean, double sd, double lo, double hi);
    // 가중치 비례 선택. 가중치 합 > 0.
    std::size_t Categorical(std::span<const double> weights);

private:
    std::array<std::uint64_t, 4> s{};
    bool hasSpare = false;
    double spare = 0.0;
};

// 경기 안의 용도별 난수 스트림 (06 §2.2).
enum class Stream : std::uint8_t
{
    Pitch,
    Swing,
    BattedBall,
    Fielding,
    Running,
    AI,
    Injury,
    Weather,
    Count,
};

std::string_view StreamName(Stream stream);

class StreamSet
{
public:
    explicit StreamSet(std::uint64_t gameSeed);
    Rng& Get(Stream stream);

private:
    std::array<Rng, static_cast<std::size_t>(Stream::Count)> streams;
};

} // namespace kbu::random
