// Deep Zoom - 192-bit fixed-point numbers for view centres and reference orbits.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Two's complement, six 32-bit limbs: one integer limb (range +-2^31) and
// five fraction limbs (160 bits, a resolution of 2^-160 ~ 6.8e-49, about 48
// decimal digits). That is ~16 digits more than double-double, which is what
// lets the view centre and the reference orbit stay exact well below 1e-32.
// Addition is exact; multiplication truncates below 2^-160.
#pragma once

#include "core/DoubleDouble.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace dz {

class BigFixed {
public:
    static constexpr int kLimbs = 6;
    static constexpr int kFracLimbs = 5;
    static constexpr int kFracBits = 32 * kFracLimbs;

    BigFixed() = default;
    BigFixed(double d);     // NOLINT: implicit on purpose (exact)
    BigFixed(const dd& v);  // NOLINT: implicit on purpose (exact)

    double toDouble() const;
    dd toDD() const;
    bool isNegative() const { return static_cast<std::int32_t>(w_[kLimbs - 1]) < 0; }
    bool isZero() const;

    friend BigFixed operator+(const BigFixed& a, const BigFixed& b);
    friend BigFixed operator-(const BigFixed& a, const BigFixed& b);
    friend BigFixed operator-(const BigFixed& a);
    friend BigFixed operator*(const BigFixed& a, const BigFixed& b);
    BigFixed& operator+=(const BigFixed& b) { return *this = *this + b; }
    BigFixed& operator-=(const BigFixed& b) { return *this = *this - b; }
    friend bool operator==(const BigFixed& a, const BigFixed& b) { return a.w_ == b.w_; }
    friend bool operator!=(const BigFixed& a, const BigFixed& b) { return !(a == b); }
    friend bool operator<(const BigFixed& a, const BigFixed& b);

    BigFixed twice() const;            // exact
    BigFixed divSmall(std::uint32_t d) const;  // truncating

    const std::array<std::uint32_t, kLimbs>& limbs() const { return w_; }

private:
    std::array<std::uint32_t, kLimbs> w_{};  // little-endian; w_[5] is the integer part
};

// Decimal text <-> BigFixed. Accepts [+-]digits[.digits][e[+-]digits].
// Fails if the integer part does not fit in 31 bits.
std::optional<BigFixed> parseBig(const std::string& text);
// Fixed-point decimal with `fracDigits` digits after the point (rounded),
// e.g. "-0.74364388703715870475219150611477359852...".
std::string formatBig(const BigFixed& v, int fracDigits = 50);

struct BigComplex {
    BigFixed re, im;
};
inline BigComplex operator+(const BigComplex& a, const BigComplex& b) { return {a.re + b.re, a.im + b.im}; }
inline BigComplex operator-(const BigComplex& a, const BigComplex& b) { return {a.re - b.re, a.im - b.im}; }
inline bool operator==(const BigComplex& a, const BigComplex& b) { return a.re == b.re && a.im == b.im; }
BigComplex operator*(const BigComplex& a, const BigComplex& b);
// z^2, with two real multiplications: (x + y)(x - y) + 2xy i.
BigComplex sqr(const BigComplex& z);

}  // namespace dz
