/**
 * @file admin.h
 * @brief The HTTP admin's start counter, as the Control Board's Administration
 *        panel reads and resets it, the new admin password the panel hands to
 *        the running admin, and the admin's sessions a restart keeps.
 *
 * The counter is `PRVSLY_ADMIN_STARTS_FILE` in the card's root, `starts=N`
 * (`interface/admin-frame/start_guard.hpp`). The Administration panel shows
 * the web UI switched off while the count keeps the admin off
 * (`admin::HeldOffByStarts()`), and switching the web UI on resets the count
 * (`AdminStartsToReset()` in `interface/f12/menu_settings.hpp`). The emulator
 * resets it as well before every restart and switching off of the Pi
 * (`Power()` in `emulator/previous/machine/requests.cpp`). The Pi
 * answers both with the admin's own reading of the file and its one reset,
 * `admin::ResetAdminStarts()` (`boards/raspberry-pi/admin/starts_file.hpp`),
 * which replaces the file whole, so a power cut leaves the old count or the
 * new one. It waits for the card and for the turn at the files the admin and
 * the emulator both write (`core/storage/shared_files.hpp`), on either core,
 * so its caller holds no such turn. The desktop
 * simulator's admin keeps no count (`boards/desktop/admin/` neither reads nor
 * writes one), so there the count is always `admin::kStartsAfterProof` and a
 * reset is kept nowhere.
 *
 * A new password is copied into one bounded buffer that the admin's own task
 * takes and changes the password from, in its own context, so the emulator
 * never touches the admin's password or its sessions
 * (`interface/admin-access/password_request.hpp`). The buffer is overwritten
 * once the change is done. The desktop simulator runs no admin, so there every
 * request is unavailable.
 *
 * Before a restart it performs, the emulator keeps the admin's sessions on the
 * card (`prvsly_admin_keep_sessions()`), as the admin's task last published
 * them, so the browsers signed in before the restart are signed in after it.
 * The desktop simulator runs no admin, so there nothing is kept.
 *
 * This header is C, as the rest of `host/` is.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_ADMIN_H_
#define PRVSLY_HOST_ADMIN_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The count of the admin's starts without proof.
 * @return `0` if the card has no counter file, as before the admin's first
 *         start; the count the file holds; `admin::kStartsLimit` for a file
 *         that is damaged or cannot be opened, as the admin reads it.
 */
unsigned prvsly_admin_starts(void);

/**
 * @brief Resets the count of the admin's starts without proof to
 *        `admin::kStartsAfterProof`, `0`, which lets the admin start again at
 *        the next start of Previously (`admin::ResetAdminStarts()`).
 * @return `1` once the file holds `starts=0`, and always in the desktop
 *         simulator; `0` if the card refused a step, and then the old file is
 *         unchanged. In a Pi's test build, the one call after
 *         `KeepAdminStartsAtNextReset()` (`boards/raspberry-pi/admin/starts_file.hpp`)
 *         writes nothing and returns `1`.
 */
int prvsly_admin_reset_starts(void);

/**
 * @brief Keeps the admin's sessions on the card for the next start, just
 *        before the kernel restarts the Pi (`Power()` in
 *        `emulator/previous/machine/requests.cpp`); a switching off keeps none.
 *
 * The admin's task publishes its sessions whenever they change, so this
 * reads what it published and never touches the sessions themselves. The
 * file is `PRVSLY_ADMIN_SESSIONS_FILE` in the card's root, one line per
 * session with the whole seconds it has left
 * (`interface/admin-access/kept_sessions_text.hpp`), and the next start reads
 * it once and removes it (`TakeKeptSessions()` in
 * `boards/raspberry-pi/admin/kept_sessions_file.hpp`). Like the reset above it
 * waits for the card and for the turn at the shared files, so its caller
 * holds no such turn.
 *
 * @return How many sessions the card holds now, `0` where none is signed in,
 *         the admin never ran, and always in the desktop simulator, and then
 *         nothing is written; `-1` if the card refused, and then the next
 *         start signs everybody out.
 */
int prvsly_admin_keep_sessions(void);

/** @brief How the Control Board's request for a new admin password stands. */
enum prvsly_admin_password_status {
  PRVSLY_ADMIN_PASSWORD_IDLE = 0,    /**< No request waits or runs, as before the first. */
  PRVSLY_ADMIN_PASSWORD_BUSY,        /**< A request is copied, waits for the admin or runs. */
  PRVSLY_ADMIN_PASSWORD_CHANGED,     /**< The admin changed the password; told once, then idle. */
  PRVSLY_ADMIN_PASSWORD_FAILED,      /**< The admin could not change it, and the old one stands; told once, then idle. */
  PRVSLY_ADMIN_PASSWORD_UNAVAILABLE  /**< No admin runs that takes a request: off, not listening, or the desktop simulator. */
};

/**
 * @brief Hands a new admin password to the running admin.
 *
 * The bytes are copied, so the caller may overwrite its own at once. The
 * admin's task overwrites the copy once it has changed the password or failed
 * to.
 *
 * @param text The password's UTF-8 bytes; `NULL` is refused.
 * @param length How many bytes @p text holds, at most
 *        `admin::kPasswordBytesMax`.
 * @return `1` once the request waits for the admin; `0` for `NULL`, for more
 *         bytes than that, while another request waits or runs or its result
 *         is not told yet (`prvsly_admin_password_poll()`), and without a
 *         running admin, and always in the desktop simulator.
 */
int prvsly_admin_password_set(const char *text, unsigned length);

/**
 * @brief How the last request stands; a finished one is told once.
 * @return `PRVSLY_ADMIN_PASSWORD_BUSY` while it waits or runs,
 *         `PRVSLY_ADMIN_PASSWORD_CHANGED` or `PRVSLY_ADMIN_PASSWORD_FAILED`
 *         once it is done, and `PRVSLY_ADMIN_PASSWORD_IDLE` after that;
 *         `PRVSLY_ADMIN_PASSWORD_UNAVAILABLE` without a running admin, and
 *         always in the desktop simulator.
 */
enum prvsly_admin_password_status prvsly_admin_password_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_ADMIN_H_ */
