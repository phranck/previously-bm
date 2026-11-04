/**
 * @file notification_picture.hpp
 * @brief The notifications drawn into the NeXT's picture, in the kit's look.
 *
 * Each notification is drawn as the admin draws `nx-notification`
 * (`docs/f12-mockup/notify.html`): the attention panel's frame, face, bar and
 * shadow with the window's close button, its sign at the left, its headline
 * in bold and its message under it, wrapped. The drawing goes into the
 * NeXT's own picture in the NeXT's own pixels, so NeXTSTEP's scaling shows
 * the notifications with it, their text as large as NeXTSTEP's own on every
 * display. Where each stands comes from `notifications.hpp`, which this only
 * draws.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_NOTIFICATION_PICTURE_HPP_
#define PRVSLY_INTERFACE_F12_NOTIFICATION_PICTURE_HPP_

#include "emulator/previous/machine/front_calls.h"
#include "interface/f12/notifications.hpp"
#include "interface/nextstep/canvas.hpp"

#include <span>

namespace prvsly::f12 {

/**
 * @brief Draws the notifications standing into the NeXT's picture.
 * @param canvas The NeXT's picture; its width places the stack at its right,
 *        and what falls outside it is left out.
 * @param standing The notifications, from the top (`NotificationStack::Standing()`).
 * @return The rows they cover (`RowsCovered()`); none without a notification.
 */
prvsly_rows DrawNotifications(nextstep::Canvas &canvas, std::span<const Notice> standing);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_NOTIFICATION_PICTURE_HPP_
