//
// display_test.cpp
//
// Tests of the filter kernels both direct display drivers give the HVS
// (scaler_kernels.hpp), against the words the HVS has always been given and the
// shape each kernel must have, and of the order both try the HDMI ports in
// (port_choice.hpp).
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/display/port_choice.hpp"
#include "boards/raspberry-pi/display/scaler_kernels.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>

namespace {

using prvsly::test::Check;

// The taps of each phase: p, p + 8, p + 16, p + 24.
constexpr std::size_t kPhases = 8;
constexpr std::size_t kTapsPerPhase = 4;

int SignedTap(std::uint32_t word, unsigned slot) {
  constexpr unsigned kTapBits = 9;
  constexpr std::uint32_t kTapMask = 0x1FF;
  constexpr int kSignBit = 0x100;
  constexpr int kWrap = 0x200;
  const int tap = static_cast<int>((word >> (kTapBits * slot)) & kTapMask);
  return (tap & kSignBit) != 0 ? tap - kWrap : tap;
}

void TestKernel(kms::Filter filter, const char *name) {
  const kms::KernelTaps taps = kms::KernelCoefficients(filter);
  bool symmetric = true;
  bool in_range = true;
  bool sums = true;
  for (std::size_t tap = 0; tap < kms::kKernelTaps; tap++) {
    symmetric = symmetric && taps.at(tap) == taps.at(kms::kKernelTaps - 1 - tap);
    in_range = in_range && taps.at(tap) >= -256 && taps.at(tap) <= 255;
  }
  for (std::size_t phase = 0; phase < kPhases; phase++) {
    int sum = 0;
    for (std::size_t step = 0; step < kTapsPerPhase; step++) {
      sum += taps.at(phase + kPhases * step);
    }
    sums = sums && sum == 256;
  }
  Check(symmetric, name, "symmetric");
  Check(in_range, name, "coefficients fit 9 signed bits");
  Check(sums, name, "each phase's four taps add up to 256");

  const kms::KernelPacked words = kms::KernelWords(filter);
  bool packed = true;
  for (unsigned word = 0; word < 5; word++) {
    for (unsigned slot = 0; slot < 3; slot++) {
      packed = packed && SignedTap(words.at(word), slot) == taps.at(3 * word + slot);
    }
  }
  packed = packed && SignedTap(words.at(5), 0) == taps.at(15) && SignedTap(words.at(5), 1) == taps.at(15) &&
           (words.at(5) >> 18U) == 0;
  for (unsigned word = 6; word < 11; word++) {
    packed = packed && words.at(word) == words.at(10 - word);
  }
  Check(packed, name, "packed 3 per word, words 6-10 mirroring 4-0");
}

void TestKernels() {
  TestKernel(kms::Filter::Smooth, "kernel smooth");
  TestKernel(kms::Filter::Sharp, "kernel sharp");

  // The words the HVS has always been given, worked out by the code before
  // it was rewritten (8cf26c0): the same kernels, bit for bit.
  const kms::KernelPacked smooth = {0x07EFFC00, 0x07E3EFF8, 0x00600FFD, 0x01DCA632,
                                    0x034D749A, 0x0001C2E1, 0x034D749A, 0x01DCA632,
                                    0x00600FFD, 0x07E3EFF8, 0x07EFFC00};
  const kms::KernelPacked sharp = {0x00000000, 0x00040200, 0x00000201, 0x00000000,
                                   0x03FDFEFF, 0x0001FEFF, 0x03FDFEFF, 0x00000000,
                                   0x00000201, 0x00040200, 0x00000000};
  Check(kms::KernelWords(kms::Filter::Smooth) == smooth, "kernel smooth", "the words as before");
  Check(kms::KernelWords(kms::Filter::Sharp) == sharp, "kernel sharp", "the words as before");

  kms::KernelTaps taps = kms::KernelCoefficients(kms::Filter::Smooth);
  // Mitchell-Netravali at 1/16 pixel: (7/6 x^3 - 2 x^2 + 8/9) * 256.
  const double offset = 1.0 / 16;
  const double expected = ((7.0 * offset * offset * offset - 12.0 * offset * offset + 16.0 / 3.0) / 6.0) * 256.0;
  std::array<char, 96> what{};
  std::snprintf(what.data(), what.size(), "centre tap %d, Mitchell-Netravali %.1f", taps.at(15), expected);
  Check(std::abs(taps.at(15) - static_cast<int>(std::lround(expected))) <= 3, "kernel smooth", what.data());
  Check(taps.at(4) < 0 && taps.at(5) < 0, "kernel smooth", "negative lobes 1 to 2 pixels out");

  taps = kms::KernelCoefficients(kms::Filter::Sharp);
  bool box = true;
  for (std::size_t phase = 0; phase < kPhases; phase++) {
    int big = 0;
    int one = 0;
    int zero = 0;
    for (std::size_t step = 0; step < kTapsPerPhase; step++) {
      const int tap = taps.at(phase + kPhases * step);
      big += tap == 255 ? 1 : 0;
      one += tap == 1 ? 1 : 0;
      zero += tap == 0 ? 1 : 0;
    }
    box = box && big == 1 && one == 1 && zero == 2;
  }
  Check(box, "kernel sharp", "one tap of 255 (and its neighbour 1) per phase");
}

/**
 * @brief The order `kms::TakePort()` tries the ports in, and which it takes.
 *
 * Each case lists the ports a take was tried on; a port in `fed` is taken.
 */
void TestTakePort() {
  const char *name = "take port";
  std::array<unsigned, 4> tried{};
  std::size_t count = 0;
  std::array<bool, 2> fed{};
  const auto take = [&](unsigned port) {
    tried.at(count) = port;
    ++count;
    return fed.at(port);
  };
  const auto run = [&](std::optional<unsigned> only, std::array<bool, 2> plugged, std::array<bool, 2> feeding) {
    count = 0;
    fed = feeding;
    return kms::TakePort(only, plugged, take);
  };

  Check(run(std::nullopt, {false, true}, {true, true}) && count == 1 && tried.at(0) == 1, name,
        "both fed, a display on HDMI1: HDMI1, as with forced hotplug");
  Check(run(std::nullopt, {false, false}, {true, true}) && count == 1 && tried.at(0) == 0, name,
        "both fed, no display: HDMI0");
  Check(run(std::nullopt, {true, true}, {true, true}) && count == 1 && tried.at(0) == 0, name,
        "a display on each port at the start: HDMI0");
  Check(run(std::nullopt, {true, false}, {false, true}) && count == 3 && tried.at(2) == 1, name,
        "the plugged port not fed: any port fed after it");
  Check(run(1U, {true, false}, {true, true}) && count == 1 && tried.at(0) == 1, name, "the port asked for alone");
  Check(!run(1U, {true, true}, {true, false}) && count == 1, name, "the port asked for not fed: none, no other tried");
  Check(!run(2U, {true, true}, {true, true}) && count == 0, name, "a port that doesn't exist: none");
}

}  // namespace

int main() {
  TestKernels();
  TestTakePort();
  return prvsly::test::Finish();
}
