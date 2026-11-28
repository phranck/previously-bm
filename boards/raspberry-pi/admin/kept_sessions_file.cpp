/**
 * @file kept_sessions_file.cpp
 * @brief The admin's sessions kept across a restart: see `kept_sessions_file.hpp`,
 *        and `host/admin.h` for the emulator's call.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/kept_sessions_file.hpp"

#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/concurrency/seqlock.hpp"
#include "core/settings/settings.h"
#include "host/admin.h"
#include "interface/admin-access/kept_sessions_text.hpp"

#include <algorithm>
#include <optional>
#include <string_view>

namespace prvsly {

namespace {

/// The file's path on the card: `"/previously-admin.sessions"`, `PRVSLY_ADMIN_SESSIONS_FILE` in the card's root.
constexpr std::string_view kSessionsPath = "/" PRVSLY_ADMIN_SESSIONS_FILE;

/**
 * @brief The sessions the admin's task published last.
 *
 * The admin's task publishes and the emulator's core reads, so a `Seqlock`
 * carries them (SEI CERT CON02-C). `prvsly_admin_keep_sessions()` is a C call
 * without a context, so the one record lives here, in this function alone.
 *
 * @return The record, none published at the start.
 */
Seqlock<admin::KeptSessions> &PublishedSessions() {
  static Seqlock<admin::KeptSessions> published;
  return published;
}

/**
 * @brief How many sessions are kept.
 * @param kept The table.
 * @return The entries that are used.
 */
unsigned CountKept(const admin::KeptSessions &kept) {
  return static_cast<unsigned>(std::ranges::count_if(kept, [](const admin::KeptSession &session) { return session.used; }));
}

}  // namespace

void PublishAdminSessions(const admin::KeptSessions &kept) { PublishedSessions().Publish(kept); }

admin::KeptSessions TakeKeptSessions() {
  admin::KeptSessionsBuffer text{};
  const card::ReplacedRead read = card::ReadReplaced(kSessionsPath, text);
  if (read.absent) {
    return {};
  }
  if (!card::RemoveReplaced(kSessionsPath)) {
    LogLine(kAdminLogSource, LogWarning) << "Cannot remove " << PRVSLY_ADMIN_SESSIONS_FILE << ", so every browser signs in again";
    return {};
  }
  if (!read.opened || read.truncated) {
    LogLine(kAdminLogSource, LogWarning) << "Cannot read " << PRVSLY_ADMIN_SESSIONS_FILE << " whole, so every browser signs in again";
    return {};
  }
  const admin::KeptSessions kept = admin::ReadKeptSessions({text.data(), read.length}, Seconds(ClockNow()));
  LogLine(kAdminLogSource, LogNotice) << "Took back " << CountKept(kept) << " sessions the restart kept";
  return kept;
}

}  // namespace prvsly

int prvsly_admin_keep_sessions() {
  const std::optional<prvsly::admin::KeptSessions> published = prvsly::PublishedSessions().Read();
  if (!published) {
    return 0;
  }
  prvsly::admin::KeptSessionsBuffer buffer{};
  const prvsly::admin::KeptSessionsText written = prvsly::admin::WriteKeptSessions(*published, Seconds(ClockNow()), buffer);
  if (written.sessions == 0) {
    return 0;
  }
  if (!prvsly::card::WriteReplaced(prvsly::kSessionsPath, written.text)) {
    return -1;
  }
  return static_cast<int>(written.sessions);
}
