/**
 * @file card_machine_store.cpp
 * @brief The configuration files on the card: see `card_machine_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-machine/card_machine_store.hpp"

#include "boards/raspberry-pi/storage/card.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/storage/fat_stamp.hpp"

#include <ctime>
#include <vector>

namespace prvsly {

namespace {

constexpr int kTmFirstYear = 1900;  ///< The year `std::tm::tm_year` counts from: `1900`, its `0`.
constexpr std::time_t kMktimeFailed = -1;  ///< What `std::mktime()` answers for a time it cannot give as seconds: `-1`.

/**
 * @brief The card path of a stored file.
 * @param file Which file.
 * @return Its path from the card's root.
 */
std::string_view PathOf(admin::StoredFile file) {
  switch (file) {
    case admin::StoredFile::kEmulatorConfig:
      return kCardEmulatorConfigPath;
    case admin::StoredFile::kSavedMachines:
      return kCardSavedMachinesPath;
  }
  return kCardEmulatorConfigPath;
}

}  // namespace

admin::ReadOutcome CardMachineStore::Read(admin::StoredFile file, std::string &text) {
  std::vector<char> buffer(admin::kStoredBytesMax);
  const card::ReplacedRead read = card::ReadReplaced(PathOf(file), buffer);
  if (read.absent) {
    return admin::ReadOutcome::kAbsent;
  }
  if (!read.opened || read.truncated) {
    return admin::ReadOutcome::kFailed;
  }
  text.assign(buffer.data(), read.length);
  return admin::ReadOutcome::kFound;
}

bool CardMachineStore::Replace(admin::StoredFile file, std::string_view text) {
  if (text.size() > admin::kStoredBytesMax) {
    return false;
  }
  return card::WriteReplaced(PathOf(file), text);
}

Replacement CardMachineStore::ReplaceIfUnchanged(admin::StoredFile file, const TextChange &change) {
  if (change.becomes.size() > admin::kStoredBytesMax) {
    return Replacement::kFailed;
  }
  return card::ReplaceIfUnchanged(PathOf(file), change);
}

std::optional<std::int64_t> CardMachineStore::ChangedAt(admin::StoredFile file) {
  card::Entry entry;
  if (card::Stat(PathOf(file), &entry) != card::Result::Ok || entry.modified.year == 0) {
    return std::nullopt;
  }
  const CardTime &modified = entry.modified;
  std::tm local{};
  local.tm_year = modified.year - kTmFirstYear;
  local.tm_mon = modified.month - 1;  // `tm_mon` counts from `0`, FAT's month from `1`
  local.tm_mday = modified.day;
  local.tm_hour = modified.hour;
  local.tm_min = modified.minute;
  local.tm_sec = modified.second;
  local.tm_isdst = -1;  // the zone's rule says whether summer time was on (`TimeZoneRule()`)
  const std::time_t seconds = std::mktime(&local);
  if (seconds == kMktimeFailed) {
    return std::nullopt;
  }
  return static_cast<std::int64_t>(seconds);
}

}  // namespace prvsly
