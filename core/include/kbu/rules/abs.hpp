#pragma once

#include "kbu/rules/ruleset.hpp"

// ABS 스트라이크 판정 (05 §8.2). 난수 없음, 결정론.
namespace kbu::rules {

// 공이 두 판정면을 지날 때의 위치 (cm). x: +1루 방향, z: 지면 기준 높이. 공 중심 좌표.
struct PlateCrossing
{
    double xMid = 0.0;
    double zMid = 0.0;
    double xBack = 0.0;
    double zBack = 0.0;
};

struct AbsZone
{
    double topCm = 0.0;
    double bottomCm = 0.0;
    double halfWidthCm = 0.0;
};

AbsZone ComputeAbsZone(const AbsRules& rules, double batterHeightCm);

// 좌우: 중간면 기준. 상하: 중간면과 끝면 모두 충족 (05 §8.1).
bool IsAbsStrike(const PlateCrossing& crossing, double batterHeightCm, const AbsRules& rules);

} // namespace kbu::rules
