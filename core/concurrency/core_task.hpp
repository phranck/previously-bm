/**
 * @file core_task.hpp
 * @brief One function a core is given to run until it returns: given by one
 *        core, run by another, which the first can wait for.
 *
 * The Pi's spare core runs the NeXTdimension's i860 this way
 * (`host/spare_core.h`): core 1 gives the function, core 2 runs it between
 * its waits, and core 1 waits for it to return before it frees what the
 * function used. Core 1's calls to core 0 and core 0's card calls to core 3
 * go the same way (`HandOver()`). A core is given one function at a time, so
 * a second one is refused until the first has returned. Waking the core that
 * runs is the caller's, as `core/` knows no hardware.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_CORE_TASK_HPP_
#define PRVSLY_CORE_CONCURRENCY_CORE_TASK_HPP_

#include <atomic>
#include <cstdint>

namespace prvsly {

/** @brief The function one core gives another to run, and whether it still runs. */
class CoreTask {
public:
  /** @brief A function a core runs: it gets the pointer it was given with. */
  using Function = void (*)(void *context);

  /**
   * @brief Gives the function; the giving core, one at a time.
   * @param run The function, not null.
   * @param context What it gets, any pointer, valid until `Busy()` is `false` again.
   * @return `true` once the running core will run it; `false` while a
   *         function is given or still runs, and then nothing changed.
   */
  [[nodiscard]] bool Give(Function run, void *context) {
    State expected = State::None;
    if (!m_State.compare_exchange_strong(expected, State::Giving, std::memory_order_acquire)) {
      return false;
    }
    m_pRun = run;
    m_pContext = context;
    // The release makes the two stores above visible to the core that reads `Given`.
    m_State.store(State::Given, std::memory_order_release);
    return true;
  }

  /**
   * @brief Runs the function if one is given; the running core, the only one that calls this.
   * @return `true` once a function has run and returned; `false` if none was given.
   */
  bool RunIfGiven() {
    if (m_State.load(std::memory_order_acquire) != State::Given) {
      return false;
    }
    m_pRun(m_pContext);
    m_State.store(State::None, std::memory_order_release);
    return true;
  }

  /**
   * @brief Whether a function is given or still runs; any core.
   * @return `true` from `Give()` until the function has returned; `false` at the start.
   */
  [[nodiscard]] bool Busy() const { return m_State.load(std::memory_order_acquire) != State::None; }


  /**
   * @brief Gives the function, wakes the running core, and waits until it has returned; the giving core.
   *
   * `Kernel::RunCore0()` hands core 1's calls to core 0 this way, and `Kernel::RunCardCall()` core 0's card calls to
   * core 3, in `boards/raspberry-pi/kernel/pi_kernel.cpp`.
   *
   * @param run The function, not null.
   * @param context What it gets, any pointer, valid until this returns.
   * @param wake Called once, right after the function is given, to wake the core that runs it.
   * @param pass Called while another function still holds the task and while this one runs: the giving core's wait,
   *        such as an event or a turn of the scheduler. It may run the task itself, as a test does.
   */
  template <typename Wake, typename Pass>
  void HandOver(Function run, void *context, Wake wake, Pass pass) {
    while (!Give(run, context)) {
      pass();
    }
    wake();
    while (Busy()) {
      pass();
    }
  }

private:
  /** @brief Where the one function is. */
  enum class State : std::uint8_t {
    None,    ///< No function is given and none runs; the default.
    Giving,  ///< `Give()` is writing the function, which the running core does not read yet.
    Given,   ///< The function is written, and the running core runs it or will.
  };

  std::atomic<State> m_State{State::None};  ///< Where the function is; `State::None` at the start.
  Function m_pRun = nullptr;                ///< The function; null until the first `Give()`.
  void *m_pContext = nullptr;               ///< What the function gets; null until the first `Give()`.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_CORE_TASK_HPP_
