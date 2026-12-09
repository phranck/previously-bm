//
// machine_test.cpp
//
// Tests what the NeXT's machine works out without Previous
// (emulator/previous/machine/machine_rules.hpp): the kind of ROM each
// machine starts from and the kinds that start it, a ROM's kind by its size
// and name, the sentence for a missing ROM, a ROM's file name, the newer of two ROMs, a path on the card
// that fits or doesn't, a frame due once the display's count of its refreshes
// moves and, without the count, once a refresh on the clock and again from
// now after a pause, a display's refresh rate and its measure with a refresh missed,
// the NeXT's speed, the cycles a counter ran, the NeXT's speed and its
// i860's share between two readings, and a share in percent.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/state.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace {

using prvsly::CardPath;
using prvsly::KindOfRom;
using prvsly::RomKind;
using prvsly::test::Check;

constexpr std::uint64_t kSmallRom = 64U * 1024U;   ///< A 68030 ROM's size.
constexpr std::uint64_t kLargeRom = 128U * 1024U;  ///< The others'.

void TestRoms() {
  const char *name = "ROMs";
  const auto kind_of = [](std::string_view machine) {
    return prvsly::RomKindOf(*std::ranges::find(prvsly::next::kMachines, machine, &prvsly::next::Machine::name));
  };
  Check(kind_of("NeXT Computer") == RomKind::k68030 && kind_of("NeXTcube") == RomKind::k68040 &&
            kind_of("NeXTstation Color") == RomKind::k68040,
        name, "the NeXT Computer starts from the 68030's ROM, the other machines without a Turbo from the 68040's");
  Check(kind_of("NeXTcube Turbo") == RomKind::kTurbo && kind_of("NeXTstation Turbo Color") == RomKind::kTurbo, name,
        "a Turbo starts from the Turbos' ROM");
  Check(prvsly::RomMachines(RomKind::k68030) == "NeXT Computer" &&
            prvsly::RomMachines(RomKind::k68040) == "NeXTcube, NeXTstation, NeXTstation Color" &&
            prvsly::RomMachines(RomKind::kTurbo) == "Turbos and Color",
        name, "each kind names the machines it starts, in the mockup's words");
  const auto starts = [](RomKind kind, std::string_view machine) {
    return prvsly::RomStarts(kind, *std::ranges::find(prvsly::next::kMachines, machine, &prvsly::next::Machine::name));
  };
  Check(starts(RomKind::k68030, "NeXT Computer") && !starts(RomKind::k68040, "NeXT Computer") &&
            !starts(RomKind::kTurbo, "NeXT Computer"),
        name, "the NeXT Computer starts from the 68030's ROM alone");
  Check(starts(RomKind::k68040, "NeXTcube") && !starts(RomKind::kTurbo, "NeXTcube") && starts(RomKind::k68040, "NeXTstation") &&
            !starts(RomKind::k68030, "NeXTstation"),
        name, "the NeXTcube and the NeXTstation from the 68040's alone");
  Check(starts(RomKind::k68040, "NeXTstation Color") && starts(RomKind::kTurbo, "NeXTstation Color") &&
            !starts(RomKind::k68030, "NeXTstation Color"),
        name, "the NeXTstation Color from the 68040's and the Turbos', as card/roms.txt says");
  Check(starts(RomKind::kTurbo, "NeXTcube Turbo") && !starts(RomKind::k68040, "NeXTcube Turbo") &&
            starts(RomKind::kTurbo, "NeXTstation Turbo Color") && !starts(RomKind::k68040, "NeXTstation Turbo Color"),
        name, "a Turbo from the Turbos' alone");
  Check(KindOfRom("Rev_1.0_v41.BIN", kSmallRom) == RomKind::k68030, name, "64K is the 68030's");
  Check(KindOfRom("Rev_2.5_v66.BIN", kLargeRom) == RomKind::k68040 && KindOfRom("Rev_3.3_v74.BIN", kLargeRom) == RomKind::kTurbo,
        name, "128K: 2.x is the 68040's and 3.x the Turbos'");
  Check(KindOfRom("turbo_v74.rom", kLargeRom) == RomKind::kTurbo && KindOfRom("next.rom", kLargeRom) == RomKind::k68040, name,
        "without a revision, v74 is the Turbos', and anything else the 68040's");
  Check(KindOfRom("Rev_3_3.bin", kLargeRom) == RomKind::kTurbo, name, "a revision with '_' counts too");
  Check(KindOfRom("ND_step1_v43.BIN", kLargeRom) == RomKind::kDimension &&
            KindOfRom("nd_step1_v43.rom", kLargeRom) == RomKind::kDimension &&
            prvsly::RomMachines(RomKind::kDimension) == "NeXTdimension" && !starts(RomKind::kDimension, "NeXTcube"),
        name, "the NeXTdimension's 128K ROM is its own kind, in any letter case, and starts no CPU board");
  Check(!KindOfRom("Rev_3.3_v74.BIN", kLargeRom + 1).has_value(), name, "another size is no ROM");
  Check(prvsly::LaterRomName("/roms/Rev_1.2_v.bin", "/roms/rev_1.0_v.BIN") &&
            !prvsly::LaterRomName("/roms/Rev_1.0.bin", "/roms/rev_1.2.bin"),
        name, "the later name, in any case, is the newer ROM");
}

void TestMissingRom() {
  const char *name = "missing ROM";
  prvsly::TextLine none;
  prvsly::MissingRomReason({.machine = "NeXTstation ", .path = ""}, none);
  Check(none.View() == "The card holds no ROM for the NeXTstation.", name,
        "without a ROM of its kind the sentence names the machine, without the blank Previous leaves after it");
  prvsly::TextLine named;
  prvsly::MissingRomReason({.machine = "NeXTstation ", .path = "/roms/Rev_2.5_v66.BIN"}, named);
  Check(named.View() == "The NeXTstation's ROM /roms/Rev_2.5_v66.BIN is not on the card.", name,
        "a ROM set but gone is named with its path");
  prvsly::TextLine turbo;
  prvsly::MissingRomReason({.machine = "NeXTcube Turbo Color", .path = ""}, turbo);
  Check(turbo.View() == "The card holds no ROM for the NeXTcube Turbo Color.", name, "a machine's whole name stays");
}

void TestCardPath() {
  const char *name = "card path";
  std::array<char, 32> out{};
  Check(CardPath("/", "roms", "a.bin", out) == 11 && std::string_view{out.data()} == "/roms/a.bin", name,
        "root, folder and name, one '/' between each");
  Check(CardPath("SD:/next", "", "previous.cfg", out) == 21 && std::string_view{out.data()} == "SD:/next/previous.cfg", name,
        "no folder, and a root without its '/'");
  Check(CardPath("/", "roms", "", out) == 6 && std::string_view{out.data()} == "/roms/", name, "a folder");
  Check(CardPath("/", "roms", "abcdefghijklmnopqrstuvwxyz", out) == 0, name, "a path too long for its room");
}

void TestFrames() {
  const char *name = "frames";
  prvsly::FramePacer pacer;
  pacer.Start(10.0);
  Check(pacer.Due(10.0, std::nullopt), name, "the first frame is due at once");
  pacer.Shown(10.0, 50.0, std::nullopt);
  Check(!pacer.Due(10.01, std::nullopt) && pacer.Due(10.02, std::nullopt), name,
        "without a display's count, the next a refresh later on the clock");
  pacer.Shown(10.02, 50.0, std::nullopt);
  pacer.Shown(11.0, 50.0, std::nullopt);
  Check(!pacer.Due(11.01, std::nullopt) && pacer.Due(11.02, std::nullopt), name, "after a pause, a refresh from now");
  Check(prvsly::PlausibleRefreshRate(60.0) && !prvsly::PlausibleRefreshRate(20.0) && !prvsly::PlausibleRefreshRate(250.0),
        name, "a display refreshes between 20 and 250 Hz");
}

/// A display's frame count as a frame is shown in `TestFramesByCount()`: `5`.
constexpr unsigned kShownCount = 5;
/// The HVS's largest frame count, after which it starts at `0` again: `63` (`hvs::FrameCountMask`).
constexpr unsigned kLastCount = 63;

void TestFramesByCount() {
  const char *name = "frames by the display's count";
  prvsly::FramePacer pacer;
  pacer.Start(10.0);
  Check(pacer.Due(10.0, kShownCount), name, "the first frame is due at once");
  pacer.Shown(10.0, 50.0, kShownCount);
  Check(!pacer.Due(10.001, kShownCount) && !pacer.Due(10.5, kShownCount), name,
        "no frame while the count stands where the last one was shown, however long the clock ran");
  Check(pacer.Due(10.001, kShownCount + 1), name, "the next as soon as the count moves, before the clock's refresh");
  pacer.Shown(10.001, 50.0, kLastCount);
  Check(pacer.Due(10.002, 0), name, "a count that starts at 0 again has moved on");
  pacer.Start(11.0);
  Check(pacer.Due(11.0, kLastCount), name, "after a start, due at once with the count where the last frame was shown");
  pacer.Shown(11.0, 50.0, kShownCount);
  Check(!pacer.Due(11.01, std::nullopt) && pacer.Due(11.02, std::nullopt), name,
        "a display whose count goes away is paced on the clock from the last frame");
}

void TestRefreshRate() {
  const char *name = "refresh rate";
  constexpr double kGap = 1.0 / 64.0;  // 64 Hz, exact in binary
  constexpr std::size_t kTimes = 21;
  std::array<double, kTimes> steady{};
  for (std::size_t index = 0; index < steady.size(); ++index) {
    steady.at(index) = 10.0 + (static_cast<double>(index) * kGap);
  }
  Check(prvsly::RefreshRate(steady) == 64.0, name, "the rate of steady refreshes");
  std::array<double, kTimes> missed = steady;
  for (std::size_t index = kTimes / 3; index < missed.size(); ++index) {
    missed.at(index) += kGap;  // one refresh missed: the gap before this one is twice as long
  }
  Check(prvsly::RefreshRate(missed) == 64.0, name, "the same with a refresh missed");
  Check(prvsly::RefreshRate(std::span{steady}.first(1)) == 0.0 && prvsly::RefreshRate({}) == 0.0, name,
        "no rate from fewer than two times");
  const std::array<double, 3> still{1.0, 1.0, 1.0};
  Check(prvsly::RefreshRate(still) == 0.0, name, "none from times without a gap");
}

void TestSpeed() {
  const char *name = "speed";
  Check(prvsly::SpeedFactor(66000000, 33.0, 2000000) == 1.0, name, "33 MHz's cycles in a second are its speed");
  Check(prvsly::SpeedFactor(33000000, 33.0, 2000000) == 0.5, name, "half of them half of it");
  Check(prvsly::SpeedFactor(1, 33.0, 0) == 1.0, name, "no time, the machine's speed");
  Check(prvsly::CyclesSince(70000000, 4000000) == 66000000 && prvsly::CyclesSince(5, 5) == 0, name,
        "a counter ran the cycles between two readings");
  Check(prvsly::CyclesSince(3000000, 4000000) == 3000000, name, "a counter that started again ran all it reads");
  Check(prvsly::Percent(prvsly::SpeedFactor(prvsly::CyclesSince(70000000, 4000000), 33.0, 10000000)) == 20, name,
        "66 million cycles in 10 s are 20% of a 33 MHz clock");
  Check(prvsly::Percent(1.0) == 100 && prvsly::Percent(0.0) == 0, name, "all of it is 100%, none 0%");
  Check(prvsly::Percent(0.336) == 34 && prvsly::Percent(0.334) == 33, name, "rounded to the nearest percent");
}

/// Both clocks of the readings `TestShares()` measures between: `33` MHz.
constexpr int kMegahertz = 33;
/// The earlier reading's time: `1000000` microseconds.
constexpr std::uint64_t kBeforeMicroseconds = 1000000;
/// The later's: `11000000`, ten seconds after it.
constexpr std::uint64_t kAfterMicroseconds = 11000000;
/// The m68k's count in the earlier reading: `4000000`.
constexpr std::uint64_t kBeforeM68k = 4000000;
/// In the later: `70000000`, 66 million cycles on, 20% of a 33 MHz clock in
/// ten seconds.
constexpr std::uint64_t kAfterM68k = 70000000;
/// The i860's count in the earlier reading: `1000000`.
constexpr std::uint64_t kBeforeI860 = 1000000;
/// In the later: `166000000`, 165 million cycles on, half of its clock.
constexpr std::uint64_t kAfterI860 = 166000000;
/// The i860's count in a later reading whose board the earlier had not:
/// `33000000`, a tenth of its clock in ten seconds.
constexpr std::uint64_t kNewBoardI860 = 33000000;
/// The m68k's count in a later reading after the NeXT started again:
/// `3300000`, below the earlier reading's, a hundredth of its clock.
constexpr std::uint64_t kRestartedM68k = 3300000;

/**
 * @brief `SharesBetween()` with the figures `SharesTest` in
 *        `tests/pi/checks_test.py` gives its Python twin, `shares_between()`
 *        in `tests/pi/checks.py`, so the two measure alike.
 */
void TestShares() {
  const char *name = "shares";
  const prvsly::machine::SpeedReading before{.uptime_microseconds = kBeforeMicroseconds,
                                             .m68k_cycles = kBeforeM68k,
                                             .m68k_megahertz = kMegahertz,
                                             .i860_cycles = kBeforeI860,
                                             .i860_megahertz = kMegahertz};
  prvsly::machine::SpeedReading after = before;
  after.uptime_microseconds = kAfterMicroseconds;
  after.m68k_cycles = kAfterM68k;
  after.i860_cycles = kAfterI860;
  const prvsly::SpeedShares shares = prvsly::SharesBetween(before, after);
  Check(prvsly::Percent(shares.next) == 20 && shares.i860 && prvsly::Percent(*shares.i860) == 50, name,
        "each counter's cycles in the time between two readings, against its own clock");
  after.i860_cycles = std::nullopt;
  Check(!prvsly::SharesBetween(before, after).i860, name, "no i860 share where the later reading has no board");
  prvsly::machine::SpeedReading without_board = before;
  without_board.i860_cycles = std::nullopt;
  after.i860_cycles = kNewBoardI860;
  const std::optional<double> new_board = prvsly::SharesBetween(without_board, after).i860;
  Check(new_board && prvsly::Percent(*new_board) == 10, name, "a board the earlier reading had not counts from 0");
  after.m68k_cycles = kRestartedM68k;
  Check(prvsly::Percent(prvsly::SharesBetween(before, after).next) == 1, name, "a counter that started again counts all it reads");
  after.uptime_microseconds = kBeforeMicroseconds;
  Check(prvsly::SharesBetween(before, after).next == 1.0, name, "no time between the readings is the clock's own speed");
}

}  // namespace

int main() {
  TestRoms();
  TestMissingRom();
  TestCardPath();
  TestFrames();
  TestFramesByCount();
  TestRefreshRate();
  TestSpeed();
  TestShares();
  return prvsly::test::Finish();
}
