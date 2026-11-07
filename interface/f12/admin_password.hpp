/**
 * @file admin_password.hpp
 * @brief The two admin password entries of the F12 Network panel.
 *
 * Validation shares the admin's own password rules. No text is written to
 * settings or logs here.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_ADMIN_PASSWORD_HPP_
#define PRVSLY_INTERFACE_F12_ADMIN_PASSWORD_HPP_

#include <cstdint>
#include <string_view>

namespace prvsly::f12 {

/** @brief Why two admin password entries cannot be used. */
enum class AdminPasswordProblem : std::uint8_t {
  kNone,         ///< Both entries match and are an acceptable password.
  kMismatch,     ///< The entries differ.
  kUnacceptable, ///< The password is malformed UTF-8 or outside 8 to 128 code points.
};

/**
 * @brief Validates the two entries without keeping or transmitting them.
 * @param typed The new password.
 * @param repeated The same password repeated.
 * @return `kNone` if both match and satisfy `admin::Acceptable()`, `kMismatch`
 *         if they differ, otherwise `kUnacceptable`.
 */
[[nodiscard]] AdminPasswordProblem ValidateAdminPassword(std::string_view typed, std::string_view repeated);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_ADMIN_PASSWORD_HPP_
