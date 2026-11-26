/**
 * @file card.hpp
 * @brief The card's files and folders on the Pi, through FatFs.
 *
 * The card is the medium the Pi started from: its SD card, a Compute
 * Module's eMMC, or a USB stick or SSD (`card_devices.hpp`). This is for the
 * kernel's own files (the settings, the log), the network's look at its
 * Wi-Fi files (`boards/raspberry-pi/network/link.cpp`) and the admin's card
 * stores (`boards/raspberry-pi/admin*`). A path here is a path on the card,
 * from its root (`"/disks/a.img"`); the card's volume (`Volume()`) is added
 * here, which is the one place that names it. The emulator's files go
 * through the C library (circle-newlib), whose paths carry no volume and so
 * reach FatFs's current drive, which `Mount()` sets to the card. FatFs is
 * built with `FF_FS_REENTRANT`, so these calls are safe on every core; each
 * waits while another core is in FatFs. That wait spins, so once the
 * emulator runs, core 0's calls run on core 3 while core 0 yields to its
 * other tasks (`boards/raspberry-pi/circle/card_core_call.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_HPP_

#include "boards/raspberry-pi/storage/card_devices.hpp"
#include "core/storage/fat_stamp.hpp"

#include <fatfs/ff.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// `PRVSLY_TEST_API`, which `scripts/build/kernel.mk` writes into `build/<board>/prvsly_test_api.h`: `1` declares the hold of the card at the end of this file, `0` leaves it out.
#ifndef PRVSLY_TEST_API
#include "prvsly_test_api.h"
#endif

namespace prvsly::card {

/// The longest name of a file or folder: `255` characters, FatFs's long
/// file names. `Entry::name` holds that many and a NUL.
inline constexpr std::size_t kNameLengthMax = 255;
/// The longest path with its volume and NUL: `640` bytes, with room for a
/// suffix such as `kNewSuffix` (`replaced_file.hpp`) beside a file being replaced. A longer path
/// makes every call here answer `Result::Invalid`; the network and the admin's
/// card stores size their paths with the volume by it.
inline constexpr std::size_t kPathBytes = 640;

/** @brief What a call did, from FatFs's result. */
enum class Result {
  /// It worked: FatFs's `FR_OK`.
  Ok,
  /// Anything else: a read or write error, the card full, no memory, or a
  /// write the card took only part of.
  Error,
  /// No such file, or a folder on the way is missing: `FR_NO_FILE` and
  /// `FR_NO_PATH`. `WriteReplaced()` takes it as an old file already gone.
  NotFound,
  /// The destination exists: `FR_EXIST`, as `Rename()` onto a taken name.
  Exists,
  /// A folder isn't empty, or the file is read-only or in use: `FR_DENIED`,
  /// `FR_WRITE_PROTECTED` and `FR_LOCKED`.
  Denied,
  /// A bad name, or a path too long: `FR_INVALID_NAME`, a path beyond
  /// `kPathBytes`, and a `File` call while no file is open.
  Invalid,
};

/** @brief How `File::Open()` opens a file. */
enum class Mode {
  /// An existing file, for reading: `FA_READ`. The settings are read this
  /// way.
  Read,
  /// The file created, or emptied if it exists: `FA_WRITE` and
  /// `FA_CREATE_ALWAYS`. The settings' new file is written this way, and a
  /// log file past its limit is started again.
  Write,
  /// The file created if need be, written at its end: `FA_WRITE` and
  /// `FA_OPEN_APPEND`. The log file is opened this way.
  Append,
};

/** @brief A file or folder, as `Stat()` and `List()` find it. */
struct Entry {
  /// Its name and a NUL, as the card stores it (CP850 beyond ASCII), cut to
  /// `kNameLengthMax` characters; empty by default.
  std::array<char, kNameLengthMax + 1> name{};
  /// Its bytes, `0` to `4294967295`; `0` for a folder, and by default.
  std::uint32_t size = 0;
  /// Whether it is a folder; `false` by default.
  bool folder = false;
  /// When it was last written, in local time; year `0`, the default, if
  /// unknown. The admin's saved machines are dated by it
  /// (`boards/raspberry-pi/admin-machine/card_machine_store.cpp`).
  CardTime modified;
};

/** @brief The card's size and its free space, as the admin shows them (`boards/raspberry-pi/admin/pi_board_source.cpp`). */
struct Space {
  /// All of it, in KB of `1024` bytes: its clusters but the first two
  /// entries of the allocation table; `0` by default.
  std::uint64_t total_kb = 0;
  /// What is free, in KB of `1024` bytes; `0` by default.
  std::uint64_t free_kb = 0;
};

/**
 * @brief Mounts a storage's volume as the card, now rather than on first
 *        use; core 0, at start, once the storage's device is up and before
 *        the other cores run.
 *
 * The kernel tries each storage `DevicesToTry()` names until one mounts
 * (`Kernel::OpenCard` in `boards/raspberry-pi/kernel/pi_kernel.cpp`), before
 * it reads the settings, and stops its start if none does. From then on
 * every call here, and every path of the C library without a volume, reaches
 * that storage's volume.
 *
 * @param file_system FatFs's state for the volume, which lives as long as
 *        the Pi runs. A failed mount leaves it unregistered, so the next
 *        storage can take it.
 * @param device The storage; its volume (`VolumeOf()`) becomes `Volume()`
 *        and FatFs's current drive.
 * @return `Result::Ok`, or why not.
 */
Result Mount(FATFS &file_system, Device device);

/**
 * @brief The card's volume, as FatFs names it in a path, as in
 *        `"USB:/previously.cfg"`.
 *
 * Every call here puts it in front of its path (`VolumePath()`), and the
 * network hands Circle's Wi-Fi its files with it.
 *
 * @return The volume of the storage `Mount()` was last given: `kSdVolume`
 *         or `kUsbVolume`; `kSdVolume` before the first `Mount()`.
 */
const char *Volume();

/** @brief A file on the card; closed when it goes. */
class File {
public:
  File() = default;
  File(const File &) = delete;
  File &operator=(const File &) = delete;
  File(File &&) = delete;
  File &operator=(File &&) = delete;
  /** @brief Closes the file if it is open; what `Close()` would report is lost. */
  ~File();

  /**
   * @brief Opens a file, closing the one this held.
   * @param path Its path on the card, from its root.
   * @param mode How, as `Mode` says.
   * @return `Result::Ok`, or why not; `Result::Invalid` for a path beyond
   *         `kPathBytes` with the volume. The file is closed unless it is
   *         `Ok`.
   */
  Result Open(std::string_view path, Mode mode);

  /**
   * @brief Whether a file is open.
   * @return `true` from a successful `Open()` until `Close()`; `false`
   *         otherwise.
   */
  [[nodiscard]] bool IsOpen() const { return m_bOpen; }

  /**
   * @brief Reads from where the file stands, and moves on by what came.
   * @param buffer Where the bytes go, any size; up to the largest `UINT` of
   *        them are read.
   * @param read Set to how many came, from `0` to the buffer's size; `0` at
   *        the file's end and while no file is open.
   * @return `Result::Ok`, or why not; `Result::Invalid` while no file is
   *         open.
   */
  Result Read(std::span<char> buffer, std::size_t &read);

  /**
   * @brief Writes where the file stands, and moves on by what went.
   * @param bytes What to write, up to the largest `UINT` of them.
   * @return `Result::Ok` once all of it is written; `Result::Error` if the
   *         card took less, which means it is full; `Result::Invalid` while no
   *         file is open or for more bytes than a `UINT` counts.
   */
  Result Write(std::span<const char> bytes);

  /**
   * @brief Moves to a place in the file, for the next `Read()` or `Write()`.
   *
   * The admin reads the few bytes that tell an ISO 9660 disc this way
   * (`boards/raspberry-pi/admin-disks`).
   *
   * @param offset The place, in bytes from the file's start, as FatFs's
   *        `f_lseek()` takes it.
   * @return `Result::Ok`, or why not; `Result::Invalid` while no file is open.
   */
  Result Seek(std::uint64_t offset);

  /**
   * @brief How large the file is.
   * @return Its bytes, from `0` up; `0` while no file is open. The log
   *         starts a file larger than 1 MiB again.
   */
  [[nodiscard]] std::uint32_t Size() const;

  /**
   * @brief Whether the file stands at its end.
   * @return `true` if it does, and while no file is open; `false` if more
   *         is left to read. The settings use it to tell a file larger than
   *         their buffer.
   */
  [[nodiscard]] bool AtEnd() const;

  /**
   * @brief Pushes what was written so far to the card.
   * @return `Result::Ok`, or why not; `Result::Invalid` while no file is
   *         open.
   */
  Result Sync();

  /**
   * @brief Closes the file, which is closed afterwards whatever the result.
   * @return `Result::Ok` when everything written reached the card;
   *         `Result::Invalid` while no file is open.
   */
  Result Close();

private:
  FIL m_File{};          ///< FatFs's file; all `0` while none was opened.
  bool m_bOpen = false;  ///< Whether `m_File` is open; `false` at the start.
};

/**
 * @brief Finds a file or folder.
 * @param path Its path on the card. The root itself is none FatFs can find.
 * @param entry Where what was found goes; `nullptr` if only whether
 *        matters.
 * @return `Result::Ok` if it exists, `Result::NotFound` if not, or why not.
 */
Result Stat(std::string_view path, Entry *entry);

/**
 * @brief Moves a file or folder within the card.
 * @param from Its path.
 * @param to Its new path, which must not exist, else `Result::Exists`; a
 *        change of case alone is allowed.
 * @return `Result::Ok`, or why not.
 */
Result Rename(std::string_view from, std::string_view to);

/**
 * @brief Deletes a file or an empty folder.
 * @param path Its path.
 * @return `Result::Ok`, `Result::NotFound` if there is none, `Result::Denied`
 *         for a folder that isn't empty, or why not.
 */
Result Remove(std::string_view path);

/**
 * @brief Makes a folder.
 * @param path Its path; the folders on the way have to exist.
 * @return `Result::Ok` if it was made or already exists, or why not.
 */
Result MakeFolder(std::string_view path);

/** @brief Receives each entry `List()` finds. */
class ListVisitor {
public:
  ListVisitor() = default;
  ListVisitor(const ListVisitor &) = delete;
  ListVisitor &operator=(const ListVisitor &) = delete;
  ListVisitor(ListVisitor &&) = delete;
  ListVisitor &operator=(ListVisitor &&) = delete;
  virtual ~ListVisitor() = default;

  /**
   * @brief Takes one entry.
   * @param entry The entry, valid until this returns.
   * @return `true` for the next entry, `false` to stop the listing.
   */
  virtual bool Visit(const Entry &entry) = 0;
};

/**
 * @brief Lists a folder's entries, without `"."` and `".."`, in the order
 *        the card holds them.
 * @param path The folder's path; empty for the card's root.
 * @param visitor What gets each entry.
 * @return `Result::Ok`, also when the visitor stopped, or why not.
 */
Result List(std::string_view path, ListVisitor &visitor);

/**
 * @brief The card's size and free space.
 * @param space Where they go, written only with `Result::Ok`.
 * @return `Result::Ok`, or why not.
 */
Result FreeSpace(Space &space);

/**
 * @brief A path on the card as FatFs names it, with the card's volume:
 *        `Volume()`, a `:` and the path, as in `"SD:/disks/a.img"`.
 * @param path The path on the card, from its root; empty for its root.
 * @param out Where the name and its NUL go, any size; every call here passes
 *        `kPathBytes`.
 * @return The name's length without the NUL, or `0` if it doesn't fit.
 */
std::size_t VolumePath(std::string_view path, std::span<char> out);

#if PRVSLY_TEST_API
/**
 * @brief Asks core 1 to hold FatFs's lock of the card's volume for a while, as a long read of a disk image holds it;
 *        a test build's, any core.
 *
 * The test loop checks with it that core 0 keeps serving the network while core 1 holds the card
 * (`POST /api/test/card-hold` in `interface/admin-test/test_routes.hpp`). Core 1 takes the hold at its next wait
 * (`HoldIfRequested()`), which comes within a frame while the emulator runs.
 *
 * @param ms How long in milliseconds, not `0`; the route keeps it from `admin::kCardHoldMsMin` to
 *        `admin::kCardHoldMsMax` (`interface/admin-test/test_machine.hpp`).
 * @return `true` once the hold is asked for; `false` while an earlier one is not taken yet, and then nothing changes.
 */
bool RequestHold(std::uint32_t ms);

/**
 * @brief Takes the hold `RequestHold()` asked for, if one waits: takes FatFs's lock of the card's volume, waits the
 *        asked time without giving it up, and gives it back; core 1, in each of its waits (`prvsly_sleep_us()` in
 *        `boards/raspberry-pi/kernel/host_entry.cpp`).
 */
void HoldIfRequested();
#endif

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_HPP_
