/**
 * @file menu_settings.hpp
 * @brief The F12 menu's values filled from the NeXT's settings, and the
 *        settings the values choose.
 *
 * The Machine, Startup and Disks panels show Previous's settings
 * (`emulator/previous/machine/next_settings.hpp`), and the Display panel's
 * boot screen group Previously's own (`core/settings/settings.h`). The menu
 * fills its values from them as it opens, keeps them consistent as they
 * change, and makes the settings they choose as it closes, which the front
 * end writes back once (`menu_front.cpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_SETTINGS_HPP_
#define PRVSLY_INTERFACE_F12_MENU_SETTINGS_HPP_

#include "emulator/previous/machine/next_settings.hpp"
#include "interface/boot/boot_settings.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_values.hpp"

#include <string_view>

namespace prvsly::f12 {

/**
 * @brief Fills the Display panel's boot screen group from the boot screen's
 *        settings.
 * @param settings The settings, as read (`boot::ReadBootSettings()`).
 * @param values Where the values go: the radio button of what the boot
 *        screen shows, and the slider's step for its time.
 */
void ShowBootSettings(const boot::BootSettings &settings, MenuValues &values);

/**
 * @brief The boot screen's settings the values choose.
 * @param values The values, as the menu leaves them.
 * @return The settings: what the boot screen shows and how long, each one
 *         `core/settings/settings.h` takes.
 */
boot::BootSettings ChosenBootSettings(const MenuValues &values);

/// The smallest picture size the Display panel offers, in percent of what
/// the screen takes: `80`. Its slider's first step.
inline constexpr int kPictureSizeMin = 80;
/// The step between two picture sizes: `5` percent, so the slider offers
/// 80, 85, 90, 95 and 100 %, the largest `PRVSLY_SCALE_MAX`.
inline constexpr int kPictureSizeStep = 5;
/// The step between two volumes: `10` percent, so the Sound panel's slider
/// offers off and 10 to 100 %, `PRVSLY_SETTING_VOLUME_MAX`.
inline constexpr int kVolumeStep = 10;

/**
 * @brief The Display panel's picture size slider's step for a `scale`.
 * @param scale The setting as read, any; one outside its range counts as
 *        the default, as `prvsly_scale()` takes it.
 * @return The step of the nearest size, `0` for 80 % to `4` for 100 %, half
 *         a step rounding up.
 */
[[nodiscard]] int PictureSizeChoice(double scale);

/**
 * @brief The `scale` a step of the picture size slider sets.
 * @param choice The step, `0` to `4`; outside, the nearer end.
 * @return `0.80` to `1.00`.
 */
[[nodiscard]] double PictureSizeScale(int choice);

/**
 * @brief The Display panel's resolution radio button for a `resolution`.
 * @param value The setting's value, not `NULL`.
 * @return `0` for automatic, as anything unknown is
 *         (`prvsly_resolution_lines()`), `1` for 1920 by 1080, `2` for 1280
 *         by 720.
 */
[[nodiscard]] int ResolutionChoice(const char *value);

/**
 * @brief The `resolution` a radio button sets.
 * @param choice The button, `0` to `2`; outside, automatic.
 * @return `PRVSLY_RESOLUTION_AUTO`, `PRVSLY_RESOLUTION_1080` or
 *         `PRVSLY_RESOLUTION_720`.
 */
[[nodiscard]] const char *ResolutionValue(int choice);

/**
 * @brief The Sound panel's output radio button for an `audio_out`.
 * @param value The setting's value, not `NULL`.
 * @return `0` for automatic, as anything unknown is (`prvsly_audio_out()`),
 *         `1` for HDMI, `2` for the headphone jack, `3` for a USB sound
 *         device, for which the panel has no button, so none is chosen.
 */
[[nodiscard]] int OutputChoice(const char *value);

/**
 * @brief The `audio_out` a radio button sets.
 * @param choice The button, `0` to `2`; outside, automatic.
 * @return `PRVSLY_AUDIO_OUT_AUTO`, `PRVSLY_AUDIO_OUT_HDMI` or
 *         `PRVSLY_AUDIO_OUT_ANALOG`.
 */
[[nodiscard]] const char *OutputValue(int choice);

/**
 * @brief The Sound panel's volume slider's step for a volume.
 * @param percent The volume, `0` to `100`; outside, the nearer end.
 * @return The nearest step, `0` for off to `10` for 100 %, half a step
 *         rounding up.
 */
[[nodiscard]] int VolumeChoice(int percent);

/**
 * @brief The volume a step of the volume slider sets.
 * @param choice The step, `0` to `10`; outside, the nearer end.
 * @return `0` to `100` percent.
 */
[[nodiscard]] int VolumePercent(int choice);

/**
 * @brief Fills the Machine, Startup and Disks panels' values from the NeXT's
 *        settings.
 *
 * The memory offers the sizes the machine takes; banks laid out otherwise
 * show its largest. The Disks panel's group shows the drive its list
 * chooses.
 *
 * @param settings The settings, as read.
 * @param values Where the values go.
 */
void ShowNextSettings(const machine::NextSettings &settings, MenuValues &values);

/**
 * @brief The NeXT's settings the values choose.
 * @param values The values, as the menu leaves them.
 * @param shown The settings the values were filled from.
 * @return The settings: `shown` with each value's choice, and the memory
 *         kept as it was where its banks were laid out otherwise and neither
 *         it nor the machine changed. The drives are `shown`'s: the menu
 *         keeps its own (`FollowDriveChange()`).
 */
machine::NextSettings ChosenNextSettings(const MenuValues &values, const machine::NextSettings &shown);

/**
 * @brief Keeps the Disks panel's drives and its group consistent after a
 *        value changed: the list's choice shows that drive's kind,
 *        connection and write protection, and a change of one of those is
 *        taken into the drive chosen.
 * @param changed The value that changed; any other leaves both as they are.
 * @param values The values.
 * @param drives The drives as the menu has them, which it writes back as it
 *        closes.
 */
void FollowDriveChange(Setting changed, MenuValues &values, machine::Drives &drives);

/**
 * @brief Takes the disk out of the drive the list chooses, as Eject does once
 *        its question is answered.
 * @param values The values, whose list chooses the drive; the group shows the
 *        drive without its disk then (`MenuValues::DiskInDrive()`).
 * @param drives The drives as the menu has them.
 */
void EjectDisk(MenuValues &values, machine::Drives &drives);

/**
 * @brief Puts a disk image into the drive the list chooses, as Insert, the
 *        acting button of Insert Disk...'s panel, does.
 *
 * A SCSI target of no kind takes the kind of the image (`next::ScsiDeviceFor()`),
 * one that has a kind keeps it. An optical or floppy drive is connected. A
 * disk already in the drive is replaced. A hard disk put into the first SCSI
 * target of a NeXT that starts from its ROM monitor makes it start from the
 * SCSI disk, as today's menu did, so the disk is the one it starts from. The
 * group shows the drive as it is then.
 *
 * @param values The values, whose list chooses the drive; the group and the
 *        start device follow.
 * @param drives The drives as the menu has them.
 * @param image The image's path as Previous's settings hold it, the card's
 *        root and the folders in it; its file name tells the kind of disk
 *        (`next::ImageKindOf()`).
 * @return `true` once it is in; `false` for a file name no disk image goes by
 *         and for a path that doesn't fit, and then nothing changed.
 */
bool InsertDisk(MenuValues &values, machine::Drives &drives, std::string_view image);

/**
 * @brief Keeps the values consistent after one changed: a new machine
 *        offers the memory it takes and stands on its largest, as Previous
 *        sets a new machine's memory.
 * @param changed The value that changed.
 * @param values The values.
 */
void FollowChange(Setting changed, MenuValues &values);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_SETTINGS_HPP_
