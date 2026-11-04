/**
 * @file next_images.hpp
 * @brief The disk images a NeXT's drives take, told by their file names'
 *        extensions, and the kind of disk each holds.
 *
 * One table for every place that tells a disk image from another file: the
 * F12 menu's Insert Disk... lists the images it holds
 * (`emulator/previous/machine`), the desktop simulator's script starts the NeXT from a hard
 * disk's (`run` in `boards/desktop/script/script_line.hpp`), and today's menu browses them
 * (`src/port/menu.c`, through `prvsly_next_disk_extensions()`). Previous
 * reads every image as a raw copy of a whole disk, whatever its name; the
 * extensions are the ones such copies go by, `.sd` and `.fd` those of the
 * blank disks Previously writes. `.bin` is none of them, as the NeXT's ROMs
 * are named so (`kRomExtension` in
 * `emulator/previous/machine/machine_rules.cpp`).
 *
 * Pure, so `next_images_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_IMAGES_HPP_
#define PRVSLY_CORE_NEXT_NEXT_IMAGES_HPP_

#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::next {

/** @brief The kind of disk an image holds. */
enum class ImageKind : std::uint8_t {
  /// A SCSI hard disk; the default. The desktop script starts the NeXT from one,
  /// as its first SCSI disk (`prvsly_next_request_start_from()`).
  HardDisk,
  /// A CD-ROM, for a SCSI target set to CD-ROM.
  CdRom,
  /// An optical disk, for an optical drive.
  OpticalDisk,
  /// A floppy disk, for the floppy drive or a SCSI floppy.
  FloppyDisk,
};

/** @brief One extension a disk image goes by, and the kind it holds. */
struct ImageType {
  /// The extension, small letters, without its dot; empty by default. Each
  /// is a string literal, so its characters end in a NUL, which
  /// `prvsly_next_disk_extensions()` hands to C.
  std::string_view extension{};
  ImageKind kind = ImageKind::HardDisk;  ///< What it holds; a hard disk by default.
};

/// Every disk image's extension, the hard disks' first.
inline constexpr std::array<ImageType, 10> kImageTypes{{
    {.extension = "dd", .kind = ImageKind::HardDisk},
    {.extension = "dsk", .kind = ImageKind::HardDisk},
    {.extension = "hd", .kind = ImageKind::HardDisk},
    {.extension = "img", .kind = ImageKind::HardDisk},
    {.extension = "raw", .kind = ImageKind::HardDisk},
    {.extension = "sd", .kind = ImageKind::HardDisk},
    {.extension = "cdr", .kind = ImageKind::CdRom},
    {.extension = "iso", .kind = ImageKind::CdRom},
    {.extension = "od", .kind = ImageKind::OpticalDisk},
    {.extension = "fd", .kind = ImageKind::FloppyDisk},
}};

/**
 * @brief The kind of disk an extension names.
 * @param extension The extension without its dot, in any case.
 * @return Its kind; none for an extension no disk image goes by, and for
 *         `""`.
 */
[[nodiscard]] std::optional<ImageKind> ImageKindOfExtension(std::string_view extension);

/**
 * @brief The kind of disk a file holds, by its name.
 * @param file_name The file's name, without its folder: what follows its last
 *        `.` is its extension, in any case.
 * @return Its kind; none for a name without a `.`, or with an extension no
 *         disk image goes by.
 */
[[nodiscard]] std::optional<ImageKind> ImageKindOf(std::string_view file_name);

/**
 * @brief The kind a SCSI target takes on when a disk image is put into one
 *        that is of no kind, as Previous's SCSI dialog does for a hard disk.
 * @param kind The image's kind.
 * @return A hard disk for a hard disk's image and for an optical disk's, which
 *         no SCSI target reads; a CD-ROM for a CD-ROM's; a SCSI floppy for a
 *         floppy's.
 */
[[nodiscard]] ScsiDevice ScsiDeviceFor(ImageKind kind);

/**
 * @brief The path of a disk image, from the card's root or as Previous's
 *        settings hold it, in a buffer of its own.
 *
 * It compares by its characters, not by what the buffer holds past them, so
 * two drives are the same when they hold the same path.
 */
class ImagePath {
public:
  /**
   * @brief Sets the path.
   * @param path The path; one of `kCardPathBytes` bytes or more is refused.
   * @return `true` once it is set; `false` for one that doesn't fit, and then
   *         the path is as it was.
   */
  bool Set(std::string_view path);

  /** @brief Makes it empty, as a drive with no disk has it. */
  void Clear() { m_nLength = 0; }

  /**
   * @brief The path.
   * @return Its characters; empty at the start, valid until it is set again.
   */
  [[nodiscard]] std::string_view View() const { return {m_Text.data(), m_nLength}; }

  /**
   * @brief The image's file name.
   * @return What follows the path's last `/`, or the whole path without one.
   */
  [[nodiscard]] std::string_view FileName() const;

  /**
   * @brief Whether two paths are the same.
   * @param other The other.
   * @return `true` if they hold the same characters.
   */
  [[nodiscard]] bool operator==(const ImagePath &other) const { return View() == other.View(); }

private:
  std::array<char, kCardPathBytes> m_Text{};  ///< The path, `m_nLength` characters of it; all `0` at the start.
  std::size_t m_nLength = 0;                  ///< Its length, from `0` to `kCardPathBytes` less one; `0`, empty, at the start.
};

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_IMAGES_HPP_
