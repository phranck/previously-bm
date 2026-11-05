/**
 * @file menu_front.cpp
 * @brief The F12 menu's turn on the emulator's thread: see `menu_front.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_front.h"

#include "core/input/us_layout.hpp"
#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/card_folders.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/sound/next_sound.h"
#include "core/settings/settings.h"
#include "host/input.h"
#include "host/log.h"
#include "host/networking.h"
#include "host/picture.h"
#include "host/settings.h"
#include "host/system.h"
#include "interface/boot/boot_settings.hpp"
#include "interface/f12/front_picture.hpp"
#include "interface/f12/menu_input.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_run.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_target.hpp"
#include "interface/f12/menu_values.hpp"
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
/// Either Control, with which a key types nothing, as in the menu of
/// `src/port/osd.c`.
constexpr unsigned kControl = PRVSLY_MODIFIER_LEFT_CONTROL | PRVSLY_MODIFIER_RIGHT_CONTROL;
/// The network's state as text, with its NUL: `64` bytes, as the old menu
/// passes `prvsly_network_status()`.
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
  /// reads the card's folders.
  MenuInput input{values, machine::ReadCardFolder};
  /// The NeXT's settings as the menu opened, which its values were filled
  /// from and which it writes back where they changed; the defaults at the
  /// start.
  machine::NextSettings shown{};
  /// The drives as the Disks panel changes them, `shown`'s as the menu
  /// opens, which it writes back with the NeXT's settings as it closes; the
  /// defaults at the start.
  machine::Drives drives{};
  /// Whether one of Previously's own settings changed since the menu
  /// opened, which it then saves to the card as it closes; `false` at the
  /// start and after it saved them.
  bool settings_changed = false;
  /// What the menu does once it has closed and written the settings back:
  /// Restart NeXT, Restart Previously or Power Off, answered yes; none at
  /// the start and after it is done.
  Action closing = Action::None;
};

/// The menu.
Menu s_Menu;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one F12 menu, see above

/**
 * @brief Draws the picture as the menu stands, with what the running
 *        machine says for the Info panel: the version, the machine and its
 *        ROM as Previous runs them, the speed, the display, the network, and
 *        the board's name and drawing; and the disk in each drive the Disks
 *        panel still has one in.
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
      At(std::span{next::kMachines}, s_Menu.shown.machine).name;
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Rom)) = machine::RomName();
  At(std::span{texts.readings}, static_cast<std::size_t>(Setting::Board)) = prvsly_board_name();
  texts.drive_disks = disks;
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
 * @brief Takes what a button or an answered question asks.
 * @param action The action.
 * @return `Next::Close` for Restart NeXT, Restart Previously and Power Off,
 *         which are done once the menu has closed (`Finish()`), and for Hide;
 *         `Next::Stay` for the test tones, which start here and play on as
 *         the menu goes round (`RunMenu()`); `Next::Draw` for Eject, whose drive is then empty in the
 *         Disks panel and is written back as the menu closes, for Insert
 *         in Insert Disk...'s panel and Create in New Blank Disk...'s, whose
 *         disk is then in the drive the panel shows and is written back as
 *         the menu closes, and for the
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
 *        volume at once and kept by the emulator, the sound's output and the
 *        boot screen for the next start. The NeXT's settings wait for the
 *        menu to close (`Finish()`).
 * @param changed The value that changed.
 */
void ApplyChange(Setting changed) {
  const MenuValues &values = s_Menu.values;
  switch (changed) {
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

/** @brief Fills the Display and Sound panels' values from Previously's own
 *         settings and the emulator's volume, as the menu opens. */
void ShowPreviouslySettings() {
  MenuValues &values = s_Menu.values;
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
      FollowDriveChange(outcome.setting, s_Menu.values, s_Menu.drives);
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
 * @brief Puts what the menu chose into effect once it has closed:
 *        Previously's own settings saved to the card once where they
 *        changed, then the NeXT's settings and what the menu closes with,
 *        Restart NeXT, Restart Previously or Power Off where one was answered
 *        yes (`machine::CloseWithSettings()`).
 *
 * Restart NeXT is a request (`prvsly_next_request_restart()`), as the web
 * UI's is: the emulator starts the NeXT once for it, whether it runs or
 * waits to be switched on, so a menu opened over that wait does not start
 * it a second time.
 */
void Finish() {
  if (s_Menu.settings_changed) {
    s_Menu.settings_changed = false;
    if (prvsly_settings_save() == 0) {
      prvsly_log("F12 menu: " PRVSLY_SETTINGS_FILE " was not saved");
    }
  }
  machine::NextSettings chosen = ChosenNextSettings(s_Menu.values, s_Menu.shown);
  chosen.drives = s_Menu.drives;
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
  s_Menu.shown = machine::ReadNextSettings();
  s_Menu.drives = s_Menu.shown.drives;
  ShowNextSettings(s_Menu.shown, s_Menu.values);
  ShowPreviouslySettings();
  s_Menu.values.SetResolutionChoice(prvsly_display_resolution_choice() != 0);
  Draw();
  picture.Show();
  for (;;) {
    // Before the idle round, which keeps the output half full with silence and would put it between the tone's pieces.
    static_cast<void>(prvsly_next_sound_test_tone_step());
    prvsly_next_idle();
    if (prvsly_next_pending_requests() != 0) {
      break;
    }
    Next next = TakeKeys();
    if (next != Next::Close) {
      next = std::max(next, TakeMouse());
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

extern "C" void prvsly_f12_menu() { prvsly::f12::RunMenu(std::nullopt); }
