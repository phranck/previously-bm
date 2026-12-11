/**
 * @file password_change.hpp
 * @brief The password change shared by the HTTP admin and the Control Board.
 *
 * A change draws a fresh salt, writes the scrypt hash through the existing
 * `Password`, and invalidates existing sessions only after the write succeeds.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_CHANGE_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_CHANGE_HPP_

#include "interface/admin-access/password.hpp"
#include "interface/admin-access/sessions.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/** @brief Why a password could not be changed. */
enum class PasswordChangeFailure : std::uint8_t {
  kNone,    ///< No failure; the password was changed.
  kInvalid, ///< The candidate is not an acceptable password.
  kRandom,  ///< The source of randomness failed.
  kWrite,   ///< The new hash could not be written.
};

/**
 * @brief Replaces a password and invalidates existing sessions only on success.
 * @tparam RandomSource A type whose `FillRandom(std::span<std::uint8_t>)` returns `bool`.
 * @param password The password and its card storage.
 * @param sessions The sessions to invalidate after a successful write.
 * @param random The source of the fresh salt.
 * @param typed The candidate password.
 * @param failure Where the failure reason goes; `nullptr`, the default, ignores it.
 * @return `true` after the new hash was stored and all sessions were invalidated;
 *         `false` for invalid input, a random-source failure or a write failure,
 *         and then the old hash and every session remain unchanged.
 */
template <typename RandomSource>
[[nodiscard]] bool ChangePassword(Password &password, Sessions &sessions, RandomSource &random, std::string_view typed,
                                  PasswordChangeFailure *failure = nullptr) {
  if (failure != nullptr) {
    *failure = PasswordChangeFailure::kNone;
  }
  if (!Acceptable(typed)) {
    if (failure != nullptr) {
      *failure = PasswordChangeFailure::kInvalid;
    }
    return false;
  }
  std::array<std::uint8_t, kSaltBytes> salt{};
  if (!random.FillRandom(salt)) {
    if (failure != nullptr) {
      *failure = PasswordChangeFailure::kRandom;
    }
    return false;
  }
  if (!password.Set(typed, salt)) {
    if (failure != nullptr) {
      *failure = PasswordChangeFailure::kWrite;
    }
    return false;
  }
  sessions.ForgetThemAll();
  return true;
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_CHANGE_HPP_
