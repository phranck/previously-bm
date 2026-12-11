/**
 * @file i860_runner.hpp
 * @brief The NeXTdimension's i860 on a core of its own: the loop that core
 *        runs, and how the emulator's thread paces, pauses and stops it.
 *
 * The loop takes the board's messages where one waits, runs rounds of up to
 * `kRunnerRoundBatches` batches of `kRunnerBatchCycles` cycles while it has
 * cycles to run, and waits on its core when it has none or the i860 is
 * halted. The emulator's thread grants it cycles as the m68k runs
 * (`Grant()`), as many as the i860's clock gives it in that time.
 *
 * The two processors keep step. A grant that leaves the loop further behind
 * than the bound the runner was made with waits until the loop is within it
 * again, so the m68k never runs further ahead of the i860 than that, and
 * NeXTSTEP sees both at their clocks' ratio however fast the machine runs
 * either. Previous's own i860 thread drops the cycles the i860 did not get to
 * within a vertical blank instead, which leaves a slow i860 behind an m68k at
 * full speed.
 *
 * The grant waits on the emulator's core (`Core::EmulatorWait()`), so that
 * core is idle while the i860 catches up, and the loop wakes it after the
 * batch that brings it within the bound. It waits no further than that: the
 * m68k then stays as far ahead as the bound lets it, so the two processors
 * keep running side by side, which matters more than the wakes it saves to
 * wait longer, though every wake reaches every core that waits on the Pi
 * (`host/spare_core.h`).
 *
 * An i860 that only waits rests (`i860_rest.hpp`). After each batch the loop
 * asks whether the i860 goes round a loop that changes nothing, and then
 * waits on its core with no cycle to run. The cycles granted meanwhile count
 * as run, no grant waits, and a grant wakes the loop only where the board
 * has a message for the i860 or the rest's span has passed.
 *
 * The loop waits on its core (`Core::Wait()`) and never sleeps for a time, as
 * the Pi's spare core has no clock to wake it (`host/spare_core.h`). And
 * `Pause(true)` returns only once the loop has answered that it is parked, so
 * whoever paused it, the Control Board or a restart of the NeXT, reads a board
 * that no longer changes.
 *
 * Where the machine has no core for the loop, the emulator's thread runs the
 * same rounds itself, one at each grant (`RunHere()`).
 *
 * The emulator's thread makes every call here but the loop's own. The loop
 * alone calls the `Board`, but for `Board::MessageWaits()`, which the
 * emulator's thread asks in a grant while the loop rests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_

#include "emulator/dimension/i860_rest.hpp"

#include <atomic>
#include <cstdint>

namespace prvsly::dimension {

/// The cycles the loop runs between two questions whether the i860 only
/// waits (`I860Rest::OnlyWaits()`): `64`, 2 microseconds of the i860's
/// clock. The history of rests counts in these batches (`kRestHistory`).
/// Each question takes the i860's fingerprint and compares it, and the board
/// leaves its translated code for it. In the NeXTdimension ROM's memory test,
/// which checks the memory with loads that have no effect, batches of `16`
/// cycles spent 13 % of the i860's core on the question alone on a Pi 4, and
/// batches of `64` spend 4 %. A longer batch finds a waiting i860 later, after
/// two batches or more, and runs the waiting loop that much more after each
/// rest's span.
inline constexpr int kRunnerBatchCycles = 64;

/// The most batches the loop runs in a round, between two looks at the
/// messages, the pause and its cycles left: `4`, `256` cycles, 8 microseconds
/// of the i860's clock. A round runs as many batches as its cycles left ask
/// for, one at least. A pause is answered, and a message taken, after this
/// many batches at most. More batches to a round spare more of the work
/// around a round, and keep a message and a grant that waits that much
/// longer.
inline constexpr int kRunnerRoundBatches = 4;

/** @brief The i860's loop on a core of its own, and the emulator thread's hold on it. */
class I860Runner {
public:
  /** @brief The board as the loop runs it; the loop calls these on the i860's core, and nobody else does while it runs, but for `MessageWaits()`. */
  class Board {
  public:
    Board() = default;
    virtual ~Board() = default;
    Board(const Board &) = delete;
    Board &operator=(const Board &) = delete;
    Board(Board &&) = delete;
    Board &operator=(Board &&) = delete;

    /** @brief Takes what the emulator's thread sent the i860 since the last call: a reset, its interrupt line, the blanks. */
    virtual void TakeMessages() = 0;
    /**
     * @brief Whether a message waits for `TakeMessages()`; either thread, and it takes nothing.
     * @return `true` where one waits. It may say so once more after the last was taken, and never says `false` while one waits.
     */
    [[nodiscard]] virtual bool MessageWaits() = 0;
    /** @brief Whether the i860 is halted. @return `true` while it executes nothing, and the loop then runs no cycle. */
    [[nodiscard]] virtual bool Halted() = 0;
    /** @brief Runs cycles of the i860, one batch at a call, so that the board runs them without a call of the runner for each. @param cycles The cycles, above `0`. */
    virtual void RunCycles(int cycles) = 0;

    /** @brief What `RunBatches()` ran. */
    struct BatchRun {
      int batches = 1;                     ///< The batches of `kRunnerBatchCycles` run, from `1` up; `1` by default.
      std::uint64_t last_start_effects = 0;  ///< `Effects()` at the start of the last of them; `0` by default.
    };

    /**
     * @brief Runs batches of `kRunnerBatchCycles` cycles, the next one at once where the last had an effect of its own,
     *        as `I860Rest::OnlyWaits()` then gives `false` without looking further.
     *
     * The default runs each batch through `RunCycles()`. A board whose core runs the batches itself overrides it
     * (`NdI860::RunBatches()`).
     *
     * @param batches The most batches, above `0`.
     * @return The batches run, the first always, and the effects at the last one's start.
     */
    virtual BatchRun RunBatches(int batches) {
      BatchRun run{.batches = 0};
      for (;;) {
        run.last_start_effects = Effects();
        RunCycles(kRunnerBatchCycles);
        ++run.batches;
        if (run.batches == batches || Effects() == run.last_start_effects) {
          return run;
        }
      }
    }

    /** @brief How often the i860 has done something its fingerprint does not show (`NdI860::Effects()`). @return The count, which only grows. */
    [[nodiscard]] virtual std::uint64_t Effects() = 0;
    /** @brief The i860's fingerprint between two cycles (`NdI860::Fingerprint()`). @return It; equal to an earlier one where the i860 is as it was while `Effects()` stood still. */
    [[nodiscard]] virtual I860Fingerprint Fingerprint() = 0;
  };

  /** @brief The core the loop runs on: `host/spare_core.h` on the machine, a thread in the test. */
  class Core {
  public:
    Core() = default;
    virtual ~Core() = default;
    Core(const Core &) = delete;
    Core &operator=(const Core &) = delete;
    Core(Core &&) = delete;
    Core &operator=(Core &&) = delete;

    /**
     * @brief Gives the core a function; the emulator's thread.
     * @param run The function, which runs once on the core.
     * @param context What it gets.
     * @return `true` once the core has it; `false` where there is no core or it is taken.
     */
    [[nodiscard]] virtual bool Start(void (*run)(void *context), void *context) = 0;
    /** @brief Waits for a wake; the loop. A wake sent since the last wait ends it at once, and it may end without one. */
    virtual void Wait() = 0;
    /** @brief Wakes the loop from its wait, or lets its next one end at once; the emulator's thread. */
    virtual void Wake() = 0;
    /** @brief Waits until the function has returned; the emulator's thread. */
    virtual void Join() = 0;
    /** @brief Waits for the loop's wake; the emulator's thread, in a grant. A wake sent since the last wait ends it at once, and it may end without one. */
    virtual void EmulatorWait() = 0;
    /** @brief Wakes the emulator's thread from `EmulatorWait()`, or lets its next one end at once; the loop. */
    virtual void EmulatorWake() = 0;
  };

  /** @brief How far the i860 and the emulator's thread may be apart, in the i860's cycles. */
  struct Limits {
    /// How many cycles granted and not yet run a grant may leave behind, above `0`: the furthest the emulator's thread runs ahead of the i860. A grant that leaves more waits until the loop is within this again. One batch by default, the least the loop can keep to.
    int most_ahead = kRunnerBatchCycles;
    /// The longest an i860 that only waits rests before it runs again by itself, above `0` (`I860Rest::I860Rest()`). The first span by default, with which no rest is longer than another.
    int longest_rest = kRestFirstSpanCycles;
  };

  /**
   * @brief A runner that is not started.
   * @param board The board; it outlives the runner.
   * @param core The core; it outlives the runner.
   * @param limits How far the i860 and the emulator's thread may be apart.
   */
  I860Runner(Board &board, Core &core, Limits limits)
      : m_pBoard(&board), m_pCore(&core), m_MostAhead(limits.most_ahead), m_Rest(limits.longest_rest) {}

  /**
   * @brief Starts the loop on the core, with no cycle to run, no rest and nothing remembered of the i860. It begins parked if `Pause(true)` came before.
   * @return `true` once the core runs the loop; `false` where the core gave
   *         none, and then nothing was started.
   */
  [[nodiscard]] bool Start();

  /** @brief Ends the loop and waits for it to return, from a rest as from every other state. Does nothing while it is not started. */
  void Stop();

  /**
   * @brief Pauses the loop, or lets it go on.
   * @param paused `true` returns once the loop is parked, after at most
   *        `kRunnerRoundBatches` more batches, and it then runs no cycle and
   *        takes no message until `false`. A rest ends with it. While the
   *        loop is not started, `true` only makes it begin parked.
   */
  void Pause(bool paused);

  /**
   * @brief Gives the loop cycles to run, wakes it if it waits, and returns
   *        once it is within `most_ahead` cycles of having run them all.
   *
   * The emulator's thread calls it each time the m68k has run a slice, with
   * the cycles the i860's clock gives it in that time. Where the loop is
   * then more than `most_ahead` cycles behind, the grant waits on its core
   * (`Core::EmulatorWait()`) until the loop is within `most_ahead` again,
   * and the loop wakes it then. A halted i860 uses its
   * cycles up without running. Nothing is granted while the loop is not
   * started, and a grant does not wait while the loop is parked.
   *
   * While the i860 rests, the cycles count as rested and are not owed, and
   * the grant returns at once. It ends the rest and wakes the loop where the
   * board has a message for the i860 (`Board::MessageWaits()`) or the rest's
   * span has passed, and wakes nothing otherwise.
   *
   * @param cycles The cycles, `0` or more.
   */
  void Grant(int cycles);

  /**
   * @brief One round of the loop on the calling thread, where the loop is
   *        not started: the board's messages, then the cycles, in batches.
   *
   * The emulator's thread calls it in place of `Grant()` where the machine
   * gave no core. A halted i860 runs nothing. An i860 that only waits rests
   * as on its core: the cycles of a call count as rested while it does, and a
   * call ends the rest where a message waited or the rest's span has passed,
   * so the i860 runs again at the call after.
   *
   * @param cycles The cycles, `0` or more.
   */
  void RunHere(int cycles);

  /**
   * @brief The cycles granted and not yet run.
   * @return Them; `0` or less once the loop has run all it was granted, as
   *         it runs whole batches, or a rest has taken over what was left.
   */
  [[nodiscard]] int Outstanding() const { return m_Budget.load(); }

  /**
   * @brief The cycles of its clock the i860 has rested; any thread.
   * @return Them since the runner was made, from `0` up (`I860Rest::Rested()`). With the cycles the i860 has run they are the cycles of its clock it has kept.
   */
  [[nodiscard]] std::uint64_t Rested() const { return m_Rest.Rested(); }

  /** @brief Whether the i860 rests; any thread. @return `true` from the batch that found it only waiting until a grant, a pause or a stop ends the rest. */
  [[nodiscard]] bool Resting() const { return m_Rest.Resting(); }

  /** @brief Whether the loop is started. @return `true` from a `Start()` that gave `true` until `Stop()`. */
  [[nodiscard]] bool Started() const { return m_bStarted; }

private:
  /** @brief What the emulator's thread wants of the loop, and the loop's answer. */
  enum class State : std::uint8_t {
    Run,          ///< The loop runs; the default.
    PauseWanted,  ///< The emulator's thread asked for a pause, and the loop has not answered yet.
    Parked,       ///< The loop answered: it runs nothing until `Run` is stored.
  };

  /** @brief The function the core runs. @param context The runner. */
  static void RunOnCore(void *context);
  /** @brief The loop, until `Stop()`. */
  void Run();
  /**
   * @brief Takes the board's messages where one waits (`Board::MessageWaits()`); the thread that runs the i860.
   * @return `true` where one waited and the messages were taken; `false` where none waited, and nothing was taken.
   */
  bool TakeWaitingMessages();
  /**
   * @brief One round of the loop on its core: whole batches, each followed by the question whether the i860 only
   *        waits, then the cycles run counted off the budget and a grant that waits answered (`AnswerGrant()`).
   * @param budget The cycles granted and not run as the round begins, above `0`. The round runs
   *        `ceil(budget / kRunnerBatchCycles)` batches, at most `kRunnerRoundBatches`, and fewer where a batch finds
   *        the i860 only waiting.
   * @return `true` where the last batch found the i860 only waiting, and it is to rest (`RestOnCore()`); `false`
   *         otherwise.
   */
  [[nodiscard]] bool RunRound(int budget);
  /**
   * @brief After a batch: whether the i860 is to rest now; the thread that runs it.
   * @return `true` where the i860 only waits (`I860Rest::OnlyWaits()`) and no message waits for it, which would end the rest at once.
   */
  [[nodiscard]] bool RestsNow();
  /** @brief The loop's rest on its core: begins it with the cycles granted and not run, and waits until a grant, a pause or a stop ends it. */
  void RestOnCore();
  /** @brief A grant's wait on the emulator's thread, from its flag to the loop's wake: says that it waits, tests, and waits while the loop is behind (`GrantBehind()`). */
  void WaitForLoop();
  /**
   * @brief Whether a grant that waits still waits; either thread.
   * @return `true` while more than `m_MostAhead` cycles are outstanding, the loop runs, and the i860 does not rest.
   */
  [[nodiscard]] bool GrantBehind() const;
  /** @brief Wakes a grant that waits once it no longer waits for anything (`GrantBehind()`); the loop, after each change that brings it closer: a batch, a halt's using the cycles up, and a rest's beginning. */
  void AnswerGrant();

  Board *m_pBoard;                           ///< The board; never null.
  Core *m_pCore;                             ///< The core; never null.
  int m_MostAhead;                           ///< The cycles a grant may leave behind, from the constructor's limits; a grant that leaves more waits until no more than this is outstanding.
  bool m_bStarted = false;                   ///< Whether the loop is started; the emulator's thread alone reads and writes it.
  std::atomic<int> m_Budget{0};              ///< The cycles granted and not yet run; `0` at each start.
  std::atomic<State> m_State{State::Run};    ///< The pause, asked and answered.
  std::atomic<bool> m_bStop{false};          ///< Whether the loop is to return; `false` from `Start()` until `Stop()`.
  std::atomic<bool> m_bWaiting{false};       ///< Whether the loop waits for cycles, which `Grant()` then wakes.
  std::atomic<bool> m_bGrantWaits{false};    ///< Whether a grant waits for the loop, which `AnswerGrant()` then wakes, and clears as it does; `false` outside a grant.
  I860Rest m_Rest;                           ///< Whether the i860 only waits, and its rest.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_
