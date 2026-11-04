/**
 * @file scaler_kernels.cpp
 * @brief The filter kernels: see `scaler_kernels.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/scaler_kernels.hpp"

#include <cmath>

namespace kms {

namespace {

/// Mitchell and Netravali's B: `1/3`, which with `kMitchellC` gives the
/// smooth kernel's two cubics.
constexpr double kMitchellB = 1.0 / 3.0;
/// Mitchell and Netravali's C: `1/3`.
constexpr double kMitchellC = 1.0 / 3.0;

/**
 * @brief One piece of Mitchell and Netravali's cubic (the paper's
 *        equation 8): k(x) = (cube |x|^3 + square |x|^2 + linear |x| +
 *        constant) / 6.
 */
struct Cubic {
  double cube;                 ///< The factor of |x|^3; no default.
  double square;               ///< The factor of |x|^2; no default.
  double linear;               ///< The factor of |x|; no default.
  double constant;             ///< The constant; no default.
};
/// The cubic within 1 of the centre, from B and C: `7`, `-12`, `0` and `16/3`
/// at B = C = 1/3.
constexpr Cubic kInner = {12 - 9 * kMitchellB - 6 * kMitchellC, -18 + 12 * kMitchellB + 6 * kMitchellC, 0.0,
                          6 - 2 * kMitchellB};
/// The cubic from 1 to 2 from the centre, from B and C: `-7/3`, `12`, `-20`
/// and `32/3` at B = C = 1/3.
constexpr Cubic kOuter = {-kMitchellB - 6 * kMitchellC, 6 * kMitchellB + 30 * kMitchellC,
                          -12 * kMitchellB - 48 * kMitchellC, 8 * kMitchellB + 24 * kMitchellC};
constexpr double kCubicDivisor = 6.0;  ///< The cubic is divided by this: `6`.
constexpr double kInnerRadius = 1.0;   ///< Where the inner piece ends: `1` source pixel out.
constexpr double kOuterRadius = 2.0;   ///< Where the outer piece ends: `2` source pixels out; `0` beyond.

// The kernel: taps sampled from 15.5 / 8 source pixels left of the centre
// in eighths of a pixel, 256 standing for one; half of them, as the other
// half mirrors them. Each of the 8 phases uses 4 taps.
constexpr std::size_t kHalfTaps = kKernelTaps / 2;    ///< The taps worked out: `16`; the rest mirror them.
constexpr double kSampleCentre = 15.5;                ///< The centre, in taps from the first: `15.5`.
constexpr double kSamplesPerPixel = 8.0;              ///< Taps a source pixel: `8`.
constexpr std::size_t kPhases = 8;                    ///< The phases: `8`.
constexpr std::size_t kPhasesAdjusted = kPhases / 2;  ///< The phases adjusted: `4`; the rest mirror them.
constexpr std::size_t kTapsPerPhase = 4;              ///< The taps a phase uses: `4`.
/// One, in a tap: `256`, which each phase's taps add up to.
constexpr int kUnity = 256;
/// The largest signed 9-bit tap: `255`. A tap of `256` becomes it, and the
/// tap next to it outwards gets the rest.
constexpr int kTapMax = 255;
/// The sharp kernel reaches this far either side: `0.5` source pixels, so
/// only the taps of the nearest pixel are `256`.
constexpr double kBoxHalfWidth = 0.5;
/// Values are rounded half up: `0.5` is added before rounding down.
constexpr double kHalf = 0.5;

// The HVS's words: three 9-bit taps each. Words 0 to 4 hold taps 0 to 14,
// word 5 the centre tap twice, words 6 to 10 mirror words 4 to 0.
constexpr unsigned kTapBits = 9;                         ///< A tap's bits: `9`, signed.
constexpr std::uint32_t kTapMask = (1U << kTapBits) - 1; ///< A tap's bits, set: `0x1FF`.
constexpr std::size_t kTapsPerWord = 3;                  ///< Taps a word: `3`, in bits `0` to `26`.
constexpr std::size_t kWordsOfTaps = 5;                  ///< Words holding taps 0 to 14: `5`.
constexpr std::size_t kCentreWord = 5;                   ///< The word holding the centre tap: word `5`.
constexpr std::size_t kCentreTap = kHalfTaps - 1;        ///< The centre tap: tap `15`.

/**
 * @brief Mitchell and Netravali's cubic.
 * @param offset The distance from the centre, in source pixels.
 * @return The filter's weight there: 8/9 at the centre, 0 from 2 pixels
 *         out.
 */
double MitchellNetravali(double offset) {
  const double distance = std::fabs(offset);
  const auto value = [distance](const Cubic &cubic) {
    return (cubic.cube * distance * distance * distance + cubic.square * distance * distance +
            cubic.linear * distance + cubic.constant) /
           kCubicDivisor;
  };
  if (distance < kInnerRadius) {
    return value(kInner);
  }
  if (distance < kOuterRadius) {
    return value(kOuter);
  }
  return 0.0;
}

/**
 * @brief Rounds to the nearest whole number, halves up.
 * @param value The number, within an `int`.
 * @return It rounded: `2.5` to `3`, `-2.5` to `-2`.
 */
int RoundHalfUp(double value) { return static_cast<int>(std::floor(value + kHalf)); }

/**
 * @brief Packs taps into a word.
 * @param slots The taps, the first in the lowest bits; a negative one in
 *        two's complement, each cut to its 9 bits.
 * @return The word, bits `27` to `31` clear.
 */
std::uint32_t PackTaps(const std::array<int, kTapsPerWord> &slots) {
  std::uint32_t word = 0;
  for (std::size_t slot = 0; slot < slots.size(); slot++) {
    word |= (static_cast<std::uint32_t>(slots.at(slot)) & kTapMask) << (kTapBits * slot);
  }
  return word;
}

}  // namespace

KernelTaps KernelCoefficients(Filter filter) {
  // The first half; the second mirrors it, tap 31 - i being tap i.
  std::array<int, kHalfTaps> half{};
  for (std::size_t tap = 0; tap < kHalfTaps; tap++) {
    const double offset = (static_cast<double>(tap) - kSampleCentre) / kSamplesPerPixel;
    if (filter == Filter::Smooth) {
      half.at(tap) = RoundHalfUp(MitchellNetravali(offset) * kUnity);
    } else {
      half.at(tap) = std::fabs(offset) < kBoxHalfWidth ? kUnity : 0;
    }
  }

  // Phase p (0 to 3) uses half[p], half[p + 8], half[15 - p] and
  // half[7 - p] (the last two through the mirror); phases 4 to 7 are their
  // mirror images. Each set is made to add up to 256 by adjusting its
  // largest tap, then every tap kept within 9 signed bits: a 256 becomes
  // 255, and the tap next to it outwards, in the same set, gets the 1. The
  // innermost tap has none outwards; these kernels never need it to spill,
  // and the AGC bit has the hardware make up a sum that is short.
  for (std::size_t phase = 0; phase < kPhasesAdjusted; phase++) {
    const std::array<std::size_t, kTapsPerPhase> taps = {phase, phase + kPhases, kHalfTaps - 1 - phase,
                                                         kPhases - 1 - phase};
    int sum = 0;
    std::size_t largest = taps.front();
    for (const std::size_t tap : taps) {
      sum += half.at(tap);
      if (half.at(tap) > half.at(largest)) {
        largest = tap;
      }
    }
    half.at(largest) += kUnity - sum;
    if (half.at(largest) > kTapMax) {
      const int spill = half.at(largest) - kTapMax;
      half.at(largest) = kTapMax;
      if (largest >= kPhases) {
        half.at(largest - kPhases) += spill;
      }
    }
  }

  KernelTaps taps{};
  for (std::size_t tap = 0; tap < kHalfTaps; tap++) {
    taps.at(tap) = half.at(tap);
    taps.at(kKernelTaps - 1 - tap) = half.at(tap);
  }
  return taps;
}

KernelPacked KernelWords(Filter filter) {
  const KernelTaps taps = KernelCoefficients(filter);
  KernelPacked words{};
  for (std::size_t word = 0; word < kWordsOfTaps; word++) {
    std::array<int, kTapsPerWord> slots{};
    for (std::size_t slot = 0; slot < slots.size(); slot++) {
      slots.at(slot) = taps.at(kTapsPerWord * word + slot);
    }
    words.at(word) = PackTaps(slots);
  }
  words.at(kCentreWord) = PackTaps({taps.at(kCentreTap), taps.at(kCentreTap), 0});
  for (std::size_t word = kCentreWord + 1; word < words.size(); word++) {
    words.at(word) = words.at(words.size() - 1 - word);
  }
  return words;
}

}  // namespace kms
