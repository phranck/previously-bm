//
// cached_board_test.cpp
//
// Tests the board whose slow readings another core keeps current: when a
// take is due, that its answers come from the last take and never from the
// real board, that it has none before the first take, and that the quick
// readings come from the real board as they are.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-board/cached_board.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-board/fixed_board.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "admin cached board";

/// How often the cached board takes its readings in these tests: `0.5` s.
constexpr double kEverySeconds = 0.5;

/**
 * @brief A board that answers as a `FixedBoard` and counts how often its slow
 *        readings are asked for, as the Pi's board asks the firmware and the
 *        card for them.
 */
class CountingBoard final : public prvsly::admin::BoardSource {
public:
  /// @brief The board whose answers this one gives.
  prvsly::admin::FixedBoard fixed;
  /// @brief How often the ARM clock, the temperature, the power bits or the card were asked for; `0` at the start.
  mutable unsigned slow_reads = 0;

  [[nodiscard]] prvsly_board Board() const override { return fixed.Board(); }
  [[nodiscard]] std::optional<std::uint32_t> ArmMegahertz() const override {
    ++slow_reads;
    return fixed.ArmMegahertz();
  }
  [[nodiscard]] std::optional<double> TemperatureCelsius() const override {
    ++slow_reads;
    return fixed.TemperatureCelsius();
  }
  [[nodiscard]] std::optional<std::uint32_t> Throttled() const override {
    ++slow_reads;
    return fixed.Throttled();
  }
  [[nodiscard]] std::optional<double> SupplyVolts() const override { return fixed.SupplyVolts(); }
  [[nodiscard]] std::optional<prvsly::admin::MemoryReading> Memory() const override { return fixed.Memory(); }
  [[nodiscard]] std::optional<prvsly::admin::DiskReading> Disk() const override {
    ++slow_reads;
    return fixed.Disk();
  }
  [[nodiscard]] std::size_t Cores(std::span<prvsly::admin::CoreTime> out) const override { return fixed.Cores(out); }
  [[nodiscard]] std::optional<prvsly::admin::EmulatorReading> Emulator() const override { return fixed.Emulator(); }
  [[nodiscard]] std::optional<prvsly::SoundState> Sound() const override { return fixed.Sound(); }
};

void TestNoneBeforeTheFirstTake() {
  CountingBoard real;
  real.fixed.SetArmMegahertz(1500);
  const prvsly::admin::CachedBoard cached{real, kEverySeconds};
  Check(cached.Due(0.0) && cached.Due(100.0), kName, "the first take is due at once");
  Check(!cached.ArmMegahertz() && !cached.TemperatureCelsius() && !cached.Throttled() && !cached.Disk(), kName,
        "the slow readings are none before the first take");
  Check(real.slow_reads == 0, kName, "asking before the first take does not ask the real board");
}

void TestAnswersFromTheLastTake() {
  CountingBoard real;
  real.fixed.SetArmMegahertz(1500);
  real.fixed.SetTemperature(52.1);
  real.fixed.SetThrottled(0x00050005U);
  real.fixed.SetDisk(prvsly::admin::DiskReading{.total_mb = 30000, .free_mb = 20000});
  prvsly::admin::CachedBoard cached{real, kEverySeconds};
  cached.Take(100.0);
  const unsigned taken = real.slow_reads;
  Check(taken == 4, kName, "a take asks the real board for each slow reading once");

  real.fixed.SetArmMegahertz(600);
  real.fixed.SetTemperature(80.0);
  real.fixed.SetThrottled(0U);
  real.fixed.SetDisk(std::nullopt);
  Check(cached.ArmMegahertz() == 1500U && cached.TemperatureCelsius() == 52.1 && cached.Throttled() == 0x00050005U, kName,
        "the clock, the temperature and the power bits are those of the last take");
  const std::optional<prvsly::admin::DiskReading> disk = cached.Disk();
  Check(disk && disk->total_mb == 30000 && disk->free_mb == 20000, kName, "the card is that of the last take");
  Check(real.slow_reads == taken, kName, "reading the slow readings never asks the real board");

  Check(!cached.Due(100.0 + kEverySeconds / 2) && cached.Due(100.0 + kEverySeconds), kName,
        "the next take is due an interval after the last one, not before");
  cached.Take(100.0 + kEverySeconds);
  Check(cached.ArmMegahertz() == 600U && cached.TemperatureCelsius() == 80.0 && cached.Throttled() == 0U && !cached.Disk(), kName,
        "the next take replaces every slow reading, a missing one with none");
}

void TestQuickReadingsFromTheRealBoard() {
  CountingBoard real;
  real.fixed.SetBoard(PRVSLY_BOARD_PI4);
  real.fixed.SetSupplyVolts(std::nullopt);
  real.fixed.SetMemory(prvsly::admin::MemoryReading{.total_mb = 4096, .available_mb = 3000});
  const std::array<prvsly::admin::CoreTime, 2> cores{{{.busy_seconds = 1.0, .total_seconds = 2.0}, {.busy_seconds = 3.0, .total_seconds = 4.0}}};
  real.fixed.SetCores(cores);
  real.fixed.SetEmulator(prvsly::admin::EmulatorReading{.busy_seconds = 5.0, .uptime_seconds = 6, .memory_mb = 7});
  const prvsly::admin::CachedBoard cached{real, kEverySeconds};
  std::array<prvsly::admin::CoreTime, prvsly::admin::kCoresMax> out{};
  const std::size_t count = cached.Cores(out);
  const std::optional<prvsly::admin::MemoryReading> memory = cached.Memory();
  const std::optional<prvsly::admin::EmulatorReading> emulator = cached.Emulator();
  Check(cached.Board() == PRVSLY_BOARD_PI4 && !cached.SupplyVolts() && memory && memory->available_mb == 3000, kName,
        "the board, its supply and its memory are the real board's, without a take");
  Check(count == 2 && out.at(1).busy_seconds == 3.0 && emulator && emulator->uptime_seconds == 6 && !cached.Sound(), kName,
        "the cores, the emulator and the sound are the real board's, without a take");
}

}  // namespace

int main() {
  TestNoneBeforeTheFirstTake();
  TestAnswersFromTheLastTake();
  TestQuickReadingsFromTheRealBoard();
  return prvsly::test::Finish();
}
