#include "kbu/detmath/detmath.hpp"

#include "kbu/base/assert.hpp"

#include <limits>

namespace kbu::detmath {
namespace {

constexpr double kLn2Hi = 6.93147180369123816490e-01;
constexpr double kLn2Lo = 1.90821492927058770002e-10;
constexpr double kInvLn2 = 1.44269504088896338700e+00;
constexpr double kSqrtHalf = 7.07106781186547524401e-01;

// pi/2 를 세 조각으로 나눈 값 (fdlibm). 범위 축소 정밀도 확보용.
constexpr double kPio2Part1 = 1.57079632673412561417e+00;
constexpr double kPio2Part2 = 6.07710050630396597660e-11;
constexpr double kPio2Part3 = 2.02226624871116645580e-21;

constexpr double kPiOver6 = 5.23598775598298815658e-01;
constexpr double kSqrt3 = 1.73205080756887719318e+00;
constexpr double kTanPiOver12 = 2.67949192431122696e-01;

constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// sin(r), |r| <= pi/4 : 테일러 급수 r^21 항까지 (Horner)
double SinKernel(double r)
{
    const double r2 = r * r;
    double p = 1.0 / 51090942171709440000.0; // 1/21!
    constexpr double kCoeffs[] = {
        -1.0 / 121645100408832000.0, // -1/19!
        1.0 / 355687428096000.0,     // 1/17!
        -1.0 / 1307674368000.0,      // -1/15!
        1.0 / 6227020800.0,          // 1/13!
        -1.0 / 39916800.0,           // -1/11!
        1.0 / 362880.0,              // 1/9!
        -1.0 / 5040.0,               // -1/7!
        1.0 / 120.0,                 // 1/5!
        -1.0 / 6.0,                  // -1/3!
        1.0,
    };
    for (double c : kCoeffs) {
        p = p * r2 + c;
    }
    return p * r;
}

// cos(r), |r| <= pi/4 : 테일러 급수 r^22 항까지
double CosKernel(double r)
{
    const double r2 = r * r;
    double p = -1.0 / 1124000727777607680000.0; // -1/22!
    constexpr double kCoeffs[] = {
        1.0 / 2432902008176640000.0, // 1/20!
        -1.0 / 6402373705728000.0,   // -1/18!
        1.0 / 20922789888000.0,      // 1/16!
        -1.0 / 87178291200.0,        // -1/14!
        1.0 / 479001600.0,           // 1/12!
        -1.0 / 3628800.0,            // -1/10!
        1.0 / 40320.0,               // 1/8!
        -1.0 / 720.0,                // -1/6!
        1.0 / 24.0,                  // 1/4!
        -1.0 / 2.0,                  // -1/2!
        1.0,
    };
    for (double c : kCoeffs) {
        p = p * r2 + c;
    }
    return p;
}

// atan(t), |t| <= tan(pi/12) : 급수 t^35 항까지
double AtanKernel(double t)
{
    const double t2 = t * t;
    double p = 0.0;
    for (int k = 17; k >= 0; --k) {
        const double coeff = ((k % 2 == 0) ? 1.0 : -1.0) / static_cast<double>(2 * k + 1);
        p = p * t2 + coeff;
    }
    return p * t;
}

// x 를 k*(pi/2) + r 로 분해. 반환값 r, quadrant 에 k mod 4.
double ReduceHalfPi(double x, int& quadrant)
{
    KBU_ASSERT_MSG(x > -1.0e6 && x < 1.0e6, "detmath 삼각함수 입력 범위 초과");
    const double k = std::floor(x * (2.0 / kPi) + 0.5);
    const double r = ((x - k * kPio2Part1) - k * kPio2Part2) - k * kPio2Part3;
    const long long ki = static_cast<long long>(k);
    quadrant = static_cast<int>(((ki % 4) + 4) % 4);
    return r;
}

} // namespace

double Exp(double x)
{
    if (x != x) {
        return x;
    }
    if (x > 709.78) {
        return kInf;
    }
    if (x < -745.2) {
        return 0.0;
    }
    const double kf = std::floor(x * kInvLn2 + 0.5);
    const double r = (x - kf * kLn2Hi) - kf * kLn2Lo; // |r| <= ln2/2
    // exp(r) 테일러 급수 r^14 항까지
    double p = 1.0 / 87178291200.0; // 1/14!
    double factorial = 87178291200.0;
    for (int n = 13; n >= 0; --n) {
        factorial /= static_cast<double>(n + 1);
        p = p * r + 1.0 / factorial;
    }
    return std::ldexp(p, static_cast<int>(kf));
}

double Log(double x)
{
    if (x != x || x < 0.0) {
        return kNaN;
    }
    if (x == 0.0) {
        return -kInf;
    }
    if (x == kInf) {
        return kInf;
    }
    int e = 0;
    double m = std::frexp(x, &e); // x = m * 2^e, m in [0.5, 1)
    if (m < kSqrtHalf) {
        m *= 2.0;
        e -= 1;
    }
    const double f = (m - 1.0) / (m + 1.0); // |f| <= 0.1716
    const double f2 = f * f;
    double s = 2.0 / 23.0;
    for (int k = 10; k >= 0; --k) {
        s = s * f2 + 2.0 / static_cast<double>(2 * k + 1);
    }
    const double de = static_cast<double>(e);
    return (de * kLn2Lo + f * s) + de * kLn2Hi;
}

double Pow(double x, double y)
{
    if (y == 0.0) {
        return 1.0;
    }
    if (x == 0.0) {
        return y > 0.0 ? 0.0 : kInf;
    }
    if (x < 0.0) {
        const double yi = std::floor(y);
        if (yi != y) {
            return kNaN;
        }
        const double mag = Exp(y * Log(-x));
        const bool odd = std::floor(yi * 0.5) * 2.0 != yi;
        return odd ? -mag : mag;
    }
    return Exp(y * Log(x));
}

double Sin(double x)
{
    int q = 0;
    const double r = ReduceHalfPi(x, q);
    switch (q) {
    case 0:
        return SinKernel(r);
    case 1:
        return CosKernel(r);
    case 2:
        return -SinKernel(r);
    default:
        return -CosKernel(r);
    }
}

double Cos(double x)
{
    int q = 0;
    const double r = ReduceHalfPi(x, q);
    switch (q) {
    case 0:
        return CosKernel(r);
    case 1:
        return -SinKernel(r);
    case 2:
        return -CosKernel(r);
    default:
        return SinKernel(r);
    }
}

double Atan(double x)
{
    if (x != x) {
        return x;
    }
    const bool negative = x < 0.0;
    double a = negative ? -x : x;
    double base = 0.0;
    bool invert = false;
    if (a > 1.0) {
        a = 1.0 / a;
        invert = true;
    }
    if (a > kTanPiOver12) {
        a = (a * kSqrt3 - 1.0) / (a + kSqrt3);
        base = kPiOver6;
    }
    double result = base + AtanKernel(a);
    if (invert) {
        result = kHalfPi - result;
    }
    return negative ? -result : result;
}

double Atan2(double y, double x)
{
    if (x > 0.0) {
        return Atan(y / x);
    }
    if (x < 0.0) {
        return y >= 0.0 ? Atan(y / x) + kPi : Atan(y / x) - kPi;
    }
    if (y > 0.0) {
        return kHalfPi;
    }
    if (y < 0.0) {
        return -kHalfPi;
    }
    return 0.0;
}

double Sigmoid(double x)
{
    if (x >= 0.0) {
        return 1.0 / (1.0 + Exp(-x));
    }
    const double e = Exp(x);
    return e / (1.0 + e);
}

double Logit(double p)
{
    KBU_ASSERT_MSG(p > 0.0 && p < 1.0, "Logit 입력은 (0, 1) 범위여야 함");
    return Log(p) - Log(1.0 - p);
}

} // namespace kbu::detmath
