/**
 * @file settings.h
 * @brief The settings the kernel reads: their keys, values and defaults,
 *        and how a value is read.
 *
 * A setting comes from `cmdline.txt` or from `PRVSLY_SETTINGS_FILE`, where
 * the Cockpit saves it (`interface/f12/front/menu_front.cpp`) and which wins over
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
 *  its working folder (`boards/desktop/simulator/simulator.cpp`). The Cockpit
 *  and the emulator's volume write it, and the admin downloads and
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
 *  free again; `admin::ResetAdminStarts()` writes it once the admin has run
 *  `admin::kProofSeconds`, and again once its first request has
 *  (`admin::StartProof`), before every restart and switching off of the Pi
 *  that Previously does itself, and at a boot whose admin was left off once
 *  it has run `admin::kProofSeconds`. */
#define PRVSLY_ADMIN_STARTS_FILE "previously-admin.starts"

/** The HTTP admin's sessions kept across a restart: `"previously-admin.sessions"`,
 *  in the card's root. The emulator writes it just before the kernel restarts
 *  the Pi (`prvsly_admin_keep_sessions()` in `host/admin.h`), and the next
 *  start reads it once and removes it before it decides whether the admin runs
 *  (`TakeKeptSessions()` in `boards/raspberry-pi/admin/kept_sessions_file.hpp`).
 *  The admin's file routes never serve it, since it holds the browsers'
 *  sessions. */
#define PRVSLY_ADMIN_SESSIONS_FILE "previously-admin.sessions"

/** The HTTP admin's choice whether the Pi looks for new releases on its own:
 *  `"previously-updates.json"`, in the card's root. It holds
 *  `{"automatic":true}` or `{"automatic":false}`, as the Python admin's
 *  `updates.json` does; without it, and with anything else in it, the Pi
 *  looks (`admin::AutomaticIn()` in `interface/admin-update/update_choice.hpp`).
 *  The Pi's admin reads it once and replaces it whole when Preferences
 *  changes the choice (`boards/raspberry-pi/admin/card_update_choice.hpp`). */
#define PRVSLY_UPDATE_CHOICE_FILE "previously-updates.json"

/** @name Logging: where the log goes.
 *
 * The Pi reads it once, as it starts (`Kernel::StartConsole` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`), and `LogDestinationFor()` in
 * `boards/raspberry-pi/log/log_destination.hpp` turns the value into a
 * destination; until then the log goes to the serial port. */
/** @{ */
#define PRVSLY_SETTING_LOGGING "enable_logging"  /**< The key: `"enable_logging"`. */
/** Nowhere: `"off"`, and so any value but `"uart"` and `"file"`. The log
 *  device drops every line (`LogDevice::Write` in
 *  `boards/raspberry-pi/log/log_device.cpp`). */
#define PRVSLY_LOGGING_OFF "off"
/** The serial port: `"uart"`. */
#define PRVSLY_LOGGING_UART "uart"
/** The file `/previously.log` on the SD card, and not the serial port:
 *  `"file"`. The file starts with what was logged since the Pi started
 *  (`Kernel::SetLogDestination`). */
#define PRVSLY_LOGGING_FILE "file"
/** Without the setting: `PRVSLY_LOGGING_OFF`. */
#define PRVSLY_SETTING_LOGGING_DEFAULT PRVSLY_LOGGING_OFF
/** @} */

/** @name Sound output: where the Pi's sound goes.
 *
 * The Pi reads it once, as it sets up the sound (`SoundOutput` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`), through
 * `prvsly_audio_out()`. The Cockpit's Sound panel offers `"auto"`,
 * `"usb"`, `"hdmi"` and `"analog"` (`kOutputValues` in
 * `interface/f12/menu_settings.cpp`), and a change takes effect after a
 * reboot. */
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
/** The headphone jack, as the Cockpit saves it: `"analog"`. A board without
 *  one, the Pi 400 and the Pi 5 and 500, sends the sound to HDMI and logs
 *  that. */
#define PRVSLY_AUDIO_OUT_ANALOG "analog"
/** The headphone jack too: `"headphones"`, the same as `"analog"`. */
#define PRVSLY_AUDIO_OUT_HEADPHONES "headphones"
/** A USB sound device alone: `"usb"`. Without one the Pi plays no sound and
 *  logs a warning, until one is plugged in, on any socket, which then plays.
 *  The Sound panel's USB button writes it. */
#define PRVSLY_AUDIO_OUT_USB "usb"
/** Without the setting: `PRVSLY_AUDIO_OUT_AUTO`. */
#define PRVSLY_SETTING_AUDIO_OUT_DEFAULT PRVSLY_AUDIO_OUT_AUTO
/** @} */

/** @name The Pi 4 and 5's display driver (`docs/raspberry-pi-4.md`).
 *
 * The Pi reads it once, as it sets up the display (`VideoDriver` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`). */
/** @{ */
#define PRVSLY_SETTING_VIDEO_DRIVER "video_driver"  /**< The key: `"video_driver"`. */
/** As `"hvs"`, with the kernel setting the video mode too: `"kms"`, and so
 *  any value the reader doesn't know. The resolution setting and the
 *  emulator's frame rate choose the mode (`Pi4Video::MatchRate` in
 *  `boards/raspberry-pi/picture/video_output.cpp`), and only with it does
 *  the Cockpit's Display panel offer the resolution. */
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
 * emulator starts, and after the Cockpit changes it (`HostAv::MatchRate` in
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`). `prvsly_resolution_lines()`
 * turns it into lines, from which `kms::RequestedMode()` chooses the mode.
 * The Cockpit's Display panel offers all four. */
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
/** 768 lines: `"1024x768"`, the display's own 1024x768 mode whose refresh
 *  is nearest the emulator's frame rate, among its EDID's detailed timings,
 *  as no CTA mode has that size (VESA DMT's 1024x768 at 60 Hz, 65 MHz). */
#define PRVSLY_RESOLUTION_768 "1024x768"
/** The lines `prvsly_resolution_lines()` gives for `PRVSLY_RESOLUTION_AUTO`:
 *  `0`. `kms::RequestedMode()` takes the display's preferred mode for it,
 *  and `kms::ModeRequest::lines` has it as its default. */
#define PRVSLY_RESOLUTION_AUTO_LINES 0U
/** The lines of `PRVSLY_RESOLUTION_1080`: `1080`, for which
 *  `kms::SizeWithLines()` gives 1920x1080. */
#define PRVSLY_RESOLUTION_1080_LINES 1080U
/** The lines of `PRVSLY_RESOLUTION_720`: `720`, for which
 *  `kms::SizeWithLines()` gives 1280x720. */
#define PRVSLY_RESOLUTION_720_LINES 720U
/** The lines of `PRVSLY_RESOLUTION_768`: `768`, for which
 *  `kms::SizeWithLines()` gives 1024x768. */
#define PRVSLY_RESOLUTION_768_LINES 768U
/** Without the setting: `PRVSLY_RESOLUTION_AUTO`. */
#define PRVSLY_SETTING_RESOLUTION_DEFAULT PRVSLY_RESOLUTION_AUTO
/** @} */

/** @name The picture's size as a share of the screen's, on the side it fills.
 *
 * The Pi reads it each time the emulator lays out its picture
 * (`HostAv::SetView` in `boards/raspberry-pi/kernel/host_av_pi4.cpp`), and
 * `av::PlaceView()` sizes the picture by it through `prvsly_scale()`. The
 * Cockpit's Display panel offers `0.80` to `1.00` in steps of `0.05`, for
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
 * `prvsly_hostname()`, and logs a setting that is no hostname. A card that
 * holds no settings file yet is on its first start, which sets it from the
 * hostname Raspberry Pi Imager wrote, where neither `cmdline.txt` nor the
 * settings file names one (`PrepareFirstStartHostname` in
 * `boards/raspberry-pi/admin/first_start_card.hpp`). Its mDNS responder answers to the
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
 * `boards/raspberry-pi/network/link.cpp`). The Cockpit's Network panel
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
 *  (`card/wpa_supplicant.conf.example`), the admin downloads and replaces
 *  it there (`kWifi` in `interface/admin-listed-files/listed_files.hpp`), and
 *  the Cockpit's Network panel reads and writes it
 *  (`interface/f12/wifi_file.hpp`). */
#define PRVSLY_WIFI_CONFIG_PATH "/wpa_supplicant.conf"
/** Without the setting: `PRVSLY_NETWORK_OFF`. */
#define PRVSLY_SETTING_NETWORK_DEFAULT PRVSLY_NETWORK_OFF
/** @} */

/** @name The time zone, as the name of a zone in tzdata.
 *
 * One of the zones the Cockpit's Network panel offers, as `"Europe/Berlin"`
 * (`kNamedZones` in `core/network/time_zone_table.hpp`); a whole number of
 * minutes east of UTC, which the setting held before, is a fixed zone of that
 * offset, and anything else UTC (`ReadTimeZone()` in
 * `core/network/time_zone.hpp`). The Pi reads it once, as the network starts,
 * and sets the C library's zone to its rule, daylight saving included, and
 * Circle's to the offset of the moment (`SetTimeZone` in
 * `boards/raspberry-pi/network/clock.cpp`); with `network` off it is not
 * read. The emulator reads it as the NeXT starts, network or not, and points
 * the hard disks' NeXTSTEP at its own file of that zone while
 * `PRVSLY_SETTING_TIMEZONE_NEXTSTEP` is on (`ApplyGuestTimeZone` in
 * `emulator/previous/machine/guest_zone.cpp`). A change takes effect after a
 * reboot. */
/** @{ */
#define PRVSLY_SETTING_TIMEZONE "timezone"        /**< The key: `"timezone"`. */
/** Without the setting: `"Etc/UTC"`, UTC. */
#define PRVSLY_SETTING_TIMEZONE_DEFAULT "Etc/UTC"
/** The key of the switch that applies the time zone to NeXTSTEP:
 *  `"timezone_nextstep"`, read by `prvsly_setting_on()` once as the emulator
 *  starts. On points each hard disk's NeXTSTEP at its own file of the
 *  `timezone` setting's zone before the NeXT starts (`ApplyGuestTimeZone` in
 *  `emulator/previous/machine/guest_zone.cpp`), in place of a zone chosen in
 *  NeXTSTEP's Preferences, whose file stays as it is; off leaves NeXTSTEP's
 *  own zone as it is. The Pi's
 *  own clocks follow `timezone` either way. The Cockpit's Network panel
 *  writes `PRVSLY_SWITCH_ON` or `PRVSLY_SWITCH_OFF` from its Apply to NeXTSTEP
 *  switch (`interface/f12/front/menu_front.cpp`), and a change takes effect
 *  after a reboot. */
#define PRVSLY_SETTING_TIMEZONE_NEXTSTEP "timezone_nextstep"
/** Without the setting: `false`, off, so the zone set in NeXTSTEP counts. */
#define PRVSLY_SETTING_TIMEZONE_NEXTSTEP_DEFAULT false
/** @} */

/** @name The keyboard layout the Cockpit types with.
 *
 * XKB's name of one of the layouts in `kLayoutNames`
 * (`core/input/keyboard_layout_table.hpp`): `"us"`, `"gb"`, `"de"`, `"ch"`,
 * `"fr"`, `"it"`, `"es"` or `"se"`. Every text entry of the Cockpit, the
 * admin password and the Wi-Fi password among them, turns a key into the
 * character that layout types (`KeyboardTyping` in
 * `core/input/keyboard_layout.hpp`); any other name types as `"us"`. The
 * Keyboard & Mouse panel's Layout pop-up list writes it, and it takes effect
 * at once (`interface/f12/front/menu_front.cpp`). A card that holds no
 * settings file yet is on its first start, which sets it from the keyboard
 * layout Raspberry Pi Imager wrote (`PrepareFirstStartKeyboard` in
 * `boards/raspberry-pi/admin/first_start_card.hpp`). The NeXT's own keyboard
 * does not follow it: NeXTSTEP sets its own. */
/** @{ */
#define PRVSLY_SETTING_KEYBOARD "keyboard"  /**< The key: `"keyboard"`. */
/** Without the setting: `"us"`, the U.S. layout. */
#define PRVSLY_SETTING_KEYBOARD_DEFAULT "us"
/** @} */

/** @name The HTTP admin, the Pi's web UI.
 *
 * The Pi reads the switch once, as the kernel starts, right after the
 * network's start (`Kernel::Start` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`), and it decides together with
 * the start counter whether the admin runs (`StartAdmin` in
 * `interface/admin-frame/start_guard.hpp`); without a network there is no
 * admin. A change in the Cockpit or the settings file takes effect after a
 * reboot. */
/** @{ */
/** The key of the switch: `"admin"`, read by `prvsly_setting_on()`. On starts
 *  the admin on port `8810`, or `8080` where it cannot have `8810` (`kAdminPorts`
 *  in `boards/raspberry-pi/admin/admin_start.hpp`), once the network is up, as
 *  long as the start counter allows it, and the emulator then shows its
 *  address once the network has one (`ShowAdmin` in
 *  `emulator/previous/machine/front_end.cpp`). Any value but an on word
 *  leaves it off. The Cockpit's Administration panel writes `PRVSLY_SWITCH_ON` or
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
 *  nobody could claim it otherwise. The Cockpit's Administration panel writes
 *  `PRVSLY_SWITCH_ON` or `PRVSLY_SWITCH_OFF` from its Show Address at Start
 *  switch (`interface/f12/front/menu_front.cpp`). */
#define PRVSLY_SETTING_ADMIN_ADDRESS "admin_address"
/** Without the setting: `true`, on, so a card that names no `admin_address`
 *  shows the address at each start. */
#define PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT true
/** @} */

/** @name The UTCP discovery and native test endpoints.
 *
 * The board stores the setting as a switch before the emulator starts, and
 * the Cockpit stores it again with each change (`core/settings/utcp_open.hpp`).
 * The admin reads that switch for every UTCP discovery and native system
 * request, so the menu's change takes effect at once. Every build offers
 * these routes while the switch is on. */
/** @{ */
/** The key of the UTCP switch: `"utcp"`, read by `prvsly_setting_on()`. On
 *  accepts authenticated discovery and native system requests; off closes
 *  `/utcp`, `/openapi.json` and the native system routes. The Cockpit's
 *  Administration panel writes `PRVSLY_SWITCH_ON` or `PRVSLY_SWITCH_OFF` from
 *  its UTCP switch (`interface/f12/front/menu_front.cpp`). */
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
 *  Cockpit's Sound panel sets it in steps of `10`, and the emulator saves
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
 *  in: `"root"`, any path up to `127` characters. The board takes it once,
 *  before the emulator starts (`prvsly_next_settle_card_root` in
 *  `emulator/previous/machine/machine_settings.cpp`), so a change takes
 *  effect at the next start. The emulator and the admin build their paths
 *  on the card from that copy (`prvsly_next_card_root`): the ROM search,
 *  `previous.cfg`, Previous's `HOME`, and the Cockpit's disks folder. */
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

/** @name The boot screen: the emulated NeXT and the wordmark the Pi shows on
 *  a gradient while the NeXT starts behind them.
 *
 * The emulator reads the switch and how long the boot screen stands once, as
 * it starts the NeXT, through `prvsly_boot_screen_on()` and
 * `prvsly_boot_screen_seconds()`, and shows the boot screen for that start or
 * not (`interface/boot/`). The Cockpit's Startup panel writes
 * `PRVSLY_SWITCH_ON` or `PRVSLY_SWITCH_OFF` from its Custom Boot-Screen
 * switch and the seconds from its Duration slider, and a change shows at the
 * next start. */
/** @{ */
/** The key of the switch: `"boot_screen"`. On shows the boot screen; off
 *  shows the NeXT's own picture from the start. */
#define PRVSLY_SETTING_BOOT_SCREEN "boot_screen"
/** A value of the switch that reads as on: `"still"`, one of the two values
 *  earlier versions of Previously write for a boot screen shown. */
#define PRVSLY_BOOT_SCREEN_STILL "still"
/** The other: `"animated"`, which reads as on too. Their `"off"` reads as
 *  off, as it does for every switch. */
#define PRVSLY_BOOT_SCREEN_ANIMATED "animated"
/** Without the setting: `true`, on, so a card that names no `boot_screen`
 *  shows it. */
#define PRVSLY_SETTING_BOOT_SCREEN_DEFAULT true
/** The key of how long the photo and the wordmark stand whole, between their
 *  fade in and their fade out, in whole seconds: `"boot_screen_seconds"`,
 *  `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to `PRVSLY_BOOT_SCREEN_SECONDS_MAX`
 *  (`Fade::stand` in `core/boot/boot_fade.hpp`). */
#define PRVSLY_SETTING_BOOT_SCREEN_SECONDS "boot_screen_seconds"
/** The shortest stand: `1` second, the Duration slider's first step. */
#define PRVSLY_BOOT_SCREEN_SECONDS_MIN 1
/** The longest: `10` seconds, its last step. */
#define PRVSLY_BOOT_SCREEN_SECONDS_MAX 10
/** Without the setting, or with one outside `PRVSLY_BOOT_SCREEN_SECONDS_MIN`
 *  to `PRVSLY_BOOT_SCREEN_SECONDS_MAX` or not a whole number: `4` seconds,
 *  so the boot screen stands `5.5` seconds in all (`kStandSeconds`). */
#define PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT 4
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

/** @name The fan on a board with a fan connector, the Pi 5 and the CM5
 *  (`prvsly_fan_connector()` in `host/system.h`).
 *
 * The board reads them as it starts and the Cockpit's Cooling panel writes
 * all four whenever it changes one (`ReadFanSetting()` in
 * `core/cooling/fan_policy.hpp` reads them, `core/cooling/fan_settings.hpp`
 * holds what was read for every core). The Pi reads what is held each time it
 * looks at the SoC's temperature, every `2` s, so a change takes effect at the
 * next look. */
/** @{ */
/** The key of how the fan runs: `"fan"`, `PRVSLY_FAN_HOLD` or
 *  `PRVSLY_FAN_ON_OFF`. The older `PRVSLY_FAN_CONTINUOUS` reads as the first
 *  and `PRVSLY_FAN_INTERVAL` as the second. */
#define PRVSLY_SETTING_FAN "fan"
/** Hold a temperature: `"hold"`, and so any value the reader doesn't know. The
 *  fan always runs, at the speed that holds `PRVSLY_SETTING_FAN_TARGET`. */
#define PRVSLY_FAN_HOLD "hold"
/** On and off: `"onoff"`. The fan runs at full speed from
 *  `PRVSLY_SETTING_FAN_ON_TEMP` and stops at `PRVSLY_SETTING_FAN_OFF_TEMP`,
 *  and stays as it was in between. */
#define PRVSLY_FAN_ON_OFF "onoff"
/** An older value, read as `PRVSLY_FAN_ON_OFF`: `"interval"`. Nothing writes
 *  it any more. */
#define PRVSLY_FAN_INTERVAL "interval"
/** An older value, read as `PRVSLY_FAN_HOLD` at the temperature of
 *  `PRVSLY_SETTING_FAN_ON_TEMP` where `PRVSLY_SETTING_FAN_TARGET` is missing:
 *  `"continuous"`. Nothing writes it any more. */
#define PRVSLY_FAN_CONTINUOUS "continuous"
/** Without the setting: `PRVSLY_FAN_HOLD`. */
#define PRVSLY_SETTING_FAN_DEFAULT PRVSLY_FAN_HOLD
/** The lowest temperature a fan setting takes: `40` C, the lowest
 *  `socmaxtemp` Circle's CPU throttle accepts (`lib/cputhrottle.cpp`). */
#define PRVSLY_FAN_TEMP_MIN 40
/** The highest temperature a fan setting takes: `80` C, below the `85` C at
 *  which the Pi 5's firmware slows the ARM down itself. */
#define PRVSLY_FAN_TEMP_MAX 80
/** The Cooling panel's step for each temperature: `5` C. */
#define PRVSLY_FAN_TEMP_STEP 5
/** The key of the temperature `PRVSLY_FAN_HOLD` holds, in whole degrees
 *  Celsius: `"fan_target"`, `PRVSLY_FAN_TEMP_MIN` to `PRVSLY_FAN_TEMP_MAX`. */
#define PRVSLY_SETTING_FAN_TARGET "fan_target"
/** Without the setting, or with one outside `PRVSLY_FAN_TEMP_MIN` to
 *  `PRVSLY_FAN_TEMP_MAX` or not a whole number: `55` C, unless `fan` is
 *  `PRVSLY_FAN_CONTINUOUS`, which holds `PRVSLY_SETTING_FAN_ON_TEMP`. */
#define PRVSLY_SETTING_FAN_TARGET_DEFAULT 55
/** The key of the temperature `PRVSLY_FAN_ON_OFF` switches the fan on at, in
 *  whole degrees Celsius: `"fan_on_temp"`, `PRVSLY_FAN_TEMP_MIN` to
 *  `PRVSLY_FAN_TEMP_MAX`. */
#define PRVSLY_SETTING_FAN_ON_TEMP "fan_on_temp"
/** Without the setting, or with one outside `PRVSLY_FAN_TEMP_MIN` to
 *  `PRVSLY_FAN_TEMP_MAX` or not a whole number: `60` C, Circle's default
 *  `socmaxtemp`. */
#define PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT 60
/** The key of the temperature `PRVSLY_FAN_ON_OFF` switches the fan off at, in
 *  whole degrees Celsius: `"fan_off_temp"`, `PRVSLY_FAN_OFF_TEMP_MIN` to
 *  `PRVSLY_FAN_OFF_TEMP_MAX`, and below `PRVSLY_SETTING_FAN_ON_TEMP`. Without
 *  it, or with one outside those, it is `PRVSLY_SETTING_FAN_ON_TEMP` less
 *  `PRVSLY_FAN_HYSTERESIS_C`. */
#define PRVSLY_SETTING_FAN_OFF_TEMP "fan_off_temp"
/** The lowest switch-off temperature: `35` C, `PRVSLY_FAN_HYSTERESIS_C` below
 *  the lowest switch-on temperature. */
#define PRVSLY_FAN_OFF_TEMP_MIN (PRVSLY_FAN_TEMP_MIN - PRVSLY_FAN_HYSTERESIS_C)
/** The highest switch-off temperature: `75` C, `PRVSLY_FAN_HYSTERESIS_C`
 *  below the highest switch-on temperature. */
#define PRVSLY_FAN_OFF_TEMP_MAX (PRVSLY_FAN_TEMP_MAX - PRVSLY_FAN_HYSTERESIS_C)
/** How far below the switch-on temperature the switch-off temperature lies
 *  at least, and where it lies without its setting: `5` C, as Circle's CPU
 *  throttle has it, so the fan does not switch at every reading near one
 *  temperature. */
#define PRVSLY_FAN_HYSTERESIS_C 5
/** @} */

/** @name Where each panel of the Cockpit opens.
 *
 * The menu stores a panel's place as its title bar is let go after a drag,
 * and reads every place as it opens (`interface/f12/panel_place.hpp`). A
 * value is the top left corner of the panel's frame in the menu's picture,
 * its column and its row, both whole numbers from `0`, as `"312,60"`.
 * Without the setting, with a value that is not two such numbers, and while
 * the panel would not lie wholly inside the picture there, the panel opens
 * where the menu's layout puts it. */
/** @{ */
#define PRVSLY_SETTING_PANEL_INFO_AT "panel_info_at"                     /**< The Info panel's: `"panel_info_at"`. */
#define PRVSLY_SETTING_PANEL_DISKS_AT "panel_disks_at"                   /**< The Disks panel's: `"panel_disks_at"`. */
#define PRVSLY_SETTING_PANEL_MACHINE_AT "panel_machine_at"               /**< The Machine panel's: `"panel_machine_at"`. */
#define PRVSLY_SETTING_PANEL_STARTUP_AT "panel_startup_at"               /**< The Startup panel's: `"panel_startup_at"`. */
#define PRVSLY_SETTING_PANEL_DISPLAY_AT "panel_display_at"               /**< The Display panel's: `"panel_display_at"`. */
#define PRVSLY_SETTING_PANEL_SOUND_AT "panel_sound_at"                   /**< The Sound panel's: `"panel_sound_at"`. */
#define PRVSLY_SETTING_PANEL_KEYBOARD_MOUSE_AT "panel_keyboard_mouse_at" /**< The Keyboard & Mouse panel's: `"panel_keyboard_mouse_at"`. */
#define PRVSLY_SETTING_PANEL_NETWORK_AT "panel_network_at"               /**< The Network panel's: `"panel_network_at"`. */
#define PRVSLY_SETTING_PANEL_ADMINISTRATION_AT "panel_administration_at" /**< The Administration panel's: `"panel_administration_at"`. */
#define PRVSLY_SETTING_PANEL_COOLING_AT "panel_cooling_at"               /**< The Cooling panel's: `"panel_cooling_at"`. */
/** @} */

/** What the Cockpit writes for a switch that is on: `"1"`, the first of the
 *  words `prvsly_setting_on()` reads as on. */
#define PRVSLY_SWITCH_ON "1"
/** What the Cockpit writes for a switch that is off: `"0"`, which
 *  `prvsly_setting_on()` reads as off, as it reads every word not on. */
#define PRVSLY_SWITCH_OFF "0"

/**
 * @brief Reads a switch.
 *
 * The one rule for every on-or-off setting, which the kernel, the emulator
 * and the Cockpit all call: `admin` and `sound`, through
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
 * `boards/raspberry-pi/kernel/host_av_pi4.cpp`), and the Cockpit's Sound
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
 * @return The lines asked for, `1080`, `720` or `768`, or
 *         `PRVSLY_RESOLUTION_AUTO_LINES` for the display's preferred mode,
 *         which is also what anything unknown gets.
 */
static inline unsigned prvsly_resolution_lines(const char *value)
{
	if (strcmp(value, PRVSLY_RESOLUTION_1080) == 0)
		return PRVSLY_RESOLUTION_1080_LINES;
	if (strcmp(value, PRVSLY_RESOLUTION_720) == 0)
		return PRVSLY_RESOLUTION_720_LINES;
	if (strcmp(value, PRVSLY_RESOLUTION_768) == 0)
		return PRVSLY_RESOLUTION_768_LINES;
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
 * @brief Reads `boot_screen`.
 *
 * The switch's rule (`prvsly_setting_on()`), and besides it the two values
 * earlier versions of Previously write, `"still"` and `"animated"`, read as
 * on.
 *
 * @param value The setting's value; `NULL` or empty without the setting.
 * @return `true` to show the boot screen: for an on word, `"still"` and
 *         `"animated"`, and without the setting
 *         (`PRVSLY_SETTING_BOOT_SCREEN_DEFAULT`); `false` for any other
 *         value, `"off"` among them.
 */
static inline bool prvsly_boot_screen_on(const char *value)
{
	if (value != NULL &&
	    (strcmp(value, PRVSLY_BOOT_SCREEN_STILL) == 0 || strcmp(value, PRVSLY_BOOT_SCREEN_ANIMATED) == 0))
		return true;
	return prvsly_setting_on(value, PRVSLY_SETTING_BOOT_SCREEN_DEFAULT);
}

/**
 * @brief Reads `boot_screen_seconds`.
 * @param value The setting as a whole number, as `prvsly_setting_int()`
 *        reads it with `PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT` as its
 *        fallback.
 * @return @p value from `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to
 *         `PRVSLY_BOOT_SCREEN_SECONDS_MAX`;
 *         `PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT` for any other.
 */
static inline int prvsly_boot_screen_seconds(int value)
{
	if (value < PRVSLY_BOOT_SCREEN_SECONDS_MIN || value > PRVSLY_BOOT_SCREEN_SECONDS_MAX)
		return PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT;
	return value;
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
