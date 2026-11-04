//
// fraction_test.cpp
//
// Tests of core/numbers/fraction.hpp: the last convergent within limits, by
// continued fractions, for the ratios HDMI sound needs (108 MHz over the
// sample rate), exact and limited, against values worked out by hand.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/numbers/fraction.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "fraction";

bool Is(const prvsly::Fraction &fraction, unsigned long numerator, unsigned long denominator) {
  return fraction.numerator == numerator && fraction.denominator == denominator;
}

}  // namespace

int main() {
  // 108 MHz / 48 kHz = 2250 exactly.
  Check(Is(prvsly::BestFraction({.value = 108000000, .divisor = 48000}, {.numerator = 0xFFFFFF, .denominator = 256}),
           2250, 1),
        kName, "108 MHz / 48 kHz is 2250/1");
  // 108 MHz / 44.1 kHz = 2448.98: 120000/49 is exact.
  Check(Is(prvsly::BestFraction({.value = 108000000, .divisor = 44100}, {.numerator = 0xFFFFFF, .denominator = 256}),
           120000, 49),
        kName, "108 MHz / 44.1 kHz is 120000/49");
  // Pi's convergents are 3, 22/7, 333/106: with denominators to 100, 22/7.
  Check(Is(prvsly::BestFraction({.value = 314159265, .divisor = 100000000}, {.numerator = 1000, .denominator = 100}),
           22, 7),
        kName, "pi with denominators to 100: 22/7, the last convergent that fits");
  // Nothing fits: the largest numerator over 1.
  Check(Is(prvsly::BestFraction({.value = 5000, .divisor = 1}, {.numerator = 100, .denominator = 10}), 100, 1), kName,
        "5000 with numerators to 100: 100/1");
  return prvsly::test::Finish();
}
