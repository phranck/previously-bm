/**
 * @file admin_password.hpp
 * @brief What the Control Board's Administration panel makes of its two admin
 *        password entries before it hands a new password to the admin.
 *
 * The rule is the admin's own (`admin::Acceptable()` in
 * `interface/admin-access/password.hpp`), so the menu refuses exactly what the
 * admin would. Nothing here keeps, writes or logs either entry.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_ADMIN_PASSWORD_HPP_
#define PRVSLY_INTERFACE_F12_ADMIN_PASSWORD_HPP_

#include <cstdint>
#include <string_view>

namespace prvsly::f12 {

/// What the note under New Password says while the admin changes the
/// password: `"Setting password..."`. The six notes are the approved words of
/// #174, which the menu's turn shows (`interface/f12/front/menu_front.cpp`).
inline constexpr std::string_view kAdminPasswordWorking = "Setting password...";
/// What it says once the admin has changed it: `"Password changed."`.
inline constexpr std::string_view kAdminPasswordChanged = "Password changed.";
/// What it says where the two entries differ (`AdminPasswordProblem::kMismatch`):
/// `"Passwords do not match."`.
inline constexpr std::string_view kAdminPasswordMismatch = "Passwords do not match.";
/// What it says where the admin would refuse the password
/// (`AdminPasswordProblem::kUnacceptable`): `"Use 8 to 128 characters."`, its
/// numbers `admin::kPasswordShortest` and `admin::kPasswordLongest` code points
/// of valid UTF-8, which `admin_password_test.cpp` holds them to.
inline constexpr std::string_view kAdminPasswordUnacceptable = "Use 8 to 128 characters.";
/// What it says where no admin runs that takes the request, and the old
/// password stays: `"Admin is not available."`.
inline constexpr std::string_view kAdminPasswordUnavailable = "Admin is not available.";
/// What it says where the admin could not keep the new password, as when the
/// salt could not be drawn or the card took no hash, and the old one stays:
/// `"Password could not be set."`.
inline constexpr std::string_view kAdminPasswordFailed = "Password could not be set.";

/** @brief Why the two entries do not give a password the admin takes. */
enum class AdminPasswordProblem : std::uint8_t {
  kNone,          ///< Both entries are equal and the admin accepts them.
  kMismatch,      ///< The entries differ.
  kUnacceptable,  ///< They are equal, but not valid UTF-8 of `admin::kPasswordShortest` to `admin::kPasswordLongest` code points.
};

/**
 * @brief Checks the two entries.
 * @param typed What New Password holds.
 * @param repeated What Repeat Password holds.
 * @return `kMismatch` where they differ, whatever either holds;
 *         `kUnacceptable` where they are equal and the admin refuses them;
 *         `kNone` where they are equal and it accepts them.
 */
[[nodiscard]] AdminPasswordProblem ValidateAdminPassword(std::string_view typed, std::string_view repeated);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_ADMIN_PASSWORD_HPP_
