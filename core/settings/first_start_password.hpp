/**
 * @file first_start_password.hpp
 * @brief The admin password a card's first start takes: the password line
 *        Raspberry Pi Imager wrote onto the card, where the card has no
 *        password file.
 *
 * A card's first start is a start where the card holds no settings file yet
 * (`CardSettings::FileFound()` in
 * `boards/raspberry-pi/settings/card_settings.hpp`). With a user and a
 * password set in its customization, the Imager writes the password's hash,
 * never the password, into the cloud-init file `user-data` in the card's
 * root, as the `passwd` of the user cloud-init makes
 * (`CustomisationGenerator::generateCloudInitUserData()` in
 * `src/customization_generator.cpp` of rpi-imager, `OptionsPopup.qml` before
 * version 2). v2.0.9 to v2.1.0 write
 *
 *     user:
 *       name: next
 *       passwd: "$y$jB5$..."
 *
 * v2.0.2 to v2.0.8 write the user as the entry of a list,
 *
 *     users:
 *     - name: next
 *       passwd: "$y$jB5$..."
 *
 * and every version before those the same with the line plain, without the
 * double quotes. The first `passwd` line below `user:` or `users:` counts,
 * and one below another key does not. Its value is the line the admin keeps
 * in the password file where it is one the admin checks
 * (`admin::KindOfImagerLine()` in `interface/admin-access/stored_hash.hpp`),
 * which the caller asks. A card that has a password file keeps it. Pure
 * computation, so `core/settings/first_start_password_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_FIRST_START_PASSWORD_HPP_
#define PRVSLY_CORE_SETTINGS_FIRST_START_PASSWORD_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly {

/// The most bytes a password line of `user-data` has that is read: `256`, as
/// many as the admin reads of its password file (`admin::kPasswordLineBytesMax`
/// in `interface/admin-access/stored_hash.hpp`). A longer one is not taken.
inline constexpr std::size_t kFirstStartPasswordBytesMax = 256;

/** @brief What the first start does about the admin password. */
enum class FirstStartPasswordChoice : std::uint8_t {
  kKeep,        ///< The card has a password file already, which stays; the default.
  kNone,        ///< `user-data` has no password line, so the admin starts without a password and shows its claim code.
  kUnreadable,  ///< The line's value is longer than `kFirstStartPasswordBytesMax` or not written as YAML writes a value, so it is not taken and the admin shows its claim code.
  kTake,        ///< The line in `FirstStartPassword::Line()` is the one the Imager wrote, which the admin keeps where it checks such a line.
};

/** @brief The first start's admin password: what is done, and the line to take. */
struct FirstStartPassword {
  FirstStartPasswordChoice choice = FirstStartPasswordChoice::kKeep;  ///< What is done; `kKeep` by default.
  /// The line to take with `kTake`, `length` bytes of it; all `0` by default
  /// and with every other choice.
  std::array<char, kFirstStartPasswordBytesMax> line{};
  std::size_t length = 0;  ///< The bytes of `line` that are the line, from `0`, the default, to `kFirstStartPasswordBytesMax`.

  /**
   * @brief The line to take.
   * @return A view into this object, as `"$y$jB5$..."`, any bytes the file
   *         held; empty unless `choice` is `kTake`, and for an empty value.
   */
  [[nodiscard]] std::string_view Line() const { return {line.data(), length}; }
};

/**
 * @brief Chooses the first start's admin password.
 * @param user_data The text of the Imager's `user-data`, any; empty without
 *        the file.
 * @param has_password_file Whether the card has a password file already.
 * @return `kKeep` with @p has_password_file; else `kNone` for a text without
 *         a password line below `user:` or `users:`, `kUnreadable` for a line
 *         whose value is longer than `kFirstStartPasswordBytesMax` or not
 *         written as YAML writes a value, and `kTake` with the value for any
 *         other, whatever it holds.
 */
[[nodiscard]] FirstStartPassword ChooseFirstStartPassword(std::string_view user_data, bool has_password_file);

}  // namespace prvsly

#endif  // PRVSLY_CORE_SETTINGS_FIRST_START_PASSWORD_HPP_
