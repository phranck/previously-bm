/**
 * @file menu_settings.hpp
 * @brief The F12 menu's values filled from the NeXT's settings, and the
 *        settings the values choose.
 *
 * The Machine, Startup and Disks panels show Previous's settings
 * (`emulator/previous/machine/next_settings.hpp`), the Display, Sound,
 * Network, Administration and Cooling panels Previously's own
 * (`core/settings/settings.h`), and the Network panel the Wi-Fi file too
 * (`core/network/wifi_config.hpp`). The menu fills its values from them as it
 * opens, keeps them consistent as they change, and makes the settings they
 * choose as it closes, which the front end writes back once
 * (`interface/f12/front/menu_front.cpp`), the Network panel's through
 * `interface/f12/network/network_panel.hpp` and the Administration panel's
 * switches through `interface/f12/administration/administration_panel.hpp`.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_SETTINGS_HPP_
#define PRVSLY_INTERFACE_F12_MENU_SETTINGS_HPP_

#include "core/cooling/fan_policy.hpp"
#include "core/network/wifi_config.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/networking.h"
#include "host/sound_output.h"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_values.hpp"

#include <span>
#include <string_view>

namespace prvsly::f12 {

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
 *         by 720, `3` for 1024 by 768.
 */
[[nodiscard]] int ResolutionChoice(const char *value);

/**
 * @brief The `resolution` a radio button sets.
 * @param choice The button, `0` to `3`; outside, automatic.
 * @return `PRVSLY_RESOLUTION_AUTO`, `PRVSLY_RESOLUTION_1080`,
 *         `PRVSLY_RESOLUTION_720` or `PRVSLY_RESOLUTION_768`.
 */
[[nodiscard]] const char *ResolutionValue(int choice);

/**
 * @brief The Sound panel's output radio button for an `audio_out`.
 * @param value The setting's value, not `NULL`.
 * @return In the mockup's order: `0` for automatic, as anything unknown is
 *         (`prvsly_audio_out()`), `1` for a USB sound device, `2` for HDMI,
 *         `3` for the headphone jack, by either of its names.
 */
[[nodiscard]] int OutputChoice(const char *value);

/**
 * @brief The `audio_out` a radio button sets.
 * @param choice The button, `0` to `3`; outside, automatic.
 * @return `PRVSLY_AUDIO_OUT_AUTO`, `PRVSLY_AUDIO_OUT_USB`,
 *         `PRVSLY_AUDIO_OUT_HDMI` or `PRVSLY_AUDIO_OUT_ANALOG`.
 */
[[nodiscard]] const char *OutputValue(int choice);

/// What the Sound panel's Playing On says while no output plays: `"None"`.
inline constexpr std::string_view kNothingPlays = "None";
/// What follows a USB sound device's name there: `" (USB)"`, as the mockup
/// writes `NeXT SoundBox mini (USB)`.
inline constexpr std::string_view kUsbPlays = " (USB)";

/**
 * @brief What the Sound panel's Playing On says for the output playing.
 *
 * The name is the one the kernel keeps for the output
 * (`core/sound/sound_state.hpp`), so the panel, the admin and the log name
 * the same output the same way.
 *
 * @param playing The output playing, as `prvsly_sound_playing()` tells it.
 * @param name Its name, as `prvsly_sound_playing()` writes it.
 * @return @p name and `kUsbPlays` for a USB sound device; @p name for HDMI
 *         and the headphone jack; `kNothingPlays` while nothing plays,
 *         whatever @p name says.
 */
[[nodiscard]] TextLine SoundPlayingText(enum prvsly_sound_plays playing, std::string_view name);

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
 * @brief The Startup panel's Duration slider's step for how long the boot
 *        screen stands.
 * @param seconds The setting as read, any; one outside
 *        `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to `PRVSLY_BOOT_SCREEN_SECONDS_MAX`
 *        counts as the default, as `prvsly_boot_screen_seconds()` takes it.
 * @return The step, `0` for `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to `9` for
 *         `PRVSLY_BOOT_SCREEN_SECONDS_MAX`.
 */
[[nodiscard]] int BootScreenSecondsChoice(int seconds);

/**
 * @brief The seconds a step of the Duration slider sets.
 * @param choice The step, `0` to `9`; outside, the nearer end.
 * @return `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to `PRVSLY_BOOT_SCREEN_SECONDS_MAX`.
 */
[[nodiscard]] int BootScreenSecondsValue(int choice);

/**
 * @brief Fills the Cooling panel's values from the fan's settings.
 *
 * The mode is its radio button in `FanMode`'s order, and each temperature
 * the step of its slider nearest to it, a step each `PRVSLY_FAN_TEMP_STEP`
 * degrees: the target and the switch-on temperature from
 * `PRVSLY_FAN_TEMP_MIN`, the switch-off temperature from
 * `PRVSLY_FAN_OFF_TEMP_MIN`.
 *
 * @param setting The settings, as `ReadFanSetting()` read them, so every
 *        temperature is in its range and `off_c` below `on_c`.
 * @param values Where the values go: `Setting::Fan`, `Setting::FanTarget`,
 *        `Setting::FanOnTemp` and `Setting::FanOffTemp`.
 */
void ShowFanSetting(const FanSetting &setting, MenuValues &values);

/**
 * @brief The fan's settings the Cooling panel's values choose.
 * @param values The values; a step past a slider's end counts as that end,
 *        and a radio button past the last as `FanMode::OnOff`.
 * @return The settings, each temperature its step's.
 */
[[nodiscard]] FanSetting ChosenFanSetting(const MenuValues &values);

/**
 * @brief Keeps the switch-off temperature below the switch-on one after a
 *        change in the Cooling panel.
 *
 * The two sliders' steps line up a step apart: Off's step `n` is
 * `PRVSLY_FAN_HYSTERESIS_C` below On's step `n`. A switch-on temperature
 * moved down to the switch-off one or below takes the switch-off one along,
 * to its own step; a switch-off temperature moved up to the switch-on one or
 * above takes the switch-on one along the same way. Any other change leaves
 * both as they are.
 *
 * @param changed The value that changed, any.
 * @param values The values, changed in place.
 */
void FollowFanChange(Setting changed, MenuValues &values);

/**
 * @brief Fills the Machine, Startup and Disks panels' values from the NeXT's
 *        settings.
 *
 * The machine shows as its board on the shelf and its model, the radio
 * buttons offering the models the board comes in. The memory offers the
 * sizes the machine takes; banks laid out otherwise show its largest. A CPU
 * clock that is none of the steps chooses none of them (`kNoChoice`). The
 * Disks panel's group shows the drive its list chooses.
 *
 * @param settings The settings, as read.
 * @param values Where the values go.
 */
void ShowNextSettings(const machine::NextSettings &settings, MenuValues &values);

/**
 * @brief The NeXT's settings with the machine `previous.cfg` holds now, as
 *        the Machine panel shows them when the menu opens.
 *
 * Previous reads `previous.cfg` only at its start, and the admin writes a
 * machine into it while the NeXT runs (`POST /api/machine`, `ApplySettled()`
 * in `interface/admin-machine/previous_config.hpp`), which the NeXT starts
 * as at its next start. The file is read as the admin reads it
 * (`admin::Describe()`), so both show the same machine.
 *
 * @param running The settings as Previous holds them
 *        (`machine::ReadNextSettings()`).
 * @param file `previous.cfg`'s text (`machine::SettingsFileText()`).
 * @return @p running with the file's machine and memory, the memory none
 *         where its banks are laid out otherwise than the machine's sizes;
 *         @p running as it is where the file does not read as a
 *         configuration, has no `kSystemSection`, or describes none of the
 *         seven machines.
 */
machine::NextSettings FileMachine(const machine::NextSettings &running, std::string_view file);

/**
 * @brief The NeXT's settings the values choose.
 * @param values The values, as the menu leaves them.
 * @param shown The settings the values were filled from.
 * @return The settings: `shown` with each value's choice, and the memory
 *         kept as it was where its banks were laid out otherwise and neither
 *         it nor the machine changed. The CPU clock is the step chosen, any,
 *         Original included; with none chosen it stays as it was, and another
 *         machine takes Original. The drives are `shown`'s: the menu
 *         keeps its own (`FollowDriveChange()`).
 */
machine::NextSettings ChosenNextSettings(const MenuValues &values, const machine::NextSettings &shown);

/**
 * @brief What the menu closes with, in the NeXT's settings' terms, which
 *        `machine::CloseWithSettings()` does after the settings.
 * @param closing Restart NeXT, Restart Previously or Power Off, answered
 *        yes; any other action, as none, closes without more.
 * @return `RestartNext`, `RestartPi` or `PowerOffPi` for those three;
 *         `Nothing` for any other.
 */
[[nodiscard]] machine::AfterSettings AfterSettingsOf(Action closing);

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
 * SCSI disk, so the disk is the one it starts from. The group shows the
 * drive as it is then.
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
 * @brief Keeps the values consistent after one changed.
 *
 * A board chosen on the shelf, or one of its models, is the machine they
 * choose together (`next::MachineOf()`): a board keeps the model chosen
 * where it comes in that one, and is its Standard where it doesn't, and the
 * radio buttons offer the models it comes in. The new machine offers the
 * memory it takes and stands on its largest, as Previous sets a new
 * machine's memory.
 *
 * @param changed The value that changed; any other than `Setting::Model`
 *        and `Setting::Variant` leaves the values as they are.
 * @param values The values.
 */
void FollowChange(Setting changed, MenuValues &values);

/**
 * @brief Whether a change of a value chooses another machine, which then
 *        starts from its own ROM rather than one chosen for the machine
 *        before.
 * @param changed The value that changed.
 * @return `true` for `Setting::Model` and `Setting::Variant`; `false` for
 *         every other.
 */
[[nodiscard]] constexpr bool ChoosesMachine(Setting changed) { return changed == Setting::Model || changed == Setting::Variant; }

/**
 * @brief The Network panel's connection radio button for a `network`.
 * @param value The setting's value, not `NULL`.
 * @return `0` for off, as anything unknown is (`StartNetwork` in
 *         `boards/raspberry-pi/network/link.cpp`), `1` for Ethernet, `2` for
 *         Wi-Fi.
 */
[[nodiscard]] int ConnectionChoice(const char *value);

/**
 * @brief The `network` a radio button sets.
 * @param choice The button, `0` to `2`; outside, off.
 * @return `PRVSLY_NETWORK_OFF`, `PRVSLY_NETWORK_ETHERNET` or
 *         `PRVSLY_NETWORK_WIFI`.
 */
[[nodiscard]] const char *ConnectionValue(int choice);

/**
 * @brief The Network panel's time zone step for a `timezone`.
 * @param minutes_east The setting, minutes east of UTC, any.
 * @return The step of the nearest whole hour, half an hour rounding away
 *         from UTC: `0` for `kTimeZoneHoursMin` to `kTimeZoneHoursMax -
 *         kTimeZoneHoursMin` for `kTimeZoneHoursMax`; outside them, the
 *         nearer end.
 */
[[nodiscard]] int TimeZoneChoice(int minutes_east);

/**
 * @brief The `timezone` a step of the time zone sets.
 * @param choice The step; outside, the nearer end.
 * @return Minutes east of UTC, whole hours from `kTimeZoneHoursMin` to
 *         `kTimeZoneHoursMax`.
 */
[[nodiscard]] int TimeZoneMinutes(int choice);

/** @brief What the Network panel shows of Previously's settings and the
 *         Wi-Fi file as the menu opens. */
struct NetworkSettings {
  /// `network`, not `NULL`; `PRVSLY_SETTING_NETWORK_DEFAULT`, off, by default.
  const char *connection = PRVSLY_SETTING_NETWORK_DEFAULT;
  /// `timezone`, minutes east of UTC; `PRVSLY_SETTING_TIMEZONE_DEFAULT`, UTC,
  /// by default.
  int time_zone = PRVSLY_SETTING_TIMEZONE_DEFAULT;
  /// `timezone_nextstep`, whether the time zone is written into NeXTSTEP as
  /// the NeXT starts, as `prvsly_setting_on()` reads it: `true` for on,
  /// `false` for off; `PRVSLY_SETTING_TIMEZONE_NEXTSTEP_DEFAULT`, off, by
  /// default.
  bool time_zone_nextstep = PRVSLY_SETTING_TIMEZONE_NEXTSTEP_DEFAULT;
  /// The Wi-Fi file as read (`ParseWifiConfig()`); no network and the country
  /// `kWifiCountryDefault` by default.
  WifiConfig wifi{};
};

/**
 * @brief Fills the Network panel's values from the settings and the Wi-Fi
 *        file.
 * @param settings What they say.
 * @param values Where the values go: the connection, the time zone, whether
 *        it applies to NeXTSTEP, and the Wi-Fi network's name, password and country. A text longer than its
 *        entry holds (`Control::length_max`, `kTextMax` at most) shows empty.
 */
void ShowNetworkSettings(const NetworkSettings &settings, MenuValues &values);

/** @brief What the Administration panel's switches show of Previously's
 *         settings and the HTTP admin's start counter as the menu opens: the
 *         web UI, its address at each start and UTCP. */
struct AdministrationSettings {
  /// `admin`, the HTTP admin that serves the web UI, as `prvsly_setting_on()`
  /// reads it: `true` for on, `false` for off; `PRVSLY_SETTING_ADMIN_DEFAULT`,
  /// on, by default.
  bool web_ui = PRVSLY_SETTING_ADMIN_DEFAULT;
  /// Whether the HTTP admin's start counter keeps it off
  /// (`admin::HeldOffByStarts()`): `true` shows the web UI's switch off
  /// whatever `web_ui` says, so switching it on sets the counter back
  /// (`AdminStartsToReset()`); `false`, the default, shows `web_ui`.
  bool admin_held_off = false;
  /// `admin_address`, whether the admin's address is shown at each start, as
  /// `prvsly_setting_on()` reads it: `true` for on, `false` for off;
  /// `PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT`, on, by default.
  bool admin_address = PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT;
  /// `utcp`, whether the build accepts UTCP requests, as `prvsly_setting_on()`
  /// reads it: `true` for on, `false` for off; `PRVSLY_SETTING_UTCP_DEFAULT`, on,
  /// by default.
  bool utcp = PRVSLY_SETTING_UTCP_DEFAULT;
};

/**
 * @brief Fills the Administration panel's switches from the settings and the
 *        start counter.
 * @param settings What they say.
 * @param values Where the switches go: the web UI, off while the admin's
 *        start counter keeps the admin off, its address at each start, and
 *        UTCP.
 */
void ShowAdministrationSettings(const AdministrationSettings &settings, MenuValues &values);

/**
 * @brief The Wi-Fi file the values choose.
 * @param values The values.
 * @return The name, password and country as the entries hold them, views
 *         into @p values.
 */
[[nodiscard]] WifiConfig ChosenWifiConfig(const MenuValues &values);

/**
 * @brief Puts the networks a scan found in the order the Network panel lists
 *        them: the strongest signal first, networks as strong in the order
 *        the scan heard them.
 * @param networks The networks (`prvsly_wifi_scan()`).
 */
void OrderNetworks(std::span<prvsly_wifi_network> networks);

/**
 * @brief A network's name, as the Network panel lists it and writes it into
 *        the Wi-Fi file.
 * @param network The network, with its name's byte length and NUL-terminated
 *        buffer as `prvsly_wifi_scan()` gives it.
 * @return Exactly `ssid_length` bytes, at most the name buffer's room before
 *         its terminating NUL. An embedded NUL remains part of the name. The
 *         view points into @p network.
 */
[[nodiscard]] std::string_view NetworkName(const prvsly_wifi_network &network);

/// The weakest signal the Network panel calls strong: `-60` dBm. A network
/// heard at it or louder is `"strong"`.
inline constexpr int kStrongSignal = -60;
/// The weakest it calls good: `-70` dBm. Between it and `kStrongSignal` a
/// network is `"good"`, below it `"weak"`.
inline constexpr int kGoodSignal = -70;

/**
 * @brief What the Network panel's list says beside a network, in the
 *        mockup's words: whether it needs a password, and how strong it is
 *        heard (`kStrongSignal`, `kGoodSignal`).
 * @param network The network.
 * @return `"secure, strong"`, `"secure, good"`, `"secure, weak"`, or the
 *         same with `"open"` for a network without a password.
 */
[[nodiscard]] std::string_view NetworkNote(const prvsly_wifi_network &network);

/**
 * @brief Fills the Network panel's list from the networks a scan found.
 * @param networks The networks, in the list's order (`OrderNetworks()`).
 * @param values Where the list goes: a row for each, standing on the network
 *        the name's entry says, or on the first where it says none of them.
 */
void ShowNetworks(std::span<const prvsly_wifi_network> networks, MenuValues &values);

/**
 * @brief Takes a network chosen in the Network panel's list into its entries:
 *        its name, the connection Wi-Fi, and the
 *        password the Wi-Fi file has for it, or none for an open network and
 *        for another one.
 * @param changed The value that changed; any but `Setting::WifiNetwork`, or a
 *        row past the networks, leaves the values as they are.
 * @param values The values, whose list chooses the network.
 * @param networks The networks the list shows.
 * @param saved The Wi-Fi file as the menu opened, whose password a network of
 *        its name keeps.
 */
void FollowNetworkChange(Setting changed, MenuValues &values, std::span<const prvsly_wifi_network> networks,
                         const WifiConfig &saved);

/**
 * @brief Why the Wi-Fi file the values choose would not let the Pi join its
 *        network.
 * @param values The values.
 * @param networks The networks the list shows, which tell a secure network.
 * @return Empty where it would; otherwise what is wrong, as a clause for the
 *         log: `WifiConfigFault()`'s, or a secure network the scan found
 *         without a password.
 */
[[nodiscard]] std::string_view WifiFault(const MenuValues &values, std::span<const prvsly_wifi_network> networks);

/**
 * @brief The `network` the Network panel writes as the menu closes.
 *
 * Wi-Fi only with a network the Pi can join (`WifiFault()`), so a Pi
 * reached over Ethernet is not switched to a Wi-Fi that leaves it unreached
 * after it restarts.
 *
 * @param values The values.
 * @param networks The networks the list shows.
 * @return The connection's value (`ConnectionValue()`); `nullptr` for Wi-Fi
 *         with a Wi-Fi file it could not join, which leaves `network` as it
 *         is.
 */
[[nodiscard]] const char *ConnectionToWrite(const MenuValues &values, std::span<const prvsly_wifi_network> networks);

/**
 * @brief Whether the menu resets the HTTP admin's start counter as it
 *        closes (`AdministrationPanel::Write()`).
 *
 * Switching the Administration panel's web UI on sets the count back to `admin::kStartsAfterProof`,
 * so an admin the counter keeps off (`admin::StartAdmin()` in
 * `interface/admin-frame/start_guard.hpp`) starts again after Previously
 * restarts. The board resets it with the admin's one reset,
 * `admin::ResetAdminStarts()` (`prvsly_admin_reset_starts()` in
 * `host/admin.h`).
 *
 * @param shown_on Whether the web UI's switch was on as the menu opened:
 *        `true` for on, `false` for off.
 * @param values The values, as the menu leaves them.
 * @return `true` where the switch was off as the menu opened and is on now;
 *         `false` otherwise, which leaves the counter as it is.
 */
[[nodiscard]] bool AdminStartsToReset(bool shown_on, const MenuValues &values);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_SETTINGS_HPP_
