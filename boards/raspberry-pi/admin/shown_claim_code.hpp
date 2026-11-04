/**
 * @file shown_claim_code.hpp
 * @brief The admin's claim code as the Pi shows it: the admin's task puts it here, the emulator's front end and a test build's test route read it.
 *
 * The admin keeps its code in its frame (`admin::Frame::ClaimCode()`), which
 * the task asks once a second (`AdminTask::Run()`). The front end shows what
 * is here in the admin's notification over the NeXT's picture (`ShowAdmin` in
 * `emulator/previous/machine/front_end.cpp`, through
 * `prvsly_admin_claim_code()`), and a test build's `GET /api/test/claim-code`
 * answers it (`PiTestMachine::ClaimCode()`). The task and both readers run on
 * core 1 as Circle's tasks or the emulator, which take turns, so nothing here
 * locks.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_CLAIM_CODE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_CLAIM_CODE_HPP_

#include <optional>
#include <string_view>

namespace prvsly {

/**
 * @brief Puts the code the Pi shows.
 * @param code The admin's code while it has no password; `std::nullopt` once it has, which takes the code away. A code longer than `admin::kClaimCodeDigits` is cut to that.
 */
void PublishClaimCode(std::optional<std::string_view> code);

/**
 * @brief The code the Pi shows.
 * @return The code; `std::nullopt` before the admin put one, without an admin, and once the admin has a password. The view stays valid until the next `PublishClaimCode()`.
 */
[[nodiscard]] std::optional<std::string_view> PublishedClaimCode();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_CLAIM_CODE_HPP_
