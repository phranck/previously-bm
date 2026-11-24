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
 * counts of the admin's spans.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_STARTS_FILE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_STARTS_FILE_HPP_

#include "interface/admin-frame/start_guard.hpp"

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

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_STARTS_FILE_HPP_
