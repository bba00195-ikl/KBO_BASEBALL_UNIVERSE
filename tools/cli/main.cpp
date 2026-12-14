#include "kbu/base/version.hpp"

#include <cstdio>

// 3단계 골격: 실제 명령(12 문서 §8)은 4단계에서 구현한다.
int main()
{
    const auto version = kbu::CoreVersion();
    std::printf("KBO BASEBALL UNIVERSE core %.*s\n", static_cast<int>(version.size()), version.data());
    return 0;
}
