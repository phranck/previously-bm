/**
 * @file starts_file.hpp
 * @brief The admin's start counter, in a file in the card's root.
 *
 * The file is `PRVSLY_ADMIN_STARTS_FILE` and holds `starts=N` (see
 * `interface/admin-frame/start_guard.hpp` for what the count decides). It is
 * replaced whole (`boards/raspberry-pi/storage/replaced_file.hpp`).
 * `admin::ResetAdminStarts()` over `CardStartsFile` is what writes `starts=0`,
 * which sets the admin free again, as switching the web UI on in the F12
 * menu's Administration panel does, and as the emulator does before every
 * restart and switching off of the Pi. The menu reads it through
 * `prvsly_admin_starts()`, and both reset it through
 * `prvsly_admin_reset_starts()` (`host/admin.h`), which `starts_file.cpp`
 * answers with `ReadAdminStarts()` and that reset. `WriteAdminStarts()` writes
 * the count a start raises, and `admin::StartProof` over `CardStartsFile` the
 * counts of the admin's spans. A test build can have the next reset leave the
 * count as it is (`KeepAdminStartsAtNextReset()`), so a check reaches
 * `admin::kStartsLimit` through restarts it asks for.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_STARTS_FILE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_STARTS_FILE_HPP_

#include "interface/admin-frame/start_guard.hpp"
#include "prvsly_test_api.h"

#include <string_view>

namespace prvsly {

/** @brief The counter file on the card, as `admin::WriteStarts()` writes it. */
class CardStartsFile final : public admin::StartsFile {
public:
  /**
   * @brief Replaces the file whole (`card::WriteReplaced()`).
   * @param text The new text.
   * @return `true` once the file holds it; `false` if the card refused a step, and then the old file is unchanged.
   */
  [[nodiscard]] bool Replace(std::string_view text) override;
};

/**
 * @brief The count of starts without proof.
 * @return `0` if the card says there is no file, as before the admin's first start; the count the file holds; `kStartsLimit` for a file that is damaged or cannot be opened, so the admin stays off (`StartsRead()`).
 */
[[nodiscard]] unsigned ReadAdminStarts();

/**
 * @brief Writes the count of starts without proof, as a start raises it; `admin::ResetAdminStarts()` writes the count of none.
 * @param starts The count, any.
 * @return `true` once the file holds it; `false` if the card refused a step, and then the old file is unchanged.
 */
[[nodiscard]] bool WriteAdminStarts(unsigned starts);

#if PRVSLY_TEST_API
/**
 * @brief Has the next `prvsly_admin_reset_starts()` leave the count as it is and write nothing, once; a test build's alone.
 *
 * The test route `POST /api/test/restart-keeping-starts`
 * (`interface/admin-test/test_routes.hpp`) calls it before it restarts the Pi,
 * so the restart counts as a start the admin did not survive, as a pull of the
 * power plug does. The reset it skips is the one `Power()` in
 * `emulator/previous/machine/requests.cpp` makes before the restart. Where no
 * reset follows, the next one is skipped all the same, whichever asks for it:
 * a later restart or switching off, or the Control Board as it turns the web UI on.
 *
 * @return The count the card holds now (`ReadAdminStarts()`), which the next boot reads.
 */
[[nodiscard]] unsigned KeepAdminStartsAtNextReset();
#endif

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_STARTS_FILE_HPP_
