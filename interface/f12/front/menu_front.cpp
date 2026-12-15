/**
 * @file menu_front.cpp
 * @brief The Cockpit's turn on the emulator's thread, which every kernel
 *        and the desktop simulator open for F12 (`prvsly_front_menu()` in
 *        `emulator/previous/machine/front_calls.h`), and a message for F12 and
 *        Previously Menu... (`message_front.cpp`): `RunMenu()` in
 *        `menu_run.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "core/cooling/fan_policy.hpp"
#include "core/cooling/fan_settings.hpp"
#include "core/input/keyboard_layout.hpp"
#include "core/input/keyboard_layout_table.hpp"
#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "core/network/time_zone_table.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/next/next_images.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/card_folders.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "emulator/previous/sound/next_sound.h"
#include "core/settings/settings.h"
#include "core/settings/utcp_open.hpp"
#include "host/admin.h"
#include "host/clock.h"
#include "host/input.h"
#include "host/log.h"
#include "host/networking.h"
#include "host/picture.h"
#include "host/settings.h"
#include "host/sound_output.h"
#include "host/system.h"
#include "interface/boot/boot_settings.hpp"
#include "interface/f12/front/front_picture.hpp"
#include "interface/f12/front/cockpit_control.hpp"
#include "interface/f12/front/emmc_panel.hpp"
#include "interface/admin-board/live_readings.hpp"
#include "interface/f12/admin_password.hpp"
#include "interface/f12/administration/administration_panel.hpp"
#include "interface/f12/disks/disk_actions.hpp"
#include "interface/f12/menu_input.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/front/menu_run.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_target.hpp"
#include "interface/f12/menu_values.hpp"
#include "interface/f12/network/network_panel.hpp"
#include "interface/f12/panel_place.hpp"
#include "interface/nextstep/canvas.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace prvsly::f12 {

namespace {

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
/// The digits of `scale` after its point: `2`, as `"0.85"`, which the old
/// menu wrote too.
constexpr unsigned kScaleDecimals = 2;
/// `prvsly_next_sound_test_tone()`'s choices: the tone the NeXT's way,
/// `1`, through the NeXT's sound at 44.1 kHz; and straight at the output's
/// rate, `0`.
constexpr int kTheNextsWay = 1;
constexpr int kAtTheOutput = 0;  ///< As `kTheNextsWay`.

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
  cockpit::View frame{}; ///< Static labels and readings from the most recent draw.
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
  /// Only a plan actually presented in the confirmation can be accepted.
  std::optional<emmc::Plan> displayed;
  bool progress_shown = false; ///< Whether the allocator owns the display.
  /// The ROM Choose ROM... chose for the machine the Machine panel has
  /// chosen, its path from the card's root, which the menu writes back with
  /// the NeXT's settings as it closes; empty, none, at the start, as the menu
  /// opens and when another machine is chosen.
  next::ImagePath rom{};
  /// The same for the NeXTdimension, while the Machine panel holds one.
  next::ImagePath dimension_rom{};
  /// Whether one of Previously's own settings changed since the menu
  /// opened, which it then saves to the card as it closes; `false` at the
  /// start and after it saved them.
  bool settings_changed = false;
  /// The Network panel beyond its values: the Wi-Fi file as the menu opened,
  /// the networks the last scan found, kept from one opening to the next, and
  /// what the panel changed; none found at the start.
  NetworkPanel network;
  /// The Administration panel beyond its values: whether the web UI's switch
  /// was on as the menu opened, which decides whether the admin's start
  /// counter is reset as it closes; off at the start.
  AdministrationPanel administration;
  /// What the menu does once it has closed and written the settings back:
  /// Restart NeXT, Restart Previously or Power Off, answered yes; none at
  /// the start and after it is done.
  Action closing = Action::None;
  /// What the Sound panel's Playing On says, as last read
  /// (`ReadSoundPlaying()`); empty at the start.
  TextLine sound_playing{};
  /// The live readings' revision in the last picture, `0` at the start. The
  /// Info panel is drawn again when their next update changes it.
  std::uint32_t live_revision = 0;
  /// Whether a new admin password waits for the admin or is being set
  /// (`QueueAdminPassword()`, `PollAdminPassword()`), kept from one opening
  /// to the next; `false` at the start and once its result is shown.
  bool admin_password_pending = false;
  /// What the note under New Password says, one of the `kAdminPassword`
  /// notes; empty, the default, shows the mockup's words, the password's
  /// rule.
  std::string_view admin_password_note{};
  /// Whether `config.txt` said `arm_boost=1` as the menu opened
  /// (`ShowArmBoost()`), against which `WriteArmBoost()` tells a change;
  /// `false` at the start.
  bool arm_boost_shown = false;
  /// The panel whose title bar the left button holds, and where its frame
  /// and the pointer stood as the button was pressed; none at the start and
  /// once the button is let go (`EndPanelDrag()`).
  std::optional<PanelDrag> panel_drag{};
  /// The keyboard layout every text entry types with, the Keyboard & Mouse
  /// panel's Layout as the menu opened or as it was chosen since, and the dead key
  /// that waits for the next key; U.S. with none waiting at the start.
  input::KeyboardTyping typing{};
};

/// The menu.
Menu s_Menu;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one Cockpit, see above

/**
 * @brief The ROM the Machine panel shows: the one Choose ROM... chose, or the
 *        one the machine the panel has chosen starts from.
 * @return Its file name; empty where the card has none for the machine.
 */
std::string_view ShownMachineRom() {
  if (!s_Menu.rom.View().empty()) {
    return s_Menu.rom.FileName();
  }
  return machine::RomNameFor(static_cast<std::size_t>(std::max(s_Menu.values.Choice(Setting::Machine), 0)));
}

/**
 * @brief The ROM shown beside the Machine panel's ROM choices.
 * @return The NeXTdimension ROM while that board is enabled, otherwise the
 *         machine ROM, as a file name without its folder.
 */
std::string_view ShownRom() {
  if (s_Menu.values.On(Setting::Dimension)) {
    if (!s_Menu.dimension_rom.View().empty()) {
      return s_Menu.dimension_rom.FileName();
    }
    return machine::DimensionRomName();
  }
  return ShownMachineRom();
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
  next::ImagePath &chosen = s_Menu.values.On(Setting::Dimension) ? s_Menu.dimension_rom : s_Menu.rom;
  if (!chosen.Set(path.data())) {
    TextLine line;
    line << "Cockpit: " << name << " could not be chosen: its path is too long";
    prvsly_log(line.CString());
    return;
  }
  ShowRomInUse();
}

/**
 * @brief Draws the picture as the menu stands, with what the running
 *        machine says for the Info panel: the product's name under the
 *        board's drawing, the machine and its ROM as Previous runs them, the
 *        speed, the product's release, the display, the network, the board's
 *        name and drawing, and the Cockpit's release; the output that plays, as last read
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
  const std::span<const prvsly_wifi_network> listed = s_Menu.network.Listed();
  for (std::size_t row = 0; row < listed.size(); ++row) {
    const prvsly_wifi_network &network = At(listed, row);
    At(std::span{network_names}, row) = NetworkName(network);
    At(std::span{network_notes}, row) = NetworkNote(network);
  }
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
  EmmcPreview preview;
  s_Menu.displayed.reset();
  if (s_Menu.input.Windows().IsOpen(PanelId::Emmc)) {
    preview.Show(s_Menu.values, s_Menu.drives, texts);
    if (s_Menu.input.Asking() == Action::ApplyEmmc) {
      s_Menu.displayed = preview.plan;
    }
  }
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Product)) = PRVSLY_PRODUCT;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Version)) = PRVSLY_VERSION;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::CockpitVersion)) = PRVSLY_COCKPIT_VERSION;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Speed)) = speed.CString();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Display)) = display.CString();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Address)) = status.data();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Machine)) =
      At(std::span{next::kMachines}, s_Menu.running_machine).name;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Rom)) = machine::RomName();
  texts.chosen_rom = ShownMachineRom();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Board)) = prvsly_board_name();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::SoundPlaying)) = s_Menu.sound_playing.View();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::DimensionRom)) = ShownRom();
  At(std::span{texts.notes}, static_cast<std::size_t>(Setting::AdminPassword)) = s_Menu.admin_password_note;
  constexpr std::array<std::pair<Setting, LiveId>, kLiveReadings> kLive{{
      {Setting::ArmClock, LiveId::ArmClock},
      {Setting::Temperature, LiveId::Temperature},
      {Setting::Power, LiveId::Power},
      {Setting::MemoryAvailable, LiveId::Memory},
      {Setting::CardSpace, LiveId::Card},
      {Setting::Uptime, LiveId::Uptime},
      {Setting::LoadAverage, LiveId::Load},
      {Setting::Core0, LiveId::Core0},
      {Setting::Core1, LiveId::Core1},
      {Setting::Core2, LiveId::Core2},
      {Setting::Core3, LiveId::Core3},
      {Setting::EmulatorActivity, LiveId::Emulator},
  }};
  for (const auto &[setting, id] : kLive) {
    At(std::span{texts.readings}, static_cast<std::size_t>(setting)) = LiveReadingText(id).CString();
  }
  // Each core's row of lamps, in the board's order from Core 0.
  constexpr std::array<Setting, admin::kCoresMax> kCoreRows{Setting::Core0, Setting::Core1, Setting::Core2, Setting::Core3};
  for (std::size_t core = 0; core < kCoreRows.size(); ++core) {
    At(std::span{texts.shares}, static_cast<std::size_t>(At(std::span{kCoreRows}, core))) = LiveCoreShare(core);
  }
  texts.load_history = LiveLoadHistory();
  texts.load_cores = LiveLoadCores();
  s_Menu.live_revision = LiveReadingsRevision();
  texts.drive_disks = disks;
  texts.networks = std::span{network_names}.first(listed.size());
  texts.network_notes = std::span{network_notes}.first(listed.size());
  texts.writing = writing;
  texts.board = prvsly_which_board();
  nextstep::Canvas canvas = picture.Canvas();
  DrawMenuPicture(canvas, s_Menu.input, s_Menu.values, texts);
  s_Menu.frame = CockpitView(s_Menu.input, s_Menu.values, preview);
  picture.DrawPointer();
}

/**
 * @brief Shows how far a blank disk is written, as `machine::BlankProgress`:
 *        the panel of New Blank Disk... says so under its name, and the
 *        emulator is kept going, as a big image takes a while to write to the
 *        card.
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

/** @brief Overwrites both admin password entries with zeroes and empties
 *         them (`MenuValues::ClearText()`), so no typed password stays in
 *         memory. */
void ClearAdminPasswordEntries() {
  s_Menu.values.ClearText(Setting::AdminPassword);
  s_Menu.values.ClearText(Setting::AdminPasswordAgain);
}

/** @brief Brings the password's rule back under New Password in place of an
 *         earlier request's result, unless a request is still on its way,
 *         whose note stays until its result comes (`PollAdminPassword()`). */
void ShowAdminPasswordRule() {
  if (!s_Menu.admin_password_pending) {
    s_Menu.admin_password_note = {};
  }
}

/**
 * @brief Hands the new admin password to the running admin, as Set
 *        Password... does once its question is answered yes, after checking
 *        both entries against each other and the admin's rule
 *        (`ValidateAdminPassword()`). Neither entry reaches the settings or
 *        the log.
 *
 * The note under New Password then says that it is being set, or that no
 * admin takes it; both entries are cleared once the admin has the request.
 * While an earlier request waits or runs, nothing more is handed over.
 */
void QueueAdminPassword() {
  if (s_Menu.admin_password_pending) {
    return;
  }
  const std::string_view typed = s_Menu.values.Text(Setting::AdminPassword);
  // Entries that differ never get this far (`Action::AdminPasswordsDiffer`),
  // nor entries too short (`Enabled::AdminPasswordLength`), and an entry types
  // UTF-8 of at most `admin::kPasswordLongest` code points; the admin's rule
  // still decides what it is handed.
  if (ValidateAdminPassword(typed, s_Menu.values.Text(Setting::AdminPasswordAgain)) != AdminPasswordProblem::kNone) {
    return;
  }
  if (prvsly_admin_password_set(typed.data(), static_cast<unsigned>(typed.size())) == 0) {
    s_Menu.admin_password_note = kAdminPasswordUnavailable;
    return;
  }
  s_Menu.admin_password_pending = true;
  s_Menu.admin_password_note = kAdminPasswordWorking;
  ClearAdminPasswordEntries();
}

/**
 * @brief Asks how the new admin password's request stands, while one waits
 *        or runs, and puts its result under New Password once it is done.
 * @return `Next::Draw` once a result has come, which the note then says;
 *         `Next::Stay` while it waits or runs, and without a request.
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



/// Keep the display, mouse and Escape responsive while the guest is off.
/// Do not re-enter the machine request loop during a storage transaction.
/// @param formatting True during FAT preparation, false for the blank scan.
/// @param percent Completion of this phase.
/// @return Whether to keep going.
bool EmmcProgress(bool formatting, unsigned percent) {
  auto &picture = ThePicture();
  static double next = 0;
  constexpr double refresh = 0.1;
  constexpr unsigned complete = 100;

  const double now = prvsly_time();
  if (!formatting && percent == 0 && !s_Menu.progress_shown) {
    next = 0;
  }
  int usage = 0;
  int pressed = 0;
  while (prvsly_key_event(&usage, &pressed)) {
    if (pressed && usage == PRVSLY_USAGE_ESCAPE) {
      return false;
    }
  }
  if (now < next && percent != complete) {
    return true;
  }
  next = now + refresh;
  TextLine progress;
  progress << (formatting ? "Preparing storage " : "Checking unallocated space ") << percent << "%";
  const auto &layout = QuestionLayout(Action::RestartPreviously);
  const Question question{
      .name = "eMMC-Memory", .text = progress.View(), .warning = "Press Escape to cancel.", .confirm = "Cancel", .safe = {}};
  auto canvas = picture.Canvas();
  DrawMessagePicture(canvas, layout, question, true);
  if (!s_Menu.progress_shown) {
    picture.Show();
    s_Menu.progress_shown = true;
  }
  const auto click = picture.TakeClick();
  picture.DrawPointer();
  FrontPicture::Present();
  const auto offset = AttentionOffset(picture.Area());
  if (click && Contains(QuestionButtonsOf(layout, question).acting,
                        {.column = click->column - offset.column, .row = click->row - offset.row})) {
    return false;
  }
  return true;
}

/// Release the display after reporting any failure.
/// @param success Whether the partition was published.
void EmmcFinished(bool success) {
  s_Menu.progress_shown = false;
  auto &picture = ThePicture();
  if (!success) {
    auto canvas = picture.Canvas();
    DrawMessagePicture(canvas, QuestionLayout(Action::RestartPreviously),
                       {.name = "Check eMMC Storage",
                        .text = "Creation stopped. Check the layout before retrying.",
                        .warning = "Restart Previously to inspect the eMMC.",
                        .confirm = "OK",
                        .safe = {}},
                       true);
    picture.Show();
    const auto until = prvsly_time() + 5.0;
    while (prvsly_time() < until) {
      int usage = 0;
      int pressed = 0;
      if (picture.TakeClick() || (prvsly_key_event(&usage, &pressed) && pressed)) {
        break;
      }
      FrontPicture::Present();
    }
  }
  picture.Hide();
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
 *         Scan, whose networks the Network panel then lists, for Set
 *         Password..., whose note under New Password then says how its
 *         request stands (`QueueAdminPassword()`), and for the actions the
 *         panels bring later, which do nothing yet.
 */
Next Act(Action action) {
  switch (action) {
    case Action::ApplyEmmc: {
      MenuTexts texts;
      EmmcPreview preview;
      preview.Show(s_Menu.values, s_Menu.drives, texts);
      if (!preview.plan || preview.plan != s_Menu.displayed || !emmc::medium.allocate) {
        return Next::Draw;
      }
      emmc::medium.confirmed = preview.plan;
      emmc::medium.progress = EmmcProgress;
      emmc::medium.finished = EmmcFinished;
      s_Menu.closing = Action::RestartPreviously;
      return Next::Close;
    }
    case Action::Eject:
      EjectDisk(s_Menu.values, s_Menu.drives);
      return Next::Draw;
    case Action::InsertDisk:
      InsertChosenDisk(s_Menu.input.Browser(), s_Menu.values, s_Menu.drives);
      return Next::Draw;
    case Action::NewBlankDisk:
      if (const next::BlankDisk *blank = s_Menu.input.ChosenBlank()) {
        CreateBlankDisk(*blank, s_Menu.values, s_Menu.drives, ShowWriting);
      }
      return Next::Draw;
    case Action::ChooseRom:
    case Action::ChooseDimensionRom:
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
      s_Menu.network.Scan(s_Menu.values);
      return Next::Draw;
    case Action::SetAdminPassword:
      QueueAdminPassword();
      return Next::Draw;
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
 * @return Whether it is set; `false` where the settings file takes no more.
 */
bool SetSetting(const char *name, const char *value) {
  if (prvsly_setting_set(name, value) == 0) {
    TextLine line;
    line << "Cockpit: " << name << " cannot be set";
    prvsly_log(line.CString());
    return false;
  }
  s_Menu.settings_changed = true;
  return true;
}

/**
 * @brief Writes the fan's four settings as the Cooling panel chose them, and
 *        stores them for the kernel once all four are set.
 *
 * All four are written on any change, because a change of one slider can move
 * another (`FollowFanChange()`), and a `fan_target` or `fan_off_temp` the file
 * doesn't hold yet would otherwise be read back from the older settings. The
 * kernel drives the fan on its own core and reads what is stored
 * (`core/cooling/fan_settings.hpp`), never the settings.
 *
 * @param setting The settings the panel chose (`ChosenFanSetting()`).
 */
void WriteFanSetting(const FanSetting &setting) {
  TextLine target;
  target << setting.target_c;
  TextLine on;
  on << setting.on_c;
  TextLine off;
  off << setting.off_c;
  const bool written = SetSetting(PRVSLY_SETTING_FAN, FanModeValue(setting.mode)) &&
                       SetSetting(PRVSLY_SETTING_FAN_TARGET, target.CString()) &&
                       SetSetting(PRVSLY_SETTING_FAN_ON_TEMP, on.CString()) &&
                       SetSetting(PRVSLY_SETTING_FAN_OFF_TEMP, off.CString());
  if (written) {
    StoreFanSetting(setting);
  }
}

/**
 * @brief Puts a change of one of Previously's own settings into effect as
 *        it is made: the picture's size and the display's mode at once, the
 *        volume at once and kept by the emulator, the sound's output, the
 *        boot screen and how long it stands, the web UI (the `admin` setting), its address at each
 *        start (`admin_address`), UTCP (`utcp`), the fan's mode and
 *        temperatures at the kernel's next look at the temperature
 *        (`WriteFanSetting()`), and the time zone and whether it applies to NeXTSTEP
 *        (`timezone_nextstep`) for the next start. A change of an admin password entry brings the password's
 *        rule back under New Password while no request runs, and is saved
 *        nowhere. The NeXT's settings, the connection and the Wi-Fi file wait
 *        for the menu to close (`Finish()`), as a network chosen from the
 *        list changes the name and the connection together; the Network
 *        panel notes those (`NetworkPanel::Follow()`).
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
    case Setting::Utcp:
      // The admin answers on its own core and reads the switch, never the setting.
      if (SetSetting(PRVSLY_SETTING_UTCP, values.On(changed) ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF)) {
        SetUtcpOpen(values.On(changed));
      }
      break;
    case Setting::Fan:
    case Setting::FanTarget:
    case Setting::FanOnTemp:
    case Setting::FanOffTemp:
      WriteFanSetting(ChosenFanSetting(values));
      break;
    case Setting::TimeZone: {
      // The zone's name in tzdata, which the Pi's clock and the emulator read
      // as they start (`ReadTimeZone()`).
      const int choice = values.Choice(changed);
      if (choice != kNoChoice && static_cast<std::size_t>(choice) < kNamedZones.size()) {
        TextLine name;
        name << At(std::span{kNamedZones}, static_cast<std::size_t>(choice)).name;
        SetSetting(PRVSLY_SETTING_TIMEZONE, name.CString());
      }
      break;
    }
    case Setting::TimeZoneNextstep:
      SetSetting(PRVSLY_SETTING_TIMEZONE_NEXTSTEP, values.On(changed) ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF);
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
      SetSetting(PRVSLY_SETTING_BOOT_SCREEN, values.On(changed) ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF);
      break;
    case Setting::BootScreenSeconds: {
      TextLine seconds;
      seconds << BootScreenSecondsValue(values.Choice(changed));
      SetSetting(PRVSLY_SETTING_BOOT_SCREEN_SECONDS, seconds.CString());
      break;
    }
    case Setting::Keyboard: {
      // The next key an entry takes types through the layout chosen.
      const int choice = values.Choice(changed);
      if (choice != kNoChoice && static_cast<std::size_t>(choice) < input::kLayoutNames.size()) {
        TextLine name;
        name << At(std::span{input::kLayoutNames}, static_cast<std::size_t>(choice)).xkb;
        SetSetting(PRVSLY_SETTING_KEYBOARD, name.CString());
        s_Menu.typing.Use(static_cast<std::size_t>(choice));
      }
      break;
    }
    case Setting::AdminPassword:
    case Setting::AdminPasswordAgain:
      // An entry is no setting: it is kept nowhere.
      ShowAdminPasswordRule();
      break;
    default:
      break;
  }
}

/** @brief Fills the Keyboard & Mouse panel's Layout from the `keyboard`
 *         setting as the menu opens, and types through that layout from
 *         there, no dead key waiting. A name that is none of the layouts types
 *         as U.S. */
void ShowKeyboard() {
  const std::size_t layout =
      input::LayoutNamed(prvsly_setting_text(PRVSLY_SETTING_KEYBOARD, PRVSLY_SETTING_KEYBOARD_DEFAULT)).value_or(input::kUsLayout);
  s_Menu.values.SetChoice(Setting::Keyboard, static_cast<int>(layout));
  s_Menu.typing.Use(layout);
}

/** @brief Fills where each panel was left (`panel_place.hpp`), the
 *         Keyboard & Mouse panel's layout (`ShowKeyboard()`), the Startup
 *         panel's boot screen, and the Display, Sound, Network,
 *         Administration and Cooling panels' values from Previously's own
 *         settings, the emulator's volume, the Wi-Fi file and the HTTP
 *         admin's start counter, as the menu opens (`NetworkPanel::Show()`,
 *         `AdministrationPanel::Show()`). */
void ShowPreviouslySettings() {
  MenuValues &values = s_Menu.values;
  for (std::size_t index = 0; index < kPanelCount; ++index) {
    const auto id = static_cast<PanelId>(index);
    values.SetPanelPlace(id, ParsePanelPlace(prvsly_setting_text(PanelPlaceKey(id), nullptr)));
  }
  s_Menu.network.Show(values);
  s_Menu.administration.Show(values);
  values.SetOn(Setting::BootScreen, boot::BootScreenOn());
  ShowKeyboard();
  values.SetChoice(Setting::BootScreenSeconds, BootScreenSecondsChoice(boot::BootScreenSeconds()));
  values.SetChoice(Setting::PictureSize,
                   PictureSizeChoice(prvsly_setting_real(PRVSLY_SETTING_SCALE, PRVSLY_SETTING_SCALE_DEFAULT)));
  values.SetChoice(Setting::Resolution,
                   ResolutionChoice(prvsly_setting_text(PRVSLY_SETTING_RESOLUTION, PRVSLY_SETTING_RESOLUTION_DEFAULT)));
  values.SetChoice(Setting::Output,
                   OutputChoice(prvsly_setting_text(PRVSLY_SETTING_AUDIO_OUT, PRVSLY_SETTING_AUDIO_OUT_DEFAULT)));
  values.SetChoice(Setting::Volume, VolumeChoice(prvsly_next_volume()));
  ShowFanSetting(ReadFanSetting({.mode = prvsly_setting_text(PRVSLY_SETTING_FAN, nullptr),
                                 .target = prvsly_setting_text(PRVSLY_SETTING_FAN_TARGET, nullptr),
                                 .on = prvsly_setting_text(PRVSLY_SETTING_FAN_ON_TEMP, nullptr),
                                 .off = prvsly_setting_text(PRVSLY_SETTING_FAN_OFF_TEMP, nullptr)}),
                 values);
}

/** @brief Fills the Machine panel's ARM switch from the card's `config.txt`
 *         as the menu opens, and shows it only where `prvsly_arm_boost()`
 *         offers it. */
void ShowArmBoost() {
  const enum prvsly_arm_boost_state boost = prvsly_arm_boost();
  s_Menu.arm_boost_shown = boost == PRVSLY_ARM_BOOST_ON;
  s_Menu.values.SetArmBoostChoice(boost != PRVSLY_ARM_BOOST_NONE);
  s_Menu.values.SetOn(Setting::ArmBoost, s_Menu.arm_boost_shown);
}

/** @brief Turns `config.txt`'s boost line as the ARM switch says, once the
 *         menu has closed and only where the switch changed, so the card is
 *         written once however often it was turned; the host logs a write the
 *         card refused (`prvsly_arm_boost_set()`). */
void WriteArmBoost() {
  const bool on = s_Menu.values.On(Setting::ArmBoost);
  if (!s_Menu.values.ArmBoostChoice() || on == s_Menu.arm_boost_shown) {
    return;
  }
  if (prvsly_arm_boost_set(on ? 1 : 0) != 0) {
    s_Menu.arm_boost_shown = on;
  }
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
      if (outcome.setting == Setting::Dimension) {
        // The switch moves Choose ROM... between the machine and its board.
        ShowRomInUse();
      }
      FollowDriveChange(outcome.setting, s_Menu.values, s_Menu.drives);
      FollowFanChange(outcome.setting, s_Menu.values);
      s_Menu.network.Follow(outcome.setting, s_Menu.values);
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
 * @brief Gives a pressed key to the menu, with what it types through the
 *        Keyboard & Mouse panel's layout (`input::KeyboardTyping`).
 *
 * A key that types two characters, a dead key's own and one it does not
 * compose with, gives the first to the menu as a character without a key
 * (usage `0`), so only the second press is the key itself.
 *
 * @param usage The key's USB HID usage.
 * @return The strongest of what the menu asks for after it.
 */
Next Take(int usage) {
  const unsigned modifiers = prvsly_key_modifiers();
  const auto key = static_cast<unsigned>(usage);
  const input::TypedCharacters typed = s_Menu.typing.Type(key, modifiers);
  Next next = Next::Stay;
  for (std::size_t index = 0; index + 1 < typed.count; ++index) {
    next = std::max(next, NextOf(s_Menu.input.Key({.modifiers = modifiers, .typed = At(std::span{typed.code_points}, index)})));
  }
  const char32_t last = typed.count == 0 ? char32_t{0} : At(std::span{typed.code_points}, typed.count - 1);
  return std::max(next, NextOf(s_Menu.input.Key({.usage = key, .modifiers = modifiers, .typed = last})));
}

/**
 * @brief Keeps where the panel being dragged by its title bar was let go, as
 *        one of Previously's own settings, which the menu saves to the card
 *        as it closes, and ends the drag; nothing while no panel is dragged.
 */
void EndPanelDrag() {
  if (!s_Menu.panel_drag) {
    return;
  }
  const PanelId panel = s_Menu.panel_drag->panel;
  s_Menu.panel_drag.reset();
  if (const std::optional<nextstep::Point> place = s_Menu.values.PanelPlace(panel)) {
    SetSetting(PanelPlaceKey(panel), PanelPlaceTextOf(*place).CString());
  }
}

/**
 * @brief Starts dragging a panel by its title bar.
 * @param panel The panel.
 * @param tip Where the pointer's tip was pressed, in the picture.
 */
void StartPanelDrag(PanelId panel, nextstep::Point tip) {
  const PanelLayout &layout = ShownLayoutOf(panel, s_Menu.values);
  s_Menu.panel_drag =
      PanelDrag{.panel = panel, .frame = PanelFrame(layout, s_Menu.values.PanelPlace(panel), ThePicture().Area()), .pressed = tip};
}

/**
 * @brief Moves the pointer as the mouse moved, and gives the left button's
 *        press to the menu as a click at the pointer's tip, the pointer's
 *        moves with the button held as a drag of the slider the press was
 *        on or through the pop-up list it holds up, and its letting go as the
 *        end of the drag, which chooses the list's row under the pointer. A
 *        press on a panel's
 *        title bar brings it to front as the key window and drags it,
 *        wholly inside the picture, and its letting go keeps where it stands
 *        (`EndPanelDrag()`).
 * @return What the menu asks for after it; `Next::Stay` without a mouse,
 *         after a move alone, while the button is held and the pointer
 *         still, and after the button let go over nothing it ends.
 */
Next TakeMouse() {
  const MouseStep mouse = ThePicture().TakeMouse();
  switch (mouse.step) {
    case ButtonStep::Pressed: {
      const Target target = TargetAt(s_Menu.input, s_Menu.values, ThePicture().Area(), mouse.tip);
      if (target.kind == Target::Kind::TitleBar && target.panel) {
        // The panel moves with the pointer's first move.
        StartPanelDrag(*target.panel, mouse.tip);
      }
      return NextOf(s_Menu.input.Click(target));
    }
    case ButtonStep::Dragged:
      if (s_Menu.panel_drag) {
        s_Menu.values.SetPanelPlace(s_Menu.panel_drag->panel, DraggedPlace(*s_Menu.panel_drag, mouse.tip, ThePicture().Area()));
        return Next::Draw;
      }
      return NextOf(s_Menu.input.Drag(DragTargetAt(s_Menu.input, s_Menu.values, ThePicture().Area(), mouse.tip)));
    case ButtonStep::Released:
      EndPanelDrag();
      return NextOf(s_Menu.input.Release(TargetAt(s_Menu.input, s_Menu.values, ThePicture().Area(), mouse.tip)));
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
 * @brief Puts what the menu chose into effect once it has closed, after
 *        keeping where a panel still dragged stands (`EndPanelDrag()`) and
 *        clearing both admin password entries: the admin's start counter
 *        reset where the web UI was switched on (`AdministrationPanel::Write()`),
 *        what the Network panel changed (`NetworkPanel::Write()`), its connection as
 *        one of Previously's own settings, those saved to the card once where
 *        they changed, `config.txt`'s boost line where the ARM switch changed
 *        (`WriteArmBoost()`), then the NeXT's settings and what the menu closes
 *        with, Restart NeXT, Restart Previously or Power Off where one was
 *        answered yes (`AfterSettingsOf()`, `machine::CloseWithSettings()`).
 *
 * Restart NeXT is a request (`prvsly_next_request_restart()`), as the web
 * UI's is: the emulator starts the NeXT once for it, whether it runs or
 * waits to be switched on, so a menu opened over that wait does not start
 * it a second time.
 */
void Finish() {
  // A panel still held by its title bar as the menu closes stays where it is.
  EndPanelDrag();
  ClearAdminPasswordEntries();
  s_Menu.administration.Write(s_Menu.values);
  if (const char *connection = s_Menu.network.Write(s_Menu.values)) {
    SetSetting(PRVSLY_SETTING_NETWORK, connection);
  }
  if (s_Menu.settings_changed) {
    s_Menu.settings_changed = false;
    if (prvsly_settings_save() == 0) {
      prvsly_log("Cockpit: " PRVSLY_SETTINGS_FILE " was not saved");
    }
  }
  WriteArmBoost();
  machine::NextSettings chosen = ChosenNextSettings(s_Menu.values, s_Menu.shown);
  chosen.drives = s_Menu.drives;
  chosen.rom = s_Menu.rom;
  chosen.dimension_rom = s_Menu.dimension_rom;
  const Action closing = s_Menu.closing;
  s_Menu.closing = Action::None;
  machine::CloseWithSettings(chosen, s_Menu.shown, AfterSettingsOf(closing));
}

}  // namespace

void RunMenu(std::optional<PanelId> panel) {
  FrontPicture &picture = ThePicture();
  if (picture.Pixels().empty()) {
    cockpit::channel.Publish({.storage = cockpit::MountedStorage()}, true);
    return;
  }
  // Before a panel is shown, which shows Cooling only with its entry.
  s_Menu.values.SetChoice(Setting::EmmcSize, 2);
  s_Menu.values.SetChoice(Setting::EmmcCount, 2);
  s_Menu.values.SetFanChoice(prvsly_fan_connector() != 0);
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
  s_Menu.dimension_rom.Clear();
  const machine::NextSettings running = machine::ReadNextSettings();
  s_Menu.running_machine = running.machine;
  s_Menu.shown = FileMachine(running, machine::SettingsFileText());
  s_Menu.drives = s_Menu.shown.drives;
  ShowNextSettings(s_Menu.shown, s_Menu.values);
  // The CPU clocks past those the Pi's ARM keeps up with stay disabled.
  s_Menu.values.SetRows(Setting::CpuClock, static_cast<int>(next::CpuClocksFor(prvsly_arm_megahertz_max())));
  ShowRomInUse();
  ShowPreviouslySettings();
  // Both password entries open empty.
  ClearAdminPasswordEntries();
  ShowAdminPasswordRule();
  s_Menu.values.SetResolutionChoice(prvsly_display_resolution_choice() != 0);
  ShowArmBoost();
  static_cast<void>(ReadSoundPlaying());
  UpdateLiveReadings(prvsly_time());
  Draw();
  picture.Show();
  machine::SetMenuShown(true);
  cockpit::channel.Publish(s_Menu.frame);
  bool remote_close = false;
  for (;;) {
    // Before the idle round, which keeps the output half full with silence and would put it between the tone's pieces.
    static_cast<void>(prvsly_next_sound_test_tone_step());
    prvsly_next_idle();
    if (prvsly_next_pending_requests() != 0) {
      break;
    }
    const Next password = PollAdminPassword();
    Next next = TakeKeys();
    if (next != Next::Close) {
      next = std::max(next, TakeMouse());
    }
    const bool local = next != Next::Stay;
    bool operated = false;
    if (!local) {
      if (const auto command = cockpit::channel.Take()) {
        next = NextOf(Operate(*command, s_Menu.input, s_Menu.values));
        remote_close = next == Next::Close;
        operated = true;
      }
    }
    next = std::max(next, password);
    // The readings keep their interval (`kLiveReadingSeconds`) here too while
    // the machine's own tick is paused for the menu. Only a changed text causes
    // a redraw.
    UpdateLiveReadings(prvsly_time());
    if (s_Menu.input.Windows().IsOpen(PanelId::Info) && LiveReadingsRevision() != s_Menu.live_revision) {
      next = std::max(next, Next::Draw);
    }
    // A USB sound device plugged in or removed changes the output while the
    // Sound panel shows it, so its Playing On is read each round it is open.
    if (s_Menu.input.Windows().IsOpen(PanelId::Sound) && ReadSoundPlaying()) {
      next = std::max(next, Next::Draw);
    }
    if (next == Next::Close) {
      break;
    }
    if (next == Next::Draw || operated) {
      Draw();
      if (local || operated) {
        cockpit::channel.Publish(s_Menu.frame, local);
      }
    }
    FrontPicture::Present();
  }
  picture.Hide();
  machine::SetMenuShown(false);
  Finish();
  cockpit::channel.Publish({.storage = cockpit::MountedStorage()}, !remote_close);
}

}  // namespace prvsly::f12

extern "C" void prvsly_front_menu() { prvsly::f12::RunMenu(std::nullopt); }
