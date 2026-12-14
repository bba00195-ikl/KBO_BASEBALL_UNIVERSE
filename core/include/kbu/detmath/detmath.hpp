#pragma once

#include <cmath>

// 결정론 수학 (12 문서 §4.3, 13 문서 R5).
// 표준 라이브러리 초월 함수는 플랫폼·버전마다 마지막 비트가 다를 수 있으므로
// 판정 경로에서는 사칙연산·sqrt·floor·ldexp·frexp(모두 IEEE 754에서 정확)만으로 구현한 이 함수들을 쓴다.
namespace kbu::detmath {

inline constexpr double kPi = 3.14159265358979311600e+00;
inline constexpr double kHalfPi = 1.57079632679489655800e+00;
inline constexpr double kDegToRad = kPi / 180.0;
inline constexpr double kRadToDeg = 180.0 / kPi;

double Exp(double x);
double Log(double x);
double Pow(double x, double y);
double Sin(double x);
double Cos(double x);
double Atan(double x);
double Atan2(double y, double x);
double Sigmoid(double x);
double Logit(double p);

inline double Sqrt(double x)
{
    return std::sqrt(x); // IEEE 754 정확 반올림 연산
}

inline double Clamp(double x, double lo, double hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

} // namespace kbu::detmath
