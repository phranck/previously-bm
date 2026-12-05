/**
 * @file published_picture.hpp
 * @brief The picture the Pi sends to a display, published by the emulator's
 *        core for the admin on core 0.
 *
 * `Pi4Video` publishes it as it shows each frame, and `PiPlatform::Facts()`
 * reads it for the admin's state and events (`kernel.picture`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_PUBLISHED_PICTURE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_PUBLISHED_PICTURE_HPP_

#include "core/picture/shown_picture.hpp"

#include <atomic>

namespace prvsly {

static_assert(std::atomic<ShownPicture>::is_always_lock_free, "core 0 reads the picture without a lock");

/// The picture last published; none sent at the start. The word is the whole
/// publication and orders no other memory, so it is stored and loaded relaxed.
inline std::atomic<ShownPicture> g_PublishedPicture{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one picture the Pi shows

/**
 * @brief Publishes the picture the Pi sends to a display now; the emulator's
 *        core.
 * @param picture Its port and mode's size, or none sent.
 */
inline void PublishPicture(const ShownPicture &picture) { g_PublishedPicture.store(picture, std::memory_order_relaxed); }

/**
 * @brief The picture last published; any core.
 * @return It; none sent before the first `PublishPicture()`.
 */
[[nodiscard]] inline ShownPicture PublishedPicture() { return g_PublishedPicture.load(std::memory_order_relaxed); }

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_PUBLISHED_PICTURE_HPP_
