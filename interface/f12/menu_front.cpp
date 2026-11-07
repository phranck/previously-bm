/**
 * @file menu_front.cpp
 * @brief The F12 menu's turn on the emulator's thread, which every kernel
 *        and the desktop simulator open for F12 (`prvsly_front_menu()` in
 *        `emulator/previous/machine/front_calls.h`), and a message for F12 and
 *        Previously Menu... (`message_front.cpp`): `RunMenu()` in
 *        `menu_run.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "core/input/us_layout.hpp"
#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "core/network/wifi_config.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/next/next_images.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/card_folders.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/sound/next_sound.h"
#include "core/settings/settings.h"
#include "host/admin.h"
#include "host/input.h"
#include "host/log.h"
#include "host/networking.h"
#include "host/picture.h"
#include "host/settings.h"
#include "host/sound_output.h"
#include "host/system.h"
#include "interface/admin-frame/start_guard.hpp"
#include "interface/boot/boot_settings.hpp"
#include "interface/f12/admin_password.hpp"
#include "interface/f12/front_picture.hpp"
#include "interface/f12/menu_input.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_run.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_target.hpp"
#include "interface/f12/menu_values.hpp"
#include "interface/f12/wifi_file.hpp"
#include "interface/nextstep/canvas.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// Either Shift, which types a key's upper half.
constexpr unsigned kShift = PRVSLY_MODIFIER_LEFT_SHIFT | PRVSLY_MODIFIER_RIGHT_SHIFT;
/// Either Control, with which a key types nothing, so a Control chord never
/// lands in an entry as a letter.
constexpr unsigned kControl = PRVSLY_MODIFIER_LEFT_CONTROL | PRVSLY_MODIFIER_RIGHT_CONTROL;
/// The network's state as text, with its NUL: `64` bytes, more than any of
/// the states `prvsly_network_status()` writes (`host/networking.h`), which
/// it cuts to fit.
constexpr std::size_t kStatusBytes = 64;
/// The digits of the refresh rate after its point: `2`, as the mockup shows
/// `60.34 Hz`.
constexpr unsigned kRateDecimals = 2;
/// Between a display's width and height: `" × "`, U+00D7 in UTF-8, as the
/// mockup writes `1920 × 1080`.
constexpr std::string_view kTimes = " \xC3\x97 ";
/// The digits of the boot screen's time after its point: `1`, which holds
/// its half seconds, as `"3.5"`.
constexpr unsigned kBootTimeDecimals = 1;
/// The digits of `scale` after its point: `2`, as `"0.85"`, which the old
/// menu wrote too.
constexpr unsigned kScaleDecimals = 2;
/// `prvsly_next_sound_test_tone()`'s choices: the tone the NeXT's way,
/// `1`, through the NeXT's sound at 44.1 kHz; and straight at the output's
/// rate, `0`.
constexpr int kTheNextsWay = 1;
constexpr int kAtTheOutput = 0;  ///< As `kTheNextsWay`.
/// The most Wi-Fi networks a scan takes: `20`, more than the Network panel's
/// list shows (`PanelListRowsInView()`), which lists the strongest of them.
constexpr std::size_t kNetworksMax = 20;
/// Why a connection set to Wi-Fi stays as it was when the card took no Wi-Fi
/// file, as a clause for the log, as `WifiFault()` gives its own.
constexpr std::string_view kWifiFileUnwritten = "its file could not be written";
/// The admin password request's states under the first entry.
constexpr std::string_view kAdminPasswordWorking = "Setting password...";
constexpr std::string_view kAdminPasswordChanged = "Password changed.";             ///< After a successful change.
constexpr std::string_view kAdminPasswordMismatch = "Passwords do not match.";      ///< The two entries differ.
constexpr std::string_view kAdminPasswordUnacceptable = "Use 8 to 128 characters."; ///< The password is invalid.
constexpr std::string_view kAdminPasswordUnavailable = "Admin is not available.";   ///< No admin accepts requests.
constexpr std::string_view kAdminPasswordFailed = "Password could not be set.";     ///< The write or random source failed.

/** @brief What a round of keys asks of the menu, the strongest last. */
enum class Next : std::uint8_t {
  Stay,   ///< Nothing changed on the screen; the default.
  Draw,   ///< The picture is drawn again.
  Close,  ///< The menu closes.
};

/** @brief The menu; only the emulator's thread touches it. */
struct Menu {
  /// What the controls show, kept from one opening to the next; the
  /// defaults at the start.
  MenuValues values;
  /// The focus, kept from one opening to the next, so the menu opens on the
  /// entry lit when it closed; Info at the start. Insert Disk...'s browser
  /// reads the card's folders, and Choose ROM... the card's ROMs.
  MenuInput input{values, {.folders = machine::ReadCardFolder, .roms = machine::ReadRomFolder}};
  /// The NeXT's settings as the menu opened, with the machine
  /// `previous.cfg` holds then (`FileMachine()`), which its values were
  /// filled from and which it writes back where they changed; the defaults
  /// at the start.
  machine::NextSettings shown{};
  /// The machine Previous runs as the menu opened, its place in
  /// `next::kMachines`, which the Info panel names; the NeXT Computer, `0`,
  /// at the start.
  std::size_t running_machine = 0;
  /// The drives as the Disks panel changes them, `shown`'s as the menu
  /// opens, which it writes back with the NeXT's settings as it closes; the
  /// defaults at the start.
  machine::Drives drives{};
  /// The ROM Choose ROM... chose for the machine the Machine panel has
  /// chosen, its path from the card's root, which the menu writes back with
  /// the NeXT's settings as it closes; empty, none, at the start, as the menu
  /// opens and when another machine is chosen.
  next::ImagePath rom{};
  /// Whether one of Previously's own settings changed since the menu
  /// opened, which it then saves to the card as it closes; `false` at the
  /// start and after it saved them.
  bool settings_changed = false;
  /// The Wi-Fi file's text as the menu opened (`PRVSLY_WIFI_CONFIG_PATH`),
  /// which `saved_wifi` points into; empty at the start.
  std::array<char, kWifiConfigBytesMax> wifi_file{};
  /// What the Wi-Fi file said as the menu opened, whose password a network
  /// of its name keeps when it is chosen from the list; no network at the
  /// start.
  WifiConfig saved_wifi{};
  /// Whether the Network panel's Wi-Fi name, password or country changed
  /// since the menu opened, which then writes the Wi-Fi file as it closes;
  /// `false` at the start and after it wrote it.
  bool wifi_changed = false;
  /// Whether the Network panel's connection changed since the menu opened,
  /// which then writes `network` as it closes (`ConnectionToWrite()`);
  /// `false` at the start and after it wrote it.
  bool connection_changed = false;
  /// Whether the Network panel's web UI switch was on as the menu opened,
  /// which decides whether the menu sets the HTTP admin's start counter back
  /// as it closes (`AdminStartsToReset()`); off at the start.
  bool web_ui_shown = false;
  /// The networks the last scan found, the strongest first, kept from one
  /// opening to the next; none at the start.
  std::array<prvsly_wifi_network, kNetworksMax> networks{};
  /// How many of `networks` the Network panel lists, from `0` to the rows its
  /// list shows; `0` at the start and after a scan that found none.
  std::size_t network_count = 0;
  /// What the menu does once it has closed and written the settings back:
  /// Restart NeXT, Restart Previously or Power Off, answered yes; none at
  /// the start and after it is done.
  Action closing = Action::None;
  /// What the Sound panel's Playing On says, as last read
  /// (`ReadSoundPlaying()`); empty at the start.
  TextLine sound_playing{};
  /// Whether the admin task is still changing the password; `false` at the start
  /// and after a completed result.
  bool admin_password_pending = false;
  /// What the note under the first password entry says; empty shows the mockup's
  /// password rule. Empty by default.
  std::string_view admin_password_note{};
};

/// The menu.
Menu s_Menu;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one F12 menu, see above

/**
 * @brief The networks the Network panel lists.
 * @return The first `Menu::network_count` of the last scan's.
 */
std::span<const prvsly_wifi_network> ListedNetworks() { return std::span{s_Menu.networks}.first(s_Menu.network_count); }

/**
 * @brief The ROM the Machine panel shows: the one Choose ROM... chose, or the
 *        one the machine the panel has chosen starts from.
 * @return Its file name; empty where the card has none for the machine.
 */
std::string_view ShownRom() {
  if (!s_Menu.rom.View().empty()) {
    return s_Menu.rom.FileName();
  }
  return machine::RomNameFor(static_cast<std::size_t>(std::max(s_Menu.values.Choice(Setting::Machine), 0)));
}

/**
 * @brief Reads which output plays now (`prvsly_sound_playing()`), as the
 *        Sound panel's Playing On says it (`SoundPlayingText()`).
 * @return `true` where it says something else than at the last read, and
 *         the picture is then out of date; `false` otherwise.
 */
bool ReadSoundPlaying() {
  std::array<char, TextLine::kLengthMax + 1> name{};
  const enum prvsly_sound_plays playing = prvsly_sound_playing(name.data(), static_cast<unsigned>(name.size()));
  const TextLine text = SoundPlayingText(playing, name.data());
  if (text.View() == s_Menu.sound_playing.View()) {
    return false;
  }
  s_Menu.sound_playing = text;
  return true;
}

/** @brief Tells Choose ROM... the ROM the Machine panel shows, which its list
 *         has chosen as it opens. */
void ShowRomInUse() { s_Menu.input.SetRomInUse(ShownRom()); }

/**
 * @brief Takes the ROM Choose ROM...'s list has chosen for the machine the
 *        Machine panel has chosen, which the menu writes back as it closes.
 *        The log hears of one whose path doesn't fit.
 */
void TakeChosenRom() {
  const std::string_view name = s_Menu.input.ChosenRom();
  if (name.empty()) {
    return;
  }
  std::array<char, next::kCardPathBytes> folder{};
  std::array<char, next::kCardPathBytes> file{};
  std::array<char, next::kCardPathBytes> path{};
  CopyText(next::kRomsFolder, folder);
  CopyText(name, file);
  prvsly_next_card_path(path.data(), static_cast<unsigned>(path.size()), folder.data(), file.data());
  if (!s_Menu.rom.Set(path.data())) {
    TextLine line;
    line << "F12 menu: " << name << " could not be chosen: its path is too long";
    prvsly_log(line.CString());
    return;
  }
  ShowRomInUse();
}

/**
 * @brief Draws the picture as the menu stands, with what the running
 *        machine says for the Info panel: the version, the machine and its
 *        ROM as Previous runs them, the speed, the display, the network, and
 *        the board's name and drawing; the output that plays, as last read
 *        (`ReadSoundPlaying()`); the disk in each drive the Disks panel
 *        still has one in; and the networks the last scan found, each with
 *        its note.
 * @param writing What New Blank Disk... says while it writes a disk, which
 *        shows its panel (`MenuTexts::writing`); empty, the default, while
 *        nothing is written.
 */
void Draw(std::string_view writing = {}) {
  FrontPicture &picture = ThePicture();
  if (picture.Pixels().empty()) {
    return;
  }
  std::array<std::string_view, next::kDrives> disks{};
  for (std::size_t drive = 0; drive < disks.size(); ++drive) {
    const machine::DriveSettings &held = At(std::span{s_Menu.drives}, drive);
    if (held.inserted) {
      At(std::span{disks}, drive) = held.image.FileName();
    }
  }
  std::array<std::string_view, kNetworksMax> network_names{};
  std::array<std::string_view, kNetworksMax> network_notes{};
  const std::span<const prvsly_wifi_network> listed = ListedNetworks();
  for (std::size_t row = 0; row < listed.size(); ++row) {
    const prvsly_wifi_network &network = At(listed, row);
    At(std::span{network_names}, row) = NetworkName(network);
    At(std::span{network_notes}, row) = NetworkNote(network);
  }
  TextLine version;
  version << "Previously " << PRVSLY_VERSION;
  TextLine speed;
  speed << prvsly_next_speed_percent() << " % of the real NeXT";
  int width = 0;
  int height = 0;
  prvsly_display_size(&width, &height);
  TextLine display;
  display << width << kTimes << height << " at " << Fixed{.value = prvsly_next_refresh_rate(), .decimals = kRateDecimals}
          << " Hz";
  std::array<char, kStatusBytes> status{};
  prvsly_network_status(status.data(), static_cast<unsigned>(status.size()));

  MenuTexts texts;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Version)) = version.CString();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Speed)) = speed.CString();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Display)) = display.CString();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Address)) = status.data();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Machine)) =
      At(std::span{next::kMachines}, s_Menu.running_machine).name;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Rom)) =
      s_Menu.input.OpenPanel() == PanelId::Machine ? ShownRom() : machine::RomName();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Board)) = prvsly_board_name();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::SoundPlaying)) = s_Menu.sound_playing.View();
  At(std::span{texts.notes}, static_cast<std::size_t>(Setting::AdminPassword)) = s_Menu.admin_password_note;
  texts.drive_disks = disks;
  texts.networks = std::span{network_names}.first(listed.size());
  texts.network_notes = std::span{network_notes}.first(listed.size());
  texts.writing = writing;
  texts.board = prvsly_which_board();
  nextstep::Canvas canvas = picture.Canvas();
  DrawMenuPicture(canvas, s_Menu.input, s_Menu.values, texts);
  picture.DrawPointer();
}

/**
 * @brief Tells the log that a disk could not be had.
 * @param what The disk: its path or its file name.
 * @param problem What went wrong, as a clause that follows @p what.
 */
void LogDiskProblem(std::string_view what, std::string_view problem) {
  TextLine line;
  line << "F12 menu: " << what << problem;
  prvsly_log(line.CString());
}

/**
 * @brief Puts a disk image into the drive the Disks panel shows. The log hears
 *        of one that could not be put in.
 * @param path The image's path as Previous's settings hold it.
 */
void InsertIntoDrive(std::string_view path) {
  if (!InsertDisk(s_Menu.values, s_Menu.drives, path)) {
    LogDiskProblem(path, " could not be put into the drive");
  }
}

/**
 * @brief Puts the disk image Insert Disk...'s browser has chosen into the
 *        drive the Disks panel shows.
 */
void InsertChosenDisk() {
  std::array<char, next::kCardPathBytes> relative{};
  std::array<char, next::kCardPathBytes> path{};
  if (!s_Menu.input.Browser().ImagePath(relative)) {
    LogDiskProblem(relative.data(), " could not be put into the drive");
    return;
  }
  prvsly_next_card_path(path.data(), static_cast<unsigned>(path.size()), "", relative.data());
  InsertIntoDrive(path.data());
}

/**
 * @brief Shows how far a blank disk is written: the panel of New Blank Disk...
 *        says so under its name, and the emulator is kept going, as a big
 *        image takes a while to write to the card.
 * @param context Not used.
 * @param file The image's name.
 * @param percent How much is written, in percent.
 */
void ShowWriting(void *context, std::string_view file, int percent) {
  static_cast<void>(context);
  TextLine line;
  line << "Writing " << file << ": " << percent << " %";
  Draw(line.CString());
  FrontPicture::Present();
  prvsly_next_idle();
}

/**
 * @brief Makes the blank disk New Blank Disk...'s list has chosen in the
 *        card's disks folder, showing how far it is, and puts it into the
 *        drive the Disks panel shows. The log hears of one that could not be
 *        made.
 */
void CreateBlankDisk() {
  const next::BlankDisk *blank = s_Menu.input.ChosenBlank();
  if (blank == nullptr) {
    return;
  }
  std::array<char, next::kCardPathBytes> path{};
  switch (machine::MakeBlankDisk(*blank, path, ShowWriting)) {
    case machine::BlankOutcome::Made:
      InsertIntoDrive(path.data());
      break;
    case machine::BlankOutcome::NotWritten:
      LogDiskProblem(blank->file, " was not written: the card may be full");
      break;
    case machine::BlankOutcome::NotCreated:
      LogDiskProblem(blank->file, " could not be made on the card");
      break;
  }
}

/**
 * @brief Looks for the Wi-Fi networks in reach, as Scan does, and lists the
 *        strongest of them, as many as the Network panel's list shows, the
 *        list standing on the one the name's entry says. The emulator waits
 *        meanwhile, the Pi's scan for 4 s (`prvsly_wifi_scan()`); the log
 *        hears of a Wi-Fi that isn't running, which only the connection Wi-Fi
 *        starts, after Previously restarts, and the list is then empty.
 */
void ScanNetworks() {
  std::array<prvsly_wifi_network, kNetworksMax> found{};
  const int count = prvsly_wifi_scan(found.data(), static_cast<int>(found.size()));
  if (count < 0) {
    prvsly_log("F12 menu: Wi-Fi is not running, so the scan finds no networks");
  }
  const auto heard_count = static_cast<std::size_t>(std::clamp(count, 0, static_cast<int>(found.size())));
  const std::span<prvsly_wifi_network> heard = std::span{found}.first(heard_count);
  OrderNetworks(heard);
  s_Menu.networks = found;
  s_Menu.network_count = std::min(heard.size(), PanelListRowsInView(PanelId::Network, Setting::WifiNetwork));
  ShowNetworks(ListedNetworks(), s_Menu.values);
}

/** @brief Overwrites both admin password entries. */
void ClearAdminPasswordEntries() {
  s_Menu.values.ClearText(Setting::AdminPassword);
  s_Menu.values.ClearText(Setting::AdminPasswordAgain);
}

/**
 * @brief Validates and queues the confirmed password for the running admin.
 * @return `Next::Draw` with the validation result or the pending state shown;
 *         `Next::Stay` when another request is already running.
 */
Next QueueAdminPassword() {
  if (s_Menu.admin_password_pending) {
    return Next::Stay;
  }
  const std::string_view typed = s_Menu.values.Text(Setting::AdminPassword);
  const std::string_view repeated = s_Menu.values.Text(Setting::AdminPasswordAgain);
  switch (ValidateAdminPassword(typed, repeated)) {
    case AdminPasswordProblem::kMismatch:
      s_Menu.admin_password_note = kAdminPasswordMismatch;
      return Next::Draw;
    case AdminPasswordProblem::kUnacceptable:
      s_Menu.admin_password_note = kAdminPasswordUnacceptable;
      return Next::Draw;
    case AdminPasswordProblem::kNone:
      break;
  }
  if (prvsly_admin_password_set(typed.data(), static_cast<unsigned>(typed.size())) == 0) {
    s_Menu.admin_password_note = kAdminPasswordUnavailable;
    return Next::Draw;
  }
  s_Menu.admin_password_pending = true;
  s_Menu.admin_password_note = kAdminPasswordWorking;
  ClearAdminPasswordEntries();
  return Next::Draw;
}

/**
 * @brief Shows the result of the running admin password request.
 * @return `Next::Draw` when a result arrives; `Next::Stay` while it runs or no request exists.
 */
Next PollAdminPassword() {
  if (!s_Menu.admin_password_pending) {
    return Next::Stay;
  }
  const enum prvsly_admin_password_status status = prvsly_admin_password_poll();
  if (status == PRVSLY_ADMIN_PASSWORD_IDLE || status == PRVSLY_ADMIN_PASSWORD_BUSY) {
    return Next::Stay;
  }
  s_Menu.admin_password_pending = false;
  if (status == PRVSLY_ADMIN_PASSWORD_CHANGED) {
    s_Menu.admin_password_note = kAdminPasswordChanged;
  } else if (status == PRVSLY_ADMIN_PASSWORD_UNAVAILABLE) {
    s_Menu.admin_password_note = kAdminPasswordUnavailable;
  } else {
    s_Menu.admin_password_note = kAdminPasswordFailed;
  }
  return Next::Draw;
}

/**
 * @brief Takes what a button or an answered question asks.
 * @param action The action.
 * @return `Next::Close` for Restart NeXT, Restart Previously and Power Off,
 *         which are done once the menu has closed (`Finish()`), and for Hide;
 *         `Next::Stay` for the test tones, which start here and play on as
 *         the menu goes round (`RunMenu()`); `Next::Draw` for Eject, whose drive is then empty in the
 *         Disks panel and is written back as the menu closes, for Insert
 *         in Insert Disk...'s panel and Create in New Blank Disk...'s, whose
 *         disk is then in the drive the panel shows and is written back as
 *         the menu closes, for Choose in Choose ROM...'s, whose ROM the
 *         Machine panel then shows and the menu writes back as it closes, for
 *         Scan, whose networks the Network panel then lists, and for the
 *         actions the panels bring later, which do nothing yet.
 */
Next Act(Action action) {
  switch (action) {
    case Action::Eject:
      EjectDisk(s_Menu.values, s_Menu.drives);
      return Next::Draw;
    case Action::InsertDisk:
      InsertChosenDisk();
      return Next::Draw;
    case Action::NewBlankDisk:
      CreateBlankDisk();
      return Next::Draw;
    case Action::ChooseRom:
      TakeChosenRom();
      return Next::Draw;
    case Action::RestartNext:
    case Action::RestartPreviously:
    case Action::PowerOff:
      s_Menu.closing = action;
      return Next::Close;
    case Action::Hide:
      return Next::Close;
    case Action::PlayNextTone:
      prvsly_next_sound_test_tone(kTheNextsWay);
      return Next::Stay;
    case Action::PlayTestTone:
      prvsly_next_sound_test_tone(kAtTheOutput);
      return Next::Stay;
    case Action::ScanWifi:
      ScanNetworks();
      return Next::Draw;
    case Action::SetAdminPassword:
      return QueueAdminPassword();
    default:
      return Next::Draw;
  }
}

/**
 * @brief Sets one of Previously's own settings, which the menu saves to the
 *        card as it closes; the log hears where the settings file takes no
 *        more of them.
 * @param name Its key (`core/settings/settings.h`).
 * @param value Its value.
 */
void SetSetting(const char *name, const char *value) {
  if (prvsly_setting_set(name, value) == 0) {
    TextLine line;
    line << "F12 menu: " << name << " cannot be set";
    prvsly_log(line.CString());
    return;
  }
  s_Menu.settings_changed = true;
}

/**
 * @brief Puts a change of one of Previously's own settings into effect as
 *        it is made: the picture's size and the display's mode at once, the
 *        volume at once and kept by the emulator, the sound's output, the
 *        boot screen, the web UI (the `admin` setting), its address at each
 *        start (`admin_address`) and the time zone for the next start. The
 *        NeXT's settings, the connection and the Wi-Fi file wait
 *        for the menu to close (`Finish()`), as a network chosen from the
 *        list changes the name and the connection together.
 * @param changed The value that changed.
 */
void ApplyChange(Setting changed) {
  const MenuValues &values = s_Menu.values;
  switch (changed) {
    case Setting::WebUi:
      SetSetting(PRVSLY_SETTING_ADMIN, values.On(changed) ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF);
      break;
    case Setting::AdminAddress:
      SetSetting(PRVSLY_SETTING_ADMIN_ADDRESS, values.On(changed) ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF);
      break;
    case Setting::TimeZone: {
      TextLine minutes;
      minutes << TimeZoneMinutes(values.Choice(changed));
      SetSetting(PRVSLY_SETTING_TIMEZONE, minutes.CString());
      break;
    }
    case Setting::Connection:
      s_Menu.connection_changed = true;
      break;
    case Setting::WifiNetwork:
      s_Menu.connection_changed = true;
      s_Menu.wifi_changed = true;
      break;
    case Setting::WifiName:
    case Setting::WifiPassword:
    case Setting::WifiCountry:
      s_Menu.wifi_changed = true;
      break;
    case Setting::AdminPassword:
    case Setting::AdminPasswordAgain:
      if (!s_Menu.admin_password_pending) {
        s_Menu.admin_password_note = {};
      }
      break;
    case Setting::PictureSize: {
      TextLine scale;
      scale << Fixed{.value = PictureSizeScale(values.Choice(changed)), .decimals = kScaleDecimals};
      SetSetting(PRVSLY_SETTING_SCALE, scale.CString());
      prvsly_next_video_settings_changed();
      break;
    }
    case Setting::Resolution:
      SetSetting(PRVSLY_SETTING_RESOLUTION, ResolutionValue(values.Choice(changed)));
      prvsly_next_display_mode_changed();
      break;
    case Setting::Output:
      SetSetting(PRVSLY_SETTING_AUDIO_OUT, OutputValue(values.Choice(changed)));
      break;
    case Setting::Volume:
      prvsly_next_set_volume(VolumePercent(values.Choice(changed)));
      break;
    case Setting::BootScreen:
    case Setting::BootScreenTime: {
      const boot::BootSettings boot = ChosenBootSettings(values);
      TextLine time;
      time << Fixed{.value = boot.time, .decimals = kBootTimeDecimals};
      SetSetting(PRVSLY_SETTING_BOOT_SCREEN, prvsly_boot_screen_value(boot.kind));
      SetSetting(PRVSLY_SETTING_BOOT_SCREEN_TIME, time.CString());
      break;
    }
    default:
      break;
  }
}

/** @brief Fills the Network panel's values from Previously's own settings,
 *         the HTTP admin's start counter and the Wi-Fi file
 *         (`PRVSLY_WIFI_CONFIG_PATH`), as the menu opens, and its list from
 *         the last scan. */
void ShowNetworkPanel() {
  ClearAdminPasswordEntries();
  if (!s_Menu.admin_password_pending) {
    s_Menu.admin_password_note = {};
  }
  s_Menu.saved_wifi = ParseWifiConfig(ReadWifiFile(PRVSLY_WIFI_CONFIG_PATH, s_Menu.wifi_file));
  s_Menu.wifi_changed = false;
  s_Menu.connection_changed = false;
  // The counter is read from the card only where the admin is wanted, since
  // it keeps nothing off otherwise.
  const bool admin_on = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN, nullptr), PRVSLY_SETTING_ADMIN_DEFAULT);
  ShowNetworkSettings({.connection = prvsly_setting_text(PRVSLY_SETTING_NETWORK, PRVSLY_SETTING_NETWORK_DEFAULT),
                       .web_ui = admin_on,
                       .admin_held_off = admin_on && admin::HeldOffByStarts(admin_on, prvsly_admin_starts()),
                       .admin_address = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN_ADDRESS, nullptr),
                                                          PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT),
                       .time_zone = prvsly_setting_int(PRVSLY_SETTING_TIMEZONE, PRVSLY_SETTING_TIMEZONE_DEFAULT),
                       .wifi = s_Menu.saved_wifi},
                      s_Menu.values);
  s_Menu.web_ui_shown = s_Menu.values.On(Setting::WebUi);
  ShowNetworks(ListedNetworks(), s_Menu.values);
}

/** @brief Fills the Display, Sound and Network panels' values from
 *         Previously's own settings, the emulator's volume and the Wi-Fi
 *         file, as the menu opens. */
void ShowPreviouslySettings() {
  MenuValues &values = s_Menu.values;
  ShowNetworkPanel();
  ShowBootSettings(boot::ReadBootSettings(), values);
  values.SetChoice(Setting::PictureSize,
                   PictureSizeChoice(prvsly_setting_real(PRVSLY_SETTING_SCALE, PRVSLY_SETTING_SCALE_DEFAULT)));
  values.SetChoice(Setting::Resolution,
                   ResolutionChoice(prvsly_setting_text(PRVSLY_SETTING_RESOLUTION, PRVSLY_SETTING_RESOLUTION_DEFAULT)));
  values.SetChoice(Setting::Output,
                   OutputChoice(prvsly_setting_text(PRVSLY_SETTING_AUDIO_OUT, PRVSLY_SETTING_AUDIO_OUT_DEFAULT)));
  values.SetChoice(Setting::Volume, VolumeChoice(prvsly_next_volume()));
}

/**
 * @brief What the menu does after a key or a click.
 * @param outcome What the key or the click did.
 * @return What the menu asks for.
 */
Next NextOf(const Outcome &outcome) {
  switch (outcome.kind) {
    case Outcome::Kind::None:
      return Next::Stay;
    case Outcome::Kind::Changed:
      FollowChange(outcome.setting, s_Menu.values);
      if (ChoosesMachine(outcome.setting)) {
        // A ROM was chosen for the machine before; the new one starts on its own.
        s_Menu.rom.Clear();
        ShowRomInUse();
      }
      FollowDriveChange(outcome.setting, s_Menu.values, s_Menu.drives);
      FollowNetworkChange(outcome.setting, s_Menu.values, ListedNetworks(), s_Menu.saved_wifi);
      ApplyChange(outcome.setting);
      return Next::Draw;
    case Outcome::Kind::Moved:
      return Next::Draw;
    case Outcome::Kind::Act:
      return Act(outcome.action);
    case Outcome::Kind::Leave:
      return Next::Close;
  }
  return Next::Stay;
}

/**
 * @brief Gives a pressed key to the menu.
 * @param usage The key's USB HID usage.
 * @return What the menu asks for after it.
 */
Next Take(int usage) {
  const unsigned modifiers = prvsly_key_modifiers();
  char32_t typed = 0;
  if ((modifiers & kControl) == 0) {
    if (const std::optional<char> character = input::UsCharacter(static_cast<unsigned>(usage), (modifiers & kShift) != 0)) {
      typed = static_cast<unsigned char>(*character);
    }
  }
  return NextOf(s_Menu.input.Key({.usage = static_cast<unsigned>(usage), .modifiers = modifiers, .typed = typed}));
}

/**
 * @brief Moves the pointer as the mouse moved, and gives the left button's
 *        press to the menu as a click at the pointer's tip, the pointer's
 *        moves with the button held as a drag of the slider the press was
 *        on, and its letting go as the end of the drag.
 * @return What the menu asks for after it; `Next::Stay` without a mouse,
 *         after a move alone, while the button is held and the pointer
 *         still, and after the button let go.
 */
Next TakeMouse() {
  const MouseStep mouse = ThePicture().TakeMouse();
  switch (mouse.step) {
    case ButtonStep::Pressed:
      return NextOf(s_Menu.input.Click(TargetAt(s_Menu.input, s_Menu.values, mouse.tip)));
    case ButtonStep::Dragged:
      return NextOf(s_Menu.input.Drag(DragTargetAt(s_Menu.input, s_Menu.values, mouse.tip)));
    case ButtonStep::Released:
      s_Menu.input.Release();
      break;
    case ButtonStep::None:
      break;
  }
  return Next::Stay;
}

/**
 * @brief Takes the keys pressed since the last round.
 * @return The strongest of what they ask for; `Next::Stay` without any.
 *         The keys after one that closes the menu are left for the NeXT.
 */
Next TakeKeys() {
  Next next = Next::Stay;
  int usage = 0;
  int pressed = 0;
  while (next != Next::Close && prvsly_key_event(&usage, &pressed) != 0) {
    if (pressed != 0) {
      next = std::max(next, Take(usage));
    }
  }
  return next;
}

/**
 * @brief Writes what the Network panel changed and the next start reads,
 *        as the menu closes: the Wi-Fi file where its name, password or
 *        country changed, and `network` where the connection did. Neither is
 *        written where the Pi could not join the Wi-Fi network they name
 *        (`WifiFault()`): a connection set to Wi-Fi then stays as it was, so
 *        a Pi reached over Ethernet is still reached after it restarts. The
 *        HTTP admin's start counter is set back where the web UI was
 *        switched on (`AdminStartsToReset()`). The log hears of what was not
 *        written.
 */
void WriteNetwork() {
  if (AdminStartsToReset(s_Menu.web_ui_shown, s_Menu.values) && prvsly_admin_reset_starts() == 0) {
    prvsly_log("F12 menu: " PRVSLY_ADMIN_STARTS_FILE " could not be written");
  }
  const std::span<const prvsly_wifi_network> listed = ListedNetworks();
  std::string_view fault = WifiFault(s_Menu.values, listed);
  if (s_Menu.wifi_changed) {
    s_Menu.wifi_changed = false;
    TextLine line;
    if (!fault.empty()) {
      line << "F12 menu: " << PRVSLY_WIFI_CONFIG_PATH << " is not written: " << fault;
      prvsly_log(line.CString());
    } else if (!WriteWifiFile(PRVSLY_WIFI_CONFIG_PATH, ChosenWifiConfig(s_Menu.values))) {
      line << "F12 menu: " << PRVSLY_WIFI_CONFIG_PATH << " could not be written";
      prvsly_log(line.CString());
      // The card holds the old file, another network or none, so the
      // connection must not turn to Wi-Fi on it.
      fault = kWifiFileUnwritten;
    }
  }
  if (s_Menu.connection_changed) {
    s_Menu.connection_changed = false;
    const char *connection = ConnectionToWrite(s_Menu.values, listed);
    if (connection != nullptr && (fault.empty() || std::string_view{connection} != PRVSLY_NETWORK_WIFI)) {
      SetSetting(PRVSLY_SETTING_NETWORK, connection);
    } else {
      TextLine line;
      line << "F12 menu: the connection stays as it was, as Wi-Fi could not join: " << fault;
      prvsly_log(line.CString());
    }
  }
}

/**
 * @brief What the menu closes with, in the NeXT's settings' terms.
 * @param closing Restart NeXT, Restart Previously or Power Off, answered
 *        yes; any other action, as none, closes without more.
 * @return `RestartNext`, `RestartPi` or `PowerOffPi` for those three;
 *         `Nothing` for any other.
 */
machine::AfterSettings AfterSettingsOf(Action closing) {
  switch (closing) {
    case Action::RestartNext:
      return machine::AfterSettings::RestartNext;
    case Action::RestartPreviously:
      return machine::AfterSettings::RestartPi;
    case Action::PowerOff:
      return machine::AfterSettings::PowerOffPi;
    default:
      return machine::AfterSettings::Nothing;
  }
}

/**
 * @brief Puts what the menu chose into effect once it has closed: what the
 *        Network panel changed (`WriteNetwork()`), Previously's own settings
 *        saved to the card once where they changed, then the NeXT's settings
 *        and what the menu closes with, Restart NeXT, Restart Previously or
 *        Power Off where one was answered yes (`machine::CloseWithSettings()`).
 *
 * Restart NeXT is a request (`prvsly_next_request_restart()`), as the web
 * UI's is: the emulator starts the NeXT once for it, whether it runs or
 * waits to be switched on, so a menu opened over that wait does not start
 * it a second time.
 */
void Finish() {
  ClearAdminPasswordEntries();
  WriteNetwork();
  if (s_Menu.settings_changed) {
    s_Menu.settings_changed = false;
    if (prvsly_settings_save() == 0) {
      prvsly_log("F12 menu: " PRVSLY_SETTINGS_FILE " was not saved");
    }
  }
  machine::NextSettings chosen = ChosenNextSettings(s_Menu.values, s_Menu.shown);
  chosen.drives = s_Menu.drives;
  chosen.rom = s_Menu.rom;
  const Action closing = s_Menu.closing;
  s_Menu.closing = Action::None;
  machine::CloseWithSettings(chosen, s_Menu.shown, AfterSettingsOf(closing));
}

}  // namespace

void RunMenu(std::optional<PanelId> panel) {
  FrontPicture &picture = ThePicture();
  if (picture.Pixels().empty()) {
    return;
  }
  if (panel) {
    s_Menu.input.Show(*panel);
  } else {
    s_Menu.input.Open();
  }
  s_Menu.closing = Action::None;
  s_Menu.input.SetBrowserRows(ChooserRowsInView(ChooserLayout(Action::InsertDisk)));
  s_Menu.input.SetSizeRows(ChooserRowsInView(ChooserLayout(Action::NewBlankDisk)));
  s_Menu.input.SetRomRows(ChooserRowsInView(ChooserLayout(Action::ChooseRom)));
  s_Menu.rom.Clear();
  const machine::NextSettings running = machine::ReadNextSettings();
  s_Menu.running_machine = running.machine;
  s_Menu.shown = FileMachine(running, machine::SettingsFileText());
  s_Menu.drives = s_Menu.shown.drives;
  ShowNextSettings(s_Menu.shown, s_Menu.values);
  ShowRomInUse();
  ShowPreviouslySettings();
  s_Menu.values.SetResolutionChoice(prvsly_display_resolution_choice() != 0);
  static_cast<void>(ReadSoundPlaying());
  Draw();
  picture.Show();
  for (;;) {
    // Before the idle round, which keeps the output half full with silence and would put it between the tone's pieces.
    static_cast<void>(prvsly_next_sound_test_tone_step());
    prvsly_next_idle();
    if (prvsly_next_pending_requests() != 0) {
      break;
    }
    Next next = PollAdminPassword();
    next = std::max(next, TakeKeys());
    if (next != Next::Close) {
      next = std::max(next, TakeMouse());
    }
    // A USB sound device plugged in or removed changes the output while the
    // Sound panel shows it, so its Playing On is read each round it is open.
    if (s_Menu.input.OpenPanel() == PanelId::Sound && ReadSoundPlaying()) {
      next = std::max(next, Next::Draw);
    }
    if (next == Next::Close) {
      break;
    }
    if (next == Next::Draw) {
      Draw();
    }
    FrontPicture::Present();
  }
  FrontPicture::Hide();
  Finish();
}

}  // namespace prvsly::f12

extern "C" void prvsly_front_menu() { prvsly::f12::RunMenu(std::nullopt); }
