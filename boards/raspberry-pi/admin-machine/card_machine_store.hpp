/**
 * @file card_machine_store.hpp
 * @brief The two files of the machine's configuration, kept on the card: `previous.cfg` and the configurations somebody saved.
 *
 * `previous.cfg` is at the card's root where `PRVSLY_NEXT_CONFIG_FILE` names it, the same place the emulator reads it at start. The saved configurations are in `previously-machines.json` at the root. Both are replaced whole through `card::WriteReplaced()`, so a power cut leaves the old text or the new one, and both are read and written holding the turn at the files the emulator writes too (`core/storage/shared_files.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_MACHINE_CARD_MACHINE_STORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_MACHINE_CARD_MACHINE_STORE_HPP_

#include "core/settings/settings.h"
#include "interface/admin-machine/machine_store.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly {

/// `previous.cfg` on the card: `"/previous.cfg"`, `PRVSLY_NEXT_CONFIG_FILE` at the card's root, where the emulator reads it. The admin's file routes send and replace it as well (`CardListedFileStore`).
inline constexpr std::string_view kCardEmulatorConfigPath = "/" PRVSLY_NEXT_CONFIG_FILE;

/// The configurations somebody saved: `"/previously-machines.json"`, at the card's root. The admin's file routes send and replace it as well.
inline constexpr std::string_view kCardSavedMachinesPath = "/previously-machines.json";

/** @brief The configuration files on the card, read and replaced through the admin's machine store. */
class CardMachineStore final : public admin::MachineStore {
public:
  /** @brief A store over the card. */
  CardMachineStore() = default;

  /**
   * @brief Reads one file from the card.
   * @param file Which file.
   * @param text Where its bytes go, replaced only where the file is found.
   * @return `kFound` once the whole file is read, `kAbsent` where the card has no such file, and `kFailed` where it is there and cannot be read whole.
   */
  [[nodiscard]] admin::ReadOutcome Read(admin::StoredFile file, std::string &text) override;

  /**
   * @brief Replaces one file on the card.
   * @param file Which file.
   * @param text The new bytes, at most `admin::kStoredBytesMax`.
   * @return `true` once the new file is in place; `false` if the text is too long or the card refuses a step.
   */
  [[nodiscard]] bool Replace(admin::StoredFile file, std::string_view text) override;

  /**
   * @brief Replaces one file on the card only where it still holds what was read, through `card::ReplaceIfUnchanged()`.
   * @param file Which file.
   * @param change The file's text as `Read()` found it, and the new bytes, at most `admin::kStoredBytesMax`.
   * @return `Replacement::kReplaced` once the new file is in place; `kChanged` where the card's file holds anything else now; `kFailed` if the new text is too long or the card refuses a step.
   */
  [[nodiscard]] Replacement ReplaceIfUnchanged(admin::StoredFile file, const TextChange &change) override;

  /**
   * @brief When one file on the card was last written.
   *
   * FAT keeps the time in local time, as Circle's clock gave it when the file
   * was written (`get_fattime()` in Circle's FatFs glue), and the C library's
   * `mktime()` turns it back with the same time zone, its daylight saving
   * included (`SetTimeZone()` in `boards/raspberry-pi/network/clock.hpp`
   * gives both the zone).
   *
   * @param file Which file.
   * @return Seconds since 1970-01-01 00:00 UTC; none where the card has no such file, and where its time is unknown, as for a file written before the clock was set from the network.
   */
  [[nodiscard]] std::optional<std::int64_t> ChangedAt(admin::StoredFile file) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_MACHINE_CARD_MACHINE_STORE_HPP_
