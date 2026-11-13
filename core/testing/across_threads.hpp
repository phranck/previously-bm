/**
 * @file across_threads.hpp
 * @brief One thread publishes numbered values while another reads the latest
 *        over and over, for a test that checks a publication between two
 *        cores on the host.
 *
 * The emulator publishes on its core what the admin reads on its own, such as
 * the speed reading (`emulator/previous/machine/state.hpp`) or the claim code
 * the Pi shows (`boards/raspberry-pi/admin/shown_claim_code.hpp`). A test
 * stands a thread in for each core. The publishing thread publishes values
 * numbered from `1` in a row, without a pause between them, and the reading
 * thread looks at the latest value until the last publication is made. Every
 * part of a value is worked out from its number, so the test sees a value
 * put together from two publications. The tests are built with
 * ThreadSanitizer, which reports any data race between the two threads.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TESTING_ACROSS_THREADS_HPP_
#define PRVSLY_CORE_TESTING_ACROSS_THREADS_HPP_

#include <atomic>
#include <cstdint>
#include <optional>
#include <thread>

namespace prvsly::test {

/** @brief What the reading thread found while the other published. */
struct Found {
  /// Whether every value it read was one publication's; `true` until one was not.
  bool every_one_whole = true;
  /// Whether no value it read came before the one it read last; `true` until one did.
  bool never_back = true;
  /// The values it read; `0` at the start.
  std::uint64_t reads = 0;
};

/** @brief What the reading thread finds in one look at the latest value. */
struct Look {
  /// The value's number; `0` by default, before the first publication.
  std::uint64_t number = 0;
  /// Whether every part of it is that number's; `true` by default.
  bool whole = true;
};

/**
 * @brief Publishes values numbered from `1` to @p count on this thread, as the
 *        emulator's core, while another thread, as the admin's, looks at the
 *        latest over and over.
 * @tparam Publish A callable taking a number, which publishes that number's value.
 * @tparam LookAtLatest A callable returning a `Look` at the latest value; none
 *         where there is nothing to look at, such as before the first
 *         publication.
 * @param count The values to publish.
 * @param publish Publishes one.
 * @param look Reads the latest.
 * @return What the reading thread found. It has read at least once whenever
 *         @p look gives a value after the last publication, since it looks
 *         once more after that.
 */
template <typename Publish, typename LookAtLatest>
[[nodiscard]] Found AcrossThreads(std::uint64_t count, Publish publish, LookAtLatest look) {
  std::atomic<bool> reading{false};
  std::atomic<bool> done{false};
  Found found;
  std::thread reader([&reading, &done, &found, &look] {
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
  // The publications begin once the reading thread reads, so the two overlap.
  while (!reading.load(std::memory_order_acquire)) {
  }
  for (std::uint64_t number = 1; number <= count; ++number) {
    publish(number);
  }
  done.store(true, std::memory_order_release);
  reader.join();
  return found;
}

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_TESTING_ACROSS_THREADS_HPP_
