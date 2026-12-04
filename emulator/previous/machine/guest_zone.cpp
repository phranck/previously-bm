/**
 * @file guest_zone.cpp
 * @brief Puts the Pi's time zone into the NeXT's disk while the switch that
 *        applies it to NeXTSTEP is on: see `machine_internal.hpp`.
 *
 * Previous hands the guest UTC (`emulator/previous/network/slirp_calls.cpp`),
 * and NeXTSTEP shows it in the zone of `/private/etc/zoneinfo/localtime`. This
 * writes the fixed zone of the `timezone` setting over that file's contents
 * in the disk image while `timezone_nextstep` is on (`WriteNextZone()` in
 * `core/next/next_zone.hpp`, `NextZoneFile()` in
 * `core/network/time_zone.hpp`) before the NeXT first reads the disk.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/time_zone.hpp"
#include "core/next/next_ufs.hpp"
#include "core/next/next_zone.hpp"
#include "core/settings/settings.h"
#include "core/storage/open_file.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "host/log.h"
#include "host/settings.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <configuration.h>

namespace {

/**
 * @brief A disk image on the card, opened for reading and changing in place,
 *        as Previous opens a disk the NeXT writes to.
 *
 * It closes when it ends, which pushes what was written out to the card.
 */
class ImageFile final : public prvsly::next::ImageStorage {
public:
  /**
   * @brief Opens a disk image.
   * @param path The image's path, as Previous opens it.
   */
  explicit ImageFile(const char *path) : m_File(path, prvsly::FileUse::Update) {}

  /**
   * @brief Whether the image could be opened.
   * @return `true` if it is open, `false` if the file is not there or could
   *         not be opened for writing.
   */
  [[nodiscard]] bool IsOpen() const { return m_File.IsOpen(); }

  [[nodiscard]] bool Read(std::uint64_t offset, std::span<std::byte> out) override {
    return m_File.Seek(offset) && m_File.Read(out) == out.size();
  }

  [[nodiscard]] bool Write(std::uint64_t offset, std::span<const std::byte> data) override {
    return m_File.Seek(offset) && m_File.Write(data);
  }

private:
  prvsly::OpenFile m_File;  ///< The image, open from the constructor on unless it did not open.
};

/**
 * @brief Writes the zone file into the disk's `localtime` while the switch is
 *        on.
 * @param disk The hard disk's settings, one that is inserted and not write
 *        protected.
 * @param applied The switch (`PRVSLY_SETTING_TIMEZONE_NEXTSTEP`): `false`
 *        leaves the image unopened.
 * @param zone The zone file's bytes.
 * @return What `next::WriteNextZone()` did; `next::NextZoneWrite::kNotWritten`
 *         as well where the image did not open.
 */
prvsly::next::NextZoneWrite WriteZone(const SCSIDISK &disk, bool applied, std::span<const std::byte> zone) {
  if (!applied) {
    return prvsly::next::NextZoneWrite::kLeftToNextstep;
  }
  ImageFile image{static_cast<const char *>(disk.szImageName)};
  if (!image.IsOpen()) {
    return prvsly::next::NextZoneWrite::kNotWritten;
  }
  return prvsly::next::WriteNextZone(image, applied, zone);
}

/**
 * @brief The log's words for what a write did, before the image's name.
 * @param write What `WriteZone()` did.
 * @return The words, ending in a space.
 */
const char *ZoneWriteWords(prvsly::next::NextZoneWrite write) {
  switch (write) {
    case prvsly::next::NextZoneWrite::kWritten:
      return "NeXTSTEP's time zone is the Pi's, in ";
    case prvsly::next::NextZoneWrite::kLeftToNextstep:
      return "NeXTSTEP keeps its own time zone, as Apply to NeXTSTEP is off, in ";
    case prvsly::next::NextZoneWrite::kNotWritten:
      break;
  }
  return "no NeXTSTEP time zone to set in ";
}

}  // namespace

namespace prvsly::machine {

void ApplyGuestTimeZone() {
  const int minutes_east = prvsly_setting_int(PRVSLY_SETTING_TIMEZONE, PRVSLY_SETTING_TIMEZONE_DEFAULT);
  const bool applied = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_TIMEZONE_NEXTSTEP, nullptr), PRVSLY_SETTING_TIMEZONE_NEXTSTEP_DEFAULT);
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
    line << ZoneWriteWords(WriteZone(disk, applied, std::span<const std::byte>{file}.first(bytes))) << static_cast<const char *>(disk.szImageName);
    prvsly_log(line.CString());
  }
}

}  // namespace prvsly::machine
