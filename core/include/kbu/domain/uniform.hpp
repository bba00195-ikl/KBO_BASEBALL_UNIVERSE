#pragma once

#include <string>
#include <string_view>

// 등번호. 0 = 미배정, 1~199 는 그 번호.
// "0", "01"~"09", "00" 은 1~9 와 다른 번호라 200, 201~209, 210 으로 둔다. 자료(JSON)에는 "02" 처럼 글자로 적는다.
namespace kbu::domain {

inline constexpr int kUniformZero = 200;
inline constexpr int kUniformDoubleZero = 210;

// 읽을 수 없는 글자면 -1
inline int ParseUniform(std::string_view s)
{
    if (s == "00") {
        return kUniformDoubleZero;
    }
    if (s.empty() || s.size() > 3 || s.find_first_not_of("0123456789") != std::string_view::npos) {
        return -1;
    }
    int n = 0;
    for (const char c : s) {
        n = n * 10 + (c - '0');
    }
    if (s.front() == '0') {
        return s.size() <= 2 ? kUniformZero + n : -1;
    }
    return n <= 199 ? n : -1;
}

// 미배정이면 빈 글
inline std::string UniformText(int n)
{
    if (n <= 0) {
        return {};
    }
    if (n == kUniformDoubleZero) {
        return "00";
    }
    if (n >= kUniformZero && n < kUniformDoubleZero) {
        return n == kUniformZero ? "0" : "0" + std::to_string(n - kUniformZero);
    }
    return std::to_string(n);
}

} // namespace kbu::domain
