/**
 * @file state_threads_test.cpp
 * @brief Tests that the latest speed reading and the NeXT's run are read
 *        whole while another thread publishes (`PublishSpeed()`,
 *        `LatestSpeed()`, `NoteRunProgress()` and `LatestRun()` in
 *        `state.hpp`), with a thread on the host as the emulator's and one as
 *        the admin's.
 *
 * The emulator's thread publishes a hundred thousand readings in a row,
 * without a pause between them, while the admin's thread reads the latest
 * over and over, and then as many runs in the same way. Every field of a
 * reading or a run is worked out from its number, so one put together from
 * two publications shows. Built with ThreadSanitizer, which reports any data
 * race between the two.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include "core/testing/check.hpp"
#include "emulator/dimension/i860_faults.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>

namespace {

using prvsly::machine::LatestRun;
using prvsly::machine::LatestSpeed;
using prvsly::machine::NextRun;
using prvsly::machine::NoteRunProgress;
using prvsly::machine::PublishSpeed;
using prvsly::machine::RunProgress;
using prvsly::machine::SpeedReading;

/// The readings the emulator's thread publishes, numbered from `1`: `100000`.
constexpr std::uint64_t kReadings = 100000;
/// The m68k's cycles per number of a reading: `33`, so its count is the
/// number times this.
constexpr std::uint64_t kM68kCyclesPerNumber = 33;
/// The i860's cycles per number of a reading that has a board: `7`.
constexpr std::uint64_t kI860CyclesPerNumber = 7;
/// Every how many numbers a reading has no board: every `3`rd.
constexpr std::uint64_t kBoardlessEvery = 3;
/// The spread of the clocks, which are the number's remainder by it: `97`.
constexpr std::uint64_t kMegahertzSpread = 97;
/// Every how many numbers the i860 is halted: every `2`nd.
constexpr std::uint64_t kHaltedEvery = 2;
/// The runs the emulator's thread publishes, numbered from `1`: `100000`.
constexpr unsigned kRuns = 100000;
/// Every how many numbers a run does not run: every `2`nd.
constexpr unsigned kStoppedEvery = 2;
/// Every how many numbers Previous cannot switch the NeXT on: every `3`rd.
constexpr unsigned kNotReadyEvery = 3;
/// The seconds a run's start lies after the clock's start per number: `0.25`.
constexpr double kSecondsPerNumber = 0.25;

/**
 * @brief The i860's faults of a number, every count and the last fault worked out from that number.
 * @param number The number.
 * @return Each kind's count the number plus the kind's index, the last fault the kind at the number's remainder by
 *         `kI860FaultKinds`, and its address the number's low 32 bits.
 */
prvsly::dimension::I860Faults FaultsOf(std::uint64_t number) {
  prvsly::dimension::I860Faults faults;
  for (std::size_t index = 0; index < prvsly::dimension::kI860FaultKinds; ++index) {
    faults.counts.at(index) = number + index;
  }
  faults.last = prvsly::dimension::FaultAt(number % prvsly::dimension::kI860FaultKinds);
  faults.last_address = static_cast<std::uint32_t>(number);
  return faults;
}

/**
 * @brief The reading of a number, every field of it worked out from that
 *        number.
 * @param number The number, from `1` to `kReadings`.
 * @return The reading: its time the number itself, the m68k's count the
 *         number times `kM68kCyclesPerNumber`, no board for every
 *         `kBoardlessEvery`th number and the number times
 *         `kI860CyclesPerNumber` otherwise, both clocks the number's
 *         remainder by `kMegahertzSpread`, the i860 halted for every
 *         `kHaltedEvery`th number, and its faults those of `FaultsOf()`.
 */
SpeedReading ReadingOf(std::uint64_t number) {
  const auto megahertz = static_cast<int>(number % kMegahertzSpread);
  return {.uptime_microseconds = number,
          .m68k_cycles = number * kM68kCyclesPerNumber,
          .m68k_megahertz = megahertz,
          .i860_cycles = number % kBoardlessEvery == 0 ? std::nullopt : std::optional(number * kI860CyclesPerNumber),
          .i860_megahertz = megahertz,
          .i860_halted = number % kHaltedEvery == 0,
          .i860_faults = FaultsOf(number)};
}

/**
 * @brief Whether a reading is the whole reading of its number.
 * @param reading The reading read.
 * @return `true` where every field is the one `ReadingOf()` gives its time,
 *         `false` where one comes from another publication.
 */
bool Whole(const SpeedReading &reading) {
  const SpeedReading expected = ReadingOf(reading.uptime_microseconds);
  return reading.m68k_cycles == expected.m68k_cycles && reading.m68k_megahertz == expected.m68k_megahertz &&
         reading.i860_cycles == expected.i860_cycles && reading.i860_megahertz == expected.i860_megahertz &&
         reading.i860_halted == expected.i860_halted && reading.i860_faults == expected.i860_faults;
}

/**
 * @brief The run of a number, every part of it worked out from that number.
 * @param number The number, from `1` to `kRuns`.
 * @return The run: its starts the number itself, not running for every
 *         `kStoppedEvery`th number, not ready for every `kNotReadyEvery`th,
 *         and started the number times `kSecondsPerNumber` seconds in.
 */
RunProgress RunOf(unsigned number) {
  return {.running = number % kStoppedEvery != 0,
          .ready = number % kNotReadyEvery != 0,
          .starts = number,
          .switched_on_at = number * kSecondsPerNumber};
}

/**
 * @brief Whether a run is the whole run of its number.
 * @param run The run read.
 * @return `true` where every part is the one `RunOf()` gives its starts, or
 *         the run before the first publication; `false` where one comes from
 *         another publication.
 */
bool WholeRun(const NextRun &run) {
  if (run.progress.starts == 0) {
    return !run.progress.running && !run.progress.ready && run.progress.switched_on_at == 0.0;
  }
  const RunProgress expected = RunOf(run.progress.starts);
  return run.progress.running == expected.running && run.progress.ready == expected.ready &&
         run.progress.switched_on_at == expected.switched_on_at;
}

/** @brief Publishes runs on one thread and reads them on another, and checks every run read. */
void TestRunAcrossThreads() {
  std::atomic<bool> reading{false};
  std::atomic<bool> done{false};
  bool every_run_whole = true;
  bool never_back = true;
  std::thread admin([&reading, &done, &every_run_whole, &never_back] {
    unsigned last = 0;
    reading.store(true, std::memory_order_release);
    // Once more after the last publication, so even a thread that started late reads one.
    bool published = false;
    do {
      published = done.load(std::memory_order_acquire);
      const NextRun latest = LatestRun();
      every_run_whole = every_run_whole && WholeRun(latest);
      never_back = never_back && latest.progress.starts >= last;
      last = latest.progress.starts;
    } while (!published);
  });
  // The publications begin once the admin's thread reads, so the two overlap.
  while (!reading.load(std::memory_order_acquire)) {
  }
  for (unsigned number = 1; number <= kRuns; ++number) {
    NoteRunProgress(RunOf(number));
  }
  done.store(true, std::memory_order_release);
  admin.join();
  prvsly::test::Check(every_run_whole && never_back && LatestRun().progress.starts == kRuns, "state threads",
                      "every run read while another thread published is one publication's, none goes back, and the last is the latest");
}

/** @brief Publishes speed readings on one thread and reads them on another, and checks every reading read. */
void TestSpeedAcrossThreads() {
  std::atomic<bool> reading{false};
  std::atomic<bool> done{false};
  bool every_read_whole = true;
  bool never_back = true;
  std::uint64_t whole_reads = 0;
  std::thread admin([&reading, &done, &every_read_whole, &never_back, &whole_reads] {
    std::uint64_t last = 0;
    reading.store(true, std::memory_order_release);
    // Once more after the last publication, so even a thread that started late reads one.
    bool published = false;
    do {
      published = done.load(std::memory_order_acquire);
      const std::optional<SpeedReading> latest = LatestSpeed();
      if (!latest) {
        continue;
      }
      every_read_whole = every_read_whole && Whole(*latest);
      never_back = never_back && latest->uptime_microseconds >= last;
      last = latest->uptime_microseconds;
      ++whole_reads;
    } while (!published);
  });
  // The publications begin once the admin's thread reads, so the two overlap.
  while (!reading.load(std::memory_order_acquire)) {
  }
  for (std::uint64_t number = 1; number <= kReadings; ++number) {
    PublishSpeed(ReadingOf(number));
  }
  done.store(true, std::memory_order_release);
  admin.join();
  const std::optional<SpeedReading> last = LatestSpeed();
  prvsly::test::Check(every_read_whole && never_back && whole_reads > 0, "state threads",
                      "every reading read while another thread published is one publication's, and none goes back");
  prvsly::test::Check(last && last->uptime_microseconds == kReadings && Whole(*last), "state threads",
                      "the last publication is the latest reading");
}

}  // namespace

/**
 * @brief Runs both tests across threads.
 * @return The check framework's result.
 */
int main() {
  TestSpeedAcrossThreads();
  TestRunAcrossThreads();
  return prvsly::test::Finish();
}
