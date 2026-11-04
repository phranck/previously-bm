/**
 * @file starts_file.cpp
 * @brief The admin's start counter on the card: see `starts_file.hpp`, and
 *        `host/admin.h` for the F12 menu's call.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/starts_file.hpp"

#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/settings/settings.h"
#include "host/admin.h"
#include "interface/admin-frame/start_guard.hpp"

#include <array>
#include <optional>
#include <string_view>

namespace prvsly {

namespace {

/// The counter file's path on the card: `"/previously-admin.starts"`, `PRVSLY_ADMIN_STARTS_FILE` in the card's root.
constexpr std::string_view kStartsPath = "/" PRVSLY_ADMIN_STARTS_FILE;

}  // namespace

unsigned ReadAdminStarts() {
  std::array<char, admin::kStartsTextBytesMax> text{};
  const card::ReplacedRead read = card::ReadReplaced(kStartsPath, text);
  if (read.absent) {
    return admin::StartsRead(std::nullopt);
  }
  // A file that cannot be opened reads as an empty text, which is no count.
  return admin::StartsRead(read.opened && !read.truncated ? std::string_view{text.data(), read.length} : std::string_view{});
}

bool CardStartsFile::Replace(std::string_view text) { return card::WriteReplaced(kStartsPath, text); }

bool WriteAdminStarts(unsigned starts) {
  std::array<char, admin::kStartsTextBytesMax> text{};
  const std::string_view line = admin::StartsText(starts, text);
  CardStartsFile file;
  return !line.empty() && file.Replace(line);
}

}  // namespace prvsly

unsigned prvsly_admin_starts() { return prvsly::ReadAdminStarts(); }

int prvsly_admin_reset_starts() {
  prvsly::CardStartsFile file;
  return prvsly::admin::ResetAdminStarts(file) ? 1 : 0;
}
