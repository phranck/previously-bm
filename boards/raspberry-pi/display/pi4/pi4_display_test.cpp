//
// pi4_display_test.cpp
//
// Tests of the Pi 4 direct display driver's parts that are pure
// calculation: its display list entries and where their line buffers go
// beside the other HDMI output's (list_entry.hpp), its HDMI PHY's
// settings and lanes (phy_settings.hpp), its register addresses worked out at
// run time (regs.hpp), and which channel it takes over from the registers it
// reads (channel_check.hpp), against the values they must produce. The
// register writes themselves need a Pi 4.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/display/pi4/channel_check.hpp"
#include "boards/raspberry-pi/display/pi4/list_entry.hpp"
#include "boards/raspberry-pi/display/pi4/phy_settings.hpp"
#include "boards/raspberry-pi/display/pi4/regs.hpp"
#include "core/bits/bits.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace {

using prvsly::test::Check;

std::uint32_t Bits(std::uint32_t word, unsigned high, unsigned low) {
  return kms::Get(kms::BitField{high, low}, word);
}

void TestDlist() {
  using kms::BuildList;
  using kms::DisplayList;
  using kms::Plane;

  // Unity: no scaling words.
  const Plane unity = {0xC1000000, 1920 * 4, 1920, 1080, 0, 0, 1920, 1080, false};
  DisplayList list = BuildList(unity, {}).value_or(DisplayList{});
  const auto &words = list.words;
  Check(list.count == 9, "pi4 unity entry", "8 words and the end word");
  Check(Bits(words.at(0), 30, 30) == 1 && Bits(words.at(0), 29, 24) == 8 && Bits(words.at(0), 15, 15) == 1 &&
            Bits(words.at(0), 4, 0) == 7 && Bits(words.at(0), 14, 13) == 2 && Bits(words.at(0), 12, 11) == 3,
        "pi4 unity entry", "control: valid, size 8, unity, RGBA8888, ARGB, expand");
  Check(words.at(2) == ((1U << 30U) | (0xFFFU << 4U)), "pi4 unity entry", "fixed opaque alpha");
  Check(words.at(3) == (1920U | (1080U << 16U)), "pi4 unity entry", "source size");
  Check(words.at(4) == 0xC0C0C0C0 && words.at(5) == 0xC1000000 && words.at(6) == 0xC0C0C0C0 &&
            words.at(7) == 1920 * 4,
        "pi4 unity entry", "context, pointer, context, pitch");
  Check(words.at(8) == 0x80000000, "pi4 unity entry", "end word");
  Check(kms::LbmWords(unity) == 0, "pi4 unity entry", "no line buffer memory");

  // The NeXT's 1120x832 filling 1080p, sharp: 1454x1080 at 233
  // (core/picture/view_layout_test.cpp).
  const Plane sharp = {0xC2000000, 1120 * 4, 1120, 832, 233, 0, 1454, 1080, true};
  list = BuildList(sharp, {.lbm = 32768, .kernel = 3083}).value_or(DisplayList{});
  Check(list.count == 18, "pi4 sharp entry", "17 words and the end word");
  Check(Bits(words.at(0), 29, 24) == 17 && Bits(words.at(0), 15, 15) == 0 && Bits(words.at(0), 7, 5) == 0 &&
            Bits(words.at(0), 10, 8) == 0,
        "pi4 sharp entry", "control: size 17, scaled, PPF both ways in both channels");
  Check(words.at(1) == 233U, "pi4 sharp entry", "position");
  Check(words.at(3) == (1454U | (1080U << 16U)), "pi4 sharp entry", "size on screen");
  Check(words.at(4) == (1120U | (832U << 16U)), "pi4 sharp entry", "source size");
  Check(words.at(9) == 32768, "pi4 sharp entry", "line buffer memory address");
  // Step 1120/1454 in 16.16: 50481, with 946/65536 of a pixel left over.
  // Phase -32/64 plus half the step (24/64) = -8/64; half the error is
  // less than 1/64.
  const std::uint32_t horizontal = words.at(10);
  Check(Bits(horizontal, 31, 31) == 1 && Bits(horizontal, 30, 30) == 1 && Bits(horizontal, 24, 8) == 50481 &&
            Bits(horizontal, 6, 0) == 0x78,
        "pi4 sharp entry", "horizontal PPF: no interpolation, AGC, step, phase -8/64");
  // Step 832/1080: 50486, with 1072/65536 left over, half of it less than
  // 1/64: the phase is -8/64 as well.
  const std::uint32_t vertical = words.at(11);
  Check(Bits(vertical, 24, 8) == 50486 && Bits(vertical, 6, 0) == 0x78 && words.at(12) == 0xC0C0C0C0,
        "pi4 sharp entry", "vertical PPF and its context word");
  Check(words.at(13) == 3083 && words.at(14) == 3083 && words.at(15) == 3083 && words.at(16) == 3083,
        "pi4 sharp entry", "four kernel words");
  Check(words.at(17) == 0x80000000, "pi4 sharp entry", "end word");
  // 1120 x 16 = 17920 bytes, a multiple of 128; / 4 = 4480 words, a
  // multiple of 64.
  Check(kms::LbmWords(sharp) == 4480, "pi4 sharp entry", "line buffer memory 4480 words");

  // Smooth: no "no interpolation" bit.
  Plane smooth = sharp;
  smooth.nearest = false;
  list = BuildList(smooth, {.lbm = 32768, .kernel = 3072}).value_or(DisplayList{});
  Check(Bits(words.at(10), 31, 31) == 0 && Bits(words.at(11), 31, 31) == 0 && words.at(13) == 3072,
        "pi4 smooth entry", "interpolating PPF, smooth kernel");

  // Only vertical scaling: mode 5, no horizontal PPF word.
  const Plane only_vertical = {0xC3000000, 1280 * 4, 1280, 360, 0, 0, 1280, 720, true};
  list = BuildList(only_vertical, {.lbm = 100, .kernel = 7}).value_or(DisplayList{});
  Check(Bits(words.at(0), 7, 5) == 5 && Bits(words.at(0), 10, 8) == 5 && list.count == 17, "pi4 vertical entry",
        "vertical PPF only: mode 5, 16 words");

  // Shrinking to less than 2/3 can't be done with the PPF.
  const Plane shrink = {0xC4000000, 1920 * 4, 1920, 1080, 0, 0, 640, 360, true};
  Check(!BuildList(shrink, {}), "pi4 shrink entry", "refused");
}

// Where each output's plane puts its line buffer: in the kernel's part of
// line buffer memory, from word 32768 to 61440, clear of the other output's.
void TestLbmSplit() {
  const char *name = "pi4 line buffer split";
  // The NeXT's 1120 pixels scaled down the screen: 4480 words.
  constexpr unsigned kWords = 4480;
  Check(kms::PlaneLbmBase(kWords, {}) == 56960U, name, "one output: the top of line buffer memory");
  const kms::Area console = {.base = 56960, .size = kWords};
  Check(kms::PlaneLbmBase(kWords, console) == 52480U, name, "beside the console's plane: just below it");
  Check(kms::PlaneLbmBase(28672 - kWords, console) == 32768U, name, "the rest of the kernel's part, down to 32768");
  Check(!kms::PlaneLbmBase(28672 - kWords + 64, console), name, "more than is left beside the console's: none");
  Check(!kms::PlaneLbmBase(28672 + 64, {}), name, "never into the firmware's part below 32768");
  const kms::Area low = {.base = 32768, .size = kWords};
  Check(kms::PlaneLbmBase(kWords, low) == 56960U, name, "the other output's plane lower down: the top");
}

void TestPhy() {
  std::optional<kms::PhySettings> phy = kms::ComputePhy(148500000);
  Check(phy && phy->vco_divider == 3 && phy->vco_hz == 4455000000ULL && !phy->vco_high, "phy 148.5",
        "VCO 4.455 GHz, divider 3");
  // 4.455 GHz x 2 x 2^22 / 54 MHz / 4 = 4.455e9 x 2^21 / 54e6, in bits
  // 30:0, with "offset only" in bit 31.
  const double offset = 4455000000.0 * 2097152.0 / 54000000.0;
  Check(phy && phy->rm_offset == (static_cast<std::uint32_t>(offset) | 0x80000000U), "phy 148.5",
        "rate manager offset");
  Check(phy && phy->icp == 0x18 && phy->vco_gain == 5, "phy 148.5", "charge pump 0x18, VCO gain 5");
  Check(phy && phy->lanes.at(0).main_driver == 0x09 && phy->lanes.at(0).res_sel == 0x12 &&
            phy->lanes.at(0).termination == 0 && phy->lanes.at(3).main_driver == 0x0C &&
            phy->lanes.at(3).res_sel == 0x18 && phy->lanes.at(3).termination == 3,
        "phy 148.5", "75-165 MHz lane settings");

  phy = kms::ComputePhy(74250000);
  Check(phy && phy->vco_divider == 5 && phy->vco_gain == 6 && phy->icp == 0x18, "phy 74.25",
        "VCO 3.7125 GHz, divider 5, gain 6");
  phy = kms::ComputePhy(25175000);
  Check(phy && phy->vco_divider == 12 && phy->lanes.at(0).main_driver == 0x0A, "phy 25.175",
        "divider 12, slowest band");
  Check(!kms::ComputePhy(594000000), "phy 594", "refused (needs scrambling)");
}

void TestPhyLanes() {
  std::array<unsigned, kms::kPhyLanes> lanes = kms::PhyLanes(0);
  Check(lanes == std::array<unsigned, kms::kPhyLanes>{0, 1, 2, 3}, "phy lanes", "HDMI0 in order");
  Check(kms::PhyChannelSwap(0) == 0x3210, "phy lanes", "HDMI0 CHANNEL_SWAP 0x3210");
  lanes = kms::PhyLanes(1);
  Check(lanes == std::array<unsigned, kms::kPhyLanes>{1, 0, 3, 2}, "phy lanes",
        "HDMI1: lane 1, lane 0, clock, lane 2");
  Check(kms::PhyChannelSwap(1) == 0x2301, "phy lanes", "HDMI1 CHANNEL_SWAP 0x2301");
  // HDMI1's TX2 output carries the clock, so takes the clock lane's
  // settings; its clock output carries lane 2, a data lane.
  const std::optional<kms::PhySettings> phy = kms::ComputePhy(148500000);
  Check(phy && phy->lanes.at(lanes.at(2)).main_driver == 0x0C && phy->lanes.at(lanes.at(2)).res_sel == 0x18 &&
            phy->lanes.at(lanes.at(3)).main_driver == 0x09 && phy->lanes.at(lanes.at(3)).res_sel == 0x12,
        "phy lanes", "HDMI1 TX2 gets the clock's settings, the clock output a data lane's");
}

void TestRegisters() {
  const char *name = "pi4 registers";
  // The register tables are worked out while compiling; these are the same
  // helpers on values only known at run time.
  volatile std::uint32_t bus = 0x7E20A000;  // pixel valve 2
  volatile std::uint32_t offset = 0x44;
  Check(kms::FromBus(bus) == static_cast<kms::Mmio>(0xFE20A000), name, "a bus address as the ARM sees it");
  Check(kms::FromBus(bus) + offset == static_cast<kms::Mmio>(0xFE20A044), name, "a register at an offset from it");
  volatile unsigned channel = 2;
  Check(kms::hvs::Of(kms::hvs::DispCtrlX, channel) == 0x60, name, "channel 2's DISPCTRL");
  volatile unsigned fifo_bytes = 64;
  Check(kms::pv::FifoLevelFor(fifo_bytes) == 46, name, "a FIFO's level: its bytes less 6 pixels of 3 bytes");
}

// Which channel the HVS takes over, from the registers a Pi 4 at 1920x1080
// reads: `DISPCTRLx` `0x87800438`, enabled at 1920 by 1080, and `DISPSTATx`
// with its state in bits 31 and 30. A running channel reads `2` there, and
// for moments twice a frame `3`, and now and then `1`.
void TestChannelRefusal() {
  const char *name = "pi4 channel check";
  constexpr std::uint32_t kRunningCtrl = 0x87800438;
  constexpr std::uint32_t kStatRunning = 0xA0004421;
  constexpr std::uint32_t kStatThree = 0xE0004421;
  constexpr std::uint32_t kStatOne = 0x60004421;
  constexpr std::uint32_t kStatStopped = 0x20004421;
  Check(kms::ChannelRefusal(kRunningCtrl, kStatRunning) == kms::Refusal::kNone, name, "state 2: taken");
  Check(kms::ChannelRefusal(kRunningCtrl, kStatThree) == kms::Refusal::kNone, name,
        "state 3, as a running channel reads twice a frame: taken");
  Check(kms::ChannelRefusal(kRunningCtrl, kStatOne) == kms::Refusal::kNone, name,
        "state 1, as a running channel reads now and then: taken");
  Check(kms::ChannelRefusal(kRunningCtrl, kStatStopped) == kms::Refusal::kChannelStopped, name,
        "state 0: stopped");
  Check(kms::ChannelRefusal(kRunningCtrl & ~kms::hvs::CtrlEnable, kStatRunning) == kms::Refusal::kChannelStopped,
        name, "not enabled: stopped");
  Check(kms::ChannelRefusal(kms::hvs::CtrlEnable, kStatRunning) == kms::Refusal::kNoSize, name,
        "enabled at 0 by 0: no size");
}

}  // namespace

int main() {
  TestDlist();
  TestLbmSplit();
  TestPhy();
  TestPhyLanes();
  TestRegisters();
  TestChannelRefusal();
  return prvsly::test::Finish();
}
