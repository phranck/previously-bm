//
// spsc_queue_threads_test.cpp
//
// Tests the queue from the USB interrupt to the emulator
// (core/concurrency/spsc_queue.hpp) with a thread on the host as each core: a
// hundred thousand key events, every one taken once and in order, built
// with ThreadSanitizer, which reports any data race.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/spsc_queue.hpp"
#include "core/testing/check.hpp"

#include <cstdint>
#include <thread>

namespace {

constexpr std::uint32_t kEvents = 100000;
constexpr std::size_t kPlaces = 128;  // as the kernel's key queue

}  // namespace

int main() {
  input::SpscQueue<std::uint32_t, kPlaces> queue;
  std::thread writer([&queue] {
    for (std::uint32_t event = 0; event < kEvents;) {
      if (queue.Push(event)) {
        event++;
      } else {
        std::this_thread::yield();
      }
    }
  });
  std::uint32_t expected = 0;
  bool in_order = true;
  while (expected < kEvents) {
    const std::optional<std::uint32_t> event = queue.Pop();
    if (!event) {
      std::this_thread::yield();
      continue;
    }
    in_order = in_order && *event == expected;
    expected++;
  }
  writer.join();
  prvsly::test::Check(in_order && !queue.Pop(), "key queue", "100000 events across threads, each once, in order");
  return prvsly::test::Finish();
}
