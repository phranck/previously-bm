/**
 * @file settings.h
 * @brief The settings the kernel reads: their keys, values and defaults,
 *        and how a value is read.
 *
 * A setting comes from `cmdline.txt` or from `PRVSLY_SETTINGS_FILE`, where
 * the F12 menu saves it (`interface/f12/front/menu_front.cpp`) and which wins over
 * `cmdline.txt` (`core/settings/settings_table.hpp` reads and writes both).
 * The kernel, the network's start, the emulator and the video layer read it.
 * A value holds at most `127` characters (`SettingsTable::kValueLengthMax`).
 * This header is C, so C and C++ share one definition of each.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_SETTINGS_H_
#define PRVSLY_CORE_SETTINGS_SETTINGS_H_

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/** The settings file: `"previously.cfg"`. The Pi reads it from the card's
 *  root as it starts (`kSettingsFile` in
 *  `boards/raspberry-pi/kernel/pi_kernel.cpp`), the desktop simulator from
 *  its working folder (`boards/desktop/simulator/simulator.cpp`). The F12
 *  menu and the emulator's volume write it, and the admin downloads and
 *  replaces it (`interface/admin-listed-files/`). */
#define PRVSLY_SETTINGS_FILE "previously.cfg"

/** The emulator's own settings file: `"previous.cfg"`, in the `root`
 *  setting's folder on the card (`prvsly_next_card_path()` in
 *  `emulator/previous/machine/next_machine.h`). The HTTP admin names it as
 *  the emulator's configuration (`PiPlatform::ConfigPath()`), and downloads
 *  and replaces it (`kEmulatorConfig` in
 *  `interface/admin-listed-files/listed_files.hpp`). */
#define PRVSLY_NEXT_CONFIG_FILE "previous.cfg"

/** The HTTP admin's password file: `"previously.password"`, in the card's
 *  root. The Pi's admin reads and writes it (`boards/raspberry-pi/admin/`),
 *  and its file routes never serve it, since it holds the password's hash. */
#define PRVSLY_ADMIN_PASSWORD_FILE "previously.password"

/** The HTTP admin's start counter file: `"previously-admin.starts"`, in the
 *  card's root. It holds `starts=N`; the admin stays off once `N` reaches the
 *  limit (`interface/admin-frame/start_guard.hpp`). `starts=0` sets the admin
 *  free again; `admin::ResetAdminStarts()` writes it before every restart the
 *  admin asks for, and at a boot whose admin was left off once it has run
 *  `admin::kProofSeconds`. */
#define PRVSLY_ADMIN_STARTS_FILE "previously-admin.starts"

/** @name Logging: where the log goes.
 *
 * The Pi reads it once, as it starts (`Kernel::StartConsole` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`); until then the log goes to
 * the serial port. */
/** @{ */
#define PRVSLY_SETTING_LOGGING "enable_logging"  /**< The key: `"enable_logging"`. */
/** Nowhere: `"off"`, and so any value but `"uart"` and `"file"`. The log
 *  device drops every line (`LogDevice::Write` in
 *  `boards/raspberry-pi/log/log_device.cpp`). */
#define PRVSLY_LOGGING_OFF "off"
/** The serial port: `"uart"`. */
#define PRVSLY_LOGGING_UART "uart"
/** The serial port and the file `/previously.log` on the SD card: `"file"`.
 *  The file starts with what was logged since the Pi started
 *  (`Kernel::SetLogDestination`). */
#define PRVSLY_LOGGING_FILE "file"
/** Without the setting: `PRVSLY_LOGGING_OFF`. */
#define PRVSLY_SETTING_LOGGING_DEFAULT PRVSLY_LOGGING_OFF
/** @} */

/** @name Sound output: where the Pi's sound goes.
 *
 * The Pi reads it once, as it sets up the sound (`SoundOutput` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`), through
 * `prvsly_audio_out()`. The F12 menu's Sound panel offers `"auto"`,
 * `"hdmi"` and `"analog"`, and a change takes effect after a reboot. */
/** @{ */
#define PRVSLY_SETTING_AUDIO_OUT "audio_out"      /**< The key: `"audio_out"`. */
/** The board's choice: `"auto"`, and so any value the reader doesn't know.
 *  A USB sound device; where there is none or it doesn't play, the HDMI
 *  port with a display on it, or HDMI0; and where HDMI takes no sound the
 *  headphone jack of a board that has one (`prvsly::SoundOutputOrder` in
 *  `boards/raspberry-pi/sound/sound_order.hpp`). A USB sound device plugged
 *  in while the emulator runs takes the sound over, and once it is removed
 *  the sound goes back to HDMI, then the headphone jack
 *  (`prvsly::SoundSwitchOrder`). */
#define PRVSLY_AUDIO_OUT_AUTO "auto"
/** HDMI: `"hdmi"`, and no sound if HDMI takes none. */
#define PRVSLY_AUDIO_OUT_HDMI "hdmi"
/** The headphone jack, as the F12 menu saves it: `"analog"`. A board without
 *  one, the Pi 400 and the Pi 5 and 500, sends the sound to HDMI and logs
 *  that. */
#define PRVSLY_AUDIO_OUT_ANALOG "analog"
/** The headphone jack too: `"headphones"`, the same as `"analog"`. */
#define PRVSLY_AUDIO_OUT_HEADPHONES "headphones"
/** A USB sound device alone: `"usb"`. Without one the Pi plays no sound and
 *  logs a warning, until one is plugged in, on any socket, which then plays.
 *  The menu offers no button for it. */
#define PRVSLY_AUDIO_OUT_USB "usb"
/** Without the setting: `PRVSLY_AUDIO_OUT_AUTO`. */
#define PRVSLY_SETTING_AUDIO_OUT_DEFAULT PRVSLY_AUDIO_OUT_AUTO
/** @} */

/** @name The Pi 4 and 5's display driver (`docs/PI4.md`).
 *
 * The Pi reads it once, as it sets up the display (`VideoDriver` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`). */
/** @{ */
#define PRVSLY_SETTING_VIDEO_DRIVER "video_driver"  /**< The key: `"video_driver"`. */
/** As `"hvs"`, with the kernel setting the video mode too: `"kms"`, and so
 *  any value the reader doesn't know. The resolution setting and the
 *  emulator's frame rate choose the mode (`Pi4Video::MatchRate` in
 *  `boards/raspberry-pi/picture/video_output.cpp`), and only with it does
 *  the F12 menu's Display panel offer the resolution. */
#define PRVSLY_VIDEO_DRIVER_KMS "kms"
/** The kernel's display lists on the firmware's video mode: `"hvs"`. Where
 *  the HVS can't be taken over, the firmware's framebuffer stays
 *  (`Pi4Video::Initialize`). */
#define PRVSLY_VIDEO_DRIVER_HVS "hvs"
/** The firmware's framebuffer, scaled by the ARM: `"firmware"`. */
#define PRVSLY_VIDEO_DRIVER_FIRMWARE "firmware"
/** Without the setting: `PRVSLY_VIDEO_DRIVER_KMS`. */
#define PRVSLY_SETTING_VIDEO_DRIVER_DEFAULT PRVSLY_VIDEO_DRIVER_KMS
/** @} */

/** @name The Pi 4 and 5's display resolution, with `video_driver` `kms`.
 *
 * The Pi reads it each time the emulator asks for its frame rate: as the
 * emulator starts, and after the F12 menu changes it (`HostAv::MatchRate` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`). `prvsly_resolution_lines()`
 * turns it into lines, from which `kms::RequestedMode()` chooses the mode.
 * The F12 menu's Display panel offers all three. */
/** @{ */
#define PRVSLY_SETTING_RESOLUTION "resolution"   /**< The key: `"resolution"`. */
/** The display's preferred mode, from its EDID: `"auto"`, and so any value
 *  the reader doesn't know. */
#define PRVSLY_RESOLUTION_AUTO "auto"
/** 1080 lines: `"1920x1080"`, 1080p at 60 or 50 Hz, whichever is nearer the
 *  emulator's frame rate, if the display lists that one. */
#define PRVSLY_RESOLUTION_1080 "1920x1080"
/** 720 lines: `"1280x720"`, 720p at 60 or 50 Hz, as for 1080 lines. */
#define PRVSLY_RESOLUTION_720 "1280x720"
/** The lines `prvsly_resolution_lines()` gives for `PRVSLY_RESOLUTION_AUTO`:
 *  `0`. `kms::RequestedMode()` takes the display's preferred mode for it,
 *  and `kms::ModeRequest::lines` has it as its default. */
#define PRVSLY_RESOLUTION_AUTO_LINES 0U
/** The lines of `PRVSLY_RESOLUTION_1080`: `1080`, for which
 *  `kms::CtaSizeWithLines()` gives 1920x1080. */
#define PRVSLY_RESOLUTION_1080_LINES 1080U
/** The lines of `PRVSLY_RESOLUTION_720`: `720`, for which
 *  `kms::CtaSizeWithLines()` gives 1280x720. */
#define PRVSLY_RESOLUTION_720_LINES 720U
/** Without the setting: `PRVSLY_RESOLUTION_AUTO`. */
#define PRVSLY_SETTING_RESOLUTION_DEFAULT PRVSLY_RESOLUTION_AUTO
/** @} */

/** @name The picture's size as a share of the screen's, on the side it fills.
 *
 * The Pi reads it each time the emulator lays out its picture
 * (`HostAv::SetView` in `boards/raspberry-pi/kernel/host_av_pi4.cpp`), and
 * `av::PlaceView()` sizes the picture by it through `prvsly_scale()`. The
 * F12 menu's Display panel offers `0.80` to `1.00` in steps of `0.05`, for
 * a TV that cuts off the edges. */
/** @{ */
#define PRVSLY_SETTING_SCALE "scale"             /**< The key: `"scale"`. */
/** `0.1`: scales at or below it count as the default. */
#define PRVSLY_SCALE_MIN 0.1
/** The largest scale, `1.0`, at which the side the picture fills reaches
 *  the screen's edge; scales above it count as the default. */
#define PRVSLY_SCALE_MAX 1.0
/** Without the setting, with one that isn't a number, or with one outside
 *  the range: `PRVSLY_SCALE_MAX`, as large as the screen takes. */
#define PRVSLY_SETTING_SCALE_DEFAULT PRVSLY_SCALE_MAX
/** @} */

/** @name The name the Pi asks DHCP for and answers to as name.local.
 *
 * The Pi reads it once, as it starts, whether or not a network is chosen
 * (`ChooseHostname` in `boards/raspberry-pi/network/name.cpp`), through
 * `prvsly_hostname()`, and logs a setting that is no hostname. Its mDNS responder answers to the
 * name, or to it with `-2` and on where another host has it
 * (`core/mdns/responder.hpp`); the admin answers to the name, and the emulator's
 * `gethostname()` gives it (`prvsly_socket_gethostname` in
 * `emulator/previous/sockets/socket_calls.cpp`). */
/** @{ */
#define PRVSLY_SETTING_HOSTNAME "hostname"            /**< The key: `"hostname"`. */
/** The fewest characters: `2`, as RFC 952 allows no single-character name.
 *  A shorter one is no hostname. */
#define PRVSLY_HOSTNAME_LENGTH_MIN 2U
/** The most: `30`, what Circle's DHCP client takes
 *  (`lib/net/dhcpclient.cpp`). A longer one is no hostname. With a suffix up
 *  to `-99` the name stays within an mDNS label's `63` characters. */
#define PRVSLY_HOSTNAME_LENGTH_MAX 30U
/** The one character a name may have besides letters and digits: `'-'`,
 *  neither first nor last. */
#define PRVSLY_HOSTNAME_HYPHEN '-'
/** Without the setting, or with one that is no hostname: `"previously"`. */
#define PRVSLY_SETTING_HOSTNAME_DEFAULT "previously"
/** @} */

/** @name The network the Pi joins.
 *
 * The Pi reads it once, as it starts (`StartNetwork` in
 * `boards/raspberry-pi/network/link.cpp`). The F12 menu's Network panel
 * offers all three, chooses `"wifi"` once a network is chosen from a scan,
 * and writes `"wifi"` only with a Wi-Fi file the Pi can join from
 * (`ConnectionToWrite()` in `interface/f12/menu_settings.hpp`); a change
 * takes effect after a reboot. */
/** @{ */
#define PRVSLY_SETTING_NETWORK "network"          /**< The key: `"network"`. */
/** None: `"off"`, and so any value the reader doesn't know. The Pi logs
 *  `"No network chosen"` and sets no time zone, and the time, the mDNS
 *  responder and the admin don't start. */
#define PRVSLY_NETWORK_OFF "off"
/** Ethernet: `"ethernet"`. */
#define PRVSLY_NETWORK_ETHERNET "ethernet"
/** Wi-Fi, as `PRVSLY_WIFI_CONFIG_PATH` says: `"wifi"`. Without that file,
 *  Wi-Fi starts for scanning only. */
#define PRVSLY_NETWORK_WIFI "wifi"
/** The Wi-Fi network's settings on the card: `"/wpa_supplicant.conf"`, the
 *  network's name, password and country in the form Circle's WPA reads. It
 *  lies in the card's root whatever the `root` setting says. The Pi joins
 *  the network it names (`JoinWifi` in
 *  `boards/raspberry-pi/network/link.cpp`), the card ships a template of it
 *  (`sdcard/wpa_supplicant.conf.example`), the admin downloads and replaces
 *  it there (`kWifi` in `interface/admin-listed-files/listed_files.hpp`), and
 *  the F12 menu's Network panel reads and writes it
 *  (`interface/f12/wifi_file.hpp`). */
#define PRVSLY_WIFI_CONFIG_PATH "/wpa_supplicant.conf"
/** Without the setting: `PRVSLY_NETWORK_OFF`. */
#define PRVSLY_SETTING_NETWORK_DEFAULT PRVSLY_NETWORK_OFF
/** @} */

/** @name The time zone, as minutes east of UTC.
 *
 * The Pi reads it once, as the network starts, and sets the C library's and
 * Circle's zone by it (`SetTimeZone` in
 * `boards/raspberry-pi/network/clock.cpp`); with `network` off it is not
 * read. The emulator reads it as the NeXT starts, network or not, and
 * writes that zone into the hard disks' NeXTSTEP
 * (`ApplyGuestTimeZone` in `emulator/previous/machine/guest_zone.cpp`). A zone `1440` minutes or more from UTC is not set
 * (`kTimeZoneMinutesLimit` in `core/network/time_zone.hpp`). The F12 menu's
 * Network panel offers UTC-12 to UTC+14, `-720` to `840`, and a change takes
 * effect after a reboot. */
/** @{ */
#define PRVSLY_SETTING_TIMEZONE "timezone"        /**< The key: `"timezone"`. */
/** Without the setting, or with one that isn't a whole number: `0`, UTC. */
#define PRVSLY_SETTING_TIMEZONE_DEFAULT 0
/** @} */

/** @name The HTTP admin, the Pi's web UI.
 *
 * The Pi reads the switch once, as the kernel starts, right after the
 * network's start (`Kernel::Start` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`), and it decides together with
 * the start counter whether the admin runs (`StartAdmin` in
 * `interface/admin-frame/start_guard.hpp`); without a network there is no
 * admin. A change in the F12 menu or the settings file takes effect after a
 * reboot. */
/** @{ */
/** The key of the switch: `"admin"`, read by `prvsly_setting_on()`. On starts
 *  the admin on port `80`, or `8080` where it cannot have `80` (`kAdminPorts`
 *  in `boards/raspberry-pi/admin/admin_start.hpp`), once the network is up, as
 *  long as the start counter allows it, and the emulator then shows its
 *  address once the network has one (`ShowAdmin` in
 *  `emulator/previous/machine/front_end.cpp`). Any value but an on word
 *  leaves it off. The F12 menu's Network panel writes `PRVSLY_SWITCH_ON` or
 *  `PRVSLY_SWITCH_OFF` from its Activate Web UI switch (`interface/f12/front/menu_front.cpp`),
 *  and switching it on also clears the start counter, so the next start
 *  brings back an admin the counter kept off (`AdminStartsToReset()` in
 *  `interface/f12/menu_settings.hpp`). */
#define PRVSLY_SETTING_ADMIN "admin"
/** Without the setting: `true`, on, so a card that names no `admin` starts
 *  the admin; `admin=0` keeps it off. */
#define PRVSLY_SETTING_ADMIN_DEFAULT true
/** The key of the switch for the admin's address at each start:
 *  `"admin_address"`, read by `prvsly_setting_on()` once a second until the
 *  address is shown. On shows the admin's address in its notification once
 *  the network has one (`ShowNetworkAddress` in
 *  `emulator/previous/machine/front_end.cpp`); off leaves it out. The claim
 *  code of an admin without a password is shown either way (`ShowAdmin`), as
 *  nobody could claim it otherwise. The F12 menu's Network panel writes
 *  `PRVSLY_SWITCH_ON` or `PRVSLY_SWITCH_OFF` from its Show Address at Start
 *  switch (`interface/f12/front/menu_front.cpp`). */
#define PRVSLY_SETTING_ADMIN_ADDRESS "admin_address"
/** Without the setting: `true`, on, so a card that names no `admin_address`
 *  shows the address at each start. */
#define PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT true
/** @} */

/** @name The UTCP discovery and native test endpoints.
 *
 * The admin reads the switch for every UTCP discovery and native system
 * request, so the F12 menu's change takes effect at once. Every build offers
 * these routes while the switch is on. */
/** @{ */
/** The key of the UTCP switch: `"utcp"`, read by `prvsly_setting_on()`. On
 *  accepts authenticated discovery and native system requests; off closes
 *  `/utcp`, `/openapi.json` and the native system routes. The F12 menu's
 *  Network panel writes `PRVSLY_SWITCH_ON` or `PRVSLY_SWITCH_OFF` from its
 *  UTCP switch (`interface/f12/front/menu_front.cpp`). */
#define PRVSLY_SETTING_UTCP "utcp"
/** Without the setting: `true`, on, so every build offers UTCP until it is
 *  switched off. */
#define PRVSLY_SETTING_UTCP_DEFAULT true
/** @} */

/** @name Sound. */
/** @{ */
/** The key of the NeXT's sound switch: `"sound"`, read by
 *  `prvsly_setting_on()` once, as the emulator starts (`StartupSettings` in
 *  `emulator/previous/machine/machine_settings.cpp`). On plays the NeXT's
 *  sound; any value but an on word keeps it silent (`Audio_Output_Enable` in
 *  `emulator/previous/sound/sound_calls.cpp`). */
#define PRVSLY_SETTING_SOUND "sound"
/** Without the setting: `true`, on. */
#define PRVSLY_SETTING_SOUND_DEFAULT true
/** The key of the volume: `"volume"`, in percent, `0` to
 *  `PRVSLY_SETTING_VOLUME_MAX`; a number outside counts as the nearer end.
 *  The emulator reads it once and turns the NeXT's sound down by it
 *  (`prvsly_next_volume` in `emulator/previous/sound/sound_calls.cpp`). The
 *  F12 menu's Sound panel sets it in steps of `10`, and the emulator saves
 *  it to the settings file at once (`prvsly_next_set_volume`). */
#define PRVSLY_SETTING_VOLUME "volume"
/** Without the setting, or with one that isn't a whole number: `100`,
 *  full. */
#define PRVSLY_SETTING_VOLUME_DEFAULT 100
/** Full: `100`, at which the samples are written as they are; `0` is
 *  silent, and a volume between scales them (`prvsly::ScaleVolume`). */
#define PRVSLY_SETTING_VOLUME_MAX 100
/** The key of the sound kept queued at the output, in milliseconds:
 *  `"audio_buffer_ms"`, `PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN` to
 *  `PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX`. The emulator reads it each time it
 *  opens the sound, as it starts and after a display mode change, and paces
 *  the NeXT's sound to keep queued what the output keeps of it
 *  (`prvsly_next_sound_open` in `emulator/previous/sound/sound_calls.cpp`).
 *  The Pi's queue holds the whole range, and the Pi keeps at least two of
 *  its output's transfers: 16 ms on the Pi 4's HDMI and headphone jack and
 *  64 ms on the Pi 5's HDMI, so the Pi 5 keeps 64 ms for anything less. A
 *  USB sound device's transfers are the ones its driver sends
 *  (`prvsly::KeptLatencyFrames` and `prvsly::UsbSoundQueue` in
 *  `boards/raspberry-pi/sound/sound_latency.hpp`). */
#define PRVSLY_SETTING_AUDIO_BUFFER_MS "audio_buffer_ms"
/** Without the setting, or with one that isn't a whole number: `120`. */
#define PRVSLY_SETTING_AUDIO_BUFFER_MS_DEFAULT 120
/** The least taken: `20`; less is taken as this. */
#define PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN 20
/** The most taken: `500`; more is taken as this. */
#define PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX 500
/** @} */

/** @name Where the emulator's files are, and how its picture is drawn. */
/** @{ */
/** The key of the folder on the card the roms, disks and `previous.cfg` are
 *  in: `"root"`, any path. The emulator builds its paths on the card from
 *  it (`prvsly_next_card_root` in
 *  `emulator/previous/machine/machine_settings.cpp`): the ROM search,
 *  `previous.cfg`, Previous's `HOME`, and the F12 menu's disks folder. */
#define PRVSLY_SETTING_ROOT "root"
/** Without the setting: `"/"`, the card's root. */
#define PRVSLY_SETTING_ROOT_DEFAULT "/"
/** The key of a factor on the picture's aspect ratio, for a display whose
 *  pixels aren't square: `"aspect"`, any number. The emulator multiplies the
 *  NeXT screen's aspect by it each time it lays out its picture
 *  (`ApplyView` in `emulator/previous/machine/front_end.cpp`): a larger
 *  factor makes the picture wider against its height. A factor of `0` or
 *  less gives a square picture (`av::PlaceView()`). */
#define PRVSLY_SETTING_ASPECT "aspect"
/** Without the setting, or with one that isn't a number: `1.0`, square
 *  pixels. */
#define PRVSLY_SETTING_ASPECT_DEFAULT 1.0
/** @} */

/** @name The boot screen: the board and the wordmark the Pi shows while the
 *  NeXT starts behind them.
 *
 * The emulator reads both once, as it starts the NeXT, through
 * `prvsly_boot_screen()` and `prvsly_boot_screen_time()`, and shows the
 * boot screen for that start (`interface/boot/`). The F12 menu's Display
 * panel offers every value, and a change shows at the next start. */
/** @{ */
#define PRVSLY_SETTING_BOOT_SCREEN "boot_screen"  /**< The key: `"boot_screen"`. */
/** None: `"off"`. The NeXT's own picture shows from the start. */
#define PRVSLY_BOOT_SCREEN_OFF "off"
/** The board and the wordmark standing above the vertical middle: `"still"`.
 *  They come in and go as the animated ones fly in and out, and stand for the
 *  time set in between. */
#define PRVSLY_BOOT_SCREEN_STILL "still"
/** The board flying in, gliding past the middle for the time set and flying
 *  out, its wordmark coming and going with it: `"animated"`, and so any
 *  value the reader doesn't know. */
#define PRVSLY_BOOT_SCREEN_ANIMATED "animated"
/** Without the setting: `PRVSLY_BOOT_SCREEN_ANIMATED`. */
#define PRVSLY_SETTING_BOOT_SCREEN_DEFAULT PRVSLY_BOOT_SCREEN_ANIMATED
/** The key of how long it stands, in seconds: `"boot_screen_time"`, from
 *  `PRVSLY_BOOT_SCREEN_TIME_MIN` to `PRVSLY_BOOT_SCREEN_TIME_MAX` in steps
 *  of `PRVSLY_BOOT_SCREEN_TIME_STEP`. Animated, the board glides past the
 *  middle for that long; still, it stands for that long. Coming in and going
 *  take their own time besides. */
#define PRVSLY_SETTING_BOOT_SCREEN_TIME "boot_screen_time"
/** The shortest: `2.0` seconds; a shorter time is taken as this. */
#define PRVSLY_BOOT_SCREEN_TIME_MIN 2.0
/** The longest: `6.0` seconds; a longer time is taken as this. */
#define PRVSLY_BOOT_SCREEN_TIME_MAX 6.0
/** The step: `0.5` seconds; a time between two is taken as the nearer. */
#define PRVSLY_BOOT_SCREEN_TIME_STEP 0.5
/** Without the setting, or with one that isn't a number: `3.5` seconds. */
#define PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT 3.5
/** @} */

/** @name The NeXT's SCSI activity LED on the Pi.
 *
 * The Pi reads the pin once, after the card's settings load
 * (`Kernel::StartCard()` in `boards/raspberry-pi/kernel/pi_kernel.cpp`). A
 * change takes effect after a reboot. */
/** @{ */
/** The BCM GPIO that drives the LED: `"scsi_led_gpio"`. */
#define PRVSLY_SETTING_SCSI_LED_GPIO "scsi_led_gpio"
/** Without the setting: `-1`, no pin and no LED. A valid pin is on the 40-pin
 *  header and not reserved (`ScsiLedPin()` in
 *  `boards/raspberry-pi/gpio/scsi_led.hpp`). */
#define PRVSLY_SETTING_SCSI_LED_GPIO_DEFAULT (-1)
/** @} */

/** What the F12 menu writes for a switch that is on: `"1"`, the first of the
 *  words `prvsly_setting_on()` reads as on. */
#define PRVSLY_SWITCH_ON "1"
/** What the F12 menu writes for a switch that is off: `"0"`, which
 *  `prvsly_setting_on()` reads as off, as it reads every word not on. */
#define PRVSLY_SWITCH_OFF "0"

/**
 * @brief Reads a switch.
 *
 * The one rule for every on-or-off setting, which the kernel, the emulator
 * and the F12 menu all call: `admin` and `sound`, through
 * `SettingsStore::On()` too.
 *
 * @param value The setting's value; `NULL` or empty without the setting.
 * @param default_value What the switch is without the setting: `true` for
 *        on, `false` for off.
 * @return `true` for `"1"`, `"yes"`, `"true"` or `"on"`, `false` for any
 *         other value, and @p default_value without the setting.
 */
static inline bool prvsly_setting_on(const char *value, bool default_value)
{
	static const char *const on_words[] = {PRVSLY_SWITCH_ON, "yes", "true", "on"};
	if (value == NULL || value[0] == '\0')
		return default_value;
	for (size_t index = 0; index < sizeof on_words / sizeof on_words[0]; index++) {
		if (strcmp(value, on_words[index]) == 0)
			return true;
	}
	return false;
}

/**
 * @brief Where the sound goes, as `audio_out` says.
 *
 * The Pi turns each into its sound's output (`SoundOutput` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`), and the F12 menu's Sound
 * panel finds the radio button of each (`OutputChoice()` in
 * `interface/f12/menu_settings.hpp`).
 */
enum prvsly_audio_out {
	PRVSLY_SOUND_AUTO,        /**< The board's choice: `0`, `"auto"`. */
	PRVSLY_SOUND_HDMI,        /**< HDMI: `1`, `"hdmi"`. */
	PRVSLY_SOUND_HEADPHONES,  /**< The headphone jack: `2`, `"analog"` or `"headphones"`. */
	PRVSLY_SOUND_USB          /**< A USB sound device: `3`, `"usb"`. */
};

/**
 * @brief Reads `audio_out`.
 * @param value The setting's value, not `NULL`.
 * @return Where the sound goes; anything unknown is the board's choice,
 *         `PRVSLY_SOUND_AUTO`.
 */
static inline enum prvsly_audio_out prvsly_audio_out(const char *value)
{
	if (strcmp(value, PRVSLY_AUDIO_OUT_HDMI) == 0)
		return PRVSLY_SOUND_HDMI;
	if (strcmp(value, PRVSLY_AUDIO_OUT_ANALOG) == 0 ||
	    strcmp(value, PRVSLY_AUDIO_OUT_HEADPHONES) == 0)
		return PRVSLY_SOUND_HEADPHONES;
	if (strcmp(value, PRVSLY_AUDIO_OUT_USB) == 0)
		return PRVSLY_SOUND_USB;
	return PRVSLY_SOUND_AUTO;
}

/**
 * @brief Reads `resolution`.
 * @param value The setting's value, not `NULL`.
 * @return The lines asked for, `1080` or `720`, or
 *         `PRVSLY_RESOLUTION_AUTO_LINES` for the display's preferred mode,
 *         which is also what anything unknown gets.
 */
static inline unsigned prvsly_resolution_lines(const char *value)
{
	if (strcmp(value, PRVSLY_RESOLUTION_1080) == 0)
		return PRVSLY_RESOLUTION_1080_LINES;
	if (strcmp(value, PRVSLY_RESOLUTION_720) == 0)
		return PRVSLY_RESOLUTION_720_LINES;
	return PRVSLY_RESOLUTION_AUTO_LINES;
}

/**
 * @brief Reads `scale`.
 * @param value The setting's value, any number.
 * @return The value if it is above `PRVSLY_SCALE_MIN` and at most
 *         `PRVSLY_SCALE_MAX`, else the default, `1.0`.
 */
static inline double prvsly_scale(double value)
{
	if (value <= PRVSLY_SCALE_MIN || value > PRVSLY_SCALE_MAX)
		return PRVSLY_SETTING_SCALE_DEFAULT;
	return value;
}

/**
 * @brief What the boot screen shows, as `boot_screen` says.
 *
 * The emulator shows the boot screen by it, and the F12 menu's Display
 * panel indexes its radio buttons by it.
 */
enum prvsly_boot_screen {
	PRVSLY_BOOT_NONE,      /**< None: `0`, `"off"`. */
	PRVSLY_BOOT_STILL,     /**< The board and the wordmark standing: `1`, `"still"`. */
	PRVSLY_BOOT_ANIMATED   /**< The board flying past: `2`, `"animated"`. */
};

/**
 * @brief Reads `boot_screen`.
 * @param value The setting's value, not `NULL`.
 * @return What the boot screen shows; anything unknown is animated,
 *         `PRVSLY_BOOT_ANIMATED`.
 */
static inline enum prvsly_boot_screen prvsly_boot_screen(const char *value)
{
	if (strcmp(value, PRVSLY_BOOT_SCREEN_OFF) == 0)
		return PRVSLY_BOOT_NONE;
	if (strcmp(value, PRVSLY_BOOT_SCREEN_STILL) == 0)
		return PRVSLY_BOOT_STILL;
	return PRVSLY_BOOT_ANIMATED;
}

/**
 * @brief The value `boot_screen` is written as, which `prvsly_boot_screen()`
 *        reads back as the same.
 * @param kind What the boot screen shows; a value outside the enum is
 *        animated.
 * @return `PRVSLY_BOOT_SCREEN_OFF`, `PRVSLY_BOOT_SCREEN_STILL` or
 *         `PRVSLY_BOOT_SCREEN_ANIMATED`.
 */
static inline const char *prvsly_boot_screen_value(enum prvsly_boot_screen kind)
{
	if (kind == PRVSLY_BOOT_NONE)
		return PRVSLY_BOOT_SCREEN_OFF;
	if (kind == PRVSLY_BOOT_STILL)
		return PRVSLY_BOOT_SCREEN_STILL;
	return PRVSLY_BOOT_SCREEN_ANIMATED;
}

/**
 * @brief Reads `boot_screen_time`.
 * @param value The setting's value in seconds, any number.
 * @return The value taken to the nearer end of `PRVSLY_BOOT_SCREEN_TIME_MIN`
 *         to `PRVSLY_BOOT_SCREEN_TIME_MAX` and then to the nearest
 *         `PRVSLY_BOOT_SCREEN_TIME_STEP`, half a step up; the default,
 *         `3.5`, for a value that isn't a number.
 */
static inline double prvsly_boot_screen_time(double value)
{
	if (value > PRVSLY_BOOT_SCREEN_TIME_MAX)
		return PRVSLY_BOOT_SCREEN_TIME_MAX;
	if (value < PRVSLY_BOOT_SCREEN_TIME_MIN)
		return PRVSLY_BOOT_SCREEN_TIME_MIN;
	/* Neither above nor below the range, nor inside it: not a number. */
	if (!(value >= PRVSLY_BOOT_SCREEN_TIME_MIN))
		return PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT;
	/* Whole steps, counted from the range's start, half a step rounding up;
	 * the range holds them as an unsigned. */
	const double half_step = 0.5;
	unsigned steps = (unsigned)((value - PRVSLY_BOOT_SCREEN_TIME_MIN) / PRVSLY_BOOT_SCREEN_TIME_STEP + half_step);
	return PRVSLY_BOOT_SCREEN_TIME_MIN + (double)steps * PRVSLY_BOOT_SCREEN_TIME_STEP;
}

/**
 * @brief Whether a character may stand in a hostname.
 * @param character Any character.
 * @return `true` for an ASCII letter, a digit or a hyphen (RFC 952), `false`
 *         for any other.
 */
static inline bool prvsly_hostname_character(char character)
{
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
	       (character >= '0' && character <= '9') || character == PRVSLY_HOSTNAME_HYPHEN;
}

/**
 * @brief Whether a text is a hostname this Pi can take.
 *
 * RFC 952's syntax as RFC 1123, section 2.1, relaxes it: letters, digits
 * and hyphens, a letter or a digit first, no hyphen last, and at least
 * `PRVSLY_HOSTNAME_LENGTH_MIN` characters. One label, without a domain: the
 * Pi adds `.local` itself. At most `PRVSLY_HOSTNAME_LENGTH_MAX` characters.
 *
 * @param value The text; `NULL` is no hostname.
 * @return `true` if it is one, `false` otherwise.
 */
static inline bool prvsly_hostname_valid(const char *value)
{
	if (value == NULL)
		return false;
	size_t length = 0;
	while (value[length] != '\0') {
		if (length == PRVSLY_HOSTNAME_LENGTH_MAX || !prvsly_hostname_character(value[length]))
			return false;
		length++;
	}
	return length >= PRVSLY_HOSTNAME_LENGTH_MIN && value[0] != PRVSLY_HOSTNAME_HYPHEN &&
	       value[length - 1] != PRVSLY_HOSTNAME_HYPHEN;
}

/**
 * @brief Reads `hostname`.
 * @param value The setting's value; `NULL` without the setting.
 * @return The value if it is a hostname (`prvsly_hostname_valid()`), else
 *         `PRVSLY_SETTING_HOSTNAME_DEFAULT`.
 */
static inline const char *prvsly_hostname(const char *value)
{
	return prvsly_hostname_valid(value) ? value : PRVSLY_SETTING_HOSTNAME_DEFAULT;
}

#endif /* PRVSLY_CORE_SETTINGS_SETTINGS_H_ */
