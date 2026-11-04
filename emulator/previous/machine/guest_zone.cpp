/**
 * @file guest_zone.cpp
 * @brief Puts the Pi's time zone into the NeXT's disk, so NeXTSTEP shows the
 *        time where the Pi is: see `machine_internal.hpp`.
 *
 * Previous hands the guest UTC (`emulator/previous/network/slirp_calls.cpp`),
 * and NeXTSTEP shows it in the zone of `/private/etc/zoneinfo/localtime`. This
 * writes the fixed zone of the `timezone` setting over that file's contents
 * in the disk image (`core/next/next_ufs.hpp`, `NextZoneFile()` in
 * `core/network/time_zone.hpp`) before the NeXT first reads the disk.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/time_zone.hpp"
#include "core/next/next_ufs.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "host/log.h"
#include "host/settings.h"

#include <sys/types.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

#include <configuration.h>

namespace {

/// Where NeXTSTEP keeps its time zone in its root file system:
/// `"/private/etc/zoneinfo/localtime"`.
constexpr const char *kZonePath = "/private/etc/zoneinfo/localtime";
/// The mode a disk image is opened in to change bytes of it: `"rb+"`, as
/// Previous opens a disk the NeXT writes to.
constexpr const char *kUpdateMode = "rb+";

/** @brief A disk image on the card, a file opened for reading and writing. */
class ImageFile final : public prvsly::next::ImageStorage {
public:
  /**
   * @brief Opens a disk image.
   * @param path The image's path, as Previous opens it.
   */
  explicit ImageFile(const char *path) : m_File(std::fopen(path, kUpdateMode)) {}

  ImageFile(const ImageFile &) = delete;
  ImageFile &operator=(const ImageFile &) = delete;
  ImageFile(ImageFile &&) = delete;
  ImageFile &operator=(ImageFile &&) = delete;

  /** @brief Closes the image, which pushes what was written out to the card. */
  ~ImageFile() override {
    if (m_File != nullptr) {
      static_cast<void>(std::fclose(m_File));  // NOLINT(cppcoreguidelines-owning-memory): stdio's FILE, opened in the constructor
    }
  }

  /**
   * @brief Whether the image could be opened.
   * @return `true` if it is open, `false` if the file is not there or could
   *         not be opened for writing.
   */
  [[nodiscard]] bool IsOpen() const { return m_File != nullptr; }

  [[nodiscard]] bool Read(std::uint64_t offset, std::span<std::byte> out) override {
    return Seek(offset) && std::fread(out.data(), 1, out.size(), m_File) == out.size();
  }

  [[nodiscard]] bool Write(std::uint64_t offset, std::span<const std::byte> data) override {
    return Seek(offset) && std::fwrite(data.data(), 1, data.size(), m_File) == data.size();
  }

private:
  /**
   * @brief Moves to a place in the image.
   * @param offset The place in bytes from the image's start.
   * @return `true` once there.
   */
  [[nodiscard]] bool Seek(std::uint64_t offset) { return m_File != nullptr && fseeko(m_File, static_cast<off_t>(offset), SEEK_SET) == 0; }

  std::FILE *m_File = nullptr;  ///< The open image; `nullptr` if it did not open.
};

/**
 * @brief Writes the zone file over the contents of the disk's `localtime`.
 * @param disk The hard disk's settings, one that is inserted and not write
 *        protected.
 * @param zone The zone file's bytes.
 * @return `true` if the disk held `localtime` and now has the zone in it;
 *         `false` if the image did not open, held no `localtime`, its file is
 *         shorter than the zone, or the write failed. The file's bytes after
 *         the zone are left as they were: the zone file says how long it is.
 */
bool WriteZone(const SCSIDISK &disk, std::span<const std::byte> zone) {
  ImageFile image{static_cast<const char *>(disk.szImageName)};
  if (!image.IsOpen()) {
    return false;
  }
  const auto file = prvsly::next::FindNextFile(image, kZonePath);
  return file.has_value() && file->size >= zone.size() && image.Write(file->offset, zone);
}

}  // namespace

namespace prvsly::machine {

void ApplyGuestTimeZone() {
  const int minutes_east = prvsly_setting_int(PRVSLY_SETTING_TIMEZONE, PRVSLY_SETTING_TIMEZONE_DEFAULT);
  std::array<std::byte, kNextZoneFileBytesMax> file{};
  const std::size_t bytes = NextZoneFile(minutes_east, file);
  if (bytes == 0) {
    prvsly_log("the time zone setting is not one NeXTSTEP can show");
    return;
  }
  for (const SCSIDISK &disk : ConfigureParams.SCSI.target) {
    if (disk.nDeviceType != SD_HARDDISK || !disk.bDiskInserted || disk.bWriteProtected) {
      continue;
    }
    TextLine line;
    line << (WriteZone(disk, std::span<const std::byte>{file}.first(bytes)) ? "NeXTSTEP's time zone is the Pi's, in " : "no NeXTSTEP time zone to set in ")
         << static_cast<const char *>(disk.szImageName);
    prvsly_log(line.CString());
  }
}

}  // namespace prvsly::machine
