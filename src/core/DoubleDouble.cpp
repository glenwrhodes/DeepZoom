// Deep Zoom - double-double arithmetic.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Algorithms follow Hida, Li & Bailey, "Library for Double-Double and
// Quad-Double Arithmetic" (2000) and Dekker (1971).
#include "core/DoubleDouble.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <vector>

namespace dz {

dd twoSum(double a, double b) {
    const double s = a + b;
    const double bb = s - a;
    const double err = (a - (s - bb)) + (b - bb);
    return {s, err};
}

dd quickTwoSum(double a, double b) {
    const double s = a + b;
    const double err = b - (s - a);
    return {s, err};
}

namespace {
// Dekker's split: a = hi + lo with each half having at most 26 significant bits.
inline void split(double a, double& hi, double& lo) {
    constexpr double kSplitter = 134217729.0;  // 2^27 + 1
    const double t = kSplitter * a;
    hi = t - (t - a);
    lo = a - hi;
}
}  // namespace

dd twoProd(double a, double b) {
    const double p = a * b;
    double ah, al, bh, bl;
    split(a, ah, al);
    split(b, bh, bl);
    const double err = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
    return {p, err};
}

dd operator+(const dd& a, const dd& b) {
    // Accurate (IEEE-style) addition.
    dd s = twoSum(a.hi, b.hi);
    dd t = twoSum(a.lo, b.lo);
    s.lo += t.hi;
    s = quickTwoSum(s.hi, s.lo);
    s.lo += t.lo;
    return quickTwoSum(s.hi, s.lo);
}

dd operator-(const dd& a) { return {-a.hi, -a.lo}; }

dd operator-(const dd& a, const dd& b) { return a + (-b); }

dd operator*(const dd& a, const dd& b) {
    dd p = twoProd(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return quickTwoSum(p.hi, p.lo);
}

dd operator*(const dd& a, double b) {
    dd p = twoProd(a.hi, b);
    p.lo += a.lo * b;
    return quickTwoSum(p.hi, p.lo);
}

dd operator/(const dd& a, const dd& b) {
    // Long division: three correction steps.
    const double q1 = a.hi / b.hi;
    dd r = a - b * q1;
    const double q2 = r.hi / b.hi;
    r = r - b * q2;
    const double q3 = r.hi / b.hi;
    dd q = quickTwoSum(q1, q2);
    return q + dd(q3);
}

bool operator==(const dd& a, const dd& b) { return a.hi == b.hi && a.lo == b.lo; }

bool operator<(const dd& a, const dd& b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }

dd ddAbs(const dd& a) { return a.hi < 0.0 ? -a : a; }

dd ddPow10(int e) {
    dd result(1.0);
    dd base(10.0);
    int n = e < 0 ? -e : e;
    while (n > 0) {  // exponentiation by squaring
        if (n & 1) result = result * base;
        base = base * base;
        n >>= 1;
    }
    return e < 0 ? dd(1.0) / result : result;
}

std::optional<dd> parseDD(const std::string& text) {
    size_t i = 0;
    const size_t n = text.size();
    while (i < n && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    bool negative = false;
    if (i < n && (text[i] == '+' || text[i] == '-')) negative = text[i++] == '-';

    dd value(0.0);
    int decimalExponent = 0;
    int digits = 0;
    bool seenPoint = false;
    bool sawDigit = false;
    for (; i < n; ++i) {
        const char c = text[i];
        if (c == '.') {
            if (seenPoint) return std::nullopt;
            seenPoint = true;
        } else if (c >= '0' && c <= '9') {
            sawDigit = true;
            // Digits past ~36 cannot change a dd value; just track the exponent.
            if (digits < 36) {
                value = value * 10.0 + dd(static_cast<double>(c - '0'));
                if (value.hi != 0.0) ++digits;
                if (seenPoint) --decimalExponent;
            } else if (!seenPoint) {
                ++decimalExponent;
            }
        } else {
            break;
        }
    }
    if (!sawDigit) return std::nullopt;
    if (i < n && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        bool expNegative = false;
        if (i < n && (text[i] == '+' || text[i] == '-')) expNegative = text[i++] == '-';
        if (i >= n || !std::isdigit(static_cast<unsigned char>(text[i]))) return std::nullopt;
        int e = 0;
        while (i < n && std::isdigit(static_cast<unsigned char>(text[i]))) {
            if (e < 100000) e = e * 10 + (text[i] - '0');
            ++i;
        }
        decimalExponent += expNegative ? -e : e;
    }
    while (i < n && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    if (i != n) return std::nullopt;
    if (decimalExponent < -340 || decimalExponent > 340) {
        if (value.hi == 0.0 || decimalExponent < -340) return dd(0.0);
        return std::nullopt;
    }

    if (decimalExponent > 0) value = value * ddPow10(decimalExponent);
    else if (decimalExponent < 0) value = value / ddPow10(-decimalExponent);
    return negative ? -value : value;
}

std::string formatDD(const dd& v, int significantDigits) {
    if (significantDigits < 1) significantDigits = 1;
    if (significantDigits > 34) significantDigits = 34;
    if (!std::isfinite(v.hi)) return v.hi != v.hi ? "nan" : (v.hi > 0 ? "inf" : "-inf");

    const bool negative = v.hi < 0.0;
    dd x = ddAbs(v);
    if (x.hi == 0.0) {
        std::string s = negative ? "-0." : "0.";
        s.append(static_cast<size_t>(significantDigits - 1), '0');
        return s + "e+00";
    }

    // Scale into [1, 10).
    int e = static_cast<int>(std::floor(std::log10(x.hi)));
    if (e > 0) x = x / ddPow10(e);
    else if (e < 0) x = x * ddPow10(-e);
    if (x.hi >= 10.0) { x = x / dd(10.0); ++e; }
    if (x.hi < 1.0) { x = x * 10.0; --e; }

    // Extract one more digit than needed, then round.
    std::vector<int> d(static_cast<size_t>(significantDigits) + 1);
    for (int k = 0; k <= significantDigits; ++k) {
        double digit = std::floor(x.hi);
        // The low part can make the true value fall just below an integer.
        if (x.hi == digit && x.lo < 0.0) digit -= 1.0;
        if (digit < 0.0) digit = 0.0;
        if (digit > 9.0) digit = 9.0;
        d[static_cast<size_t>(k)] = static_cast<int>(digit);
        x = (x - dd(digit)) * 10.0;
    }
    if (d.back() >= 5) {
        int k = significantDigits - 1;
        for (; k >= 0; --k) {
            if (++d[static_cast<size_t>(k)] < 10) break;
            d[static_cast<size_t>(k)] = 0;
        }
        if (k < 0) {  // 9.99... rounded up to 10.0
            d.insert(d.begin(), 1);
            ++e;
        }
    }

    std::string s;
    if (negative) s += '-';
    s += static_cast<char>('0' + d[0]);
    s += '.';
    for (int k = 1; k < significantDigits; ++k) s += static_cast<char>('0' + d[static_cast<size_t>(k)]);
    char exp[16];
    std::snprintf(exp, sizeof(exp), "e%c%02d", e < 0 ? '-' : '+', e < 0 ? -e : e);
    return s + exp;
}

}  // namespace dz
