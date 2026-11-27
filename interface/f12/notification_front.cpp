/**
 * @file notification_front.cpp
 * @brief The notifications over the NeXT's picture on the emulator's thread,
 *        as the mockup has them.
 *
 * Every kernel and the desktop simulator show them so
 * (`prvsly_front_notify()`, `prvsly_front_draw_notification()` and
 * `prvsly_front_notification_rows()` in
 * `emulator/previous/machine/front_calls.h`): a stack at the top right of the
 * NeXT's picture, drawn into it in the NeXT's own pixels
 * (`notification_picture.hpp`), each notification gone after its seconds
 * (`notifications.hpp`). A later notification of the same kind and headline
 * rewrites the one shown, and a call without one shows nothing. Each one
 * posted is counted with its kind for the admin's state
 * (`prvsly::machine::NoteNotificationPosted()`). Drawing
 * lets those go whose seconds are up, and draws into a frame buffer only
 * where it holds the picture's whole width; the rows given back are clamped
 * to the picture's height.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "emulator/previous/machine/state.hpp"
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

extern "C" void prvsly_front_notify(const struct prvsly_notification *notification) {
  if (notification == nullptr) {
    return;
  }
  prvsly::machine::NoteNotificationPosted(notification->notice);
  prvsly::f12::TheShown().stack.Post(prvsly::f12::NoticeFor(*notification, prvsly_time()));
}

extern "C" int prvsly_front_draw_notification(uint16_t *pixels, int pitch, int width, int height) {
  prvsly::f12::ShownNotifications &shown = prvsly::f12::TheShown();
  // The boot screen covers the picture, so their seconds start once it is gone.
  if (prvsly_front_boot_showing() != 0) {
    shown.stack.Restart(prvsly_time());
  }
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

extern "C" struct prvsly_rows prvsly_front_notification_rows(int height) {
  const prvsly_rows covered = prvsly::f12::TheShown().covered;
  const int first = std::clamp(covered.first, 0, std::max(height, 0));
  const int foot = std::clamp(covered.first + covered.count, first, std::max(height, 0));
  return {.first = first, .count = foot - first};
}
