/**
 * @file kept_sessions_file.hpp
 * @brief The admin's sessions kept across a restart, in a file in the card's root.
 *
 * The admin's task publishes its sessions whenever they change
 * (`PublishAdminSessions()`), through a `Seqlock`
 * (`core/concurrency/seqlock.hpp`), so the emulator's core, which restarts the
 * Pi, reads them without touching the sessions themselves. Just before a
 * restart the kernel performs, `prvsly_admin_keep_sessions()` (`host/admin.h`)
 * writes what was published to `PRVSLY_ADMIN_SESSIONS_FILE`, one line per
 * session with the seconds it has left
 * (`interface/admin-access/kept_sessions_text.hpp`). At the next start the
 * kernel reads the file once and removes it (`TakeKeptSessions()`), before it
 * decides whether the admin runs, so a power cut, a crash, or a start with the
 * admin off signs everybody out all the same.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_KEPT_SESSIONS_FILE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_KEPT_SESSIONS_FILE_HPP_

#include "interface/admin-access/sessions.hpp"

namespace prvsly {

/**
 * @brief Publishes the admin's sessions as they are now: the admin's task alone.
 * @param kept What `admin::Sessions::Kept()` gave, its ends on the clock of
 *        `Seconds(ClockNow())`.
 */
void PublishAdminSessions(const admin::KeptSessions &kept);

/**
 * @brief Reads the sessions the last restart kept and removes their file, once, as the kernel starts.
 *
 * The log hears how many sessions came back, and why none did where the file
 * could not be read whole or removed; never an identifier.
 *
 * @return The sessions, their ends on the clock of `Seconds(ClockNow())`; none
 *         where the card holds no file, where it could not be read whole, and
 *         where it could not be removed, so a file that stays never signs
 *         anybody in twice.
 */
[[nodiscard]] admin::KeptSessions TakeKeptSessions();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_KEPT_SESSIONS_FILE_HPP_
