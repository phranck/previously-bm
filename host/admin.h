/**
 * @file admin.h
 * @brief The HTTP admin's start counter, as the F12 menu's Administration
 *        panel reads and resets it.
 *
 * The counter is `PRVSLY_ADMIN_STARTS_FILE` in the card's root, `starts=N`
 * (`interface/admin-frame/start_guard.hpp`). The Administration panel shows
 * the web UI switched off while the count keeps the admin off
 * (`admin::HeldOffByStarts()`), and switching the web UI on resets the count
 * (`AdminStartsToReset()` in `interface/f12/menu_settings.hpp`). The Pi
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

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_ADMIN_H_ */
