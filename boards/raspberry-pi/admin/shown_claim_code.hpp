/**
 * @file shown_claim_code.hpp
 * @brief The admin's claim code as the Pi shows it: the admin's task puts it here, the emulator's front end and a test build's test route read it.
 *
 * The admin keeps its code in its frame (`admin::Frame::ClaimCode()`), which
 * the task asks once a second (`AdminTask::Run()`). The front end shows what
 * is here in the admin's notification over the NeXT's picture (`ShowAdmin` in
 * `emulator/previous/machine/front_end.cpp`, through
 * `prvsly_admin_claim_code()`), and a test build's `GET /api/test/claim-code`
 * answers it (`PiTestMachine::ClaimCode()`). The task and the test route run
 * on the admin's core, the front end on the emulator's, so the code lives in
 * one atomic word that each side reads and writes whole, and a reader gets a
 * copy of it rather than a view.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_CLAIM_CODE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_CLAIM_CODE_HPP_

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief Puts the code the Pi shows.
 * @param code The admin's code while it has no password, its digits as `admin::Frame::ClaimCode()` gives them; `std::nullopt` once it has, which takes the code away. A code longer than `admin::kClaimCodeDigits` is cut to that, and one with a `0` byte ends before it.
 */
void PublishClaimCode(std::optional<std::string_view> code);

/**
 * @brief Copies the code the Pi shows.
 * @param out Where its digits go, without a NUL; `admin::kClaimCodeDigits` bytes hold every code, and a shorter span gets the code's first digits.
 * @return The digits copied, at most `out.size()`; `0` before the admin put a code, without an admin, and once the admin has a password.
 */
[[nodiscard]] std::size_t PublishedClaimCode(std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_CLAIM_CODE_HPP_
