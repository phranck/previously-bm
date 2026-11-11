/**
 * @file core_event.hpp
 * @brief The event that wakes the Pi's cores from their wait for one.
 *
 * A core with nothing to do waits with `wfe`. A core that gives another
 * something to do first makes it visible with a data barrier and then sends
 * the event (`sev`), so a core that looked just before either wakes at once
 * or finds it: the event stays set for a core that was not waiting yet (Arm,
 * "Wait For Event and Send Event"). The event reaches every core, so a core
 * tests what it waits for again each time its wait ends.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CORE_EVENT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CORE_EVENT_HPP_

#include <circle/synchronize.h>

namespace prvsly {

/**
 * @brief Wakes the cores that wait for an event, after what they wait for was
 *        written; any core.
 */
inline void WakeWaitingCores() {
  DataSyncBarrier();
  SendEvent();
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CORE_EVENT_HPP_
