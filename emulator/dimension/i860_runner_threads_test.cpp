//
// i860_runner_threads_test.cpp
//
// Tests the NeXTdimension's i860 on a core of its own
// (emulator/dimension/i860_runner.hpp) with a thread on the host as that
// core: the loop uses its budget up and no more, a pause returns only once
// the loop is parked and nothing runs until it goes on, a refill told once
// wakes a waiting loop every time, a halted i860 runs nothing, and the loop stops
// from every state it can be in. The board counts its cycles in plain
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
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>

namespace {

using prvsly::dimension::I860Runner;
using prvsly::dimension::kRunnerBatchCycles;
using prvsly::test::Check;

constexpr const char *kName = "i860 runner";

/// A budget of ten batches: `160` cycles.
constexpr int kTenBatches = 10 * kRunnerBatchCycles;
/// A budget the loop does not use up while a test looks: `1000000000` cycles.
constexpr int kEndlessBudget = 1000000000;
/// The refills the emulator's thread sends a waiting loop, one after another: `2000`.
constexpr int kRefills = 2000;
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

  void TakeMessages() override { ++messages; }
  [[nodiscard]] bool Halted() override { return halted.load(); }
  void RunCycle() override { ++cycles; }
};

/** @brief Whether the emulator's thread tells the loop of its budget again while a test waits for it. */
enum class Reminders : std::uint8_t {
  Keep,  ///< It calls `BudgetArrived()` at each look, as the emulator's thread does every few hundred cycles of the 68040.
  None,  ///< It called `BudgetArrived()` once, with the refill, and the loop has to run on that call alone.
};

/** @brief A board, a core and a budget with the runner over them. */
struct Rig {
  CountingBoard board;                       ///< The board.
  ThreadCore core;                           ///< The core.
  int budget = 0;                            ///< The budget, through `std::atomic_ref` while the loop is started; `0` at the start.
  I860Runner runner{board, core, budget};    ///< The runner.

  /** @brief Sets the budget as the emulator's thread does at a blank, and tells the loop. @param cycles The cycles. */
  void Refill(int cycles) {
    std::atomic_ref<int>{budget}.store(cycles);
    runner.BudgetArrived();
  }

  /**
   * @brief Waits until the loop has used its budget up.
   * @param reminders Whether the test tells the loop of its budget again while
   *        it waits; `Reminders::Keep` by default.
   * @return `true` once the budget is `0` or less; `false` after `kPatience`.
   */
  [[nodiscard]] bool UsedUp(Reminders reminders = Reminders::Keep) {
    return WaitFor([this] { return std::atomic_ref<int>{budget}.load() <= 0; }, reminders);
  }

  /**
   * @brief Waits until the loop runs, which it shows by counting its budget down.
   * @param refilled The budget `Refill()` gave it.
   * @return `true` once the budget is below `refilled`; `false` after `kPatience`.
   */
  [[nodiscard]] bool Runs(int refilled) {
    return WaitFor([this, refilled] { return std::atomic_ref<int>{budget}.load() < refilled; }, Reminders::Keep);
  }

private:
  /**
   * @brief Waits until `done` holds, for `kPatience` at most.
   * @param done What is waited for; it reads only the budget, through `std::atomic_ref`.
   * @param reminders Whether `BudgetArrived()` is called at each look.
   * @return `true` once `done` holds; `false` after `kPatience`.
   */
  template <typename Done>
  [[nodiscard]] bool WaitFor(Done done, Reminders reminders) {
    const auto give_up = std::chrono::steady_clock::now() + kPatience;
    while (!done()) {
      if (std::chrono::steady_clock::now() > give_up) {
        return false;
      }
      if (reminders == Reminders::Keep) {
        runner.BudgetArrived();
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
  Check(used && rig.board.cycles == kTenBatches, kName, "a budget of ten batches runs ten batches and no cycle more");
  rig.runner.Pause(false);
  rig.Refill(2 * kTenBatches);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(used_again && rig.board.cycles == 3 * kTenBatches && !rig.runner.Started(), kName, "a refill runs on from there, and the loop stops");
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
  std::atomic_ref<int>{rig.budget}.store(kTenBatches);
  rig.runner.Pause(false);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(used && rig.board.cycles == cycles + kTenBatches && rig.board.messages > messages, kName,
        "let go on, it takes its messages and runs what its budget gives");
  rig.runner.Stop();
  Check(rig.board.cycles == cycles + kTenBatches, kName, "stopped while parked, it ran nothing more");
}

void TestRefills() {
  Rig rig;
  static_cast<void>(rig.runner.Start());
  int refills_used = 0;
  // A refill the loop missed costs `kPatience`, so the test ends at the first one.
  while (refills_used < kRefills) {
    rig.Refill(kRunnerBatchCycles);
    if (!rig.UsedUp(Reminders::None)) {
      break;
    }
    ++refills_used;
  }
  rig.runner.Stop();
  Check(refills_used == kRefills && rig.board.cycles == static_cast<long>(kRefills) * kRunnerBatchCycles, kName,
        "2000 refills of one batch, each told once, wake the waiting loop every time");
}

void TestHalted() {
  Rig rig;
  rig.board.halted.store(true);
  static_cast<void>(rig.runner.Start());
  rig.Refill(kTenBatches);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(used && rig.board.cycles == 0 && rig.board.messages > 0, kName, "a halted i860 takes its messages, runs nothing and uses its time up");
  rig.board.halted.store(false);
  rig.runner.Pause(false);
  rig.Refill(kTenBatches);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(used_again && rig.board.cycles == kTenBatches, kName, "and runs once it is no longer halted");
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
      std::atomic_ref<int>{rig.budget}.store(0);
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
  Check(rig.board.cycles == 0 && rig.budget == kTenBatches, kName, "and a pause, a refill and a stop return at once");
}

}  // namespace

int main() {
  TestBudget();
  TestPause();
  TestRefills();
  TestHalted();
  TestStartsAndStops();
  TestNoCore();
  return prvsly::test::Finish();
}
