/**
 * @file card_software_store.hpp
 * @brief The software catalog's file of changes and its kept covers, on the card.
 *
 * The file of changes is `previously-software.json` at the card's root. It is
 * replaced whole through `card::WriteReplaced()`, so a power cut leaves the old
 * text or the new one. The covers are files in `previously-covers` at the
 * card's root, each named `KeptCoverName()` of its entry. Only the admin writes
 * either, so reading a cover takes no turn at the files the emulator writes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SOFTWARE_CARD_SOFTWARE_STORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SOFTWARE_CARD_SOFTWARE_STORE_HPP_

#include "interface/admin-software/software_store.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly {

/// The file of changes to the software catalog: `"/previously-software.json"`, at the card's root.
inline constexpr std::string_view kCardSoftwarePath = "/previously-software.json";

/// The folder the covers are kept in: `"/previously-covers"`, at the card's root. #603's fetch writes into it.
inline constexpr std::string_view kCardCoversFolder = "/previously-covers";

/** @brief The software catalog's file of changes and covers, on the card. */
class CardSoftwareStore final : public admin::SoftwareStore {
public:
  /** @brief A store over the card. */
  CardSoftwareStore() = default;

  /**
   * @brief Reads the file of changes whole.
   * @param text Where its text goes; replaced only when the outcome is `kFound`.
   * @return `kAbsent` where the card has no such file; `kFailed` where it is there and cannot be read whole, or holds more than `admin::kSoftwareFileBytesMax` bytes; `kFound` otherwise.
   */
  [[nodiscard]] admin::ReadOutcome ReadCatalog(std::string &text) override;

  /**
   * @brief Replaces the file of changes on the card.
   * @param text The new text, at most `admin::kSoftwareFileBytesMax` bytes.
   * @return `true` once the new file is in place; `false` if the text is too long or the card refuses a step.
   */
  [[nodiscard]] bool ReplaceCatalog(std::string_view text) override;

  /**
   * @brief Reads a kept cover from `kCardCoversFolder`.
   * @param name What it is kept as.
   * @param bytes Where its bytes go: as many of its first bytes as fit.
   * @return How many bytes went into @p bytes; none where the card has no such file, it is a folder, or it cannot be read.
   */
  [[nodiscard]] std::optional<std::size_t> ReadCover(std::string_view name, std::span<std::uint8_t> bytes) override;

  /**
   * @brief Deletes every file in `kCardCoversFolder` whose name `admin::IsKeptCoverOf()` the identifier. A file the card will not delete stays.
   * @param identifier The entry's identifier.
   */
  void ForgetCovers(std::string_view identifier) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SOFTWARE_CARD_SOFTWARE_STORE_HPP_
