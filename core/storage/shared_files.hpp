/**
 * @file shared_files.hpp
 * @brief The turn at the files on the card that both the admin and the
 *        emulator write.
 *
 * The admin and the emulator, with its Control Board, both write
 * `/previously.cfg`, `/previous.cfg`, `/wpa_supplicant.conf` and the admin's
 * start counter. Each side holds this one turn around its whole sequence on
 * any of them: a read, the comparison after it and the write that depends on
 * it, or a write and the rename that puts it in place. So neither side reads
 * a file the other has half written, removes one the other has open, or
 * writes between the other's read and its write.
 *
 * `card::ReadReplaced()`, `card::WriteReplaced()` and
 * `card::ReplaceIfUnchanged()` take it for every file the Pi replaces whole
 * (`boards/raspberry-pi/storage/replaced_file.hpp`). The emulator takes it
 * where Previous reads and writes `previous.cfg` itself
 * (`emulator/previous/machine/machine_settings.cpp`, `previous_run.cpp`), and
 * the menu around the Wi-Fi file (`interface/f12/wifi_file.cpp`).
 *
 * Both sides wait for it by spinning (`Turn::Take()` in
 * `core/concurrency/turn.hpp`). A holder never yields while it has the turn,
 * since Circle is built without `NO_BUSY_WAIT` and its SD card drivers wait
 * without yielding. So no task waits for the turn on the core of a holder
 * that has not finished. A holder never takes it a second time, which would
 * spin for ever.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_SHARED_FILES_HPP_
#define PRVSLY_CORE_STORAGE_SHARED_FILES_HPP_

#include <atomic>
#include <cstdint>
#include <string_view>

namespace prvsly {

/** @brief What a replacement did that compares the file with an earlier read first, holding the turn across both. */
enum class Replacement : std::uint8_t {
  kReplaced,  ///< The file still held what the caller read, and holds the new text now.
  kChanged,   ///< Another writer changed the file since the caller read it, so it was left as it is.
  kFailed,    ///< The file could not be read or written, and holds what it held.
};

/** @brief A file's content as a caller read it, and what the caller replaces it with only while the file still holds that. */
struct TextChange {
  std::string_view was{};      ///< The content as the caller read it; empty by default, an empty file.
  std::string_view becomes{};  ///< The content the file is to hold instead; empty by default, an empty file.
};

/**
 * @brief The flag that is set while one side has the turn at the shared files.
 * @return The one flag, clear while nobody has the turn, which every holder
 *         takes with `Turn::Take()` and gives back as its `Turn` ends.
 */
[[nodiscard]] std::atomic_flag &SharedFilesTurn();

}  // namespace prvsly

#endif  // PRVSLY_CORE_STORAGE_SHARED_FILES_HPP_
