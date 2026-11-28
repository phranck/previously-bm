/**
 * @file kept_sessions_text.hpp
 * @brief The sessions a restart keeps, as the text of a file.
 *
 * Just before the kernel restarts the Pi, the admin's sessions go to a file on
 * the card, and the next start reads them back (`sessions.hpp`). The clock
 * starts again at every start, so the file holds no clock: each line is a
 * session's identifier, `kSessionIdChars` lower-case hex characters, a blank,
 * and the whole seconds it has left in decimal, then a line feed. The text
 * comes from the card, so a line that is anything else is skipped, a lifetime
 * is never longer than `kSessionSeconds`, and no more than `kSessionsMax`
 * lines are taken. Pure, so `kept_sessions_text_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_KEPT_SESSIONS_TEXT_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_KEPT_SESSIONS_TEXT_HPP_

#include "interface/admin-access/sessions.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace prvsly::admin {

/// The digits of the seconds at most: `10`, those of the largest `std::uint32_t`.
inline constexpr std::size_t kKeptSecondsDigitsMax = std::numeric_limits<std::uint32_t>::digits10 + 1;

/// The bytes of one line at most: `76`, an identifier, a blank, `kKeptSecondsDigitsMax` digits and a line feed.
inline constexpr std::size_t kKeptSessionLineBytesMax = kSessionIdChars + 1 + kKeptSecondsDigitsMax + 1;

/// The bytes of the whole text at most: `1216`, one longest line for each of `kSessionsMax` sessions.
inline constexpr std::size_t kKeptSessionsTextBytesMax = kSessionsMax * kKeptSessionLineBytesMax;

/// Room for the whole text: `kKeptSessionsTextBytesMax` bytes.
using KeptSessionsBuffer = std::array<char, kKeptSessionsTextBytesMax>;

/** @brief The text `WriteKeptSessions()` wrote. */
struct KeptSessionsText {
  std::string_view text{};   ///< The lines, a prefix of the buffer; empty by default.
  std::size_t sessions = 0;  ///< How many sessions it holds, one per line; `0` by default.
};

/**
 * @brief Writes the sessions that are held as lines.
 * @param kept The table as `Sessions::Kept()` gave it, its ends on the clock
 *        @p now is read from.
 * @param now The clock in seconds.
 * @param out Where the text goes; every table fits it.
 * @return The text and how many sessions it holds. A session with less than
 *         a whole second left gets no line.
 */
[[nodiscard]] KeptSessionsText WriteKeptSessions(const KeptSessions &kept, double now, KeptSessionsBuffer &out);

/**
 * @brief Reads the lines `WriteKeptSessions()` wrote.
 * @param text The file's text, from the card, so it may be anything.
 * @param now The clock in seconds at this start.
 * @return The sessions, their ends on the clock @p now is read from, in the
 *         order of their lines from the first slot on. A line that is not an
 *         identifier, a blank and whole seconds above `0`, followed by a line
 *         feed, gives none; seconds above `kSessionSeconds` count as that
 *         many; lines after the `kSessionsMax`th session are not read.
 */
[[nodiscard]] KeptSessions ReadKeptSessions(std::string_view text, double now);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_KEPT_SESSIONS_TEXT_HPP_
