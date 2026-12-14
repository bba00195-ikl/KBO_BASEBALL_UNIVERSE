#pragma once

#include "kbu/base/ids.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

// 결정론 바이너리 직렬화 (15 §3 S3). 정수 varint/zigzag, 실수는 고정소수점(×scale) 또는 비트 그대로.
// 같은 Io(archive, value) 함수로 쓰기·읽기를 함께 정의한다.
namespace kbu::persist {

class ByteWriter
{
public:
    static constexpr bool kReading = false;
    std::string buf;

    void U(std::uint64_t v)
    {
        while (v >= 0x80) {
            buf.push_back(static_cast<char>((v & 0x7F) | 0x80));
            v >>= 7;
        }
        buf.push_back(static_cast<char>(v));
    }
    void S(std::int64_t v) { U((static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63)); }
    void Fixed64(std::uint64_t v)
    {
        for (int i = 0; i < 8; ++i) {
            buf.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
        }
    }

    void operator()(int& v) { S(v); }
    void operator()(std::int64_t& v) { S(v); }
    void operator()(std::uint8_t& v) { U(v); }
    void operator()(std::uint16_t& v) { U(v); }
    void operator()(std::uint32_t& v) { U(v); }
    void operator()(std::uint64_t& v) { Fixed64(v); }
    void operator()(bool& v) { U(v ? 1 : 0); }
    // 실수: ×1000 고정소수점 (이벤트 해시와 같은 정밀도)
    void operator()(double& v) { S(static_cast<std::int64_t>(std::llround(v * 1000.0))); }
    void Bits(double& v)
    {
        std::uint64_t u = 0;
        static_assert(sizeof(u) == sizeof(v));
        std::memcpy(&u, &v, sizeof(u));
        Fixed64(u);
    }
    void Str(std::string& s)
    {
        U(s.size());
        buf.append(s);
    }
    template <class Tag>
    void operator()(StrongId<Tag>& id)
    {
        U(id.IsValid() ? static_cast<std::uint64_t>(id.value) + 1 : 0);
    }
    template <class E>
        requires std::is_enum_v<E>
    void operator()(E& e)
    {
        U(static_cast<std::uint64_t>(e));
    }
    std::size_t Size(std::size_t n)
    {
        U(n);
        return n;
    }
    bool Ok() const { return true; }
};

class ByteReader
{
public:
    static constexpr bool kReading = true;
    explicit ByteReader(const std::string& b, std::size_t start = 0) : buf(b), pos(start) {}

    std::uint64_t U()
    {
        std::uint64_t v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (pos >= buf.size()) {
                ok = false;
                return 0;
            }
            const auto c = static_cast<std::uint8_t>(buf[pos++]);
            v |= static_cast<std::uint64_t>(c & 0x7F) << shift;
            if ((c & 0x80) == 0) {
                return v;
            }
        }
        ok = false;
        return 0;
    }
    std::int64_t S()
    {
        const std::uint64_t u = U();
        return static_cast<std::int64_t>(u >> 1) ^ -static_cast<std::int64_t>(u & 1);
    }
    std::uint64_t Fixed64()
    {
        std::uint64_t v = 0;
        if (pos + 8 > buf.size()) {
            ok = false;
            return 0;
        }
        for (int i = 0; i < 8; ++i) {
            v |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(buf[pos++])) << (8 * i);
        }
        return v;
    }

    void operator()(int& v) { v = static_cast<int>(S()); }
    void operator()(std::int64_t& v) { v = S(); }
    void operator()(std::uint8_t& v) { v = static_cast<std::uint8_t>(U()); }
    void operator()(std::uint16_t& v) { v = static_cast<std::uint16_t>(U()); }
    void operator()(std::uint32_t& v) { v = static_cast<std::uint32_t>(U()); }
    void operator()(std::uint64_t& v) { v = Fixed64(); }
    void operator()(bool& v) { v = U() != 0; }
    void operator()(double& v) { v = static_cast<double>(S()) / 1000.0; }
    void Bits(double& v)
    {
        const std::uint64_t u = Fixed64();
        std::memcpy(&v, &u, sizeof(v));
    }
    void Str(std::string& s)
    {
        const std::uint64_t n = U();
        if (!ok || n > buf.size() - pos) {
            ok = false;
            return;
        }
        s.assign(buf, pos, static_cast<std::size_t>(n));
        pos += static_cast<std::size_t>(n);
    }
    template <class Tag>
    void operator()(StrongId<Tag>& id)
    {
        const std::uint64_t u = U();
        id = u == 0 ? StrongId<Tag>{} : StrongId<Tag>(static_cast<std::uint32_t>(u - 1));
    }
    template <class E>
        requires std::is_enum_v<E>
    void operator()(E& e)
    {
        e = static_cast<E>(U());
    }
    // 컨테이너 크기: 남은 바이트보다 큰 값은 손상으로 본다
    std::size_t Size(std::size_t)
    {
        const std::uint64_t n = U();
        if (!ok || n > buf.size() - pos) {
            ok = false;
            return 0;
        }
        return static_cast<std::size_t>(n);
    }
    bool Ok() const { return ok; }
    bool AtEnd() const { return pos == buf.size(); }
    std::size_t Pos() const { return pos; }

private:
    const std::string& buf;
    std::size_t pos = 0;
    bool ok = true;
};

// 벡터 직렬화 도우미: Io(a, element) 가 정의된 요소
template <class A, class T, class F>
void IoVector(A& a, std::vector<T>& v, F&& each)
{
    const std::size_t n = a.Size(v.size());
    if constexpr (A::kReading) {
        v.assign(n, T{});
    }
    for (std::size_t i = 0; i < n && a.Ok(); ++i) {
        each(a, v[i]);
    }
}

} // namespace kbu::persist
