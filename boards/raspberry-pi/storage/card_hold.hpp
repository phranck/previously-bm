/**
 * @file card_hold.hpp
 * @brief A test build's hold of the card: core 1 keeps FatFs's lock of the card's volume for a while, as a long read
 *        of a disk image keeps it.
 *
 * The test loop checks with it that core 0 keeps serving the network while core 1 holds the card
 * (`POST /api/test/card-hold` in `interface/admin-test/test_routes.hpp`). Only code a test build compiles includes
 * this, and `card.cpp` defines both functions only where `PRVSLY_TEST_API` is `1`, so a release has neither.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_HOLD_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_HOLD_HPP_

#include <cstdint>

namespace prvsly::card {

/**
 * @brief Asks core 1 to hold FatFs's lock of the card's volume for a while; any core.
 *
 * Core 1 takes the hold at the NeXT's next tick (`HoldIfRequested()`).
 *
 * @param ms How long in milliseconds, not `0`; the route keeps it from `admin::kCardHoldMsMin` to
 *        `admin::kCardHoldMsMax` (`interface/admin-test/test_machine.hpp`).
 * @return `true` once the hold is asked for; `false` while an earlier one is not taken yet, and then nothing changes.
 */
bool RequestHold(std::uint32_t ms);

/**
 * @brief Takes the hold `RequestHold()` asked for, if one waits: takes FatFs's lock of the card's volume, waits the
 *        asked time without giving it up, and gives it back; core 1, on each of the NeXT's ticks (`prvsly_mouse_read()` in
 *        `boards/raspberry-pi/kernel/host_entry.cpp`).
 */
void HoldIfRequested();

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_HOLD_HPP_
