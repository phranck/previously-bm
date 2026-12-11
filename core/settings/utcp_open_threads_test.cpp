/**
 * @file utcp_open_threads_test.cpp
 * @brief Tests the UTCP switch (`core/settings/utcp_open.hpp`) with one thread
 *        switching it, as the Control Board on the emulator's core, while another
 *        reads it, as the admin on its own.
 *
 * Built with ThreadSanitizer, which reports a data race between the two.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/settings.h"
#include "core/settings/utcp_open.hpp"
#include "core/testing/check.hpp"

#include <atomic>
#include <cstdint>
#include <thread>

namespace {

/// The times the switching thread switches: `1000`, each an odd number to
/// open the routes and an even one to close them, so it ends closed.
constexpr std::uint64_t kSwitches = 1000;

/**
 * @brief Whether a switch opens the routes.
 * @param number The switch's number, from `1` to `kSwitches`.
 * @return `true` for an odd one, `false` for an even one.
 */
bool OpensAt(std::uint64_t number) { return number % 2 == 1; }

/** @brief How often the reading thread found the routes open and closed. */
struct Reads {
  /// The reads that found the routes open; `0` at the start.
  std::uint64_t open = 0;
  /// The reads that found them closed; `0` at the start.
  std::uint64_t closed = 0;
};

/**
 * @brief Switches `kSwitches` times on this thread while another reads.
 * @return What the reading thread read, once more after the last switch too.
 */
Reads SwitchWhileReading() {
  std::atomic<bool> reading{false};
  std::atomic<bool> done{false};
  Reads reads;
  std::thread reader([&reading, &done, &reads] {
    reading.store(true, std::memory_order_release);
    // Once more after the last switch, so even a thread that started late reads one.
    bool switched = false;
    do {
      switched = done.load(std::memory_order_acquire);
      if (prvsly::UtcpOpen()) {
        ++reads.open;
      } else {
        ++reads.closed;
      }
    } while (!switched);
  });
  // The switches begin once the reading thread reads, so the two overlap.
  while (!reading.load(std::memory_order_acquire)) {
  }
  for (std::uint64_t number = 1; number <= kSwitches; ++number) {
    prvsly::SetUtcpOpen(OpensAt(number));
  }
  done.store(true, std::memory_order_release);
  reader.join();
  return reads;
}

}  // namespace

/**
 * @brief Checks the default, then switches on one thread and reads on another.
 * @return The check framework's result.
 */
int main() {
  prvsly::test::Check(prvsly::UtcpOpen() == PRVSLY_SETTING_UTCP_DEFAULT, "utcp open", "the routes answer before anything stores the setting");
  const Reads reads = SwitchWhileReading();
  prvsly::test::Check(reads.closed > 0, "utcp open", "the admin's thread sees the routes closed once the menu's thread closes them");
  prvsly::test::Check(!prvsly::UtcpOpen(), "utcp open", "the routes refuse after the last switch closed them");
  prvsly::SetUtcpOpen(true);
  prvsly::test::Check(prvsly::UtcpOpen(), "utcp open", "the routes answer once the switch opens them again");
  return prvsly::test::Finish();
}
