/**
 * @file previous_config.cpp
 * @brief `previous.cfg` told apart and a machine written into it: see
 *        `previous_config.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/previous_config.hpp"

#include "core/next/next_choices.hpp"
#include "core/text/trim.hpp"

#include <algorithm>
#include <array>

namespace prvsly::admin {

namespace {

/// Parts the folders of a path from its name.
constexpr char kPathSeparator = '/';

/// Whether each SCSI slot holds an inserted disk, in slot order.
constexpr std::array<std::string_view, next::kScsiTargets> kInsertedKeys{"bDiskInserted0", "bDiskInserted1", "bDiskInserted2", "bDiskInserted3",
                                                                         "bDiskInserted4", "bDiskInserted5", "bDiskInserted6"};
/// The image each SCSI slot holds, in slot order.
constexpr std::array<std::string_view, next::kScsiTargets> kImageKeys{"szImageName0", "szImageName1", "szImageName2", "szImageName3",
                                                                      "szImageName4", "szImageName5", "szImageName6"};
/// What each SCSI slot is, as `next::ScsiDevice` numbers it, in slot order.
constexpr std::array<std::string_view, next::kScsiTargets> kDeviceTypeKeys{"nDeviceType0", "nDeviceType1", "nDeviceType2", "nDeviceType3",
                                                                           "nDeviceType4", "nDeviceType5", "nDeviceType6"};
/// What the machine starts from, as `next::BootDevice` numbers it, in `kBootSection`.
constexpr std::string_view kBootDeviceKey = "nBootDevice";

/**
 * @brief The whole path of the image the machine boots.
 * @param file The file.
 * @return The first inserted slot's `szImageName`; `std::nullopt` where no
 *         slot is inserted or that one names nothing.
 */
std::optional<std::string_view> BootingImage(const Settings &file) {
  for (std::size_t slot = 0; slot < next::kScsiTargets; ++slot) {
    if (FlagOf(file, kHardDiskSection, kInsertedKeys.at(slot))) {
      const std::optional<std::string_view> image = ValueOf(file, kHardDiskSection, kImageKeys.at(slot));
      return image && !image->empty() ? image : std::nullopt;
    }
  }
  return std::nullopt;
}

}  // namespace

FileDescription DescribeFile(const Settings &file) { return {.machine = Describe(file), .disk = DiskBooted(file)}; }

std::optional<std::string> DiskBooted(const Settings &file) {
  const std::optional<std::string_view> image = BootingImage(file);
  if (!image) {
    return std::nullopt;
  }
  const std::size_t separator = image->rfind(kPathSeparator);
  return std::string(separator == std::string_view::npos ? *image : image->substr(separator + 1));
}

std::optional<std::size_t> MatchFile(const Settings &file, std::span<const SettledMachine> machines) {
  for (std::size_t place = 0; place < machines.size(); ++place) {
    const Settings wanted = SettingsOf(machines.subspan(place).front());
    const bool holds = std::ranges::all_of(wanted.entries, [&](const Setting &setting) {
      const std::optional<std::string_view> has = ValueOf(file, setting.section, setting.key);
      return has && TrimmedText(*has, kPythonBlanks) == TrimmedText(setting.value, kPythonBlanks);
    });
    if (holds) {
      return place;
    }
  }
  return std::nullopt;
}

AppliedConfig ApplySettled(std::string_view text, const SettledMachine &machine) {
  const AppliedConfig written = ApplySettings(text, WrittenFor(machine));
  AppliedConfig forgotten = ForgetRoms(written.text);
  forgotten.changed += written.changed;
  return forgotten;
}

AppliedConfig ApplyStartDisk(std::string_view text, std::string_view disk) {  // NOLINT(bugprone-easily-swappable-parameters): a file's text and a path on the card, as the other Apply functions take the text first
  Settings settings;
  AddSetting(settings, kHardDiskSection, kDeviceTypeKeys.at(next::kStartTarget), std::to_string(static_cast<int>(next::ScsiDevice::HardDisk)));
  AddSetting(settings, kHardDiskSection, kInsertedKeys.at(next::kStartTarget), std::string(kTrueWord));
  AddSetting(settings, kHardDiskSection, kImageKeys.at(next::kStartTarget), std::string(disk));
  AddSetting(settings, kBootSection, kBootDeviceKey, std::to_string(static_cast<int>(next::BootDevice::ScsiDisk)));
  return ApplySettings(text, settings);
}

}  // namespace prvsly::admin
