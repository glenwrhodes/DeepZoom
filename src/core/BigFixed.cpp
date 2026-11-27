// Deep Zoom - 192-bit fixed-point numbers for view centres and reference orbits.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/BigFixed.h"

#include <cctype>
#include <cmath>
#include <vector>

namespace dz {

namespace {
using Limbs = std::array<std::uint32_t, BigFixed::kLimbs>;

Limbs negateLimbs(const Limbs& a) {
    Limbs r{};
    std::uint64_t carry = 1;
    for (int i = 0; i < BigFixed::kLimbs; ++i) {
        const std::uint64_t t = static_cast<std::uint64_t>(static_cast<std::uint32_t>(~a[static_cast<size_t>(i)])) + carry;
        r[static_cast<size_t>(i)] = static_cast<std::uint32_t>(t);
        carry = t >> 32;
    }
    return r;
}
}  // namespace

BigFixed::BigFixed(double d) {
    if (d == 0.0 || !std::isfinite(d)) return;
    const bool neg = d < 0.0;
    int e = 0;
    const double m = std::frexp(std::abs(d), &e);  // |d| = m * 2^e, m in [0.5, 1)
    std::uint64_t mant = static_cast<std::uint64_t>(std::ldexp(m, 53));  // exact, 53 bits
    // |d| = mant * 2^(e - 53); in units of 2^-kFracBits: mant << (e - 53 + kFracBits)
    int shift = e - 53 + kFracBits;
    if (shift <= -64) return;  // below resolution
    if (shift + 53 > 32 * kLimbs - 1) shift = 32 * kLimbs - 1 - 53;  // clamp overflow
    if (shift < 0) {
        mant >>= -shift;
        shift = 0;
    }
    Limbs r{};
    const int limb = shift / 32, bit = shift % 32;
    // Spread the (up to 64-bit) value over up to three limbs.
    const std::uint64_t lo = mant << bit;  // bits that overflow 64 are caught by `hi`
    const std::uint64_t hi = bit ? (mant >> (64 - bit)) : 0;
    const std::uint32_t parts[4] = {static_cast<std::uint32_t>(lo), static_cast<std::uint32_t>(lo >> 32),
                                    static_cast<std::uint32_t>(hi), 0};
    for (int k = 0; k < 3; ++k) {
        if (limb + k < kLimbs) r[static_cast<size_t>(limb + k)] = parts[k];
    }
    w_ = neg ? negateLimbs(r) : r;
}

BigFixed::BigFixed(const dd& v) { *this = BigFixed(v.hi) + BigFixed(v.lo); }

bool BigFixed::isZero() const {
    for (auto x : w_)
        if (x) return false;
    return true;
}

double BigFixed::toDouble() const {
    // Called on every escape check, so no ldexp: constant limb weights.
    static constexpr double kWeight[kLimbs] = {
        1.0 / 1461501637330902918203684832716283019655932542976.0,  // 2^-160
        1.0 / 340282366920938463463374607431768211456.0,            // 2^-128
        1.0 / 79228162514264337593543950336.0,                      // 2^-96
        1.0 / 18446744073709551616.0,                               // 2^-64
        1.0 / 4294967296.0,                                         // 2^-32
        1.0};
    const bool neg = isNegative();
    const Limbs m = neg ? negateLimbs(w_) : w_;
    double v = 0.0;
    for (int i = 0; i < kLimbs; ++i) v += static_cast<double>(m[static_cast<size_t>(i)]) * kWeight[i];
    return neg ? -v : v;
}

dd BigFixed::toDD() const {
    const double hi = toDouble();
    const double lo = (*this - BigFixed(hi)).toDouble();
    return twoSum(hi, lo);
}

BigFixed operator+(const BigFixed& a, const BigFixed& b) {
    BigFixed r;
    std::uint64_t carry = 0;
    for (int i = 0; i < BigFixed::kLimbs; ++i) {
        const std::uint64_t t = static_cast<std::uint64_t>(a.w_[static_cast<size_t>(i)]) + b.w_[static_cast<size_t>(i)] + carry;
        r.w_[static_cast<size_t>(i)] = static_cast<std::uint32_t>(t);
        carry = t >> 32;
    }
    return r;
}

BigFixed operator-(const BigFixed& a) {
    BigFixed r;
    r.w_ = negateLimbs(a.w_);
    return r;
}

BigFixed operator-(const BigFixed& a, const BigFixed& b) { return a + (-b); }

BigFixed operator*(const BigFixed& a, const BigFixed& b) {
    constexpr int N = BigFixed::kLimbs;
    const bool neg = a.isNegative() != b.isNegative();
    const Limbs x = a.isNegative() ? negateLimbs(a.w_) : a.w_;
    const Limbs y = b.isNegative() ? negateLimbs(b.w_) : b.w_;
    std::uint32_t p[2 * N] = {};
    for (int i = 0; i < N; ++i) {
        const std::uint64_t xi = x[static_cast<size_t>(i)];
        if (!xi) continue;
        std::uint64_t carry = 0;
        for (int j = 0; j < N; ++j) {
            const std::uint64_t t = xi * y[static_cast<size_t>(j)] + p[i + j] + carry;
            p[i + j] = static_cast<std::uint32_t>(t);
            carry = t >> 32;
        }
        p[i + N] = static_cast<std::uint32_t>(carry);
    }
    BigFixed r;
    for (int i = 0; i < N; ++i) r.w_[static_cast<size_t>(i)] = p[i + BigFixed::kFracLimbs];
    if (neg) r.w_ = negateLimbs(r.w_);
    return r;
}

bool operator<(const BigFixed& a, const BigFixed& b) {
    if (a.isNegative() != b.isNegative()) return a.isNegative();
    for (int i = BigFixed::kLimbs - 1; i >= 0; --i) {
        if (a.w_[static_cast<size_t>(i)] != b.w_[static_cast<size_t>(i)])
            return a.w_[static_cast<size_t>(i)] < b.w_[static_cast<size_t>(i)];
    }
    return false;
}

BigFixed BigFixed::twice() const { return *this + *this; }

BigFixed BigFixed::divSmall(std::uint32_t d) const {
    const bool neg = isNegative();
    Limbs m = neg ? negateLimbs(w_) : w_;
    std::uint64_t rem = 0;
    for (int i = kLimbs - 1; i >= 0; --i) {
        const std::uint64_t cur = (rem << 32) | m[static_cast<size_t>(i)];
        m[static_cast<size_t>(i)] = static_cast<std::uint32_t>(cur / d);
        rem = cur % d;
    }
    BigFixed r;
    r.w_ = neg ? negateLimbs(m) : m;
    return r;
}

BigComplex operator*(const BigComplex& a, const BigComplex& b) {
    return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
}

BigComplex sqr(const BigComplex& z) {
    return {(z.re + z.im) * (z.re - z.im), (z.re * z.im).twice()};
}

std::optional<BigFixed> parseBig(const std::string& text) {
    size_t i = 0;
    const size_t n = text.size();
    while (i < n && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    bool negative = false;
    if (i < n && (text[i] == '+' || text[i] == '-')) negative = text[i++] == '-';

    std::string digits;
    long long pointPos = -1;  // digits before the decimal point
    bool sawDigit = false;
    for (; i < n; ++i) {
        const char c = text[i];
        if (c == '.') {
            if (pointPos >= 0) return std::nullopt;
            pointPos = static_cast<long long>(digits.size());
        } else if (c >= '0' && c <= '9') {
            sawDigit = true;
            if (digits.size() < 400) digits += c;
            else if (pointPos < 0) return std::nullopt;  // absurdly long integer part
        } else {
            break;
        }
    }
    if (!sawDigit) return std::nullopt;
    if (pointPos < 0) pointPos = static_cast<long long>(digits.size());
    if (i < n && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        bool expNeg = false;
        if (i < n && (text[i] == '+' || text[i] == '-')) expNeg = text[i++] == '-';
        if (i >= n || !std::isdigit(static_cast<unsigned char>(text[i]))) return std::nullopt;
        long long e = 0;
        while (i < n && std::isdigit(static_cast<unsigned char>(text[i]))) {
            if (e < 100000) e = e * 10 + (text[i] - '0');
            ++i;
        }
        pointPos += expNeg ? -e : e;
    }
    while (i < n && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    if (i != n) return std::nullopt;

    // Split into integer and fraction digits around the (shifted) point.
    std::string intDigits, fracDigits;
    const long long len = static_cast<long long>(digits.size());
    if (pointPos <= 0) {
        if (-pointPos > 200) return BigFixed();  // far below resolution
        fracDigits = std::string(static_cast<size_t>(-pointPos), '0') + digits;
    } else if (pointPos >= len) {
        intDigits = digits + std::string(static_cast<size_t>(std::min<long long>(pointPos - len, 20)), '0');
    } else {
        intDigits = digits.substr(0, static_cast<size_t>(pointPos));
        fracDigits = digits.substr(static_cast<size_t>(pointPos));
    }
    long long intValue = 0;
    for (char c : intDigits) {
        intValue = intValue * 10 + (c - '0');
        if (intValue >= (1LL << 31)) return std::nullopt;
    }
    if (fracDigits.size() > 70) fracDigits.resize(70);  // beyond 2^-160 resolution

    // fraction = 0.d1 d2 ... dk, built from the last digit: f = (d + f) / 10.
    BigFixed f;
    for (auto it = fracDigits.rbegin(); it != fracDigits.rend(); ++it) {
        f = (f + BigFixed(static_cast<double>(*it - '0'))).divSmall(10);
    }
    BigFixed v = BigFixed(static_cast<double>(intValue)) + f;
    return negative ? -v : v;
}

std::string formatBig(const BigFixed& v, int fracDigits) {
    if (fracDigits < 0) fracDigits = 0;
    const bool neg = v.isNegative();
    const BigFixed mag = neg ? -v : v;
    std::uint64_t intPart = mag.limbs()[BigFixed::kLimbs - 1];
    // Fraction as kFracLimbs limbs; multiply by 10 to pull out each digit.
    std::array<std::uint32_t, BigFixed::kFracLimbs> frac{};
    for (int i = 0; i < BigFixed::kFracLimbs; ++i) frac[static_cast<size_t>(i)] = mag.limbs()[static_cast<size_t>(i)];
    std::vector<int> d;
    for (int k = 0; k <= fracDigits; ++k) {
        std::uint64_t carry = 0;
        for (int i = 0; i < BigFixed::kFracLimbs; ++i) {
            const std::uint64_t t = static_cast<std::uint64_t>(frac[static_cast<size_t>(i)]) * 10 + carry;
            frac[static_cast<size_t>(i)] = static_cast<std::uint32_t>(t);
            carry = t >> 32;
        }
        d.push_back(static_cast<int>(carry));
    }
    // Round on the extra digit.
    if (d.back() >= 5) {
        int k = fracDigits - 1;
        for (; k >= 0; --k) {
            if (++d[static_cast<size_t>(k)] < 10) break;
            d[static_cast<size_t>(k)] = 0;
        }
        if (k < 0) ++intPart;
    }
    d.pop_back();
    bool allZero = intPart == 0;
    for (int x : d) allZero = allZero && x == 0;
    std::string s = (neg && !allZero) ? "-" : "";
    s += std::to_string(intPart);
    if (fracDigits > 0) {
        s += '.';
        for (int x : d) s += static_cast<char>('0' + x);
    }
    return s;
}

}  // namespace dz
