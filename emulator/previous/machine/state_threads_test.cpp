/**
 * @file state_threads_test.cpp
 * @brief Tests that the latest speed reading, the NeXT's run and its settings
 *        are read whole while another thread publishes them (`state.hpp`),
 *        with a thread on the host as the emulator's and one as the admin's.
 *
 * For each, the emulator's thread publishes numbered values in a row, without
 * a pause between them, while the admin's thread reads the latest over and
 * over. Every part of a value is worked out from its number, so one put
 * together from two publications shows. Built with ThreadSanitizer, which
 * reports any data race between the two.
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
#include <string>
#include <thread>

namespace {

using prvsly::machine::LatestRun;
using prvsly::machine::LatestSettings;
using prvsly::machine::LatestSpeed;
using prvsly::machine::NextRun;
using prvsly::machine::NoteRunProgress;
using prvsly::machine::PublishSettings;
using prvsly::machine::PublishSpeed;
using prvsly::machine::RunProgress;
using prvsly::machine::SettingsReading;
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
constexpr std::uint64_t kRuns = 100000;
/// Every how many numbers a run does not run: every `2`nd.
constexpr std::uint64_t kStoppedEvery = 2;
/// Every how many numbers Previous cannot switch the NeXT on: every `3`rd.
constexpr std::uint64_t kNotReadyEvery = 3;
/// The seconds a run's start lies after the clock's start per number: `0.25`.
constexpr double kSecondsPerNumber = 0.25;
/// The settings the emulator's thread publishes, numbered from `1`: `2000`,
/// fewer than the others, as each is several thousand bytes.
constexpr std::uint64_t kSettings = 2000;
/// The slots a console may be in, which the number's remainder by it gives: `7`.
constexpr std::uint64_t kSlots = 7;

/** @brief What the admin's thread found while the emulator's published. */
struct Found {
  /// Whether every value it read was one publication's; `true` until one was not.
  bool every_one_whole = true;
  /// Whether no value it read came before the one it read last; `true` until one did.
  bool never_back = true;
  /// The values it read; `0` at the start.
  std::uint64_t reads = 0;
};

/** @brief What the admin's thread finds in one look at the latest value. */
struct Look {
  /// The value's number; `0` by default, before the first publication.
  std::uint64_t number = 0;
  /// Whether every part of it is that number's; `true` by default.
  bool whole = true;
};

/**
 * @brief Publishes values numbered from `1` to @p count on this thread, as the
 *        emulator's, while another thread, as the admin's, looks at the latest
 *        over and over.
 * @tparam Publish A callable taking a number, which publishes that number's value.
 * @tparam LookAtLatest A callable returning a `Look` at the latest value; none
 *         before the first publication.
 * @param count The values to publish.
 * @param publish Publishes one.
 * @param look Reads the latest.
 * @return What the admin's thread found.
 */
template <typename Publish, typename LookAtLatest>
Found AcrossThreads(std::uint64_t count, Publish publish, LookAtLatest look) {
  std::atomic<bool> reading{false};
  std::atomic<bool> done{false};
  Found found;
  std::thread admin([&reading, &done, &found, &look] {
    std::uint64_t last = 0;
    reading.store(true, std::memory_order_release);
    // Once more after the last publication, so even a thread that started late reads one.
    bool published = false;
    do {
      published = done.load(std::memory_order_acquire);
      const std::optional<Look> latest = look();
      if (!latest) {
        continue;
      }
      found.every_one_whole = found.every_one_whole && latest->whole;
      found.never_back = found.never_back && latest->number >= last;
      last = latest->number;
      ++found.reads;
    } while (!published);
  });
  // The publications begin once the admin's thread reads, so the two overlap.
  while (!reading.load(std::memory_order_acquire)) {
  }
  for (std::uint64_t number = 1; number <= count; ++number) {
    publish(number);
  }
  done.store(true, std::memory_order_release);
  admin.join();
  return found;
}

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
RunProgress RunOf(std::uint64_t number) {
  return {.running = number % kStoppedEvery != 0,
          .ready = number % kNotReadyEvery != 0,
          .starts = static_cast<unsigned>(number),
          .switched_on_at = static_cast<double>(number) * kSecondsPerNumber};
}

/**
 * @brief Whether a run is the whole run of its number.
 * @param run The run read.
 * @return `true` where every part is the one `RunOf()` gives its starts;
 *         `false` where one comes from another publication.
 */
bool WholeRun(const NextRun &run) {
  const RunProgress expected = RunOf(run.progress.starts);
  return run.progress.running == expected.running && run.progress.ready == expected.ready &&
         run.progress.switched_on_at == expected.switched_on_at;
}

/**
 * @brief An image path of a number, long enough that a torn copy shows.
 * @param number The number.
 * @return `/disks/`, the number, and `.img`.
 */
std::string PathOf(std::uint64_t number) { return "/disks/" + std::to_string(number) + ".img"; }

/**
 * @brief The settings of a number, the parts at both ends of them worked out
 *        from that number.
 * @param number The number, from `1` to `kSettings`.
 * @return The settings: their mode the number, the console's slot the
 *         number's remainder by `kSlots`, and the last drive's image and the
 *         NeXTdimension's ROM `PathOf()` the number.
 */
SettingsReading SettingsOf(std::uint64_t number) {
  SettingsReading reading{.mode = static_cast<int>(number), .console_slot = static_cast<int>(number % kSlots)};
  static_cast<void>(reading.next.drives.back().image.Set(PathOf(number)));
  static_cast<void>(reading.next.dimension_rom.Set(PathOf(number)));
  return reading;
}

/** @brief Publishes speed readings on one thread and reads them on another, and checks every reading read. */
void TestSpeedAcrossThreads() {
  const Found found = AcrossThreads(
      kReadings, [](std::uint64_t number) { PublishSpeed(ReadingOf(number)); },
      []() -> std::optional<Look> {
        const std::optional<SpeedReading> latest = LatestSpeed();
        if (!latest) {
          return std::nullopt;
        }
        return Look{.number = latest->uptime_microseconds, .whole = Whole(*latest)};
      });
  const std::optional<SpeedReading> last = LatestSpeed();
  prvsly::test::Check(found.every_one_whole && found.never_back && found.reads > 0, "state threads",
                      "every reading read while another thread published is one publication's, and none goes back");
  prvsly::test::Check(last && last->uptime_microseconds == kReadings && Whole(*last), "state threads",
                      "the last publication is the latest reading");
}

/** @brief Publishes runs on one thread and reads them on another, and checks every run read. */
void TestRunAcrossThreads() {
  const Found found = AcrossThreads(
      kRuns, [](std::uint64_t number) { NoteRunProgress(RunOf(number)); },
      []() -> std::optional<Look> {
        const NextRun latest = LatestRun();
        return Look{.number = latest.progress.starts, .whole = latest.progress.starts == 0 || WholeRun(latest)};
      });
  prvsly::test::Check(found.every_one_whole && found.never_back && LatestRun().progress.starts == kRuns, "state threads",
                      "every run read while another thread published is one publication's, none goes back, and the last is the latest");
}

/** @brief Publishes settings on one thread and reads them on another, and checks the settings read. */
void TestSettingsAcrossThreads() {
  const Found found = AcrossThreads(
      kSettings, [](std::uint64_t number) { PublishSettings(SettingsOf(number)); },
      []() -> std::optional<Look> {
        const SettingsReading latest = LatestSettings();
        const auto number = static_cast<std::uint64_t>(latest.mode);
        return Look{.number = number, .whole = number == 0 || latest == SettingsOf(number)};
      });
  prvsly::test::Check(found.every_one_whole && found.never_back && LatestSettings() == SettingsOf(kSettings), "state threads",
                      "every set of settings read while another thread published is one publication's, none goes back, and the last is the latest");
}

}  // namespace

/**
 * @brief Runs the tests across threads.
 * @return The check framework's result.
 */
int main() {
  TestSpeedAcrossThreads();
  TestRunAcrossThreads();
  TestSettingsAcrossThreads();
  return prvsly::test::Finish();
}
