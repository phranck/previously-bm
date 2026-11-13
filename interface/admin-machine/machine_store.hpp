/**
 * @file machine_store.hpp
 * @brief Where the admin keeps the two files of the machine's configuration: the emulator's `previous.cfg` and the configurations somebody saved.
 *
 * The routes know nothing of the card. A board hands them a store: the Pi keeps both files on the card, a desktop keeps them in memory. Each file is replaced whole, so a power cut leaves the old text or the new one.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_STORE_HPP_

#include "core/storage/shared_files.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The most bytes of one stored file the store reads: `65536`, the same as the saved configurations may hold.
inline constexpr std::size_t kStoredBytesMax = std::size_t{64} * 1024;

/** @brief Which of the two files a store holds. */
enum class StoredFile : std::uint8_t {
  kEmulatorConfig,  ///< The emulator's `previous.cfg`, which Previous reads when the NeXT starts.
  kSavedMachines,   ///< The configurations somebody saved, which only the admin reads.
};

/** @brief What a read of a stored file found. */
enum class ReadOutcome : std::uint8_t {
  kFound,   ///< The file was read whole into the text.
  kAbsent,  ///< There is no such file, which is not an error: the text is left as it was.
  kFailed,  ///< The file is there and could not be read whole, so the text is left as it was.
};

/** @brief The place the two files are kept. */
class MachineStore {
public:
  MachineStore() = default;
  MachineStore(const MachineStore &) = delete;
  MachineStore &operator=(const MachineStore &) = delete;
  MachineStore(MachineStore &&) = delete;
  MachineStore &operator=(MachineStore &&) = delete;
  virtual ~MachineStore() = default;

  /**
   * @brief Reads one file whole.
   * @param file Which file.
   * @param text Where its text goes; replaced only when the outcome is `kFound`.
   * @return What the read found.
   */
  [[nodiscard]] virtual ReadOutcome Read(StoredFile file, std::string &text) = 0;

  /**
   * @brief Replaces one file with new text, so a failure leaves the old text in place.
   * @param file Which file.
   * @param text The new text, at most `kStoredBytesMax` bytes.
   * @return `true` once the new text is in place; `false` if the store could not write it.
   */
  [[nodiscard]] virtual bool Replace(StoredFile file, std::string_view text) = 0;

  /**
   * @brief Replaces one file with new text only where it still holds what the caller read, as one step that no other writer of the file comes between.
   *
   * The emulator writes `previous.cfg` too, so a text worked out from a read and written back without this could write over the emulator's save in between.
   *
   * @param file Which file.
   * @param was The file's text as the caller's `Read()` found it.
   * @param text The new text, at most `kStoredBytesMax` bytes.
   * @return `Replacement::kReplaced` once the new text is in place; `kChanged` where the file holds anything other than @p was now, and is left as it is; `kFailed` where the store could not read or write it.
   */
  [[nodiscard]] virtual Replacement ReplaceIfUnchanged(StoredFile file, std::string_view was, std::string_view text) = 0;

  /**
   * @brief When one file was last written, which the status answers as `file.changed_at` for `previous.cfg`.
   * @param file Which file.
   * @return Seconds since 1970-01-01 00:00 UTC; none where the file is absent or the store does not know its time.
   */
  [[nodiscard]] virtual std::optional<std::int64_t> ChangedAt(StoredFile file) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_STORE_HPP_
