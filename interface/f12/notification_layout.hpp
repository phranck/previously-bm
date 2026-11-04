/**
 * @file notification_layout.hpp
 * @brief Where the notifications over the NeXT's picture stand, and what
 *        each says.
 *
 * The places are the approved mockup's (`docs/f12-mockup/notify.html`) as
 * WebKit lays it out with the kit at the NeXT's own 1120 by 832
 * (`docs/f12-mockup/layout.json`, measured by `tools/f12-mockup/measure.mjs`),
 * generated into `build/generated/prvsly_f12_layout.hpp` by
 * `scripts/build/f12_layout.py`, so no place and no word is copied by hand.
 * The kernel draws the notifications into the NeXT's picture in the NeXT's
 * own pixels, so NeXTSTEP's scaling shows them with it, at the size of
 * NeXTSTEP's own text on every display.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_NOTIFICATION_LAYOUT_HPP_
#define PRVSLY_INTERFACE_F12_NOTIFICATION_LAYOUT_HPP_

#include "emulator/previous/machine/front_calls.h"
#include "interface/f12/menu_layout.hpp"

#include <span>
#include <string_view>

namespace prvsly::f12 {

/// What starts a new line in a notification's message wherever it stands:
/// `'\n'`, a line break, which the kit's `nx-notification .message` keeps
/// (`white-space: pre-line`; `scripts/build/kit_tokens_test.py` holds the
/// pinned stylesheet to it), so the kernel and the mockup in WebKit break a
/// message alike (`MessageLines()` in `notifications.hpp`).
inline constexpr char kMessageLineBreak = '\n';

/** @brief What a notification of the mockup says. */
struct NotificationWords {
  /// Its sign, by the kit's name for the picture: `"sign-info"`, `"sign-alert"`
  /// or `"stop"`; empty by default, no sign.
  std::string_view art{};
  /// The line in bold at its top; empty by default. A missing disk's is the
  /// drive's name.
  std::string_view headline{};
  /// The sentence under it, with the mockup's samples in it; empty by
  /// default. A `kMessageLineBreak` in it starts a new line.
  std::string_view message{};
  /// The part of `message` the kernel fills in as it shows a notification:
  /// the admin's address, the disk image's name, or Previous's whole
  /// notice; empty by default.
  std::string_view sample{};
  /// The part of `message` after `sample` the kernel fills in with the
  /// admin's claim code: `"12345678"` in the unclaimed admin's notification,
  /// on the line its line break starts; empty by default and in every other.
  std::string_view code{};
};

/** @brief One notification of the mockup, its boxes in the NeXT's picture to
 *         the fraction of a pixel WebKit lays them out at. */
struct NotificationLayout {
  Box frame{};     ///< Its frame, the title bar included; nothing by default.
  Box close{};     ///< Its close button at the bar's right; nothing by default.
  Box sign{};      ///< Its sign's picture at the left; nothing by default.
  Box headline{};  ///< Its headline's line; nothing by default.
  Box message{};   ///< Its message, every line of it; nothing by default.
  /// The lines of the message, each the box of its words as WebKit wrapped
  /// them, from the top; none by default.
  std::span<const Box> lines{};
  NotificationWords words{};  ///< What it says; nothing by default.
};

/**
 * @brief The NeXT's picture the notifications were measured in.
 * @return Its box: `0`, `0` and the NeXT's own `1120` by `832`.
 */
Box NotificationView();

/**
 * @brief Where the stack of the mockup's notifications stands.
 * @return Its box, as wide as a notification, from the top of the first to
 *         the foot of the last.
 */
Box NotificationStackBox();

/**
 * @brief How the mockup lays out a notification of a kind, with its words.
 * @param notice The kind: `PRVSLY_NOTICE_ADMIN` gives the admin's address
 *        and, unclaimed, its code, `PRVSLY_NOTICE_MISSING_DISK` a missing
 *        disk, and `PRVSLY_NOTICE_PREVIOUS` and any other value a notice of
 *        Previous's.
 * @return Its layout, its boxes where it stands in the mockup's stack. The
 *         stack is the mockup's page as it opens, with the admin unclaimed.
 */
const NotificationLayout &NotificationLayoutOf(prvsly_notice notice);

/**
 * @brief How the mockup lays out the admin's notification once the admin has
 *        a password: its address alone, without the code's line.
 * @return Its layout, measured on the mockup's page opened with `?claimed`,
 *         where it stands at the top of the stack as the unclaimed one does,
 *         its sign, headline and message in the same columns.
 */
const NotificationLayout &ClaimedAdminLayout();

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_NOTIFICATION_LAYOUT_HPP_
