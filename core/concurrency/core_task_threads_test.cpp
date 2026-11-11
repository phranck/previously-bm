//
// core_task_threads_test.cpp
//
// Tests the function one core gives another to run
// (core/concurrency/core_task.hpp) with a thread on the host as each core:
// one thread gives ten thousand functions, one after another, each with a
// count of its own that it wrote before and reads after, while the other
// thread runs whatever is given. Built with ThreadSanitizer, which reports
// any data race, such as a count read before its function returned.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/core_task.hpp"
#include "core/testing/check.hpp"

#include <atomic>
#include <thread>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "core task";

/// The functions the giving thread gives, one after another: `10000`.
constexpr unsigned kTasks = 10000;
/// What a function adds to its count: `7`.
constexpr unsigned kStep = 7;

/** @brief What a function gets: a count nobody else touches while it runs. */
struct Count {
  unsigned value = 0;  ///< The count; the giving thread writes it before and reads it after.
};

/** @brief Adds `kStep` to the count it is given. @param context The `Count`. */
void AddStep(void *context) { static_cast<Count *>(context)->value += kStep; }

void TestOneThread() {
  prvsly::CoreTask task;
  Count first;
  Count second;
  Check(!task.Busy() && !task.RunIfGiven(), kName, "none is given at the start, and none runs");
  Check(task.Give(AddStep, &first) && task.Busy(), kName, "a function is given");
  Check(!task.Give(AddStep, &second) && second.value == 0, kName, "a second one is refused while the first waits");
  Check(task.RunIfGiven() && first.value == kStep && !task.Busy(), kName, "the first runs once, with what it was given");
  Check(!task.RunIfGiven() && first.value == kStep, kName, "and does not run again");
  Check(task.Give(AddStep, &second) && task.RunIfGiven() && second.value == kStep, kName, "the next one is taken once the first returned");
}

void TestTwoThreads() {
  prvsly::CoreTask task;
  std::atomic<bool> done{false};
  std::thread running([&task, &done] {
    while (!done.load(std::memory_order_acquire)) {
      task.RunIfGiven();
    }
  });
  bool every_count_right = true;
  bool every_task_given = true;
  for (unsigned given = 0; given < kTasks; ++given) {
    Count count{.value = given};
    every_task_given = task.Give(AddStep, &count) && every_task_given;
    while (task.Busy()) {
    }
    every_count_right = every_count_right && count.value == given + kStep;
  }
  done.store(true, std::memory_order_release);
  running.join();
  Check(every_task_given && every_count_right, kName, "10000 functions given across threads, each run once before its count was read");
}

}  // namespace

int main() {
  TestOneThread();
  TestTwoThreads();
  return prvsly::test::Finish();
}
