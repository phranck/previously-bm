/**
 * @file log_source.hpp
 * @brief How the kernel writes to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_LOG_SOURCE_HPP_

namespace prvsly {

/// The name the kernel's lines, and the emulator's through `prvsly_log()`,
/// carry in the log: `"prvsly"`, which Circle's logger writes before the
/// line and `": "`. The kernel's start, its watch over core 1, its power
/// button and its restart and switch off log under it.
inline constexpr const char *kKernelLogSource = "prvsly";

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_LOG_SOURCE_HPP_
