/**
 * @file notifications.cpp
 * @brief The notifications over the NeXT's picture: see `notifications.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/notifications.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_folder.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/notification_layout.hpp"
#include "interface/nextstep/text.hpp"
#include "interface/nextstep/window.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// The lines an empty stretch of a message between two `kMessageLineBreak`s
/// takes: `1`, an empty line, as WebKit sets it with `white-space: pre-line`.
constexpr std::size_t kEmptyStretchLines = 1;

/** @brief A part of a notification's words the request fills in, and what
 *         stands there instead. */
struct Filling {
  std::string_view sample{};  ///< The part of the mockup's words; empty by default, which fills in nothing.
  std::string_view with{};    ///< What stands in its place; empty by default.
};

/**
 * @brief A text a request gives, as a view.
 * @param text The text, or `nullptr`.
 * @return It; empty for `nullptr`.
 */
std::string_view TextOf(const char *text) { return text != nullptr ? std::string_view{text} : std::string_view{}; }

/**
 * @brief The mockup's words a notification is shown in.
 * @param notice What it tells of.
 * @param code The admin's claim code; empty once the admin has a password.
 * @return The words of the mockup's notification of the kind; for the admin
 *         without a code, the claimed admin's (`ClaimedAdminLayout()`).
 */
const NotificationWords &WordsOf(prvsly_notice notice, std::string_view code) {
  return notice == PRVSLY_NOTICE_ADMIN && code.empty() ? ClaimedAdminLayout().words : NotificationLayoutOf(notice).words;
}

/**
 * @brief Writes the mockup's words with what a request fills in.
 * @param words The mockup's message, its samples in it.
 * @param fillings The parts filled in, in the order they stand in @p words;
 *        one whose sample is empty or not found after the one before it is
 *        left out.
 * @param message Where the words go, appended to.
 */
void FillIn(std::string_view words, std::span<const Filling> fillings, TextLine &message) {
  for (const Filling &filling : fillings) {
    const std::size_t at = filling.sample.empty() ? std::string_view::npos : words.find(filling.sample);
    if (at == std::string_view::npos) {
      continue;
    }
    message << words.substr(0, at) << filling.with;
    words.remove_prefix(at + filling.sample.size());
  }
  message << words;
}

/**
 * @brief The name of a drive, as the Disks panel lists it.
 * @param drive Its row, any.
 * @return Its name; empty for a row the list hasn't.
 */
std::string_view DriveName(int drive) {
  const std::span<const std::string_view> names = DriveNames();
  return drive >= 0 && static_cast<std::size_t>(drive) < names.size() ? At(names, static_cast<std::size_t>(drive))
                                                                       : std::string_view{};
}

/**
 * @brief How a notification's message is set: the kit's text, as the
 *        panel's ordinary type `nx-notification .message` takes.
 * @return The style.
 */
nextstep::TextStyle MessageStyle() { return {}; }

/**
 * @brief How far apart the lines of a notification's message stand.
 * @param layout The mockup's notification.
 * @return Its message's height over its lines, to a fraction; `0` for one
 *         without lines.
 */
float PitchOf(const NotificationLayout &layout) {
  return layout.lines.empty() ? 0.0F : layout.message.height / static_cast<float>(layout.lines.size());
}

/**
 * @brief How tall a notification stands with a message of some lines.
 * @param layout The mockup's notification of its kind.
 * @param lines Its message's lines.
 * @return The frame's height: down to the foot of the sign or of the words,
 *         whichever reaches lower, and the room the mockup leaves under them.
 */
float HeightOf(const NotificationLayout &layout, std::size_t lines) {
  const float sign_foot = layout.sign.top + layout.sign.height - layout.frame.top;
  const float measured_foot = std::max(sign_foot, layout.message.top + layout.message.height - layout.frame.top);
  const float room_below = layout.frame.height - measured_foot;
  const float words_foot = layout.message.top - layout.frame.top + (static_cast<float>(lines) * PitchOf(layout));
  return std::max(sign_foot, words_foot) + room_below;
}

}  // namespace

Notice NoticeFor(const prvsly_notification &request, double now) {
  const bool missing_disk = request.notice == PRVSLY_NOTICE_MISSING_DISK;
  const std::string_view subject = TextOf(request.subject);
  const std::string_view code = request.notice == PRVSLY_NOTICE_ADMIN ? TextOf(request.code) : std::string_view{};
  const NotificationWords &words = WordsOf(request.notice, code);
  Notice notice{.notice = request.notice, .posted = now};
  notice.headline << (missing_disk ? DriveName(request.drive) : words.headline);
  const std::array fillings{Filling{.sample = words.sample, .with = missing_disk ? next::FileNameOf(subject) : subject},
                            Filling{.sample = words.code, .with = code}};
  FillIn(words.message, fillings, notice.message);
  return notice;
}

void NotificationStack::Post(const Notice &notice) {
  const std::span<Notice> standing = std::span{m_Notices}.first(m_nCount);
  const auto same = std::ranges::find_if(standing, [&notice](const Notice &shown) {
    return shown.notice == notice.notice && shown.headline.View() == notice.headline.View();
  });
  if (same != standing.end()) {
    *same = notice;
    return;
  }
  if (m_nCount == m_Notices.size()) {
    std::shift_left(m_Notices.begin(), m_Notices.end(), 1);
    --m_nCount;
  }
  At(std::span{m_Notices}, m_nCount++) = notice;
}

bool NotificationStack::Expire(double now) {
  const std::span<Notice> standing = std::span{m_Notices}.first(m_nCount);
  const auto kept = std::ranges::remove_if(standing, [now](const Notice &shown) {
    const double seconds = shown.notice == PRVSLY_NOTICE_ADMIN ? kAdminNotificationSeconds : kNotificationSeconds;
    return now - shown.posted >= seconds;
  });
  const auto gone = static_cast<std::size_t>(kept.size());
  m_nCount -= gone;
  return gone != 0;
}

void NotificationStack::Restart(double now) {
  for (Notice &shown : std::span{m_Notices}.first(m_nCount)) {
    shown.posted = now;
  }
}

std::span<const Notice> NotificationStack::Standing() const { return std::span{m_Notices}.first(m_nCount); }

std::size_t MessageLines(const Notice &notice, std::span<std::string_view> lines) {
  const float room = NotificationLayoutOf(notice.notice).message.width;
  std::size_t count = 0;
  std::string_view rest = notice.message.View();
  while (!rest.empty()) {
    const std::size_t end = rest.find(kMessageLineBreak);
    const std::string_view stretch = rest.substr(0, end);
    const std::size_t wrapped = nextstep::WrapParagraph(stretch, MessageStyle(), room, lines.subspan(std::min(count, lines.size())));
    if (wrapped == 0 && count < lines.size()) {
      At(lines, count) = stretch;
    }
    count += std::max(wrapped, kEmptyStretchLines);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
  }
  return count;
}

float MessageLineWidth(std::string_view line) { return nextstep::TextWidth(line, MessageStyle()); }

float MessageLinePitch(prvsly_notice notice) { return PitchOf(NotificationLayoutOf(notice)); }

std::size_t PlacesOf(std::span<const Notice> standing, float picture_width, std::span<NotificationPlace> places) {
  const Box stack = NotificationStackBox();
  const Box view = NotificationView();
  const float right_gap = view.width - (stack.left + stack.width);
  // The gap between the mockup's first two notifications, which stand one
  // under the other.
  const NotificationLayout &first = NotificationLayoutOf(PRVSLY_NOTICE_ADMIN);
  const float gap = NotificationLayoutOf(PRVSLY_NOTICE_MISSING_DISK).frame.top - (first.frame.top + first.frame.height);
  const std::size_t count = std::min(standing.size(), places.size());
  float top = stack.top;
  for (std::size_t at = 0; at < count; ++at) {
    const Notice &notice = At(standing, at);
    const NotificationLayout &layout = NotificationLayoutOf(notice.notice);
    const std::size_t lines = MessageLines(notice, {});
    const float height = HeightOf(layout, lines);
    At(places, at) = {.frame = {.left = picture_width - right_gap - layout.frame.width, .top = top, .width = layout.frame.width, .height = height},
                      .lines = lines};
    top += height + gap;
  }
  return count;
}

prvsly_rows RowsCovered(std::span<const NotificationPlace> places, int picture_height) {
  if (places.empty()) {
    return {.first = 0, .count = 0};
  }
  const int first = std::max(0, Snapped(places.front().frame).top);
  const nextstep::Rect last = Snapped(places.back().frame);
  const int foot = std::min(last.top + last.height + nextstep::kPanelShadowOffset, picture_height);
  return {.first = first, .count = std::max(0, foot - first)};
}

prvsly_rows RowsTogether(prvsly_rows one, prvsly_rows other) {
  if (one.count <= 0) {
    return other.count > 0 ? other : prvsly_rows{.first = 0, .count = 0};
  }
  if (other.count <= 0) {
    return one;
  }
  const int first = std::min(one.first, other.first);
  const int foot = std::max(one.first + one.count, other.first + other.count);
  return {.first = first, .count = foot - first};
}

}  // namespace prvsly::f12
