// quick_math.h -- exp, sin, cos, tan and pow for a synthesiser's inner loop.
//
// MinGW works most of these out on the x87 for msvcrt, several times slower
// than elsewhere, and TGSpeechBox asks for several a sample. These are out by
// some 1e-14 at the most, far less than 16 bits can tell.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace svs {

inline double quick_exp(double x) {
    if (!(x > -700 && x < 700)) return std::exp(x);
    // x is n times ln 2 and a rest of at most half of that
    double shifted = x * 1.4426950408889634 + 6755399441055744.0;
    double n = shifted - 6755399441055744.0;
    double r = (x - n * 6.93147180369123816490e-01) - n * 1.90821492927058770002e-10;
    // its power series, the even terms and the odd
    double s = r * r;
    double even = 1.0 + s * (1.0 / 2 + s * (1.0 / 24 + s * (1.0 / 720 + s * (1.0 / 40320 + s * (1.0 / 3628800 +
                  s * (1.0 / 479001600))))));
    double odd = 1.0 + s * (1.0 / 6 + s * (1.0 / 120 + s * (1.0 / 5040 + s * (1.0 / 362880 + s * (1.0 / 39916800 +
                 s * (1.0 / 6227020800.0))))));
    int64_t bits = (int64_t(n) + 1023) << 52;
    double power;
    std::memcpy(&power, &bits, sizeof power);
    return (even + r * odd) * power;
}

//: of an angle from -pi/2 to pi/2
inline double quick_sin(double x) {
    double s = x * x;
    double sum = -1.0 / 6 + s * (1.0 / 120 + s * (-1.0 / 5040 + s * (1.0 / 362880 + s * (-1.0 / 39916800 +
                 s * (1.0 / 6227020800.0 + s * (-1.0 / 1307674368000.0 + s * (1.0 / 355687428096000.0 +
                 s * (-1.0 / 121645100408832000.0 + s * (1.0 / 51090942171709440000.0)))))))));
    return x + x * s * sum;
}

//: of an angle from 0 to pi
inline double quick_cos(double x) { return quick_sin(1.57079632679489661923 - x); }

//: of an angle from 0 to just under pi/2
inline double quick_tan(double x) { return quick_sin(x) / quick_cos(x); }

//: of a number from 0 up
inline double quick_pow(double x, double y) { return x > 0 ? quick_exp(y * std::log(x)) : std::pow(x, y); }

}  // namespace svs
