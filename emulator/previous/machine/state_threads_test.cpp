/**
 * @file state_threads_test.cpp
 * @brief Tests that the latest speed reading is read whole while another
 *        thread publishes (`PublishSpeed()` and `LatestSpeed()` in
 *        `state.hpp`), with a thread on the host as the emulator's and one as
 *        the admin's.
 *
 * The emulator's thread publishes a hundred thousand readings in a row,
 * without a pause between them, while the admin's thread reads the latest
 * over and over. Every field of a reading is worked out from its number, so
 * a reading put together from two publications shows. Built with
 * ThreadSanitizer, which reports any data race between the two.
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

using prvsly::machine::LatestSpeed;
using prvsly::machine::PublishSpeed;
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

}  // namespace

/**
 * @brief Publishes on one thread and reads on another, and checks every
 *        reading read.
 * @return The check framework's result.
 */
int main() {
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
  return prvsly::test::Finish();
}
