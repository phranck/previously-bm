/**
 * @file notification_front.cpp
 * @brief The notifications over the NeXT's picture on the emulator's thread:
 *        see `notification_front.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/notification_front.h"

#include "host/clock.h"
#include "interface/f12/notification_picture.hpp"
#include "interface/f12/notifications.hpp"
#include "interface/nextstep/canvas.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace prvsly::f12 {

namespace {

/** @brief The notifications shown, and the rows they covered. */
struct ShownNotifications {
  NotificationStack stack;  ///< The notifications standing; none at the start.
  prvsly_rows drawn{};      ///< The rows the last drawing covered; none at the start.
  prvsly_rows covered{};    ///< Those and the rows the drawing before covered; none at the start.
};

/**
 * @brief The notifications the front end shows. Only the emulator's thread
 *        posts and draws them, so it is kept without a lock.
 * @return Them.
 */
ShownNotifications &TheShown() {
  static ShownNotifications shown;
  return shown;
}

}  // namespace

}  // namespace prvsly::f12

extern "C" void prvsly_f12_notify(const struct prvsly_notification *notification) {
  if (notification == nullptr) {
    return;
  }
  prvsly::f12::TheShown().stack.Post(prvsly::f12::NoticeFor(*notification, prvsly_time()));
}

extern "C" int prvsly_f12_draw_notifications(uint16_t *pixels, int pitch, int width, int height) {
  prvsly::f12::ShownNotifications &shown = prvsly::f12::TheShown();
  static_cast<void>(shown.stack.Expire(prvsly_time()));
  if (shown.stack.Standing().empty() && shown.drawn.count <= 0) {
    // Nothing shown now or a frame before: no row is left to copy again.
    shown.covered = {};
    return 0;
  }
  if (pixels == nullptr || width < 1 || height < 1 || pitch < width) {
    return 0;
  }
  const std::span<std::uint16_t> buffer{pixels, static_cast<std::size_t>(pitch) * static_cast<std::size_t>(height)};
  prvsly::nextstep::Canvas canvas{buffer, {.width = width, .height = height, .pitch = pitch}};
  const prvsly_rows now = prvsly::f12::DrawNotifications(canvas, shown.stack.Standing());
  shown.covered = prvsly::f12::RowsTogether(shown.drawn, now);
  shown.drawn = now;
  return 1;
}

extern "C" struct prvsly_rows prvsly_f12_notification_rows(int height) {
  const prvsly_rows covered = prvsly::f12::TheShown().covered;
  const int first = std::clamp(covered.first, 0, std::max(height, 0));
  const int foot = std::clamp(covered.first + covered.count, first, std::max(height, 0));
  return {.first = first, .count = foot - first};
}
