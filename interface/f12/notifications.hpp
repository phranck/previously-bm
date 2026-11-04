/**
 * @file notifications.hpp
 * @brief The notifications over the NeXT's picture: what each says, which
 *        stand and in what order, where each stands and how many lines its
 *        message takes, and the rows they cover.
 *
 * The admin's address and claim code, a disk image that isn't on the card
 * and Previous's notices are shown so (`prvsly_front_notify()` in
 * `emulator/previous/machine/front_calls.h`), as the approved mockup has
 * them (`docs/f12-mockup/notify.html`): a stack at the picture's top right
 * beside NeXTSTEP's dock, the newest under the others, each one gone after
 * `kNotificationSeconds`. The places are the mockup's as WebKit laid them out
 * at the NeXT's own size (`notification_layout.hpp`), so the notifications
 * stand in the NeXT's own pixels and NeXTSTEP's scaling shows them at the
 * size of its own text on every display.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_NOTIFICATIONS_HPP_
#define PRVSLY_INTERFACE_F12_NOTIFICATIONS_HPP_

#include "core/text/text_line.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "interface/f12/menu_layout.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::f12 {

/// How long a notification stands: `3.0` seconds from when it was posted or
/// last rewritten, for every kind but the admin's (`kAdminNotificationSeconds`).
inline constexpr double kNotificationSeconds = 3.0;
/// How long the admin's notification stands: `10.0` seconds, more than three
/// times the others, because its address and claim code are read and typed in.
inline constexpr double kAdminNotificationSeconds = 10.0;
/// The most notifications the stack holds: `7`, as many with a message of two
/// lines as stand in the NeXT's 832 rows. One more posted pushes out the
/// oldest.
inline constexpr std::size_t kNotificationsMax = 7;
/// The most lines a message can wrap into: `255`, the most bytes a `TextLine`
/// holds, every one of them a `kMessageLineBreak` that starts an empty line.
inline constexpr std::size_t kMessageLinesMax = TextLine::kLengthMax;

/** @brief A notification: what it tells of, its words, and when it came. */
struct Notice {
  /// What it tells of; a notice of Previous's by default.
  prvsly_notice notice = PRVSLY_NOTICE_PREVIOUS;
  /// Its headline: `"Admin"`, the drive's name, or `"Previously"`; empty by
  /// default. With the kind it says which notification it is.
  TextLine headline{};
  /// Its message, wrapped as it is drawn, a `kMessageLineBreak` starting a
  /// new line; empty by default.
  TextLine message{};
  /// When it was posted, in seconds (`prvsly_time()`); `0` by default.
  double posted = 0.0;
};

/**
 * @brief A notification's words, as the mockup has them for its kind with
 *        what the request fills in.
 * @param request What the machine asks for. The admin's address stands where
 *        the mockup has its sample, and its claim code where the mockup has
 *        its code, on the line of its own the mockup gives it; without a
 *        code the words are the claimed admin's (`ClaimedAdminLayout()`),
 *        which have no such line. The disk image's name without its folder
 *        stands where the mockup has the image's, and Previous's notice in
 *        place of all of the mockup's message. A missing disk's headline is
 *        the drive's name as the Disks panel lists it, and empty for a drive
 *        the list hasn't.
 * @param now The time, in seconds, which becomes `Notice::posted`.
 * @return The notification.
 */
Notice NoticeFor(const prvsly_notification &request, double now);

/** @brief The notifications standing, the oldest at the top. */
class NotificationStack {
public:
  /**
   * @brief Shows a notification, or rewrites the one of the same kind and
   *        headline in place, its seconds counted again from its own.
   *
   * A new one goes under the others; where `kNotificationsMax` stand, the
   * oldest goes first.
   *
   * @param notice The notification.
   */
  void Post(const Notice &notice);

  /**
   * @brief Lets every notification go whose seconds are up.
   * @param now The time, in seconds.
   * @return `true` if any went; `false` if every one stays.
   */
  bool Expire(double now);

  /**
   * @brief Counts every notification standing from @p now, as if each had
   *        been posted then, for a picture that was not on screen until then.
   * @param now The time, in seconds.
   */
  void Restart(double now);

  /**
   * @brief The notifications standing.
   * @return Them, the oldest first, as the stack shows them from its top;
   *         none at the start.
   */
  [[nodiscard]] std::span<const Notice> Standing() const;

private:
  /// The notifications, the first `m_nCount` of them standing; none at the start.
  std::array<Notice, kNotificationsMax> m_Notices{};
  /// How many stand, from `0` to `kNotificationsMax`; `0` at the start.
  std::size_t m_nCount = 0;
};

/** @brief Where a notification stands in the NeXT's picture. */
struct NotificationPlace {
  /// Its frame, the title bar included, to the fraction of a pixel as WebKit
  /// would lay it out; nothing by default.
  Box frame{};
  /// The lines its message wraps into, from `1` up for a message with words;
  /// `0` by default.
  std::size_t lines = 0;
};

/**
 * @brief Wraps a notification's message into its lines, as WebKit wraps it
 *        in the mockup's room for it.
 *
 * Each `kMessageLineBreak` starts a new line, as the kit's
 * `white-space: pre-line` has it: the text between two breaks wraps on its
 * own, an empty one is an empty line, and a break at the message's end adds
 * none.
 *
 * @param notice The notification.
 * @param lines Where the lines go, from the first, each a part of
 *        `Notice::message`; as many as it holds are written, any.
 * @return How many lines the message takes, every one counted.
 */
std::size_t MessageLines(const Notice &notice, std::span<std::string_view> lines);

/**
 * @brief How wide a line of a notification's message is set.
 * @param line The line, UTF-8.
 * @return Its width in pixels, to a fraction, in the message's type.
 */
float MessageLineWidth(std::string_view line);

/**
 * @brief How far apart a notification's message's lines stand.
 * @param notice What the notification tells of.
 * @return The rows from one line's top to the next's, to a fraction, as WebKit
 *         lays out the mockup's message: `16.1875` for the kit's `1.35` lines
 *         of `12` px.
 */
float MessageLinePitch(prvsly_notice notice);

/**
 * @brief Where each notification standing stands, as the stack lays them out.
 *
 * The first stands at the stack's top, each further one under the last with
 * the mockup's gap between them, every one as far from the picture's right
 * edge as the mockup's stack stands from the NeXT's. A notification is as
 * tall as its sign or its words, whichever reach lower, with the mockup's
 * room below them.
 *
 * @param standing The notifications, from the top (`NotificationStack::Standing()`).
 * @param picture_width The picture's width in pixels, any: the NeXT's `1120`.
 * @param places Where the places go, from the top; as many as it holds are
 *        written, any.
 * @return How many were written: as many as stand, or as @p places holds.
 */
std::size_t PlacesOf(std::span<const Notice> standing, float picture_width, std::span<NotificationPlace> places);

/**
 * @brief The rows of the picture the notifications cover.
 * @param places Where they stand (`PlacesOf()`), from the top.
 * @param picture_height The picture's rows, any: the NeXT's `832`.
 * @return From the first one's top row to the last one's foot and the
 *         `nextstep::kPanelShadowOffset` rows its shadow reaches below it, put
 *         on whole rows as they are drawn and cut to the picture; none
 *         without a notification.
 */
prvsly_rows RowsCovered(std::span<const NotificationPlace> places, int picture_height);

/**
 * @brief The rows two sets of rows cover together, as the stack covered them
 *        a frame ago and covers them now.
 * @param one One set.
 * @param other The other.
 * @return From the higher top to the lower foot of the two; the other alone
 *         where one has no rows, and none where neither has.
 */
prvsly_rows RowsTogether(prvsly_rows one, prvsly_rows other);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_NOTIFICATIONS_HPP_
