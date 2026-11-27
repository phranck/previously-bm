/**
 * @file card_core_call.hpp
 * @brief Runs a call into FatFs on the card's core, so that core 0 never
 *        waits in FatFs's volume lock while core 1 holds the card.
 *
 * FatFs's lock spins until it is free (Circle's `addon/fatfs/ffsystem.cpp`,
 * `ff_mutex_take()`), and core 1 holds it for as long as it reads or writes
 * a disk image. On core 0 that would stop USB, the network and the Pi 5's
 * power button with it. So a call core 0 makes once the cores run goes to
 * core 3 (`kCardCore` in `pi_cores.hpp`), and core 0's task yields to
 * Circle's scheduler until it has returned (`Kernel::RunCardCall()` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`). Every other call runs where
 * it is made. `boards/raspberry-pi/storage/card.cpp` makes every FatFs call
 * through it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CARD_CORE_CALL_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CARD_CORE_CALL_HPP_

#include "core/concurrency/core_call.hpp"
#include "core/concurrency/core_task.hpp"

namespace prvsly {

/**
 * @brief Runs one card call and returns once it has run: on core 3 for core 0 once the cores run, and where it is
 *        made otherwise.
 * @param function The call, not null.
 * @param context What it gets, valid until this returns.
 */
void RunOnCardCore(CoreTask::Function function, void *context);

/**
 * @brief Calls a callable with a result as `RunOnCardCore()` runs a call.
 * @tparam Result The callable's result, such as FatFs's `FRESULT`.
 * @param function The callable, run once.
 * @return What it returned.
 */
template <typename Result, typename Function>
Result EvaluateOnCardCore(Function function) {
  return EvaluateThrough<Result>(RunOnCardCore, function);
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CARD_CORE_CALL_HPP_
