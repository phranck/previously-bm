/**
 * @file log_source.hpp
 * @brief How the input devices write to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_INPUT_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_INPUT_LOG_SOURCE_HPP_

namespace input {

/// The name the keyboards' and the mouse's lines carry in the log:
/// `"input"`, which Circle's logger writes before the line and `": "`. The
/// lines are `"Keyboard "` with its number and `" connected"`, and
/// `"Mouse connected"`.
inline constexpr const char *kLogSource = "input";

}  // namespace input

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_INPUT_LOG_SOURCE_HPP_
