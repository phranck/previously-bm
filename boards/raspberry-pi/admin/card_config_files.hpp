/**
 * @file card_config_files.hpp
 * @brief The card's files as `config.txt`'s switches ask them (`admin::ConfigFiles`): read whole, and written over in place.
 *
 * `admin::PrefixSwitch` turns the prefix line through it for a kernel install
 * (`CardKernelFiles` in `card_kernel_store.hpp`), and `admin::ArmBoostSwitch`
 * the boost line for the Control Board (`arm_boost_host.cpp`). `card::` is safe on
 * either core, so both may use it from where they run.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_CONFIG_FILES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_CONFIG_FILES_HPP_

#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief The card's files, read whole and written over in place (`card::File`). */
class CardConfigFiles : public admin::ConfigFiles {
public:
  /**
   * @brief Reads a file whole (`card::File`).
   * @param path Its path on the card.
   * @param room Where its bytes go.
   * @return A view of them in @p room; `std::nullopt` if it cannot be opened or read, or holds more than @p room.
   */
  [[nodiscard]] std::optional<std::string_view> ReadWhole(std::string_view path, std::span<char> room) override;

  /**
   * @brief Writes bytes over a file where it stands: opened to write without emptying it, so it keeps its length and every other byte.
   * @param path Its path.
   * @param edit Where and what.
   * @return `true` once written and closed; `false` if the card refused a step.
   */
  [[nodiscard]] bool WriteAt(std::string_view path, const admin::ConfigEdit &edit) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_CONFIG_FILES_HPP_
