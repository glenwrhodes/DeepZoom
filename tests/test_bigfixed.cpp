// Deep Zoom - tests for 192-bit fixed-point numbers.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/BigFixed.h"

#include <cmath>

using namespace dz;

TEST_CASE("doubles convert exactly both ways") {
    // Exact whenever the double's lowest bit is >= 2^-160 (true down to ~1e-32).
    for (double d : {0.0, 1.0, -1.0, 0.5, -0.75, 3.141592653589793, -2.718281828459045e-20, 1e-30, 123456.789,
                     -65536.0, 1e9}) {
        CAPTURE(d);
        CHECK(BigFixed(d).toDouble() == d);
    }
    CHECK(BigFixed(-0.25).isNegative());
    CHECK_FALSE(BigFixed(0.25).isNegative());
    CHECK(BigFixed(0.0).isZero());
}

TEST_CASE("arithmetic matches double-double where both are exact enough") {
    const dd a = dd(1.0) / dd(3.0), b = dd(-2.0) / dd(7.0);
    const BigFixed A(a), B(b);
    CHECK(std::abs(((A + B).toDD() - (a + b)).toDouble()) < 1e-31);
    CHECK(std::abs(((A - B).toDD() - (a - b)).toDouble()) < 1e-31);
    CHECK(std::abs(((A * B).toDD() - (a * b)).toDouble()) < 1e-31);
    CHECK(std::abs(((B * B).toDD() - (b * b)).toDouble()) < 1e-31);
    CHECK((BigFixed(-1.5) * BigFixed(-2.0)).toDouble() == 3.0);
    CHECK((BigFixed(-1.5) * BigFixed(2.0)).toDouble() == -3.0);
    CHECK(BigFixed(0.75).twice().toDouble() == 1.5);
    CHECK(BigFixed(-1.0).divSmall(4).toDouble() == -0.25);
    CHECK(BigFixed(-1.0) < BigFixed(0.5));
    CHECK(BigFixed(-0.5) < BigFixed(-0.25));
    CHECK_FALSE(BigFixed(0.5) < BigFixed(0.5));
}

TEST_CASE("keeps ~48 digits: far past double-double") {
    const BigFixed tiny = *parseBig("1e-45");
    const BigFixed diff = (BigFixed(1.0) + tiny) - BigFixed(1.0);
    CHECK(diff.toDouble() == doctest::Approx(1e-45).epsilon(1e-3));

    // (1 + e)^2 = 1 + 2e + e^2 with e = 1e-20: the e^2 = 1e-40 term survives.
    const BigFixed e = *parseBig("1e-20");
    const BigFixed sq = (BigFixed(1.0) + e) * (BigFixed(1.0) + e) - BigFixed(1.0) - e.twice();
    CHECK(sq.toDouble() == doctest::Approx(1e-40).epsilon(1e-6));
}

TEST_CASE("decimal text round trip") {
    const char* text = "-0.743643887037158704752191506114773598521428345";
    auto v = parseBig(text);
    REQUIRE(v);
    CHECK(formatBig(*v, 45) == text);
    CHECK(formatBig(*parseBig("2.5"), 3) == "2.500");
    CHECK(formatBig(*parseBig("-1.25e1"), 1) == "-12.5");
    CHECK(formatBig(*parseBig("9.9996"), 3) == "10.000");
    CHECK(formatBig(*parseBig("-0.00000000001"), 3) == "0.000");  // no "-0.000"
    CHECK(parseBig("1e-60")->isZero());   // below the 2^-160 resolution
    CHECK(!parseBig("1e-47")->isZero());  // above it
    CHECK(parseBig("-7.43643887037158704752191506114774e-01")->toDouble() == doctest::Approx(-0.743643887037158704));
    CHECK_FALSE(parseBig(""));
    CHECK_FALSE(parseBig("abc"));
    CHECK_FALSE(parseBig("1.2.3"));
    CHECK_FALSE(parseBig("1e"));
    CHECK_FALSE(parseBig("3000000000"));  // integer part beyond 31 bits

    // Random-ish values survive format -> parse at 48 digits.
    BigFixed x = BigFixed(dd(1.0) / dd(7.0));
    for (int i = 0; i < 20; ++i) {
        const auto back = parseBig(formatBig(x, 50));
        REQUIRE(back);
        CHECK(std::abs((*back - x).toDouble()) < 1e-48);
        x = x * BigFixed(-1.37) + BigFixed(0.001);
    }
}

TEST_CASE("complex square") {
    const BigComplex z{BigFixed(3.0), BigFixed(4.0)};
    const BigComplex s = sqr(z);
    CHECK(s.re.toDouble() == -7.0);
    CHECK(s.im.toDouble() == 24.0);
    const BigComplex p = z * BigComplex{BigFixed(1.0), BigFixed(-2.0)};
    CHECK(p.re.toDouble() == 11.0);
    CHECK(p.im.toDouble() == -2.0);
}
