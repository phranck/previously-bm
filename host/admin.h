/**
 * @file admin.h
 * @brief The HTTP admin's start counter and the F12 menu's password requests.
 *
 * The counter is `PRVSLY_ADMIN_STARTS_FILE` in the card's root, `starts=N`
 * (`interface/admin-frame/start_guard.hpp`). The Network panel shows the web
 * UI switched off while the count keeps the admin off
 * (`admin::HeldOffByStarts()`), and switching the web UI on resets the count
 * (`AdminStartsToReset()` in `interface/f12/menu_settings.hpp`). The Pi
 * answers both with the admin's own reading of the file and its one reset,
 * `admin::ResetAdminStarts()` (`boards/raspberry-pi/admin/starts_file.hpp`),
 * which replaces the file whole, so a power cut leaves the old count or the
 * new one. It waits for nothing but the card, on either core. The desktop
 * simulator's admin keeps no count (`boards/desktop/admin/` neither reads nor
 * writes one), so there the count is always `admin::kStartsAfterProof` and a
 * reset is kept nowhere.
 *
 * Password requests are copied into a bounded queue and run in the admin task's
 * own context, so the emulator never shares the password or session objects with
 * it. The queue overwrites its plaintext after use. The desktop simulator runs
 * no admin and reports password requests as unavailable.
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
 *         unchanged.
 */
int prvsly_admin_reset_starts(void);

/** @brief What the F12 menu learns about its admin password request. */
enum prvsly_admin_password_status {
  PRVSLY_ADMIN_PASSWORD_IDLE = 0,  /**< No request is pending or running. */
  PRVSLY_ADMIN_PASSWORD_BUSY,      /**< A request is being copied, waiting or running. */
  PRVSLY_ADMIN_PASSWORD_CHANGED,   /**< The password changed; this result is consumed once. */
  PRVSLY_ADMIN_PASSWORD_FAILED,    /**< The admin could not change the password; this result is consumed once. */
  PRVSLY_ADMIN_PASSWORD_UNAVAILABLE /**< No running admin accepts a request. */
};

/**
 * @brief Queues a new admin password for the running admin task.
 *
 * The caller's text is copied into a bounded handoff buffer and is not retained
 * by the caller. The admin task overwrites that buffer after processing it.
 *
 * @param text The UTF-8 password bytes, at most `admin::kPasswordBytesMax`.
 * @param length How many bytes @p text holds.
 * @return `1` once queued; `0` for a null pointer, oversized input, another
 *         request still running, or no running admin.
 */
int prvsly_admin_password_set(const char *text, unsigned length);

/**
 * @brief Reads the state of the F12 password request and consumes a completed result.
 * @return `PRVSLY_ADMIN_PASSWORD_BUSY` while it runs, `PRVSLY_ADMIN_PASSWORD_CHANGED`
 *         or `PRVSLY_ADMIN_PASSWORD_FAILED` once, `PRVSLY_ADMIN_PASSWORD_IDLE`
 *         otherwise, or `PRVSLY_ADMIN_PASSWORD_UNAVAILABLE` without a running admin.
 */
enum prvsly_admin_password_status prvsly_admin_password_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_ADMIN_H_ */
