/**
 * @file claim_code.hpp
 * @brief The code a machine without a password is claimed with: drawn at every start, shown on the machine's own screen, spent by the claim.
 *
 * Whoever reaches an unclaimed admin over the network could otherwise set
 * its password first. The code is what proves that the claim comes from
 * somebody who sees the machine's screen: the admin draws it from the
 * machine's randomness as it starts, the machine shows it (the admin's
 * notification over the NeXT's picture, `ShowAdmin()` in
 * `emulator/previous/machine/front_end.cpp`), and `POST /api/password` takes
 * it beside the password (`AccessRoutes::ChoosePassword()`). It holds until
 * the claim or the next start. A wrong code counts as a wrong password
 * (`Attempts`). Pure, so `claim_code_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_CLAIM_CODE_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_CLAIM_CODE_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The digits of a code: `8`, a hundred million codes, which `kWrongAttempts` guesses in `kWrongWindowSeconds` per source do not work through.
inline constexpr std::size_t kClaimCodeDigits = 8;

/// The random bytes a code is drawn from: `32`. A byte gives a digit unless it is `250` or more, so `32` bytes give `8` digits but for a chance far below one in a trillion.
inline constexpr std::size_t kClaimCodeRandomBytes = 32;

/** @brief The claim code of this start. */
class ClaimCode {
public:
  /**
   * @brief Draws the code from random bytes.
   * @param random Bytes from the machine's randomness. Each below `250` gives its value modulo `10`, so every digit is as likely as the others; the others are left out.
   * @return `true` once a code of `kClaimCodeDigits` digits is drawn; `false` if the bytes give too few, and then there is no code.
   */
  [[nodiscard]] bool Draw(std::span<const std::uint8_t, kClaimCodeRandomBytes> random);

  /**
   * @brief The code, to be shown on the machine's screen.
   * @return Its `kClaimCodeDigits` digits; `std::nullopt` before a code is drawn, after a draw that failed, and once it is spent.
   */
  [[nodiscard]] std::optional<std::string_view> Text() const;

  /**
   * @brief Whether a claim brought the code.
   * @param offered What the claim carried; also empty.
   * @return `true` only while there is a code and @p offered is it; the digits are compared in time that does not tell where they differ.
   */
  [[nodiscard]] bool Matches(std::string_view offered) const;

  /** @brief Spends the code, which the claim does; nothing matches until the next start draws one. */
  void Spend();

private:
  std::array<char, kClaimCodeDigits> m_Digits{};  ///< The digits; all `0` bytes by default.
  bool m_bActive = false;                         ///< Whether there is a code; `false` until `Draw()` succeeds, and after `Spend()`.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_CLAIM_CODE_HPP_
