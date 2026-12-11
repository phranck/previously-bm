/**
 * @file open_file.hpp
 * @brief A file opened through C's stdio, closed once, when its owner is done
 *        with it or ends.
 *
 * The Control Board's Wi-Fi file (`interface/f12/wifi_file.cpp`), the time zone
 * written into a NeXT disk image (`emulator/previous/machine/guest_zone.cpp`)
 * and a blank disk image (`emulator/previous/machine/blank_disks.cpp`) are
 * each read or written through one. It needs nothing but the C library's
 * stdio, which the Pi has from newlib and the host from its system, so
 * `core/storage/open_file_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_OPEN_FILE_HPP_
#define PRVSLY_CORE_STORAGE_OPEN_FILE_HPP_

#include "core/memory/owner.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

namespace prvsly {

/** @brief What a file is opened for, which decides stdio's mode. */
enum class FileUse : std::uint8_t {
  /// Read as it is, from its start: stdio's `"rb"`. A file that isn't there
  /// doesn't open. The default, `FileUse{}`.
  Read,
  /// Written whole, in place of what it held: stdio's `"wb"`. A file that
  /// isn't there is made; one in a folder that isn't there doesn't open.
  Write,
  /// Read and changed in place, its length kept: stdio's `"rb+"`, as Previous
  /// opens a disk the NeXT writes to. A file that isn't there doesn't open.
  Update,
};

/**
 * @brief A file opened through C's stdio, for as long as this lives.
 *
 * It opens in the constructor and closes once: in `Close()`, which says
 * whether what was written reached the file, or else at its end, where a
 * failure has nobody left to hear of it. A writer that has to know calls
 * `Close()`. Each call on a file that didn't open or is closed does nothing
 * and fails.
 */
class OpenFile final {
public:
  /**
   * @brief Opens a file.
   * @param path Its path, not `NULL`.
   * @param use What for: `FileUse::Read`, `FileUse::Write` or
   *        `FileUse::Update`, each with the mode and the rules its
   *        enumerator names.
   */
  OpenFile(const char *path, FileUse use);

  OpenFile(const OpenFile &) = delete;
  OpenFile &operator=(const OpenFile &) = delete;
  OpenFile(OpenFile &&) = delete;
  OpenFile &operator=(OpenFile &&) = delete;

  /** @brief Closes the file, unless `Close()` did. */
  ~OpenFile();

  /**
   * @brief Whether the file is open.
   * @return `true` from a successful open until it closes; `false` if it
   *         didn't open, because it or its folder isn't there or the system
   *         refused it, and once it is closed.
   */
  [[nodiscard]] bool IsOpen() const { return m_File != nullptr; }

  /**
   * @brief Reads from where the file is.
   * @param out Where its bytes go, any size.
   * @return The bytes read, from `0` to the size of @p out: fewer where the
   *         file ends first or the read fails, and `0` for a file that isn't
   *         open.
   */
  [[nodiscard]] std::size_t Read(std::span<std::byte> out);

  /**
   * @brief Writes at where the file is.
   * @param data The bytes, any number.
   * @return `true` once stdio took all of them; `false` where it took fewer
   *         or the file isn't open. They reach the file when it closes.
   */
  [[nodiscard]] bool Write(std::span<const std::byte> data);

  /**
   * @brief Moves to a place in the file, where the next read or write starts.
   * @param offset The place in bytes from the file's start, any; a place
   *        larger than the system's `off_t` holds is refused.
   * @return `true` once there; `false` for a place refused or a file that
   *         isn't open.
   */
  [[nodiscard]] bool Seek(std::uint64_t offset);

  /**
   * @brief Closes the file, which pushes what was written out to it.
   * @return `true` once it is closed; `false` where it wasn't open, or the
   *         system refused what was left to write.
   */
  bool Close();

private:
  /// The open file; `nullptr` if it didn't open, and once it is closed.
  gsl::owner<std::FILE *> m_File = nullptr;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_STORAGE_OPEN_FILE_HPP_
