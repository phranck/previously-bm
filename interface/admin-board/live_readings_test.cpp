//
// live_readings_test.cpp
//
// Tests the F12 Info panel's live readings: every value's text, missing
// values, the ARM clock from the board alone, the refresh interval, the per-core and emulator shares
// between samples, each core's share and the load's columns for the Info
// panel's lamps, the load history, and the revision used for redrawing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-board/live_readings.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-board/fixed_board.hpp"

#include "prvsly_kit_meters.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "f12 live readings";

std::string_view Text(const prvsly::f12::LiveReadings &readings, prvsly::f12::LiveId id) { return readings.Text(id).View(); }

void SetCores(prvsly::admin::FixedBoard &board, double busy, double total) {
  const std::array<prvsly::admin::CoreTime, 4> cores{{
      {.busy_seconds = busy, .total_seconds = total},
      {.busy_seconds = busy, .total_seconds = total},
      {.busy_seconds = busy, .total_seconds = total},
      {.busy_seconds = busy, .total_seconds = total},
  }};
  board.SetCores(cores);
}

void TestEveryReading() {
  prvsly::admin::FixedBoard board;
  board.SetArmMegahertz(1500);
  board.SetTemperature(52.1);
  board.SetThrottled(0x000A000BU);
  board.SetMemory(prvsly::admin::MemoryReading{.total_mb = 8192, .available_mb = 7000});
  board.SetDisk(prvsly::admin::DiskReading{.total_mb = 30000, .free_mb = 20000});
  SetCores(board, 0.0, 0.0);
  board.SetEmulator(prvsly::admin::EmulatorReading{.busy_seconds = 0.0, .uptime_seconds = 100, .memory_mb = 128});
  prvsly::f12::LiveReadings readings{board};
  readings.Update(100.0);
  using Id = prvsly::f12::LiveId;
  Check(Text(readings, Id::ArmClock) == "1500 MHz" && Text(readings, Id::Temperature) == "52.1 \xC2\xB0" "C" &&
            Text(readings, Id::Power) == "0x000A000B",
        kName, "the ARM clock, temperature and raw power bits");
  Check(Text(readings, Id::Memory) == "7000 / 8192 MB free" && Text(readings, Id::Card) == "20000 / 30000 MB free, 33 % used" &&
            Text(readings, Id::Uptime) == "00:01:40",
        kName, "memory, card space with its used share, and uptime");
  Check(Text(readings, Id::Load) == "0.00 / 0.00 / 0.00" && Text(readings, Id::Core0) == "n/a" && Text(readings, Id::Core1) == "n/a" &&
            Text(readings, Id::Core2) == "n/a" && Text(readings, Id::Core3) == "n/a" && Text(readings, Id::Emulator) == "n/a, 128 MB",
        kName, "the first load and no per-core shares until a second sample, with emulator memory already known");
  Check(readings.Revision() == prvsly::f12::kLiveReadings + 1, kName, "the first twelve texts and the load's first column count as changes");

  board.SetTemperature(60.0);
  readings.Update(100.0 + prvsly::f12::kLiveReadingSeconds / 2);
  Check(!readings.Due(100.0 + prvsly::f12::kLiveReadingSeconds / 2) && readings.Revision() == prvsly::f12::kLiveReadings + 1 &&
            Text(readings, Id::Temperature) == "52.1 \xC2\xB0" "C",
        kName, "half an interval later no new reading is taken");
  board.SetTemperature(52.1);
  Check(readings.Due(100.0 + prvsly::f12::kLiveReadingSeconds), kName, "a whole interval later the readings are due");
  SetCores(board, 102.0, 102.0);
  board.SetEmulator(prvsly::admin::EmulatorReading{.busy_seconds = 2.0, .uptime_seconds = 102, .memory_mb = 128});
  readings.Update(102.0);
  Check(Text(readings, Id::Core0) == "100 %" && Text(readings, Id::Core1) == "100 %" && Text(readings, Id::Core2) == "100 %" &&
            Text(readings, Id::Core3) == "100 %" && Text(readings, Id::Emulator) == "100 %, 128 MB" && Text(readings, Id::Uptime) == "00:01:42",
        kName, "four cores and the emulator at 100 percent between two samples two seconds apart");
  Check(readings.Revision() == prvsly::f12::kLiveReadings + 11, kName, "only the four cores' texts and shares, emulator and uptime changed");

  SetCores(board, 105.0, 105.0);
  readings.Update(105.0);
  Check(Text(readings, Id::Load) == "0.32 / 0.07 / 0.02", kName, "the one-, five- and fifteen-minute load after five seconds at full load");
  Check(readings.Revision() == prvsly::f12::kLiveReadings + 15, kName,
        "the load and its new column, the now-idle emulator and uptime changed, and nothing else was counted");
  SetCores(board, 107.0, 107.0);
  readings.Update(107.0);
  Check(Text(readings, Id::Uptime) == "00:01:47" && readings.Revision() == prvsly::f12::kLiveReadings + 16, kName,
        "an update two seconds later changes only uptime");
}

void TestLamps() {
  prvsly::admin::FixedBoard board;
  const auto set_cores = [&board](double busy, double total) {
    const std::array<prvsly::admin::CoreTime, 4> cores{{
        {.busy_seconds = busy, .total_seconds = total},
        {.busy_seconds = busy / 2, .total_seconds = total},
        {.busy_seconds = 0.0, .total_seconds = total},
        {.busy_seconds = busy, .total_seconds = total},
    }};
    board.SetCores(cores);
  };
  set_cores(0.0, 0.0);
  prvsly::f12::LiveReadings readings{board};
  readings.Update(100.0);
  Check(!readings.CoreShare(0) && !readings.CoreShare(3), kName, "no core has a share before a second sample");
  const std::span<const std::optional<double>> history = readings.LoadHistory();
  Check(history.size() == static_cast<std::size_t>(prvsly::kit::kChartColumns) && history.back() == 0.0 && !history.front(), kName,
        "the load's history is a chart's columns, the first load in the newest and none before it");
  Check(readings.LoadCores() == 4, kName, "the load is read against the board's four cores");
  set_cores(2.0, 2.0);
  readings.Update(102.0);
  Check(readings.CoreShare(0) == 1.0 && readings.CoreShare(1) == 0.5 && readings.CoreShare(2) == 0.0 && readings.CoreShare(3) == 1.0 &&
            !readings.CoreShare(4),
        kName, "each core's share of the last interval, from 0 to 1, and none past the board's cores");
  Check(readings.LoadHistory().back() == 0.0 && !readings.LoadHistory()[history.size() - 2], kName,
        "the history moves only once a load sample is due");
  set_cores(5.0, 5.0);
  readings.Update(105.0);
  const std::span<const std::optional<double>> later = readings.LoadHistory();
  Check(later.back() > 0.0 && later[later.size() - 2] == 0.0 && !later[later.size() - 3], kName,
        "every load sample adds a column on the right, the older ones moving left");
}

void TestMissingAndLongUptime() {
  prvsly::admin::FixedBoard board;
  board.SetTemperature(std::nullopt);
  board.SetThrottled(std::nullopt);
  board.SetMemory(std::nullopt);
  board.SetDisk(std::nullopt);
  board.SetEmulator(std::nullopt);
  prvsly::f12::LiveReadings readings{board};
  readings.Update(90061.0);
  using Id = prvsly::f12::LiveId;
  Check(Text(readings, Id::ArmClock) == "n/a" && Text(readings, Id::Temperature) == "n/a" && Text(readings, Id::Power) == "n/a" &&
            Text(readings, Id::Memory) == "n/a" && Text(readings, Id::Card) == "n/a" && Text(readings, Id::Load) == "n/a" &&
            Text(readings, Id::Emulator) == "n/a" && Text(readings, Id::Core0) == "n/a" && Text(readings, Id::Core3) == "n/a",
        kName, "every unavailable reading and all missing cores say n/a, not zero");
  Check(Text(readings, Id::Uptime) == "1d 01:01:01", kName, "uptime includes whole days and padded hours, minutes and seconds");
}

void TestGlobalApi() {
  prvsly::admin::FixedBoard board;
  board.SetArmMegahertz(1500);
  prvsly::f12::SetLiveBoardSource(board);
  prvsly::f12::UpdateLiveReadings(100.0);
  Check(prvsly::f12::LiveReadingsRevision() > 0 && prvsly::f12::LiveReadingText(prvsly::f12::LiveId::ArmClock).View() == "1500 MHz",
        kName, "the global source, update, revision and text functions, with the ARM clock the board's");
  board.SetArmMegahertz(600);
  prvsly::f12::UpdateLiveReadings(100.0 + prvsly::f12::kLiveReadingSeconds / 2);
  Check(prvsly::f12::LiveReadingText(prvsly::f12::LiveId::ArmClock).View() == "1500 MHz", kName,
        "no reading is taken while none is due, as in every round of the Control Board");
  prvsly::f12::UpdateLiveReadings(100.0 + prvsly::f12::kLiveReadingSeconds);
  Check(prvsly::f12::LiveReadingText(prvsly::f12::LiveId::ArmClock).View() == "600 MHz", kName, "a due reading takes the board's clock again");
}

}  // namespace

int main() {
  TestEveryReading();
  TestLamps();
  TestMissingAndLongUptime();
  TestGlobalApi();
  return prvsly::test::Finish();
}
