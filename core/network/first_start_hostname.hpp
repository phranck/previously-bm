/**
 * @file first_start_hostname.hpp
 * @brief The hostname a card's first start takes: the one Raspberry Pi
 *        Imager wrote onto the card, where the settings name none.
 *
 * A card's first start is a start where the card holds no settings file yet
 * (`CardSettings::FileFound()` in
 * `boards/raspberry-pi/settings/card_settings.hpp`). With a hostname set in
 * its customization, Imager 2 writes it into the cloud-init file `user-data`
 * in the card's root, as a line that is not indented
 * (`CustomisationGenerator::generateCloudInitUserData()` in
 * `src/customization_generator.cpp` of rpi-imager). v2.0.0 to v2.0.11.1 write
 * the name plain,
 *
 *     hostname: next5
 *
 * and v2.0.12 and v2.1.0 in double quotes with YAML's escapes
 * (`core/text/yaml_line.hpp`):
 *
 *     hostname: "next5"
 *
 * The first such line counts, wherever it stands, and a `hostname:` under
 * another key does not. Its name is taken where it is a hostname
 * (`prvsly_hostname_valid()` in `core/settings/settings.h`), and a card whose
 * settings name a hostname already, in `cmdline.txt` among them, keeps that
 * one. Pure computation, so `core/network/first_start_hostname_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_FIRST_START_HOSTNAME_HPP_
#define PRVSLY_CORE_NETWORK_FIRST_START_HOSTNAME_HPP_

#include "core/settings/settings.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace prvsly {

/** @brief What the first start does about the hostname. */
enum class FirstStartHostnameChoice : std::uint8_t {
  kKeep,     ///< The settings name a hostname already, which stays; the default.
  kNone,     ///< `user-data` has no hostname line, so the Pi keeps `PRVSLY_SETTING_HOSTNAME_DEFAULT`.
  kInvalid,  ///< The line's value is no hostname, so it is not taken and the Pi keeps `PRVSLY_SETTING_HOSTNAME_DEFAULT`.
  kTake,     ///< The name in `FirstStartHostname::name` becomes the `hostname` setting.
};

/** @brief The first start's hostname: what is done, and the name to take. */
struct FirstStartHostname {
  FirstStartHostnameChoice choice = FirstStartHostnameChoice::kKeep;  ///< What is done; `kKeep` by default.
  /// The name to take with `kTake`, ending in a `0`; all `0`, an empty name,
  /// by default and with every other choice.
  std::array<char, PRVSLY_HOSTNAME_LENGTH_MAX + 1> name{};

  /**
   * @brief The name to take.
   * @return A view into this object, as `"next5"`; empty unless `choice` is
   *         `kTake`.
   */
  [[nodiscard]] std::string_view Name() const { return name.data(); }
};

/**
 * @brief Chooses the first start's hostname.
 * @param user_data The text of the Imager's `user-data`, any; empty without
 *        the file.
 * @param has_hostname Whether the settings name a hostname already, in
 *        `cmdline.txt` or the settings file.
 * @return `kKeep` with @p has_hostname; else `kNone` for a text without a
 *         hostname line, `kInvalid` for a line whose value is no hostname,
 *         longer than `PRVSLY_HOSTNAME_LENGTH_MAX` or not written as YAML
 *         writes a value, and `kTake` with the name for any other.
 */
[[nodiscard]] FirstStartHostname ChooseFirstStartHostname(std::string_view user_data, bool has_hostname);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_FIRST_START_HOSTNAME_HPP_
