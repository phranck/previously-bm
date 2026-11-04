/**
 * @file log_source.hpp
 * @brief How the Pi 4 and Pi 5 video layer writes to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_LOG_SOURCE_HPP_

namespace av {

/// The name the video layer's lines carry in the log: `"video"`, which
/// Circle's logger writes before the line and `": "`. The framebuffer's size
/// and depth, a framebuffer that can't be had, the HVS taking the picture
/// over and its fall back log under it.
constexpr const char *kLogSource = "video";

}  // namespace av

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_LOG_SOURCE_HPP_
