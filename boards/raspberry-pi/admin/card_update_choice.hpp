/**
 * @file card_update_choice.hpp
 * @brief Whether the Pi looks for new releases on its own, kept in a file in the card's root.
 *
 * The file is `PRVSLY_UPDATE_CHOICE_FILE` and is replaced whole
 * (`boards/raspberry-pi/storage/replaced_file.hpp`), so a power cut leaves the
 * old choice or the new one. No file, and a file that cannot be read, read as
 * looking (`admin::AutomaticIn()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_UPDATE_CHOICE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_UPDATE_CHOICE_HPP_

#include "core/settings/settings.h"
#include "interface/admin-update/update_choice.hpp"

#include <string_view>

namespace prvsly {

/// The choice's path on the card: `"/previously-updates.json"`, `PRVSLY_UPDATE_CHOICE_FILE` in the card's root.
inline constexpr std::string_view kCardUpdateChoicePath = "/" PRVSLY_UPDATE_CHOICE_FILE;

/** @brief The choice to look for releases, in its file on the card. */
class CardUpdateChoice final : public admin::UpdateChoice {
public:
  /**
   * @brief Reads the file.
   * @return `false` where it keeps not looking; `true` otherwise, without a file or where it cannot be read included.
   */
  [[nodiscard]] bool Automatic() override;

  /**
   * @brief Replaces the file with a choice.
   * @param automatic The choice.
   * @return `true` once the file holds it; `false` if the card refused a step, and then the old file is unchanged.
   */
  [[nodiscard]] bool Keep(bool automatic) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_UPDATE_CHOICE_HPP_
