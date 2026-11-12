//
// machine_test.cpp
//
// Tests what the NeXT's machine works out without Previous
// (emulator/previous/machine/machine_rules.hpp): the kind of ROM each
// machine starts from and the kinds that start it, a ROM's kind by its size
// and name, a ROM's file name, the newer of two ROMs, a path on the card
// that fits or doesn't, a frame due once a refresh and again from now after
// a pause, a display's refresh rate and its measure with a refresh missed,
// the NeXT's speed, the cycles a counter ran, and a share in percent.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/machine_rules.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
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
        name, "the NeXTstation Color from the 68040's and the Turbos', as docs/ROMS.txt says");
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
  Check(prvsly::IsRomName("Rev_3.3_v74.BIN") && prvsly::IsRomName("x.Rom") && !prvsly::IsRomName("bin") &&
            !prvsly::IsRomName("rom.txt"),
        name, ".bin or .rom, in any case");
  Check(prvsly::LaterRomName("/roms/Rev_1.2_v.bin", "/roms/rev_1.0_v.BIN") &&
            !prvsly::LaterRomName("/roms/Rev_1.0.bin", "/roms/rev_1.2.bin"),
        name, "the later name, in any case, is the newer ROM");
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
  Check(pacer.Due(10.0), name, "the first frame is due at once");
  pacer.Shown(10.0, 50.0);
  Check(!pacer.Due(10.01) && pacer.Due(10.02), name, "the next a refresh later");
  pacer.Shown(10.02, 50.0);
  pacer.Shown(11.0, 50.0);
  Check(!pacer.Due(11.01) && pacer.Due(11.02), name, "after a pause, a refresh from now");
  Check(prvsly::PlausibleRefreshRate(60.0) && !prvsly::PlausibleRefreshRate(20.0) && !prvsly::PlausibleRefreshRate(250.0),
        name, "a display refreshes between 20 and 250 Hz");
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

}  // namespace

int main() {
  TestRoms();
  TestCardPath();
  TestFrames();
  TestRefreshRate();
  TestSpeed();
  return prvsly::test::Finish();
}
