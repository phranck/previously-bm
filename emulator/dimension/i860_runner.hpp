/**
 * @file i860_runner.hpp
 * @brief The NeXTdimension's i860 on a core of its own: the loop that core
 *        runs, and how the emulator's thread paces, pauses and stops it.
 *
 * The loop takes the board's messages, runs `kRunnerBatchCycles` cycles while
 * it has cycles to run, and waits on its core when it has none or the i860 is
 * halted. The emulator's thread grants it cycles as the 68040 runs
 * (`Grant()`), as many as the i860's clock gives it in that time.
 *
 * The two processors keep step. A grant returns only once the loop is within
 * the bound the runner was made with, so the 68040 never runs further ahead
 * of the i860 than that, and NeXTSTEP sees both at their clocks' ratio
 * however fast the machine runs either. Previous's own i860 thread drops the
 * cycles the i860 did not get to within a vertical blank instead, which
 * leaves a slow i860 behind a 68040 at full speed.
 *
 * The loop waits on its core (`Core::Wait()`) and never sleeps for a time, as
 * the Pi's spare core has no clock to wake it (`host/spare_core.h`). And
 * `Pause(true)` returns only once the loop has answered that it is parked, so
 * whoever paused it, the F12 menu or a restart of the NeXT, reads a board
 * that no longer changes.
 *
 * The emulator's thread makes every call here but the loop's own. The loop
 * alone calls the `Board`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_

#include <atomic>
#include <cstdint>

namespace prvsly::dimension {

/// The cycles the loop runs between two looks at the messages, the pause and
/// its cycles left: `16`, as Previous's i860 thread does. A pause is answered
/// after this many cycles at most.
inline constexpr int kRunnerBatchCycles = 16;

/** @brief The i860's loop on a core of its own, and the emulator thread's hold on it. */
class I860Runner {
public:
  /** @brief The board as the loop runs it; the loop calls these on the i860's core, and nobody else does while it runs. */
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
    /** @brief Whether the i860 is halted. @return `true` while it executes nothing, and the loop then runs no cycle. */
    [[nodiscard]] virtual bool Halted() = 0;
    /** @brief Runs one cycle of the i860. */
    virtual void RunCycle() = 0;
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
  };

  /**
   * @brief A runner that is not started.
   * @param board The board; it outlives the runner.
   * @param core The core; it outlives the runner.
   * @param most_ahead How many cycles granted and not yet run a grant may
   *        leave behind, above `0`: the furthest the emulator's thread runs
   *        ahead of the i860.
   */
  I860Runner(Board &board, Core &core, int most_ahead) : m_pBoard(&board), m_pCore(&core), m_MostAhead(most_ahead) {}

  /**
   * @brief Starts the loop on the core, with no cycle to run. It begins parked if `Pause(true)` came before.
   * @return `true` once the core runs the loop; `false` where the core gave
   *         none, and then nothing was started.
   */
  [[nodiscard]] bool Start();

  /** @brief Ends the loop and waits for it to return. Does nothing while it is not started. */
  void Stop();

  /**
   * @brief Pauses the loop, or lets it go on.
   * @param paused `true` returns once the loop is parked, after at most
   *        `kRunnerBatchCycles` more cycles, and it then runs no cycle and
   *        takes no message until `false`. While the loop is not started,
   *        `true` only makes it begin parked.
   */
  void Pause(bool paused);

  /**
   * @brief Gives the loop cycles to run, wakes it if it waits, and returns
   *        once it is within `most_ahead` cycles of having run them all.
   *
   * The emulator's thread calls it each time the 68040 has run a slice, with
   * the cycles the i860's clock gives it in that time. A halted i860 uses
   * its cycles up without running. Nothing is granted while the loop is not
   * started, and a grant does not wait while the loop is parked.
   *
   * @param cycles The cycles, `0` or more.
   */
  void Grant(int cycles);

  /**
   * @brief The cycles granted and not yet run.
   * @return Them; `0` or less once the loop has run all it was granted, as
   *         it runs whole batches.
   */
  [[nodiscard]] int Outstanding() const { return m_Budget.load(); }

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

  Board *m_pBoard;                           ///< The board; never null.
  Core *m_pCore;                             ///< The core; never null.
  int m_MostAhead;                           ///< The cycles a grant may leave behind, from the constructor.
  bool m_bStarted = false;                   ///< Whether the loop is started; the emulator's thread alone reads and writes it.
  std::atomic<int> m_Budget{0};              ///< The cycles granted and not yet run; `0` at each start.
  std::atomic<State> m_State{State::Run};    ///< The pause, asked and answered.
  std::atomic<bool> m_bStop{false};          ///< Whether the loop is to return; `false` from `Start()` until `Stop()`.
  std::atomic<bool> m_bWaiting{false};       ///< Whether the loop waits for cycles, which `Grant()` then wakes.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_
