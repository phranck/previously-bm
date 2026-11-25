/**
 * @file software_store.hpp
 * @brief Where the admin keeps what is changed in the software catalog, and the covers kept for it.
 *
 * The routes know nothing of the card. A board hands them a store: the Pi
 * keeps the file of changes and the covers on the card, a desktop keeps them
 * in memory. The file is replaced whole, so a power cut leaves the old text
 * or the new one.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_STORE_HPP_

#include "interface/admin-frame/read_outcome.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief The place the file of changes and the covers are kept. */
class SoftwareStore {
public:
  SoftwareStore() = default;
  SoftwareStore(const SoftwareStore &) = delete;
  SoftwareStore &operator=(const SoftwareStore &) = delete;
  SoftwareStore(SoftwareStore &&) = delete;
  SoftwareStore &operator=(SoftwareStore &&) = delete;
  virtual ~SoftwareStore() = default;

  /**
   * @brief Reads the file of changes whole.
   * @param text Where its text goes; replaced only when the outcome is `kFound`.
   * @return `kAbsent` where nothing was ever changed; `kFailed` where it is there and cannot be read, or holds more than `kSoftwareFileBytesMax` bytes; `kFound` otherwise.
   */
  [[nodiscard]] virtual ReadOutcome ReadCatalog(std::string &text) = 0;

  /**
   * @brief Replaces the file of changes with new text, so a failure leaves the old text in place.
   * @param text The new text, at most `kSoftwareFileBytesMax` bytes.
   * @return `true` once the new text is in place; `false` if the store could not write it.
   */
  [[nodiscard]] virtual bool ReplaceCatalog(std::string_view text) = 0;

  /**
   * @brief Reads a kept cover.
   * @param name What it is kept as, `KeptCoverName()` of its entry.
   * @param bytes Where its bytes go: as many of its first bytes as fit.
   * @return How many bytes went into @p bytes, all of them for a cover that fits and `bytes.size()` for one that fills it or is larger; none where no cover is kept under @p name or it cannot be read.
   */
  [[nodiscard]] virtual std::optional<std::size_t> ReadCover(std::string_view name, std::span<std::uint8_t> bytes) = 0;

  /**
   * @brief Deletes every cover kept for an entry, as the Python admin's `covers.forget()`: those whose names `IsKeptCoverOf()` the identifier. A cover that cannot be deleted stays, and is never served for another entry, since its name holds the identifier.
   * @param identifier The entry's identifier.
   */
  virtual void ForgetCovers(std::string_view identifier) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_STORE_HPP_
