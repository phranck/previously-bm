/**
 * @file fraction.hpp
 * @brief A ratio as a fraction within limits, by continued fractions.
 *
 * Each step takes the integer part and inverts the rest; the last
 * convergent whose numerator and denominator are within the limits wins.
 * HDMI sound needs it for the MAI's sample rate, the audio clock over the
 * sample rate as N/M with N in 24 bits and M up to `256`
 * (`Pi4HdmiSound::RunHdmi` in
 * `boards/raspberry-pi/sound/hdmi_sound_device.cpp`). Pure computation, so
 * `core/numbers/fraction_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NUMBERS_FRACTION_HPP_
#define PRVSLY_CORE_NUMBERS_FRACTION_HPP_

namespace prvsly {

/** @brief A ratio of two whole numbers. */
struct Ratio {
  /// The dividend, from `0`; `0` by default. The HDMI sound passes its audio
  /// clock, 108 MHz (`kAudioClockHz` in
  /// `boards/raspberry-pi/sound/hdmi_sound_device.cpp`).
  unsigned long value = 0;
  /// The divisor, from `0`; `1` by default. The HDMI sound passes its sample
  /// rate, `48000`. `0` gives no convergent, so `BestFraction()` returns the
  /// largest numerator over `1`.
  unsigned long divisor = 1;
};

/** @brief A fraction, or the largest a fraction may be. */
struct Fraction {
  /// The numerator, from `0`; `0` by default. As a limit, the largest
  /// numerator allowed.
  unsigned long numerator = 0;
  /// The denominator, from `0`; `1` by default. As a limit, the largest
  /// denominator allowed; a result's is `1` or more.
  unsigned long denominator = 1;
};

/**
 * @brief The last convergent of a ratio within limits.
 *
 * The HDMI sound writes the result's numerator into `MAI_SMP`'s N and its
 * denominator less one into M (`Pi4HdmiSound::RunHdmi`).
 *
 * @param ratio The ratio, any.
 * @param limits The largest numerator and denominator, each from `0`. The
 *        HDMI sound passes `16777215`, N's 24 bits, and `256`, M's 8 bits
 *        plus one (`kMaiNMax`, `kMaiMMax`).
 * @return The fraction nearest the ratio among the convergents within the
 *         limits; if even the first convergent doesn't fit, or the divisor
 *         is `0`, the largest numerator over `1`.
 */
constexpr Fraction BestFraction(const Ratio &ratio, const Fraction &limits) {
  Fraction before{.numerator = 0, .denominator = 1};  // convergent k-2
  Fraction last{.numerator = 1, .denominator = 0};    // convergent k-1
  unsigned long dividend = ratio.value;
  unsigned long divisor = ratio.divisor;
  while (divisor != 0) {
    const unsigned long whole = dividend / divisor;
    const Fraction next{.numerator = whole * last.numerator + before.numerator,
                        .denominator = whole * last.denominator + before.denominator};
    if (next.numerator > limits.numerator || next.denominator > limits.denominator) {
      break;
    }
    before = last;
    last = next;
    const unsigned long rest = dividend % divisor;
    dividend = divisor;
    divisor = rest;
  }
  if (last.denominator == 0) {
    return {.numerator = limits.numerator, .denominator = 1};
  }
  return last;
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_NUMBERS_FRACTION_HPP_
