/**
 * @file disc_store.hpp
 * @brief Where the admin keeps the CD images it downloads for the software catalog: the folder the Discs folder of the File Viewer shows.
 *
 * The download knows nothing of the card. A board hands it a store: the Pi
 * keeps the images in `/disks/discs`, the tests keep them in memory. An image
 * arrives under a name of its own, `<identifier>.iso.part`, which no slot
 * offers, and becomes `<identifier>.iso` only once it is whole.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_DISC_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_DISC_STORE_HPP_

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief What came of deleting a file of the folder (`DiscStore::Remove()`). */
enum class DiscRemoval : std::uint8_t {
  kRemoved,  ///< The file was there and is gone.
  kAbsent,   ///< No file of that name was there, and nothing changed.
  kFailed,   ///< The file is there and the store would not delete it, or the name makes no path.
};

/** @brief The folder downloaded CD images land in, and the one image being written. */
class DiscStore {
public:
  DiscStore() = default;
  DiscStore(const DiscStore &) = delete;
  DiscStore &operator=(const DiscStore &) = delete;
  DiscStore(DiscStore &&) = delete;
  DiscStore &operator=(DiscStore &&) = delete;
  virtual ~DiscStore() = default;

  /**
   * @brief Whether an image is in the folder.
   * @param name Its file name, such as `nextstep-3.3-developer.iso`.
   * @return `true` where a file of that name is there.
   */
  [[nodiscard]] virtual bool Has(std::string_view name) = 0;

  /**
   * @brief The free bytes where the images land.
   * @return The bytes; none where they cannot be told.
   */
  [[nodiscard]] virtual std::optional<std::uint64_t> Room() = 0;

  /**
   * @brief Starts writing a file, empty, in place of any of that name; one file is written at a time.
   * @param name Its file name.
   * @return `true` once it is open; `false` where it cannot be made.
   */
  [[nodiscard]] virtual bool Begin(std::string_view name) = 0;

  /**
   * @brief Appends bytes to the file `Begin()` opened.
   * @param bytes All of them.
   * @return `true` once they are written; `false` where they could not be, or nothing is open.
   */
  [[nodiscard]] virtual bool Write(std::span<const std::uint8_t> bytes) = 0;

  /**
   * @brief Closes the file `Begin()` opened and gives it its final name, in place of any file of that name.
   * @param written The name it was written under.
   * @param kept The name it keeps.
   * @return `true` once it is there under @p kept; `false` where it could not be closed or renamed, and it is then deleted.
   */
  [[nodiscard]] virtual bool Keep(std::string_view written, std::string_view kept) = 0;

  /**
   * @brief Closes the file `Begin()` opened, where one is open, and deletes it.
   * @param written The name it was written under.
   */
  virtual void Drop(std::string_view written) = 0;

  /**
   * @brief Deletes every file of the folder whose name ends in a suffix: what a download left that ended with the admin.
   * @param suffix The suffix, such as `.part`.
   */
  virtual void ClearEnding(std::string_view suffix) = 0;

  /**
   * @brief Deletes one file of the folder: what the test loop asks for, so a check leaves no image it downloaded (`TestRoutes` in `interface/admin-test/test_routes.hpp`).
   * @param name Its file name, which the caller has checked names a file in the folder and nothing outside it.
   * @return What came of it.
   */
  [[nodiscard]] virtual DiscRemoval Remove(std::string_view name) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_DISC_STORE_HPP_
