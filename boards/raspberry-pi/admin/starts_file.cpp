/**
 * @file starts_file.cpp
 * @brief The admin's start counter on the card: see `starts_file.hpp`, and
 *        `host/admin.h` for the Control Board's call.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/starts_file.hpp"

#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/settings/settings.h"
#include "host/admin.h"
#include "interface/admin-frame/start_guard.hpp"

#include <array>
#include <atomic>
#include <optional>
#include <string_view>

namespace prvsly {

namespace {

/// The counter file's path on the card: `"/previously-admin.starts"`, `PRVSLY_ADMIN_STARTS_FILE` in the card's root.
constexpr std::string_view kStartsPath = "/" PRVSLY_ADMIN_STARTS_FILE;

#if PRVSLY_TEST_API
/**
 * @brief Whether the next `prvsly_admin_reset_starts()` leaves the count as it is.
 *
 * The admin's task sets it and the emulator's core takes it down, so it is atomic. `prvsly_admin_reset_starts()` is a
 * C call without a context, so the one flag lives here, in this function alone.
 *
 * @return The flag: `true` from `KeepAdminStartsAtNextReset()` until that reset, `false` at the start.
 */
std::atomic<bool> &KeepStartsAtNextReset() {
  static std::atomic<bool> keep{false};
  return keep;
}
#endif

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
  CardStartsFile file;
  return admin::WriteStarts(file, starts);
}

#if PRVSLY_TEST_API
unsigned KeepAdminStartsAtNextReset() {
  KeepStartsAtNextReset().store(true, std::memory_order_release);
  return ReadAdminStarts();
}
#endif

}  // namespace prvsly

unsigned prvsly_admin_starts() { return prvsly::ReadAdminStarts(); }

int prvsly_admin_reset_starts() {
#if PRVSLY_TEST_API
  // The count stays as the test route asked, and the reset counts as done, so the emulator logs no refusal of the card.
  if (prvsly::KeepStartsAtNextReset().exchange(false, std::memory_order_acq_rel)) {
    return 1;
  }
#endif
  prvsly::CardStartsFile file;
  return prvsly::admin::ResetAdminStarts(file) ? 1 : 0;
}
