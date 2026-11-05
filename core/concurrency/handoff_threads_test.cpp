//
// handoff_threads_test.cpp
//
// Tests the pointer core 0 swaps and core 1 uses
// (core/concurrency/handoff.hpp) with a thread on the host as each core:
// one thread puts ten thousand outputs in, one after another, and deletes
// each old one once the other thread has left it, while the other thread
// uses whatever is in. Built with ThreadSanitizer, which reports any data
// race, such as a use of an output that was deleted.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/handoff.hpp"
#include "core/testing/check.hpp"

#include <atomic>
#include <memory>
#include <thread>

namespace {

/// The outputs core 0 puts in, one after another: `10000`.
constexpr unsigned kOutputs = 10000;
/// What a live output holds: `0x50FA`, any value but `kGone`.
constexpr unsigned kAlive = 0x50FAU;
/// What an output holds once it is deleted: `0`.
constexpr unsigned kGone = 0;

/** @brief An output, as core 1 would write to it. */
struct Output {
  /// `kAlive` while it lives; the destructor sets `kGone`.
  unsigned state = kAlive;
  /// How often core 1 used it, from `0` up; `0` at the start.
  unsigned uses = 0;

  Output() = default;
  Output(const Output &) = delete;
  Output &operator=(const Output &) = delete;
  Output(Output &&) = delete;
  Output &operator=(Output &&) = delete;
  /// Marks it gone, a write that ThreadSanitizer sees against any use.
  ~Output() { state = kGone; }
};

}  // namespace

int main() {
  prvsly::Handoff<Output> handoff;
  std::atomic<bool> done{false};
  bool every_use_alive = true;
  std::thread core1([&handoff, &done, &every_use_alive] {
    while (!done.load(std::memory_order_acquire)) {
      const prvsly::Handoff<Output>::Use use(handoff);
      Output *output = use.Get();
      if (output != nullptr) {
        every_use_alive = every_use_alive && output->state == kAlive;
        ++output->uses;
      }
    }
  });
  // Core 0 owns the output put in, as Pi4Sound does, and the handoff only
  // points at it.
  std::unique_ptr<Output> playing;
  bool every_handoff_arrived = true;
  for (unsigned count = 0; count < kOutputs; ++count) {
    std::unique_ptr<Output> next = std::make_unique<Output>();
    const prvsly::Handoff<Output>::Swap swap = handoff.Publish(next.get());
    // Core 1 keeps leaving each output it is given, so the wait never runs out.
    every_handoff_arrived = handoff.AwaitLeft(swap, [] { return false; }) && every_handoff_arrived;
    playing = std::move(next);
  }
  done.store(true, std::memory_order_release);
  core1.join();
  prvsly::test::Check(every_use_alive && every_handoff_arrived && handoff.Publish(nullptr).given_up == playing.get(),
                      "handoff", "10000 outputs swapped across threads, none used once it was deleted");
  return prvsly::test::Finish();
}
