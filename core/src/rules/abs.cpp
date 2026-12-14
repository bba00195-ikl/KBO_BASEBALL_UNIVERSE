#include "kbu/rules/abs.hpp"

namespace kbu::rules {

AbsZone ComputeAbsZone(const AbsRules& rules, double batterHeightCm)
{
    AbsZone zone;
    zone.topCm = batterHeightCm * rules.topRatio;
    zone.bottomCm = batterHeightCm * rules.bottomRatio;
    zone.halfWidthCm = rules.plateWidthCm / 2.0 + rules.sideMarginCm;
    return zone;
}

bool IsAbsStrike(const PlateCrossing& crossing, double batterHeightCm, const AbsRules& rules)
{
    const AbsZone zone = ComputeAbsZone(rules, batterHeightCm);
    // 공의 일부라도 존에 걸치면 스트라이크 (abs.ballRadiusIncluded, 가정값).
    const double r = rules.ballRadiusIncluded ? rules.ballRadiusCm : 0.0;
    auto inVertical = [&](double z) { return z + r >= zone.bottomCm && z - r <= zone.topCm; };
    auto inHorizontal = [&](double x) { return x - r <= zone.halfWidthCm && x + r >= -zone.halfWidthCm; };
    return inHorizontal(crossing.xMid) && inVertical(crossing.zMid) && inVertical(crossing.zBack);
}

} // namespace kbu::rules
