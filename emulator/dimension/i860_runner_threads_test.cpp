//
// i860_runner_threads_test.cpp
//
// Tests the NeXTdimension's i860 on a core of its own
// (emulator/dimension/i860_runner.hpp) with a thread on the host as that
// core: the loop runs the cycles it is granted and no more, a pause returns
// only once the loop is parked and nothing runs until it goes on, each grant
// wakes a waiting loop, a grant returns only once the loop is within its
// bound, a halted i860 runs nothing, also where a grant comes just after it
// used its cycles up, and the loop stops from every state it
// can be in. The board counts its cycles in plain
// variables that only the loop writes. The test reads them after a pause or
// a stop, and ThreadSanitizer, which it is built with, reports the read as a
// data race if the loop could still be running.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/dimension/i860_runner.hpp"

#include "core/testing/check.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <optional>
#include <thread>

namespace {

using prvsly::dimension::I860Runner;
using prvsly::dimension::kRunnerBatchCycles;
using prvsly::test::Check;

constexpr const char *kName = "i860 runner";

/// Ten batches: `160` cycles.
constexpr int kTenBatches = 10 * kRunnerBatchCycles;
/// More cycles than the loop runs while a test looks: `1000000000`.
constexpr int kEndlessBudget = 1000000000;
/// The grants the emulator's thread sends a waiting loop, one after another: `2000`.
constexpr int kRefills = 2000;
/// The grants the emulator's thread sends a halted i860 without waiting between them, so that some come just after the loop used the cycles up: `20000`.
constexpr int kHaltedGrants = 20000;
/// A bound no grant in these tests reaches, so no grant waits: the largest `int`.
constexpr int kNeverAhead = std::numeric_limits<int>::max();
/// The bound of the test of the pace: four batches, `64` cycles.
constexpr int kPaceBound = 4 * kRunnerBatchCycles;
/// The cycles of each grant in the test of the pace: two batches, `32`.
constexpr int kPaceGrant = 2 * kRunnerBatchCycles;
/// The grants in the test of the pace: `300`.
constexpr int kPaceGrants = 300;
/// The times the loop is started and stopped again: `500`.
constexpr int kStarts = 500;
/// How long a test waits for the loop to do what it must before it gives up: `20` s.
constexpr std::chrono::seconds kPatience{20};
/// How long a test lets a paused loop be, to see that nothing runs: `20` ms.
constexpr std::chrono::milliseconds kWhilePaused{20};

/** @brief A thread as the core the loop runs on, with a wake that stays set for the next wait, as the Pi's event does. */
class ThreadCore final : public I860Runner::Core {
public:
  /// Whether the core gives itself: `true` by default; `false` makes `Start()` refuse, as a taken core does.
  bool available = true;

  [[nodiscard]] bool Start(void (*run)(void *context), void *context) override {
    if (!available) {
      return false;
    }
    m_Thread.emplace(run, context);
    return true;
  }

  void Wait() override {
    std::unique_lock lock(m_Mutex);
    m_Woken.wait(lock, [this] { return m_bEvent; });
    m_bEvent = false;
  }

  void Wake() override {
    {
      const std::lock_guard lock(m_Mutex);
      m_bEvent = true;
    }
    m_Woken.notify_one();
  }

  void Join() override {
    m_Thread->join();
    m_Thread.reset();
  }

private:
  std::optional<std::thread> m_Thread;  ///< The thread; none until `Start()` and after `Join()`.
  std::mutex m_Mutex;                   ///< Guards `m_bEvent`.
  std::condition_variable m_Woken;      ///< Told of each wake.
  bool m_bEvent = false;                ///< Whether a wake is waiting to be taken; `false` at the start.
};

/** @brief A board that counts what the loop does with it. */
class CountingBoard final : public I860Runner::Board {
public:
  long cycles = 0;                  ///< The cycles run; only the loop writes it, and a test reads it while the loop is parked or stopped.
  long messages = 0;                ///< The times the messages were taken; written and read as `cycles` is.
  std::atomic<bool> halted{false};  ///< Whether the i860 is halted, which a test sets while the loop runs.

  std::atomic<bool> slow{false};    ///< Whether each cycle gives its thread's turn away first, so the loop falls behind; `false` by default.

  void TakeMessages() override { ++messages; }
  [[nodiscard]] bool Halted() override { return halted.load(); }
  void RunCycle() override {
    if (slow.load()) {
      std::this_thread::yield();
    }
    ++cycles;
  }
};

/** @brief A board and a core with the runner over them. */
struct Rig {
  CountingBoard board;                             ///< The board.
  ThreadCore core;                                 ///< The core.
  I860Runner runner;                               ///< The runner.

  /** @brief A rig. @param most_ahead The runner's bound; `kNeverAhead` by default, with which no grant waits. */
  explicit Rig(int most_ahead = kNeverAhead) : runner(board, core, most_ahead) {}

  /** @brief Grants the loop cycles, as the emulator's thread does after a slice of the 68040. @param cycles The cycles. */
  void Refill(int cycles) { runner.Grant(cycles); }

  /**
   * @brief Waits until the loop has run all it was granted.
   * @return `true` once nothing is outstanding; `false` after `kPatience`.
   */
  [[nodiscard]] bool UsedUp() {
    return WaitFor([this] { return runner.Outstanding() <= 0; });
  }

  /**
   * @brief Waits until the loop runs, which it shows by counting its cycles down.
   * @param granted What was outstanding before.
   * @return `true` once less than `granted` is outstanding; `false` after `kPatience`.
   */
  [[nodiscard]] bool Runs(int granted) {
    return WaitFor([this, granted] { return runner.Outstanding() < granted; });
  }

private:
  /**
   * @brief Waits until `done` holds, for `kPatience` at most.
   * @param done What is waited for; it reads only what the runner gives atomically.
   * @return `true` once `done` holds; `false` after `kPatience`.
   */
  template <typename Done>
  [[nodiscard]] bool WaitFor(Done done) {
    const auto give_up = std::chrono::steady_clock::now() + kPatience;
    while (!done()) {
      if (std::chrono::steady_clock::now() > give_up) {
        return false;
      }
      std::this_thread::yield();
    }
    return true;
  }
};

void TestBudget() {
  Rig rig;
  Check(!rig.runner.Started() && rig.runner.Start() && rig.runner.Started(), kName, "the loop starts on its core");
  rig.Refill(kTenBatches);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(used && rig.board.cycles == kTenBatches, kName, "ten batches granted run ten batches and no cycle more");
  rig.runner.Pause(false);
  rig.Refill(2 * kTenBatches);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(used_again && rig.board.cycles == 3 * kTenBatches && !rig.runner.Started(), kName, "a second grant runs on from there, and the loop stops");
}

void TestPause() {
  Rig rig;
  static_cast<void>(rig.runner.Start());
  rig.Refill(kEndlessBudget);
  const bool runs = rig.Runs(kEndlessBudget);
  rig.runner.Pause(true);
  const long cycles = rig.board.cycles;
  const long messages = rig.board.messages;
  std::this_thread::sleep_for(kWhilePaused);
  Check(runs && rig.board.cycles == cycles && rig.board.messages == messages, kName,
        "paused while it runs, the loop runs no cycle and takes no message");
  rig.runner.Pause(true);
  Check(rig.board.cycles == cycles, kName, "a second pause changes nothing");
  const int left = rig.runner.Outstanding();
  rig.runner.Pause(false);
  const bool runs_on = rig.Runs(left);
  rig.runner.Pause(true);
  const long cycles_later = rig.board.cycles;
  Check(runs_on && cycles_later > cycles && rig.board.messages > messages, kName, "let go on, it takes its messages and runs on");
  rig.runner.Stop();
  Check(rig.board.cycles == cycles_later, kName, "stopped while parked, it ran nothing more");
}

void TestRefills() {
  Rig rig;
  static_cast<void>(rig.runner.Start());
  int refills_used = 0;
  // A refill the loop missed costs `kPatience`, so the test ends at the first one.
  while (refills_used < kRefills) {
    rig.Refill(kRunnerBatchCycles);
    if (!rig.UsedUp()) {
      break;
    }
    ++refills_used;
  }
  rig.runner.Stop();
  Check(refills_used == kRefills && rig.board.cycles == static_cast<long>(kRefills) * kRunnerBatchCycles, kName,
        "2000 grants of one batch each wake the waiting loop every time");
}

void TestHalted() {
  Rig rig;
  rig.board.halted.store(true);
  static_cast<void>(rig.runner.Start());
  rig.Refill(kTenBatches);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(used && rig.board.cycles == 0 && rig.board.messages > 0, kName, "a halted i860 takes its messages, runs nothing and uses its cycles up");
  rig.board.halted.store(false);
  rig.runner.Pause(false);
  rig.Refill(kTenBatches);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(used_again && rig.board.cycles == kTenBatches, kName, "and runs once it is no longer halted");
}

void TestHaltedGrants() {
  Rig rig;
  rig.board.halted.store(true);
  static_cast<void>(rig.runner.Start());
  for (int grant = 0; grant < kHaltedGrants; ++grant) {
    rig.Refill(kRunnerBatchCycles);
  }
  const bool used = rig.UsedUp();
  rig.runner.Stop();
  Check(used && rig.board.cycles == 0, kName, "20000 grants to a halted i860, some just after it used its cycles up, run no cycle");
}

void TestStartsAndStops() {
  Rig rig;
  rig.runner.Pause(true);
  static_cast<void>(rig.runner.Start());
  rig.Refill(kTenBatches);
  std::this_thread::sleep_for(kWhilePaused);
  rig.runner.Pause(true);
  Check(rig.board.cycles == 0, kName, "paused before its start, the loop starts parked");
  rig.runner.Pause(false);
  const bool used = rig.UsedUp();
  rig.runner.Stop();
  Check(used && rig.board.cycles == kTenBatches, kName, "and runs when let");

  long expected = kTenBatches;
  bool every_start_ran = true;
  for (int start = 0; start < kStarts; ++start) {
    every_start_ran = rig.runner.Start() && every_start_ran;
    // Each third start is stopped while it runs, while it waits, or while it is parked.
    if (start % 3 == 0) {
      rig.Refill(kEndlessBudget);
      rig.runner.Stop();
      expected = rig.board.cycles;
    } else if (start % 3 == 1) {
      rig.Refill(kRunnerBatchCycles);
      every_start_ran = rig.UsedUp() && every_start_ran;
      rig.runner.Stop();
      expected += kRunnerBatchCycles;
    } else {
      rig.runner.Pause(true);
      rig.runner.Stop();
      rig.runner.Pause(false);
    }
    every_start_ran = every_start_ran && rig.board.cycles == expected;
  }
  Check(every_start_ran, kName, "500 starts, each stopped while it ran, waited or was parked");
  rig.runner.Stop();
  Check(!rig.runner.Started(), kName, "a stop of a loop that is not started does nothing");
}

void TestNoCore() {
  Rig rig;
  rig.core.available = false;
  Check(!rig.runner.Start() && !rig.runner.Started(), kName, "without a core the loop is not started");
  rig.runner.Pause(true);
  rig.runner.Pause(false);
  rig.Refill(kTenBatches);
  rig.runner.Stop();
  Check(rig.board.cycles == 0 && rig.runner.Outstanding() == 0, kName, "and a pause, a grant and a stop return at once, with nothing granted");
}

void TestPace() {
  Rig rig{kPaceBound};
  rig.board.slow.store(true);
  static_cast<void>(rig.runner.Start());
  bool never_further_ahead = true;
  for (int grant = 0; grant < kPaceGrants; ++grant) {
    rig.Refill(kPaceGrant);
    never_further_ahead = rig.runner.Outstanding() <= kPaceBound && never_further_ahead;
  }
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(never_further_ahead, kName, "300 grants to a slow loop each return only once it is within its bound");
  Check(used && rig.board.cycles == static_cast<long>(kPaceGrants) * kPaceGrant, kName, "and every cycle granted runs, none twice");
  rig.Refill(kTenBatches + kPaceBound);
  Check(rig.runner.Outstanding() == kTenBatches + kPaceBound, kName, "a grant to a parked loop does not wait for it");
  rig.runner.Pause(false);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(used_again, kName, "and runs once the loop goes on");
}

}  // namespace

int main() {
  TestBudget();
  TestPause();
  TestRefills();
  TestHalted();
  TestHaltedGrants();
  TestStartsAndStops();
  TestNoCore();
  TestPace();
  return prvsly::test::Finish();
}
