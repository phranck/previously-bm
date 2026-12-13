//
// i860_runner_threads_test.cpp
//
// Tests the NeXTdimension's i860 on a core of its own
// (emulator/dimension/i860_runner.hpp) with a thread on the host as that
// core: the loop runs the cycles it is granted and no more, a pause returns
// only once the loop is parked and nothing runs until it goes on, each grant
// wakes a waiting loop, a grant returns only once the loop is within its
// bound and one that leaves it beyond waits on its core until the loop wakes
// it within the bound, a halted i860 runs nothing, also where a grant
// comes just after it used its cycles up, an i860 that only waits rests until a
// message or the end of its span, and the loop stops from every state it
// can be in. The same rounds on the calling thread are tested here too.
//
// The board counts its cycles in plain variables that only the loop writes.
// The test reads them after a pause or a stop, and ThreadSanitizer, which it
// is built with, reports the read as a data race if the loop could still be
// running. The board is scripted: it says whether its i860 works, in which
// case every cycle counts an effect, or only waits, in which case none does
// and its fingerprint comes round.
//
// Every state the loop can be in with every call of the emulator's thread,
// and the test of the pair:
//
//                Grant               Pause(true)         Pause(false)        Stop
//   runs         TestPace            TestPause           TestCallsInVain     TestStartsAndStops
//   waits        TestRefills         TestBudget          TestCallsInVain     TestStartsAndStops
//   parked       TestPace            TestPause           TestPause           TestPause
//   rests        TestRest,           TestRestPaused      TestCallsInVain     TestRestStopped
//                TestRestSpans,
//                TestRestMessages
//   halted       TestHalted          TestHalted          TestHalted          TestCallsInVain
//   not started  TestNoCore          TestStartsAndStops  TestNoCore          TestStartsAndStops
//
// And what reaches a resting i860 from the board: a message that changes
// nothing and one that has an effect, as a reset has or an interrupt's trap
// (TestRestMessages), and a halt (TestRestHalted). Grants that race with the
// beginning of rests are in TestRestRaces, and grants that race with a halt's
// using the cycles up in TestHaltedGrants. A grant that waits for the loop is
// woken after a batch (TestPace, also with waits that end without a wake), as
// a rest begins and as a halt uses the cycles up (TestGrantWoken).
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
#include <limits>
#include <mutex>
#include <optional>
#include <thread>

namespace {

using prvsly::dimension::I860Fingerprint;
using prvsly::dimension::I860Runner;
using prvsly::dimension::kRestFirstSpanCycles;
using prvsly::dimension::kRunnerBatchCycles;
using prvsly::test::Check;

constexpr const char *kName = "i860 runner";
/// The name of the checks whose emulator thread's every second wait ends without a wake (`ThreadCore::spurious_wakes`).
constexpr const char *kSpuriousName = "i860 runner, spurious wakes";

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
/// The longest rest in these tests: four times the first span, `4096` cycles, so a span doubles twice before it stays.
constexpr int kLongestRest = 4 * kRestFirstSpanCycles;
/// The batches an i860 that only waits runs before it is found waiting, with nothing remembered: `2`, one that is remembered and one that ends alike.
constexpr int kBatchesToRest = 2;
/// The same after an effect: `3`, as the batch with the effect is not remembered.
constexpr int kBatchesToRestAfterEffect = 3;
/// By how many cycles a grant falls short of two batches in the test of a rest that begins in debt: `4`.
constexpr int kCyclesShort = 4;
/// The cycles of each grant that measures a rest's span: four batches, `256`, which divides every span of these tests.
constexpr int kSpanGrant = 4 * kRunnerBatchCycles;
/// The batches after which the fingerprint of the board's waiting i860 comes round in the test of a longer loop: `3`.
constexpr int kLongLoopBatches = 3;
/// The grants in the test of grants that race with rests: `20000`.
constexpr int kRaceGrants = 20000;
/// Every how many waits of the emulator's thread one ends without a wake where `ThreadCore::spurious_wakes` says so: `2`, every second.
constexpr long kSpuriousWaitEvery = 2;
/// The cycles of a call of `RunHere()` in its test: six batches and a rest of four cycles, `388`, so that a call runs
/// whole batches and a part of one.
constexpr int kHereCycles = (6 * kRunnerBatchCycles) + 4;

/**
 * @brief Gives the calling thread's turn away until `done` holds, for `kPatience` at most.
 * @param done What is waited for; it reads only what is given atomically.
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

/** @brief A wake that stays set for the next wait, as the Pi's event does for a core that was not waiting yet. */
class Event {
public:
  /** @brief Waits until the event is set, and takes it. */
  void Wait() {
    std::unique_lock lock(m_Mutex);
    m_Woken.wait(lock, [this] { return m_bSet; });
    m_bSet = false;
  }

  /**
   * @brief Waits until the event is set, and takes it, for a while at most.
   * @param patience How long at most.
   * @return `true` once it was set and taken; `false` after `patience`, with nothing taken.
   */
  [[nodiscard]] bool WaitFor(std::chrono::seconds patience) {
    std::unique_lock lock(m_Mutex);
    if (!m_Woken.wait_for(lock, patience, [this] { return m_bSet; })) {
      return false;
    }
    m_bSet = false;
    return true;
  }

  /** @brief Sets the event, which ends a wait or the next one. */
  void Set() {
    {
      const std::lock_guard lock(m_Mutex);
      m_bSet = true;
    }
    m_Woken.notify_one();
  }

private:
  std::mutex m_Mutex;               ///< Guards `m_bSet`.
  std::condition_variable m_Woken;  ///< Told of each wake.
  bool m_bSet = false;              ///< Whether a wake is waiting to be taken; `false` at the start.
};

/**
 * @brief A thread as the core the loop runs on, and the emulator's thread as the test's own.
 *
 * The loop's wait has no end but its wake. The emulator thread's wait ends after `kPatience` at the latest, which
 * counts as a missed wake: the test then fails at its check rather than hanging, and from then on the emulator's
 * thread no longer waits, so the test ends.
 */
class ThreadCore final : public I860Runner::Core {
public:
  /// Whether the core gives itself: `true` by default; `false` makes `Start()` refuse, as a taken core does.
  bool available = true;
  /// Whether every second wait of the emulator's thread ends without a wake, as a wait for the Pi's event may: `false` by default.
  bool spurious_wakes = false;
  /// The times the emulator's thread waited for the loop; only the emulator's thread, which is the test's, reads and writes it. `0` at the start.
  long emulator_waits = 0;
  /// Whether a wait of the emulator's thread went without its wake for `kPatience`; the test's thread alone. `false` at the start.
  bool missed_wake = false;
  /// Whether the emulator's thread has begun a wait for the loop; either thread reads it. `false` at the start, and `true` from the first wait on.
  std::atomic<bool> emulator_waited{false};

  [[nodiscard]] bool Start(void (*run)(void *context), void *context) override {
    if (!available) {
      return false;
    }
    m_Thread.emplace(run, context);
    return true;
  }

  void Wait() override { m_Loop.Wait(); }

  void Wake() override { m_Loop.Set(); }

  void Join() override {
    m_Thread->join();
    m_Thread.reset();
  }

  void EmulatorWait() override {
    ++emulator_waits;
    emulator_waited.store(true);
    if (missed_wake || (spurious_wakes && emulator_waits % kSpuriousWaitEvery == 0)) {
      return;
    }
    missed_wake = !m_Emulator.WaitFor(kPatience);
  }

  void EmulatorWake() override { m_Emulator.Set(); }

private:
  std::optional<std::thread> m_Thread;  ///< The thread; none until `Start()` and after `Join()`.
  Event m_Loop;                         ///< The loop's wake.
  Event m_Emulator;                     ///< The emulator thread's wake.
};

/** @brief A board that counts what the loop does with it, and whose i860 works or only waits as the test says. */
class ScriptedBoard final : public I860Runner::Board {
public:
  long cycles = 0;                  ///< The cycles run; only the loop writes it, and a test reads it while the loop is parked or stopped.
  long messages = 0;                ///< The times the messages were taken; written and read as `cycles` is.
  std::atomic<long> taken{0};       ///< The messages that waited and were taken; `0` at the start.
  std::atomic<bool> halted{false};  ///< Whether the i860 is halted, which a test sets while the loop runs.
  std::atomic<bool> slow{false};    ///< Whether each cycle gives its thread's turn away first, so the loop falls behind; `false` by default.

  /// Whether the i860 works: `true` by default, and every cycle then counts an effect, so it never rests. `false` is an i860 that only waits: no cycle counts an effect, and its fingerprint comes round every `loop_batches` batches.
  std::atomic<bool> works{true};
  /// The batches after which the waiting i860's fingerprint comes round: `1` by default, the same fingerprint at every batch's end.
  std::atomic<long> loop_batches{1};
  /// Whether the next cycle counts one effect though the i860 only waits; `false` by default, and the cycle that counts it clears it.
  std::atomic<bool> one_effect{false};
  /// Whether a message waits for the i860; `false` by default, and taking the messages clears it.
  std::atomic<bool> message{false};
  /// Whether a message taken counts an effect, as a reset does or the trap of an interrupt; `false` by default.
  std::atomic<bool> message_has_effect{false};
  /// Whether a message taken halts the i860, as a debugger break does; `false` by default.
  std::atomic<bool> message_halts{false};
  /// What the loop's cycles wait for: nothing by default, and they run at once. With a flag, no cycle runs before it is set or `kPatience` has passed. A test sets this before it starts the loop.
  const std::atomic<bool> *runs_after = nullptr;

  void TakeMessages() override {
    ++messages;
    if (!message.exchange(false)) {
      return;
    }
    if (message_has_effect.load()) {
      ++m_Effects;
    }
    if (message_halts.load()) {
      halted.store(true);
    }
    taken.fetch_add(1);
  }
  [[nodiscard]] bool MessageWaits() override { return message.load(); }
  [[nodiscard]] bool Halted() override { return halted.load(); }
  void RunCycles(int count) override {
    if (runs_after != nullptr) {
      static_cast<void>(WaitFor([this] { return runs_after->load(); }));
    }
    for (int cycle = 0; cycle < count; ++cycle) {
      if (slow.load()) {
        std::this_thread::yield();
      }
      ++cycles;
      if (works.load() || one_effect.exchange(false)) {
        ++m_Effects;
      }
    }
  }
  [[nodiscard]] std::uint64_t Effects() override { return m_Effects; }
  [[nodiscard]] I860Fingerprint Fingerprint() override {
    // Where the waiting i860 is in its loop, as its program counter.
    I860Fingerprint now;
    now.words.at(I860Fingerprint::kPc) = static_cast<std::uint32_t>((cycles / kRunnerBatchCycles) % loop_batches.load());
    return now;
  }

private:
  std::uint64_t m_Effects = 0;  ///< The effects counted; only the thread that runs the i860 reads and writes it. `0` at the start.
};

/** @brief A board and a core with the runner over them. */
struct Rig {
  ScriptedBoard board;                             ///< The board.
  ThreadCore core;                                 ///< The core.
  I860Runner runner;                               ///< The runner.

  /**
   * @brief A rig.
   * @param most_ahead The runner's bound; `kNeverAhead` by default, with which no grant waits.
   * @param longest_rest The longest rest; `kLongestRest` by default.
   */
  explicit Rig(int most_ahead = kNeverAhead, int longest_rest = kLongestRest) : runner(board, core, {.most_ahead = most_ahead, .longest_rest = longest_rest}) {}

  /** @brief Grants the loop cycles, as the emulator's thread does after a slice of the m68k. @param cycles The cycles. */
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

  /**
   * @brief Waits until the i860 rests.
   * @return `true` once it rests; `false` after `kPatience`.
   */
  [[nodiscard]] bool Rests() {
    return WaitFor([this] { return runner.Resting(); });
  }

  /**
   * @brief Grants the loop some batches and waits until its i860 rests.
   * @param batches The batches granted, as many as the i860 runs before it is found waiting or more.
   * @return `true` once it rests; `false` after `kPatience`.
   */
  [[nodiscard]] bool RestsAfter(int batches) {
    Refill(batches * kRunnerBatchCycles);
    return Rests();
  }

  /**
   * @brief Measures the span of the rest the i860 is in, by grants of `kSpanGrant` cycles until one ends the rest.
   * @return The cycles granted, the last grant's among them; with spans that `kSpanGrant` divides, the span.
   */
  [[nodiscard]] int SpanOfRest() {
    int granted = 0;
    while (runner.Resting()) {
      Refill(kSpanGrant);
      granted += kSpanGrant;
    }
    return granted;
  }

  /**
   * @brief Waits until the loop has taken a number of messages.
   * @param count The messages.
   * @return `true` once the board counts that many taken; `false` after `kPatience`.
   */
  [[nodiscard]] bool Took(long count) {
    return WaitFor([this, count] { return board.taken.load() >= count; });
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
  Check(rig.runner.Rested() == 0 && !rig.runner.Resting(), kName, "an i860 that works never rests");
}

void TestMessagesOnlyWhenSent() {
  Rig rig;
  static_cast<void>(rig.runner.Start());
  rig.Refill(kTenBatches);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(used && rig.board.cycles == kTenBatches && rig.board.messages == 0, kName, "a loop with no message for its i860 runs its cycles and never takes the messages");
  rig.board.message.store(true);
  rig.runner.Pause(false);
  rig.Refill(kTenBatches);
  const bool took = rig.Took(1);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(took && used_again && rig.board.messages == 1, kName, "a message sent is taken once, at the next round");
}

void TestPause() {
  Rig rig;
  static_cast<void>(rig.runner.Start());
  rig.Refill(kEndlessBudget);
  const bool runs = rig.Runs(kEndlessBudget);
  rig.runner.Pause(true);
  const long cycles = rig.board.cycles;
  const long messages = rig.board.messages;
  rig.board.message.store(true);
  std::this_thread::sleep_for(kWhilePaused);
  Check(runs && rig.board.cycles == cycles && rig.board.messages == messages, kName,
        "paused while it runs, the loop runs no cycle and takes no message");
  rig.runner.Pause(true);
  Check(rig.board.cycles == cycles, kName, "a second pause changes nothing");
  const int left = rig.runner.Outstanding();
  rig.runner.Pause(false);
  const bool runs_on = rig.Runs(left);
  const bool took = rig.Took(1);
  rig.runner.Pause(true);
  const long cycles_later = rig.board.cycles;
  Check(runs_on && took && cycles_later > cycles && rig.board.messages > messages, kName, "let go on, it takes the message that waited and runs on");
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
  rig.board.message.store(true);
  static_cast<void>(rig.runner.Start());
  rig.Refill(kTenBatches);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(used && rig.board.cycles == 0 && rig.board.taken.load() == 1, kName, "a halted i860 takes its messages, runs nothing and uses its cycles up");
  Check(rig.runner.Rested() == 0, kName, "and the cycles it uses up are not rested");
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

/**
 * @brief Grants to a slow loop, which keep it at its bound, and checks the pace.
 * @param spurious_wakes Whether every second wait of the emulator's thread ends without a wake (`ThreadCore::spurious_wakes`).
 */
void CheckPace(bool spurious_wakes) {
  Rig rig{kPaceBound};
  rig.board.slow.store(true);
  rig.core.spurious_wakes = spurious_wakes;
  static_cast<void>(rig.runner.Start());
  bool never_further_ahead = true;
  for (int grant = 0; grant < kPaceGrants; ++grant) {
    rig.Refill(kPaceGrant);
    never_further_ahead = rig.runner.Outstanding() <= kPaceBound && never_further_ahead;
  }
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  const char *const name = spurious_wakes ? kSpuriousName : kName;
  Check(never_further_ahead, name, "300 grants to a slow loop each return only once it is within its bound");
  Check(rig.core.emulator_waits > 0 && !rig.core.missed_wake, name, "a grant that leaves it beyond waits on its core until the loop wakes it within the bound");
  Check(used && rig.board.cycles == static_cast<long>(kPaceGrants) * kPaceGrant, name, "and every cycle granted runs, none twice");
  const long waits = rig.core.emulator_waits;
  rig.Refill(kTenBatches + kPaceBound);
  Check(rig.runner.Outstanding() == kTenBatches + kPaceBound && rig.core.emulator_waits == waits, name, "a grant to a parked loop does not wait for it");
  rig.runner.Pause(false);
  const bool used_again = rig.UsedUp();
  rig.runner.Stop();
  Check(used_again, name, "and runs once the loop goes on");
}

void TestPace() {
  CheckPace(false);
  CheckPace(true);
}

void TestGrantWoken() {
  // An i860 that only waits rests after two batches, which leave far more than the bound outstanding: only the
  // rest's beginning can wake the grant. The loop's first cycle waits for the grant's wait, as two batches are over
  // before a grant on a busy machine has looked, and a grant that finds the rest begun waits for nothing.
  Rig resting{kPaceBound};
  resting.board.works.store(false);
  resting.board.runs_after = &resting.core.emulator_waited;
  static_cast<void>(resting.runner.Start());
  resting.Refill(kTenBatches + kPaceBound);
  const bool rested = resting.runner.Resting();
  resting.runner.Stop();
  Check(rested && resting.core.emulator_waits > 0 && !resting.core.missed_wake, kName, "a grant that waits for an i860 that begins to rest is woken as the rest begins");

  // Far more than the loop runs while the test looks, so only the halt can wake the grant. The halt comes once the
  // grant waits.
  Rig halting{kPaceBound};
  halting.board.slow.store(true);
  static_cast<void>(halting.runner.Start());
  std::thread halt([&halting] {
    static_cast<void>(WaitFor([&halting] { return halting.core.emulator_waited.load(); }));
    halting.board.halted.store(true);
  });
  halting.Refill(kEndlessBudget);
  halt.join();
  const int left = halting.runner.Outstanding();
  halting.runner.Stop();
  Check(left == 0 && halting.core.emulator_waits > 0 && !halting.core.missed_wake, kName, "a grant that waits for an i860 that halts is woken as the halt uses its cycles up");
}

void TestCallsInVain() {
  {
    Rig rig;
    static_cast<void>(rig.runner.Start());
    rig.Refill(kEndlessBudget);
    const bool runs = rig.Runs(kEndlessBudget);
    rig.runner.Pause(false);
    const int left = rig.runner.Outstanding();
    const bool runs_on = rig.Runs(left);
    rig.runner.Stop();
    Check(runs && runs_on, kName, "let go on while it runs, the loop runs on");
  }
  {
    Rig rig;
    static_cast<void>(rig.runner.Start());
    rig.Refill(kTenBatches);
    const bool used = rig.UsedUp();
    rig.runner.Pause(false);
    rig.Refill(kTenBatches);
    const bool used_again = rig.UsedUp();
    rig.runner.Stop();
    Check(used && used_again && rig.board.cycles == 2 * kTenBatches, kName, "let go on while it waits for cycles, the loop waits on and runs the next grant");
  }
  {
    Rig rig;
    rig.board.works.store(false);
    static_cast<void>(rig.runner.Start());
    const bool rests = rig.RestsAfter(kBatchesToRest);
    rig.runner.Pause(false);
    std::this_thread::sleep_for(kWhilePaused);
    const bool rests_on = rig.runner.Resting();
    rig.runner.Stop();
    Check(rests && rests_on && rig.board.cycles == static_cast<long>(kBatchesToRest) * kRunnerBatchCycles, kName,
          "let go on while it rests, the loop rests on and runs nothing");
  }
  {
    Rig rig;
    rig.board.halted.store(true);
    static_cast<void>(rig.runner.Start());
    rig.Refill(kTenBatches);
    const bool used = rig.UsedUp();
    rig.runner.Stop();
    Check(used && rig.board.cycles == 0 && !rig.runner.Started(), kName, "a loop whose i860 is halted stops");
  }
}

void TestRest() {
  // A bound of one batch: a grant of more to a loop that does not run would wait for ever.
  Rig rig{kRunnerBatchCycles};
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  rig.Refill(kTenBatches);
  Check(rig.Rests(), kName, "an i860 whose fingerprint comes round with no effect rests");
  Check(rig.runner.Outstanding() == 0 && rig.runner.Rested() == static_cast<std::uint64_t>(kTenBatches - (kBatchesToRest * kRunnerBatchCycles)), kName,
        "and its rest takes over the cycles it was granted and has not run");
  rig.Refill(kSpanGrant);
  Check(rig.runner.Resting() && rig.runner.Outstanding() == 0 && rig.runner.Rested() == static_cast<std::uint64_t>(kTenBatches - (kBatchesToRest * kRunnerBatchCycles) + kSpanGrant),
        kName, "a grant while it rests returns at once though it is beyond the bound, counts as rested and is not owed");
  rig.runner.Stop();
  Check(rig.board.cycles == static_cast<long>(kBatchesToRest) * kRunnerBatchCycles, kName, "it ran the two batches that found it waiting, and none since");

  Rig short_grant;
  short_grant.board.works.store(false);
  static_cast<void>(short_grant.runner.Start());
  short_grant.Refill((kBatchesToRest * kRunnerBatchCycles) - kCyclesShort);
  const bool rests = short_grant.Rests();
  Check(rests && short_grant.runner.Outstanding() == -kCyclesShort && short_grant.runner.Rested() == 0, kName,
        "cycles the loop ran beyond its grant stay owed when its i860 begins to rest");
  short_grant.runner.Stop();
}

void TestRestSpans() {
  Rig rig;
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  bool rested_each_time = rig.RestsAfter(kBatchesToRest);
  const int first = rig.SpanOfRest();
  Check(rested_each_time && first == kRestFirstSpanCycles, kName, "a rest with no message ends once its first span has been granted, and not before");
  Check(rig.runner.Outstanding() == 0, kName, "the grant that ends a rest is rested too, so the loop runs again with the next one");
  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  const int second = rig.SpanOfRest();
  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  const int third = rig.SpanOfRest();
  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  const int fourth = rig.SpanOfRest();
  Check(rested_each_time && second == 2 * kRestFirstSpanCycles && third == kLongestRest && fourth == kLongestRest, kName,
        "found waiting again with no effect, its rest's span doubles each time up to the longest");
  rig.board.one_effect.store(true);
  rested_each_time = rig.RestsAfter(kBatchesToRestAfterEffect) && rested_each_time;
  const int after_effect = rig.SpanOfRest();
  Check(rested_each_time && after_effect == kRestFirstSpanCycles, kName, "after an effect the span is the first again");
  const std::uint64_t rested = rig.runner.Rested();
  rig.runner.Stop();
  const long batches = (4 * kBatchesToRest) + kBatchesToRestAfterEffect;
  Check(rig.board.cycles == batches * kRunnerBatchCycles, kName, "between its rests the i860 ran only the batches that found it waiting");
  Check(rested == static_cast<std::uint64_t>(first + second + third + fourth + after_effect), kName, "and every cycle granted while it rested counts as rested");

  Rig longer;
  longer.board.works.store(false);
  longer.board.loop_batches.store(kLongLoopBatches);
  static_cast<void>(longer.runner.Start());
  const bool rests = longer.RestsAfter(kLongLoopBatches + 1);
  longer.runner.Stop();
  Check(rests && longer.board.cycles == static_cast<long>(kLongLoopBatches + 1) * kRunnerBatchCycles, kName,
        "a loop that comes round every third batch is found waiting at the fourth");
}

void TestRestMessages() {
  Rig rig;
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  bool rested_each_time = rig.RestsAfter(kBatchesToRest);
  rig.board.message.store(true);
  rig.Refill(kSpanGrant);
  Check(rested_each_time && !rig.runner.Resting(), kName, "a message for the i860 ends its rest at the next grant, long before its span");
  Check(rig.Took(1), kName, "and the loop takes the message");
  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  Check(rested_each_time && rig.SpanOfRest() == 2 * kRestFirstSpanCycles, kName, "a message that has no effect lets the spans go on doubling");

  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  rig.board.message_has_effect.store(true);
  rig.board.message.store(true);
  rig.Refill(kSpanGrant);
  const bool took = rig.Took(2);
  rested_each_time = rig.RestsAfter(kBatchesToRestAfterEffect) && rested_each_time;
  Check(took && rested_each_time && rig.SpanOfRest() == kRestFirstSpanCycles, kName, "a message with an effect, as a reset is, starts them short again");
  rig.runner.Stop();
  const long batches = (3 * kBatchesToRest) + kBatchesToRestAfterEffect;
  Check(rig.board.cycles == batches * kRunnerBatchCycles, kName, "and the i860 ran only the batches that found it waiting each time");
}

void TestRestPaused() {
  Rig rig{kPaceBound};
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  const bool rests = rig.RestsAfter(kBatchesToRest);
  const std::uint64_t rested = rig.runner.Rested();
  rig.runner.Pause(true);
  const long cycles = rig.board.cycles;
  const long messages = rig.board.messages;
  Check(rests && !rig.runner.Resting() && cycles == static_cast<long>(kBatchesToRest) * kRunnerBatchCycles, kName, "paused while it rests, the loop is parked and its rest is over");
  rig.Refill(kTenBatches + kPaceBound);
  std::this_thread::sleep_for(kWhilePaused);
  Check(rig.board.cycles == cycles && rig.board.messages == messages && rig.runner.Outstanding() == kTenBatches + kPaceBound && rig.runner.Rested() == rested, kName,
        "a grant to a loop parked from its rest is owed and not rested, and nothing runs");
  rig.runner.Pause(false);
  const bool rests_again = rig.Rests();
  rig.runner.Stop();
  Check(rests_again && rig.board.cycles == cycles + (static_cast<long>(kBatchesToRest) * kRunnerBatchCycles), kName, "let go on, it runs until it is found waiting and rests again");
}

void TestRestStopped() {
  Rig rig;
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  const bool rests = rig.RestsAfter(kBatchesToRest);
  rig.runner.Stop();
  Check(rests && !rig.runner.Started() && !rig.runner.Resting() && rig.board.cycles == static_cast<long>(kBatchesToRest) * kRunnerBatchCycles, kName,
        "stopped while it rests, the loop returns and its rest is over");
  // A span doubled before the stop, to see that the next start forgets it.
  static_cast<void>(rig.runner.Start());
  bool rested_each_time = rig.RestsAfter(kBatchesToRest);
  static_cast<void>(rig.SpanOfRest());
  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  rig.runner.Stop();
  static_cast<void>(rig.runner.Start());
  rested_each_time = rig.RestsAfter(kBatchesToRest) && rested_each_time;
  const int span = rig.SpanOfRest();
  rig.runner.Stop();
  Check(rested_each_time && span == kRestFirstSpanCycles, kName, "a start after a stop remembers nothing, and its first rest's span is the first");

  bool every_stop_returned = true;
  for (int start = 0; start < kStarts; ++start) {
    const long cycles = rig.board.cycles;
    const std::uint64_t rested = rig.runner.Rested();
    every_stop_returned = rig.runner.Start() && every_stop_returned;
    rig.Refill(kTenBatches);
    // Each second start is stopped once it rests, the others wherever the stop finds them.
    if (start % 2 == 0) {
      every_stop_returned = rig.Rests() && every_stop_returned;
    }
    rig.runner.Stop();
    const long ran = rig.board.cycles - cycles;
    const auto rested_now = static_cast<long>(rig.runner.Rested() - rested);
    every_stop_returned = every_stop_returned && !rig.runner.Resting() && ran + rested_now + rig.runner.Outstanding() == kTenBatches;
  }
  Check(every_stop_returned, kName, "500 starts stopped at or about the beginning of a rest, and each cycle granted is run, rested or outstanding");
}

void TestRestHalted() {
  Rig rig;
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  const bool rests = rig.RestsAfter(kBatchesToRest);
  const std::uint64_t rested = rig.runner.Rested();
  rig.board.message_halts.store(true);
  rig.board.message.store(true);
  rig.Refill(kSpanGrant);
  const bool took = rig.Took(1);
  rig.Refill(kTenBatches);
  const bool used = rig.UsedUp();
  rig.runner.Pause(true);
  Check(rests && took && used && !rig.runner.Resting() && rig.board.cycles == static_cast<long>(kBatchesToRest) * kRunnerBatchCycles, kName,
        "halted by a message while it rests, the i860 runs nothing and uses its cycles up");
  Check(rig.runner.Rested() == rested + kSpanGrant, kName, "and none of them is rested but the grant that ended the rest");
  rig.board.halted.store(false);
  rig.runner.Pause(false);
  const bool rests_again = rig.RestsAfter(kBatchesToRest);
  rig.runner.Stop();
  Check(rests_again, kName, "and rests again once it runs and is found waiting");
}

void TestRestRaces() {
  // The first span is a few grants long, so rests begin and end all the time while the grants go on.
  Rig rig{kPaceBound};
  rig.board.works.store(false);
  static_cast<void>(rig.runner.Start());
  long granted = 0;
  for (int grant = 0; grant < kRaceGrants; ++grant) {
    // Now and then a message or an effect, so rests end both ways and begin after both.
    if (grant % 7 == 0) {
      rig.board.message.store(true);
    }
    if (grant % 11 == 0) {
      rig.board.one_effect.store(true);
    }
    rig.Refill(kPaceGrant);
    granted += kPaceGrant;
  }
  rig.runner.Stop();
  const auto rested = static_cast<long>(rig.runner.Rested());
  Check(rig.board.cycles + rested + rig.runner.Outstanding() == granted, kName, "20000 grants that race with the beginning of rests: each cycle is run, rested or outstanding, none twice");
  Check(rested > 0 && rig.board.cycles > 0, kName, "and the i860 both ran and rested meanwhile");
}

void TestHere() {
  Rig rig;
  rig.runner.RunHere(kHereCycles);
  Check(rig.board.cycles == kHereCycles && rig.board.messages == 0, kName, "on the calling thread a round with no message runs its cycles and takes no message");
  rig.board.message.store(true);
  rig.runner.RunHere(kHereCycles);
  Check(rig.board.cycles == 2 * kHereCycles && rig.board.messages == 1 && rig.board.taken.load() == 1, kName, "a round with a message takes it and runs its cycles");
  rig.board.halted.store(true);
  rig.board.message.store(true);
  rig.runner.RunHere(kHereCycles);
  Check(rig.board.cycles == 2 * kHereCycles && rig.board.taken.load() == 2 && rig.runner.Rested() == 0, kName, "a halted i860 takes its messages there and runs nothing");
  rig.board.halted.store(false);

  rig.board.works.store(false);
  rig.runner.RunHere(kHereCycles);
  const long ran = (2 * kHereCycles) + (static_cast<long>(kBatchesToRest) * kRunnerBatchCycles);
  const std::uint64_t taken_over = static_cast<std::uint64_t>(kHereCycles) - (static_cast<std::uint64_t>(kBatchesToRest) * kRunnerBatchCycles);
  Check(rig.runner.Resting() && rig.board.cycles == ran && rig.runner.Rested() == taken_over, kName,
        "an i860 that only waits rests there too, and its rest takes over the cycles of the call it has not run");
  int calls = 0;
  while (rig.runner.Resting()) {
    rig.runner.RunHere(kHereCycles);
    ++calls;
  }
  const int calls_of_span = (kRestFirstSpanCycles + kHereCycles - 1) / kHereCycles;
  Check(calls == calls_of_span && rig.board.cycles == ran && rig.runner.Rested() == taken_over + (static_cast<std::uint64_t>(calls) * kHereCycles), kName,
        "its rest ends with the call that passes the span, and no call until then runs a cycle");
  rig.runner.RunHere(kHereCycles);
  Check(rig.runner.Resting() && rig.board.cycles == ran + (static_cast<long>(kBatchesToRest) * kRunnerBatchCycles), kName, "the call after it runs until the i860 is found waiting again");
  rig.board.message.store(true);
  rig.runner.RunHere(kHereCycles);
  Check(!rig.runner.Resting() && rig.board.taken.load() == 3 && rig.board.cycles == ran + (static_cast<long>(kBatchesToRest) * kRunnerBatchCycles), kName,
        "a message ends the rest with the call that takes it, which runs no cycle");
  rig.board.message.store(true);
  rig.board.works.store(true);
  rig.runner.RunHere(kHereCycles);
  Check(rig.board.taken.load() == 4 && rig.board.cycles == ran + (static_cast<long>(kBatchesToRest) * kRunnerBatchCycles) + kHereCycles, kName,
        "and the call after it runs its cycles");
}

}  // namespace

int main() {
  TestBudget();
  TestMessagesOnlyWhenSent();
  TestPause();
  TestRefills();
  TestHalted();
  TestHaltedGrants();
  TestStartsAndStops();
  TestNoCore();
  TestPace();
  TestGrantWoken();
  TestCallsInVain();
  TestRest();
  TestRestSpans();
  TestRestMessages();
  TestRestPaused();
  TestRestStopped();
  TestRestHalted();
  TestRestRaces();
  TestHere();
  return prvsly::test::Finish();
}
