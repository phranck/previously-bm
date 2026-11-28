/**
 * @file kept_sessions_text.cpp
 * @brief The sessions a restart keeps, as text: see `kept_sessions_text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/kept_sessions_text.hpp"

#include "core/numbers/whole_number.hpp"
#include "core/text/hex_text.hpp"
#include "core/text/span_writer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

/// What follows the identifier on a line: a blank.
constexpr char kSeparator = ' ';

/// What ends a line: a line feed.
constexpr char kLineEnd = '\n';

/**
 * @brief The whole seconds a session has left.
 * @param expires_at Its end.
 * @param now The clock in seconds.
 * @return The seconds rounded down, no more than `kSessionSeconds`; `0` for
 *         less than a whole second.
 */
std::uint32_t SecondsLeft(double expires_at, double now) {
  const double left = std::min(std::floor(expires_at - now), kSessionSeconds);
  return left >= 1.0 ? static_cast<std::uint32_t>(left) : 0;
}

/**
 * @brief Reads one line.
 * @param line The line without its line feed.
 * @param now The clock in seconds.
 * @return The session the line holds, used; an unused entry for a line that is
 *         not an identifier, a blank and whole seconds above `0`.
 */
KeptSession ReadLine(std::string_view line, double now) {
  KeptSession session{};
  if (line.size() <= kSessionIdChars || line.at(kSessionIdChars) != kSeparator || !ReadHex(line.substr(0, kSessionIdChars), session.id)) {
    return {};
  }
  const std::optional<std::uint32_t> seconds = WholeNumber<std::uint32_t>(line.substr(kSessionIdChars + 1));
  if (!seconds || *seconds == 0) {
    return {};
  }
  session.used = true;
  session.expires_at = now + std::min(static_cast<double>(*seconds), kSessionSeconds);
  return session;
}

}  // namespace

KeptSessionsText WriteKeptSessions(const KeptSessions &kept, double now, KeptSessionsBuffer &out) {
  SpanWriter writer{out};
  std::size_t sessions = 0;
  for (const KeptSession &session : kept) {
    const std::uint32_t seconds = session.used ? SecondsLeft(session.expires_at, now) : 0;
    if (seconds == 0) {
      continue;
    }
    SessionId identifier{};
    static_cast<void>(WriteHex(session.id, identifier));  // the identifier has exactly the size WriteHex asks for
    writer.Append({identifier.data(), identifier.size()});
    writer.Append({&kSeparator, 1});
    writer.AppendUnsigned(seconds);
    writer.Append({&kLineEnd, 1});
    ++sessions;
  }
  // The buffer holds the longest line for every slot, so no table fails the writer.
  return {.text = writer.Written(), .sessions = sessions};
}

KeptSessions ReadKeptSessions(std::string_view text, double now) {
  KeptSessions kept{};
  std::size_t taken = 0;
  for (std::size_t end = text.find(kLineEnd); end != std::string_view::npos && taken < kept.size(); end = text.find(kLineEnd)) {
    const KeptSession session = ReadLine(text.substr(0, end), now);
    text.remove_prefix(end + 1);
    if (session.used) {
      kept.at(taken) = session;
      ++taken;
    }
  }
  return kept;
}

}  // namespace prvsly::admin
