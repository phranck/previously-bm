//
// display_test.cpp
//
// Tests of the filter kernels both direct display drivers give the HVS
// (scaler_kernels.hpp), against the words the HVS has always been given and the
// shape each kernel must have, of the order both try the HDMI ports in
// (port_choice.hpp), of how both split the HVS's memories between the
// firmware's lists and the kernel's two outputs (memory_areas.hpp,
// hvs_region.hpp), and of how the log names what refused a takeover
// (refusal.hpp).
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/display/hvs_region.hpp"
#include "boards/raspberry-pi/display/memory_areas.hpp"
#include "boards/raspberry-pi/display/port_choice.hpp"
#include "boards/raspberry-pi/display/refusal.hpp"
#include "boards/raspberry-pi/display/scaler_kernels.hpp"
#include "core/testing/check.hpp"
#include "core/text/text_line.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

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

// The firmware's allocations in one of the HVS's memories, and a free
// stretch found clear of them.
void TestMemoryAreas() {
  const char *name = "memory areas";
  kms::MemoryAreas memory(1024);
  Check(memory.FindFree(36) == 988U, name, "nothing used: the top");
  memory.Add({.base = 900, .size = 124});
  Check(memory.FindFree(36) == 864U, name, "the top used: just below it");
  Check(!memory.Overlaps({.base = 864, .size = 36}) && memory.Overlaps({.base = 864, .size = 37}), name,
        "touching is not overlapping");
  memory.Add({.base = 0, .size = 864});
  Check(memory.FindFree(36) == 864U && !memory.FindFree(37), name, "only the gap between them, if it fits");
  memory.Clear();
  for (unsigned area = 0; area < 9; area++) {
    memory.Add({.base = 100 * area, .size = 50});
  }
  Check(memory.Overlaps({.base = 700, .size = 1}) && !memory.Overlaps({.base = 800, .size = 1}), name,
        "past eight areas none are noted");
  Check(!kms::MemoryAreas(16).FindFree(17), name, "nothing larger than the memory");
  kms::MemoryAreas middle(1024);
  middle.Add({.base = 500, .size = 100});
  Check(middle.FindFree(36) == 988U, name, "of two free stretches, the higher");
}

// What the other output's plane takes is kept clear of, as the firmware's
// allocations are.
void TestAreasTakenByTheOtherOutput() {
  const char *name = "memory beside the other output";
  kms::MemoryAreas memory(1024);
  const std::array<kms::Area, 1> other_upm = {{{.base = 988, .size = 36}}};
  Check(memory.FindFree(36, other_upm) == 952U, name, "the other output's prefetch buffer at the top: just below it");
  memory.Add({.base = 900, .size = 60});
  Check(memory.FindFree(36, other_upm) == 864U, name, "below both the firmware's and the other output's");
  const std::array<kms::Area, 3> nothing_left = {
      {{.base = 0, .size = 864}, {.base = 864, .size = 36}, {.base = 960, .size = 64}}};
  Check(!memory.FindFree(36, nothing_left), name, "no room left between them");
  const std::array<kms::Area, 1> empty = {{{.base = 500, .size = 0}}};
  Check(memory.FindFree(36, empty) == 988U, name, "an area of no size takes nothing");

  Check(kms::HighestFreeHandle(0) == 31U, name, "no handle used: the highest");
  Check(kms::HighestFreeHandle(0xC0000000U) == 29U, name, "the two highest used: the next");
  Check(!kms::HighestFreeHandle(0xFFFFFFFFU), name, "every handle used: none");
}

// Where each output's list region goes: clear of the lists on every enabled
// channel and of the other output's region, so two outputs never share one.
void TestRegionBase() {
  const char *name = "list region";
  constexpr unsigned kWords = kms::ListRegion::kWords;
  kms::MemoryAreas lists(kms::hvs::DlistWords);
  Check(kms::ListRegion::FindBase(lists, {}) == 3072U, name, "nothing in the way: the first base");
  const kms::Area console = kms::ListRegion(3072).Words();
  Check(console.base == 3072 && console.size == kWords, name, "a region's words from its base");
  const kms::ListRegion second(2048);
  Check(second.Kernel(false) == 2048U && second.Kernel(true) == 2048U + kms::hvs::KernelWords, name,
        "the smooth kernel at its base, the sharp one after it");
  Check(kms::ListRegion::FindBase(lists, console) == 2048U, name,
        "the console's region at the first base: the second output's at the next");
  lists.Add({.base = 2000, .size = 100});
  Check(kms::ListRegion::FindBase(lists, console) == 1024U, name,
        "the other channel's firmware list at the next: past it too");
  lists.Add({.base = 1000, .size = 100});
  Check(!kms::ListRegion::FindBase(lists, console), name, "none clear of both: not taken over");
  kms::MemoryAreas touching(kms::hvs::DlistWords);
  touching.Add({.base = 0, .size = 3072});
  Check(kms::ListRegion::FindBase(touching, {.base = 3072 + kWords, .size = kWords}) == 3072U, name,
        "a list and a region that only touch it leave it free");
}

// How the warning before the picture falls back to the firmware's
// framebuffer names the checks that refused.
void TestRefusals() {
  const char *name = "refusals";
  const auto written = [](const kms::Refusals &refusals) {
    prvsly::TextLine line;
    kms::WriteRefusals(line << "fed", refusals);
    return std::string(line.View());
  };
  Check(written({}) == "fed", name, "nothing refused: nothing added");
  Check(written({.hvs = kms::Refusal::kNone,
                 .ports = {kms::Refusal::kChannelStopped, kms::Refusal::kPixelValveStopped}}) ==
            "fed (HDMI0: its HVS channel is stopped, HDMI1: its pixel valve is stopped)",
        name, "each port refused, HDMI0 first");
  Check(written({.hvs = kms::Refusal::kNoListRoom, .ports = {kms::Refusal::kNone, kms::Refusal::kNoChannel}}) ==
            "fed (HDMI1: no HVS channel feeds it, no display list memory is free)",
        name, "a port and the HVS, the port first");
  Check(written({.hvs = kms::Refusal::kHvsStopped, .ports = {}}) == "fed (the HVS is stopped)", name,
        "the HVS alone");

  // Every refusal has words of its own, so the log tells each check apart.
  constexpr auto kLast = static_cast<unsigned>(kms::Refusal::kNoPrefetchHandle);
  bool distinct = true;
  for (unsigned first = 0; first <= kLast; first++) {
    for (unsigned second = first + 1; second <= kLast; second++) {
      distinct = distinct && kms::RefusalText(static_cast<kms::Refusal>(first)) !=
                                 kms::RefusalText(static_cast<kms::Refusal>(second));
    }
  }
  Check(distinct, name, "each refusal's words differ from every other's");
}

}  // namespace

int main() {
  TestKernels();
  TestTakePort();
  TestMemoryAreas();
  TestAreasTakenByTheOtherOutput();
  TestRegionBase();
  TestRefusals();
  return prvsly::test::Finish();
}
