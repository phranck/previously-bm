//
// pi5_display_test.cpp
//
// Tests the Pi 5's display list entries (boards/raspberry-pi/display/pi5/list_entry.cpp), the HVS
// memory areas (memory_areas.cpp) and HDMI PHY settings (phy_settings.cpp) on the host,
// against values worked out by hand: the NeXT's 1120x832 filling 1080p,
// 1454x1080 at (233, 0), and unscaled; the PLL's divider and rate manager
// offset for the standard TMDS rates, a display's own mode and the fastest
// rate without scrambling; and its register addresses worked out at run time
// (regs.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/display/pi5/ddc_plan.hpp"
#include "boards/raspberry-pi/display/pi5/list_entry.hpp"
#include "boards/raspberry-pi/display/pi5/memory_areas.hpp"
#include "boards/raspberry-pi/display/pi5/phy_settings.hpp"
#include "boards/raspberry-pi/display/pi5/regs.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <span>

namespace {

using prvsly::test::Check;

// The plane's list, or an empty one if it can't be shown.
kms::DisplayList Build(const kms::Plane &plane, const kms::PlaneMemory &memory, bool stepping_d) {
  return kms::BuildList(plane, memory, stepping_d).value_or(kms::DisplayList{});
}

kms::Plane Scaled(bool nearest) {
  return {.address = 0x12345678,
          .pitch = 1120 * 4,
          .src_width = 1120,
          .src_height = 832,
          .left = 233,
          .top = 0,
          .width = 1454,
          .height = 1080,
          .nearest = nearest};
}

void TestScaled() {
  const char *name = "pi5 scaled entry";
  const kms::PlaneMemory memory = {.upm_handle = 31, .upm_base = 100, .scaling = {.lbm = 36, .kernel = 3072}};
  kms::DisplayList list = Build(Scaled(false), memory, false);
  const auto &words = list.words;
  Check(list.count == 19, name, "18-word entry and the list's end word");
  if (list.count != 19) {
    return;
  }
  Check(words.at(0) == 0x52004007, name, "control 0: valid, 18 words, ARGB, RGBA8888, PPF");
  Check(words.at(1) == 0x000000E9, name, "position 0: x 233, y 0");
  Check(words.at(2) == 0x4000FFF0, name, "control 2 (C): fixed alpha, opaque");
  Check(words.at(3) == 0x043705AD, name, "position 1: 1454x1080 less one");
  Check(words.at(4) == 0x033F045F, name, "position 2: 1120x832 less one");
  Check(words.at(5) == 0xC0C0C0C0, name, "context");
  Check(words.at(6) == ((100U << 16U) | (31U << 10U)), name, "pointer 0: UPM base and handle");
  Check(words.at(7) == 0x12345678, name, "pointer 1: address");
  Check(words.at(8) == 4480, name, "pointer 2: pitch");
  Check(words.at(9) == 36, name, "line buffer start");
  // Steps in 16.16, even: 1120/1454 is 50481, so 50480 (0xC530) with
  // 2400/65536 of a pixel left over; 832/1080 is 50486 (0xC536) with 1072.
  // Phases -32/64 plus half the step (24/64) plus half the error in 64ths
  // (1 and 0): -7/64 and -8/64.
  Check(words.at(10) == 0x40C53079 && words.at(11) == 0x40C53678, name, "PPF words, smooth");
  Check(words.at(12) == 0xC0C0C0C0, name, "vertical PPF context");
  Check(words.at(13) == 3072 && words.at(16) == 3072, name, "kernel words");
  Check(words.at(17) == 0x80000000 && words.at(18) == 0x80000000, name, "entry end and list end");

  list = Build(Scaled(true), memory, true);
  Check(list.count == 19 && words.at(0) == 0x520C4007, name, "control 0 (D): fixed alpha mask");
  Check(words.at(2) == 0x2000FFF0, name, "control 2 (D)");
  Check(words.at(10) == 0xC0C53079 && words.at(11) == 0xC0C53678, name, "PPF words, sharp");

  kms::Plane high = Scaled(false);
  high.address = 0x0123456780ULL;
  list = Build(high, memory, false);
  Check(list.count == 19 && (words.at(6) & 0xFFU) == 0x01 && words.at(7) == 0x23456780, name,
        "address bits 39:32 in pointer 0");
  high.address = 1ULL << 40U;
  Check(!kms::BuildList(high, memory, false), name, "addresses past 40 bits refused");
}

void TestUnscaled() {
  const char *name = "pi5 unscaled entry";
  kms::Plane plane = Scaled(false);
  plane.width = 1120;
  plane.height = 832;
  const kms::DisplayList list = Build(plane, {}, false);
  const auto &words = list.words;
  Check(list.count == 10, name, "9-word entry and the list's end word");
  Check(words.at(0) == 0x4900C007, name, "control 0: 9 words, unity");
  Check(words.at(3) == 0x033F045F, name, "position 2 follows control 2");
  Check(words.at(8) == 0x80000000 && words.at(9) == 0x80000000, name, "entry end and list end");
  Check(kms::LbmBlocksFor(plane) == 0, name, "no line buffer");

  const auto use = kms::ReadEntry(std::span(words).first(list.count));
  Check(use && use->words == 9 && !use->has_lbm && use->upm_units == 36, name, "read back");
  Check(use && use->address == 0x12345678 && use->pitch == 4480, name, "its address and pitch read back");
  Check(!kms::ReadEntry(std::span(words).subspan(9, 1)), name, "the list's end stops reading");
}

void TestSizes() {
  const char *name = "pi5 memory sizes";
  // (4480 + 62) / 32 is 141 words, 4512 bytes a line; two lines are 35.25
  // units of 256 bytes.
  Check(kms::UpmUnitsFor(4480) == 36, name, "UPM for 1120 pixels: 36 units");
  Check(kms::UpmUnitsFor(7680) == 61, name, "UPM for 1920 pixels: 61 units");
  // 1120 pixels, 4 words a component, 3 components: 13440 words, 105
  // blocks of 128.
  Check(kms::LbmBlocksFor(Scaled(false)) == 105, name, "LBM for 1120 -> 1454: 105 blocks");

  const kms::PlaneMemory memory = {.upm_handle = 5, .upm_base = 20, .scaling = {.lbm = 40, .kernel = 3072}};
  const kms::DisplayList list = Build(Scaled(false), memory, false);
  const auto use = kms::ReadEntry(std::span(list.words).first(list.count));
  Check(use && use->words == 18 && use->upm_handle == 5 && use->upm_base == 20 && use->has_lbm && use->lbm == 40 &&
            use->lbm_blocks >= 105,
        name, "a scaled entry read back");

  kms::Plane small = Scaled(false);
  small.width = 700;  // less than 2/3 of 1120
  Check(!kms::BuildList(small, memory, false), name, "shrinking past 2/3 refused");
}

void TestPhy() {
  const char *name = "pi5 phy";
  struct Case {
    std::uint64_t hz;
    unsigned divider;
    std::uint32_t offset;
    std::uint32_t data;
    std::uint32_t clock;
  };
  constexpr std::array<Case, 4> kCases = {{
      {.hz = 27000000, .divider = 37, .offset = 0x97200000, .data = 0x80828700, .clock = 0x80828700},
      {.hz = 74250000, .divider = 13, .offset = 0x96580000, .data = 0x80828700, .clock = 0x80828700},
      {.hz = 148500000, .divider = 7, .offset = 0x98100000, .data = 0x80828700, .clock = 0x80828700},
      {.hz = 297000000, .divider = 3, .offset = 0x94A00000, .data = 0xC0870000, .clock = 0xC0870800},
  }};
  for (const Case &expected : kCases) {
    const auto phy = kms::ComputePi5Phy(expected.hz);
    const bool ok = phy && phy->vco_divider == expected.divider && phy->rm_offset == expected.offset &&
                    phy->data_lane == expected.data && phy->clock_lane == expected.clock && phy->word_select == 0;
    std::array<char, 80> what{};
    std::snprintf(what.data(), what.size(), "%llu Hz: divider, offset, lanes",
                  static_cast<unsigned long long>(expected.hz));
    Check(ok, name, what.data());
  }
  // A display's own mode, DMT 1366x768 at 85.5 MHz: dividers 10 to 14 keep
  // the VCO between 8 and 12 GHz, so the middle one, 12, at 10.26 GHz.
  const auto phy = kms::ComputePi5Phy(85500000);
  Check(phy && phy->vco_divider == 12 && phy->vco_hz == 10260000000ULL && phy->data_lane == 0x80828700, name,
        "85.5 MHz: divider 12, VCO 10.26 GHz");
  // The fastest rate without scrambling, 340 MHz: a bit rate of 3.4 GHz, and
  // only divider 3 keeps the VCO between 8 and 12 GHz, at 10.2 GHz; the
  // offset is 10.2 GHz over 54 MHz with 21 fraction bits, and "offset only".
  const auto fastest = kms::ComputePi5Phy(340000000);
  Check(fastest && fastest->vco_divider == 3 && fastest->vco_hz == 10200000000ULL &&
            fastest->rm_offset == 0x979C71C7 && fastest->data_lane == 0x848F8700 &&
            fastest->clock_lane == 0x849F8F00,
        name, "340 MHz: divider 3, VCO 10.2 GHz, the third lane row");
  Check(!kms::ComputePi5Phy(340000001), name, "above 340 MHz refused (no scrambling)");
}

// The firmware's allocations in one of the HVS's memories, and a free
// stretch found clear of them.
void TestMemoryAreas() {
  const char *name = "pi5 memory areas";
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
  const char *name = "pi5 memory beside the other output";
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

  kms::MemoryAreas lists(4096);
  constexpr std::array<unsigned, 3> kBases = {3072, 2048, 1024};
  constexpr unsigned kRegionWords = 88;
  Check(lists.FirstClear(kBases, kRegionWords, {}) == 3072U, name, "the first base without anything in the way");
  const std::array<kms::Area, 1> other_region = {{{.base = 3072, .size = kRegionWords}}};
  Check(lists.FirstClear(kBases, kRegionWords, other_region) == 2048U, name,
        "the other output's region at the first base: the next");
  lists.Add({.base = 2000, .size = 100});
  Check(lists.FirstClear(kBases, kRegionWords, other_region) == 1024U, name, "past the firmware's list too");
  lists.Add({.base = 1000, .size = 100});
  Check(!lists.FirstClear(kBases, kRegionWords, other_region), name, "none clear of both");

  Check(kms::HighestFreeHandle(0, 32) == 31U, name, "no handle used: the highest");
  Check(kms::HighestFreeHandle(0xC0000000U, 32) == 29U, name, "the two highest used: the next");
  Check(!kms::HighestFreeHandle(0xFFFFFFFFU, 32), name, "every handle used: none");
}

// True if CHUNK is a write of BYTE to the 8-bit address CHIP under
// CONDITIONS.
bool IsWrite(const kms::ddc::Chunk &chunk, std::uint8_t chip, std::uint8_t byte, std::uint32_t conditions) {
  return !chunk.read && chunk.send_address && chunk.chip == chip && chunk.write_byte == byte && chunk.bytes == 1 &&
         chunk.conditions == conditions;
}

// True if CHUNK reads 32 bytes from the EDID's read address into the block
// at OFFSET under CONDITIONS, sending the address first if ADDRESS.
bool IsRead(const kms::ddc::Chunk &chunk, std::size_t offset, bool address, std::uint32_t conditions) {
  return chunk.read && chunk.send_address == address && chunk.chip == 0xA1 && chunk.offset == offset &&
         chunk.bytes == 32 && chunk.conditions == conditions;
}

void TestDdcPlan() {
  const char *name = "pi5 ddc plan";
  using kms::ddc::CondNoStart;
  using kms::ddc::CondNoStop;
  using kms::ddc::CondRestart;
  // Linux's brcmstb_i2c_xfer() for drm_do_probe_ddc_edid(): the offset
  // written with a restart and no stop, then 128 bytes in four transfers of
  // 32, the first with no stop, the middle two with neither start nor stop,
  // the last with a stop.
  const kms::ddc::Plan base = kms::ddc::PlanEdidBlockRead(0);
  Check(base.count == 5 && IsWrite(base.chunks.at(0), 0xA0, 0x00, CondRestart | CondNoStop), name,
        "block 0: offset 0 written to 0xA0, restart, no stop");
  Check(IsRead(base.chunks.at(1), 0, true, CondNoStop) && IsRead(base.chunks.at(2), 32, false, CondNoStart | CondNoStop) &&
            IsRead(base.chunks.at(3), 64, false, CondNoStart | CondNoStop) &&
            IsRead(base.chunks.at(4), 96, false, CondNoStart),
        name, "then four reads of 32 bytes from 0xA1, the stop after the last");
  const kms::ddc::Plan first = kms::ddc::PlanEdidBlockRead(1);
  Check(first.count == 5 && IsWrite(first.chunks.at(0), 0xA0, 0x80, CondRestart | CondNoStop), name,
        "block 1: offset 128 in segment 0");
  // Blocks 2 and 3 are in segment 1, which is written to 0x30 (0x60) first.
  const kms::ddc::Plan third = kms::ddc::PlanEdidBlockRead(3);
  Check(third.count == 6 && IsWrite(third.chunks.at(0), 0x60, 0x01, CondRestart | CondNoStop) &&
            IsWrite(third.chunks.at(1), 0xA0, 0x80, CondRestart | CondNoStop) &&
            IsRead(third.chunks.at(2), 0, true, CondNoStop) && IsRead(third.chunks.at(5), 96, false, CondNoStart),
        name, "block 3: segment 1 written to 0x60, then offset 128");

  // Four bytes a data register, the first in the low byte.
  std::array<std::uint8_t, 6> bytes{};
  kms::ddc::Unpack(0x44332211, std::span(bytes).subspan(1));
  Check(bytes == std::array<std::uint8_t, 6>{0, 0x11, 0x22, 0x33, 0x44, 0}, name, "a data register's bytes, low first");
  bytes.fill(0);
  kms::ddc::Unpack(0x44332211, std::span(bytes).first(2));
  Check(bytes == std::array<std::uint8_t, 6>{0x11, 0x22, 0, 0, 0, 0}, name, "only as many as there is room for");
}

void TestRegisters() {
  const char *name = "pi5 registers";
  // The register tables are worked out while compiling; these are the same
  // helpers on values only known at run time.
  volatile std::uint32_t bus = 0x00400000;
  Check(kms::FromBus(bus) == static_cast<kms::Mmio>(0x1000400000ULL), name, "a bus address as the ARM sees it");
  volatile bool stepping_d = true;
  Check(&kms::hvs::Channels(stepping_d) == &kms::hvs::ChannelsD && &kms::hvs::Channels(!stepping_d) == &kms::hvs::ChannelsC,
        name, "the channels' registers of the stepping");
}

}  // namespace

int main() {
  TestRegisters();
  TestPhy();
  TestMemoryAreas();
  TestAreasTakenByTheOtherOutput();
  TestScaled();
  TestUnscaled();
  TestSizes();
  TestDdcPlan();
  return prvsly::test::Finish();
}
