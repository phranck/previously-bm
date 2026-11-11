/**
 * @file i860_runner.hpp
 * @brief The NeXTdimension's i860 on a core of its own: the loop that core
 *        runs, and how the emulator's thread starts, pauses, wakes and stops
 *        it.
 *
 * The loop is Previous's i860 thread in shape: it takes the board's messages,
 * runs `kRunnerBatchCycles` cycles while the budget lasts, and waits when the
 * budget is used up or the i860 is halted. The emulator's thread refills the
 * budget at each vertical blank, which holds the i860 to its own clock, and
 * wakes the loop with `BudgetArrived()`.
 *
 * Two things differ from Previous's thread. The loop waits on its core
 * (`Core::Wait()`) and never sleeps for a time, as the Pi's spare core has
 * no clock to wake it (`host/spare_core.h`). And `Pause(true)` returns only
 * once the loop has answered that it is parked, so whoever paused it, the F12
 * menu or a restart of the NeXT, reads a board that no longer changes.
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
/// the budget: `16`, as Previous's i860 thread does. A pause is answered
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
   * @param budget The cycles the i860 may still run, which the emulator's
   *        thread sets and the loop counts down, both through
   *        `std::atomic_ref`; it outlives the runner.
   */
  I860Runner(Board &board, Core &core, int &budget) : m_pBoard(&board), m_pCore(&core), m_pBudget(&budget) {}

  /**
   * @brief Starts the loop on the core. It begins parked if `Pause(true)` came before.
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
   * @brief Wakes the loop if it waits and the budget is above zero. The
   *        emulator's thread calls it every few hundred cycles of the 68040,
   *        so a refill of the budget reaches a waiting loop at the next call.
   */
  void BudgetArrived();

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
  int *m_pBudget;                            ///< The cycles the i860 may still run; never null.
  bool m_bStarted = false;                   ///< Whether the loop is started; the emulator's thread alone reads and writes it.
  std::atomic<State> m_State{State::Run};    ///< The pause, asked and answered.
  std::atomic<bool> m_bStop{false};          ///< Whether the loop is to return; `false` from `Start()` until `Stop()`.
  std::atomic<bool> m_bWaiting{false};       ///< Whether the loop waits for budget, which `BudgetArrived()` then wakes.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_RUNNER_HPP_
