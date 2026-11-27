// Deep Zoom - tests for double-double arithmetic.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/DoubleDouble.h"

#include <cmath>

using namespace dz;

namespace {
double relErr(const dd& a, const dd& b) {
    const dd diff = a - b;
    const double mag = std::abs(b.hi) > 0 ? std::abs(b.hi) : 1.0;
    return std::abs(diff.toDouble()) / mag;
}
}  // namespace

TEST_CASE("twoProd and twoSum are exact") {
    const double e = std::ldexp(1.0, -30);
    const dd p = twoProd(1.0 + e, 1.0 - e);  // = 1 - 2^-60 exactly
    CHECK(p.hi == 1.0);
    CHECK(p.lo == -std::ldexp(1.0, -60));

    const dd s = twoSum(1.0, 1e-20);
    CHECK(s.hi == 1.0);
    CHECK(s.lo == 1e-20);
}

TEST_CASE("dd keeps ~32 digits where double keeps ~16") {
    const dd one(1.0);
    const dd tiny(1e-25);
    const dd sum = one + tiny;
    CHECK((1.0 + 1e-25) - 1.0 == 0.0);  // plain double loses it
    CHECK(std::abs((sum - one).toDouble() - 1e-25) < 1e-40);

    const dd third = dd(1.0) / dd(3.0);
    CHECK(relErr(third * dd(3.0), dd(1.0)) < 1e-31);

    const dd x = dd(2.0) / dd(7.0);
    CHECK(relErr(x * dd(7.0) / dd(2.0), dd(1.0)) < 1e-31);
}

TEST_CASE("parse decimal text") {
    auto v = parseDD("0.1");
    REQUIRE(v);
    CHECK(relErr(*v, dd(1.0) / dd(10.0)) < 1e-32);

    v = parseDD("-1.25e3");
    REQUIRE(v);
    CHECK(v->toDouble() == -1250.0);

    v = parseDD("  42  ");
    REQUIRE(v);
    CHECK(v->toDouble() == 42.0);

    v = parseDD("1e-30");
    REQUIRE(v);
    CHECK(relErr(*v, dd(1.0) / ddPow10(30)) < 1e-31);

    v = parseDD(".5");
    REQUIRE(v);
    CHECK(v->toDouble() == 0.5);

    CHECK_FALSE(parseDD(""));
    CHECK_FALSE(parseDD("abc"));
    CHECK_FALSE(parseDD("1.2.3"));
    CHECK_FALSE(parseDD("1e"));
    CHECK_FALSE(parseDD(".e5"));
    CHECK_FALSE(parseDD("1.5x"));
}

TEST_CASE("parse keeps digits beyond double precision") {
    // These two differ only in the 30th significant digit.
    auto a = parseDD("-0.743643887037158704752191506114774");
    auto b = parseDD("-0.743643887037158704752191506114775");
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a->hi == b->hi);  // same as doubles...
    const double diff = (*b - *a).toDouble();
    CHECK(diff == doctest::Approx(-1e-33).epsilon(0.01));  // ...but dd sees the difference
}

TEST_CASE("format and round trip") {
    CHECK(formatDD(dd(1.0), 5) == "1.0000e+00");
    CHECK(formatDD(dd(-1250.0), 3) == "-1.25e+03");
    CHECK(formatDD(dd(0.0), 3) == "0.00e+00");
    CHECK(formatDD(dd(9.9999), 3) == "1.00e+01");
    CHECK(formatDD(dd(1e-30), 2) == "1.0e-30");

    // 31 significant digits is within dd precision (~31.9), so it round-trips exactly.
    const char* text = "-7.436438870371587047521915061148e-01";
    auto v = parseDD(text);
    REQUIRE(v);
    CHECK(formatDD(*v, 31) == text);

    // Arbitrary values survive text -> dd -> text -> dd.
    dd x = dd(1.0) / dd(7.0);
    for (int i = 0; i < 20; ++i) {
        const std::string s = formatDD(x, 33);
        auto back = parseDD(s);
        REQUIRE(back);
        CHECK(relErr(*back, x) < 1e-31);
        x = x * dd(-13.37) + dd(0.001);
    }
}

TEST_CASE("complex square") {
    const ddComplex z{dd(3.0), dd(4.0)};
    const ddComplex s = sqr(z);
    CHECK(s.re.toDouble() == -7.0);
    CHECK(s.im.toDouble() == 24.0);
}
