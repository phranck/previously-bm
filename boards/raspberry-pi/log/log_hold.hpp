/**
 * @file log_hold.hpp
 * @brief A test build's slow log write: the core that writes the log file waits a while before its next piece, as a
 *        write to a slow card keeps it waiting.
 *
 * The test loop checks with it that the emulator's frames go on while the log file is written slowly
 * (`POST /api/test/log-hold` in `interface/admin-test/test_routes.hpp`). Only code a test build compiles includes
 * this, and `log_device.cpp` defines both functions only where `PRVSLY_TEST_API` is `1`, so a release has neither.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_HOLD_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_HOLD_HPP_

#include <cstdint>

namespace prvsly::log_hold {

/**
 * @brief Asks the core that writes the log file to wait a while before its next piece; any core.
 *
 * That core takes the hold as it writes the next piece of the queue to the file (`TakeIfRequested()`), so the hold
 * is taken once a line is queued for the file after it.
 *
 * @param ms How long in milliseconds, not `0`; the route keeps it from `admin::kLogHoldMsMin` to
 *        `admin::kLogHoldMsMax` (`interface/admin-test/test_machine.hpp`).
 * @return `true` once the hold is asked for; `false` while an earlier one is not taken yet, and then nothing changes.
 */
bool Request(std::uint32_t ms);

/**
 * @brief Takes the hold `Request()` asked for, if one waits: waits the asked time; the core that writes the log file,
 *        with the file's turn, before each piece it writes (`LogDevice::WritePiece()` in `log_device.cpp`).
 */
void TakeIfRequested();

}  // namespace prvsly::log_hold

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_HOLD_HPP_
