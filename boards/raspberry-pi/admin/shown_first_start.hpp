/**
 * @file shown_first_start.hpp
 * @brief The first start as the Pi shows it: the admin's task puts how far it
 *        is here, and the emulator's front end reads it and asks for another
 *        try.
 *
 * The admin follows the fetch (`admin::FirstStart` in `PiAdmin::Step()`) on
 * core 0, and the front end shows it on core 1 before the NeXT starts. Each
 * value lives in an atomic word of its own. The reason is written before the
 * phase, which is written last with release order, so a reader that reads the
 * phase first with acquire order finds the reason that belongs to it. The two
 * counts of bytes may be one step apart, which a line of progress shows no
 * differently.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_FIRST_START_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_FIRST_START_HPP_

#include "interface/admin-disks/first_start.hpp"

namespace prvsly {

/**
 * @brief Puts how far the first start is.
 * @param system The system it fetches, from `kKnownSystems`; `nullptr` for a card that names none.
 * @param state The state as `admin::FirstStart::State()` gives it; its reason views text of static storage, as a record's reasons all are.
 */
void PublishFirstStart(const admin::KnownSystem *system, const admin::FirstStartState &state);

/**
 * @brief The system the first start fetches.
 * @return It, from `kKnownSystems`; `nullptr` before the admin put one, without an admin, and for a card that names none.
 */
[[nodiscard]] const admin::KnownSystem *PublishedFirstStartSystem();

/**
 * @brief How far the first start is.
 * @return The state the admin put last; `FirstStartPhase::kNone` before it put one, and without an admin.
 */
[[nodiscard]] admin::FirstStartState PublishedFirstStart();

/** @brief Asks the admin to try a failed fetch again. */
void AskFirstStartRetry();

/**
 * @brief Takes the request to try again.
 * @return `true` once for each `AskFirstStartRetry()` since the last take; `false` otherwise.
 */
[[nodiscard]] bool TakeFirstStartRetry();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_FIRST_START_HPP_
