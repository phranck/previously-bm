/**
 * @file guest_zone.cpp
 * @brief Puts the Pi's time zone into the NeXT's disk while the switch that
 *        applies it to NeXTSTEP is on: see `machine_internal.hpp`.
 *
 * Previous hands the guest UTC (`emulator/previous/network/slirp_calls.cpp`),
 * and NeXTSTEP shows it in the zone of `/private/etc/zoneinfo/localtime`. This
 * points that name at NeXTSTEP's own file of the `timezone` setting's zone,
 * such as `CET` for Berlin (`NamedZone::next_file` in
 * `core/network/named_zone.hpp`) or `GMT+1` for a fixed zone an hour east
 * (`NextZoneName()` and `NextZoneFile()` in `core/network/time_zone.hpp`), in
 * the disk image while `timezone_nextstep` is on (`SetNextZone()` in
 * `core/next/next_zone.hpp`), before the NeXT first reads the disk. No zone
 * file's contents change.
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
#include <optional>
#include <span>
#include <string_view>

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
 * @brief Points the disk's `localtime` at NeXTSTEP's own file of the zone
 *        while the switch is on.
 * @param disk The hard disk's settings, one that is inserted and not write
 *        protected.
 * @param applied The switch (`PRVSLY_SETTING_TIMEZONE_NEXTSTEP`): `false`
 *        leaves the image unopened.
 * @param file NeXTSTEP's file of the zone; one without a name where it has
 *        none.
 * @return What `next::SetNextZone()` did; `next::NextZoneChange::kNotSet` as
 *         well where the image did not open.
 */
prvsly::next::NextZoneChange SetZone(const SCSIDISK &disk, bool applied, const prvsly::next::ZoneFileFacts &file) {
  if (!applied) {
    return prvsly::next::NextZoneChange::kLeftToNextstep;
  }
  ImageFile image{static_cast<const char *>(disk.szImageName)};
  if (!image.IsOpen()) {
    return prvsly::next::NextZoneChange::kNotSet;
  }
  return prvsly::next::SetNextZone(image, applied, file);
}

/**
 * @brief The log's words for what `SetZone()` did, before the image's name.
 * @param change What it did.
 * @return The words, ending in a space.
 */
const char *ZoneChangeWords(prvsly::next::NextZoneChange change) {
  switch (change) {
    case prvsly::next::NextZoneChange::kSet:
      return "NeXTSTEP's time zone is the Pi's, in ";
    case prvsly::next::NextZoneChange::kLeftToNextstep:
      return "NeXTSTEP keeps its own time zone, as Apply to NeXTSTEP is off, in ";
    case prvsly::next::NextZoneChange::kNoZoneFile:
      return "NeXTSTEP has no zone file of its own for the Pi's time zone, or the disk's is not the one NeXTSTEP ships, so it keeps its zone, in ";
    case prvsly::next::NextZoneChange::kNotSet:
      break;
  }
  return "no NeXTSTEP time zone to set in ";
}

}  // namespace

namespace prvsly::machine {

void ApplyGuestTimeZone() {
  const TimeZoneSetting zone = ReadTimeZone(prvsly_setting_text(PRVSLY_SETTING_TIMEZONE, PRVSLY_SETTING_TIMEZONE_DEFAULT));
  const bool applied = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_TIMEZONE_NEXTSTEP, nullptr), PRVSLY_SETTING_TIMEZONE_NEXTSTEP_DEFAULT);
  // A named zone carries NeXTSTEP's file and its facts; a fixed one is
  // NeXTSTEP's GMT file of its offset, whose bytes NextZoneFile() makes.
  std::array<std::byte, kNextZoneFileBytesMax> fixed_file{};
  std::array<char, kNextZoneNameBytesMax> fixed_name{};
  next::ZoneFileFacts file{};
  if (zone.named) {
    const NamedZone &named = kNamedZones.at(*zone.named);
    file = {.name = named.next_file, .bytes = named.next_bytes, .crc = named.next_crc};
  } else {
    const std::size_t bytes = NextZoneFile(zone.fixed_minutes, fixed_file);
    file = next::FactsOf({fixed_name.data(), NextZoneName(zone.fixed_minutes, fixed_name)}, std::span<const std::byte>{fixed_file}.first(bytes));
  }
  for (const SCSIDISK &disk : ConfigureParams.SCSI.target) {
    if (disk.nDeviceType != SD_HARDDISK || !disk.bDiskInserted || disk.bWriteProtected) {
      continue;
    }
    TextLine line;
    line << ZoneChangeWords(SetZone(disk, applied, file)) << static_cast<const char *>(disk.szImageName);
    prvsly_log(line.CString());
  }
}

}  // namespace prvsly::machine
