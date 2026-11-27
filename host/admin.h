/**
 * @file admin.h
 * @brief The HTTP admin's start counter, as the F12 menu's Administration
 *        panel reads and resets it, and the new admin password the panel
 *        hands to the running admin.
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

/** @brief How the F12 menu's request for a new admin password stands. */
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
