// Deep Zoom - double-double arithmetic.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// A dd value is the unevaluated sum hi + lo of two doubles with |lo| <= ulp(hi)/2,
// giving about 106 bits (~32 decimal digits) of precision. It is used for the
// view centre and for computing reference orbits, which is what lets the
// renderer zoom far past the ~1e-15 limit of plain doubles.
//
// The algorithms (two-sum, Dekker split product) need strict IEEE double
// arithmetic: no fast-math, no FMA contraction. CMake sets that up.
#pragma once

#include <string>
#include <optional>

namespace dz {

struct dd {
    double hi = 0.0;
    double lo = 0.0;

    constexpr dd() = default;
    constexpr dd(double h) : hi(h), lo(0.0) {}  // NOLINT: implicit on purpose
    constexpr dd(double h, double l) : hi(h), lo(l) {}

    double toDouble() const { return hi + lo; }
};

// Error-free transformations.
dd twoSum(double a, double b);       // a + b exactly
dd quickTwoSum(double a, double b);  // a + b exactly, requires |a| >= |b|
dd twoProd(double a, double b);      // a * b exactly

dd operator+(const dd& a, const dd& b);
dd operator-(const dd& a, const dd& b);
dd operator-(const dd& a);
dd operator*(const dd& a, const dd& b);
dd operator*(const dd& a, double b);
dd operator/(const dd& a, const dd& b);
inline dd& operator+=(dd& a, const dd& b) { return a = a + b; }
inline dd& operator-=(dd& a, const dd& b) { return a = a - b; }
inline dd& operator*=(dd& a, const dd& b) { return a = a * b; }

bool operator==(const dd& a, const dd& b);
bool operator<(const dd& a, const dd& b);
inline bool operator>(const dd& a, const dd& b) { return b < a; }

dd ddAbs(const dd& a);
dd ddPow10(int e);  // 10^e, exact for 0 <= e <= 22 and accurate to dd precision otherwise

// Decimal text <-> dd. parse accepts [+-]digits[.digits][e[+-]digits].
std::optional<dd> parseDD(const std::string& text);
// Formats with the given number of significant digits (max 34), in
// scientific notation, e.g. "-7.43643887037158704752191506114774e-01".
std::string formatDD(const dd& v, int significantDigits = 33);

// Complex number with dd parts.
struct ddComplex {
    dd re, im;
};
inline ddComplex operator+(const ddComplex& a, const ddComplex& b) { return {a.re + b.re, a.im + b.im}; }
inline ddComplex operator-(const ddComplex& a, const ddComplex& b) { return {a.re - b.re, a.im - b.im}; }
inline ddComplex sqr(const ddComplex& z) {
    // (x + iy)^2 = x^2 - y^2 + 2ixy
    return {z.re * z.re - z.im * z.im, (z.re * z.im) * 2.0};
}

}  // namespace dz
