/**
 * @file menu_input.cpp
 * @brief The Cockpit's keyboard: see `menu_input.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_input.hpp"

#include "core/cooling/fan_policy.hpp"
#include "core/storage/boot_medium.hpp"
#include "prvsly_f12_layout.hpp"
#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "interface/f12/admin_password.hpp"
#include "interface/f12/menu_layout.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// Both Shift keys in the modifier byte, either of which turns Tab back.
constexpr unsigned kShift = PRVSLY_MODIFIER_LEFT_SHIFT | PRVSLY_MODIFIER_RIGHT_SHIFT;
/// A step back along a list of controls or choices: `-1`.
constexpr int kBack = -1;
/// A step forward: `1`.
constexpr int kForward = 1;

/**
 * @brief Whether a key confirms: Return or the keypad's Enter.
 * @param usage The key's usage.
 * @return `true` for either.
 */
constexpr bool IsReturn(unsigned usage) { return usage == PRVSLY_USAGE_RETURN || usage == PRVSLY_USAGE_KEYPAD_ENTER; }

/**
 * @brief How a choice moves for a key.
 * @param usage The key's usage.
 * @return `-1` for the up and left arrows, `1` for the down and right arrows,
 *         `0` for any other key.
 */
constexpr int ChoiceStep(unsigned usage) {
  if (usage == PRVSLY_USAGE_UP || usage == PRVSLY_USAGE_LEFT) {
    return kBack;
  }
  if (usage == PRVSLY_USAGE_DOWN || usage == PRVSLY_USAGE_RIGHT) {
    return kForward;
  }
  return 0;
}

/**
 * @brief Whether a control moves a choice with the arrow keys.
 * @param kind The control's kind.
 * @return `true` for radio buttons, a slider, a shelf and a list; `false`
 *         for a pop-up list, whose arrows bring its list up.
 */
constexpr bool Chooses(Kind kind) {
  return kind == Kind::Radio || kind == Kind::Slider || kind == Kind::Shelf || kind == Kind::List;
}

/**
 * @brief How a pop-up list's row moves for a key, as the kit's
 *        `COLUMN_STEPS` has it.
 * @param usage The key's usage.
 * @return `-1` for the up arrow, `1` for the down arrow, `0` for any other
 *         key.
 */
constexpr int ColumnStep(unsigned usage) {
  if (usage == PRVSLY_USAGE_UP) {
    return kBack;
  }
  return usage == PRVSLY_USAGE_DOWN ? kForward : 0;
}

/// The outcome of a key that redraws and changes nothing else.
constexpr Outcome kMoved{.kind = Outcome::Kind::Moved};
/// The outcome of a key that closes the menu.
constexpr Outcome kLeave{.kind = Outcome::Kind::Leave};

/**
 * @brief The outcome of a changed value.
 * @param setting The value.
 * @return `Changed` for it.
 */
constexpr Outcome Changed(Setting setting) { return {.kind = Outcome::Kind::Changed, .setting = setting}; }

/**
 * @brief Turns a switch over.
 * @param values The values.
 * @param control The switch.
 * @return `Changed` for its value.
 */
Outcome Toggle(MenuValues &values, const Control &control) {
  values.SetOn(control.setting, !values.On(control.setting));
  return Changed(control.setting);
}

/**
 * @brief Chooses one of a control's options: a radio button, a thing on a
 *        shelf, a list's row, a slider's step or a pop-up list's row.
 * @param values The values.
 * @param control The control.
 * @param chosen The option asked for, any; one before the first is the
 *        first, one past the last the last.
 * @return `Changed` for its value; nothing where the choice stays, or the
 *         control has nothing to choose, as a list of no networks.
 */
Outcome Choose(MenuValues &values, const Control &control, int chosen) {
  const auto rows = static_cast<int>(Offered(control, values));
  const int kept = std::clamp(chosen, 0, std::max(rows - 1, 0));
  if (rows == 0 || kept == values.Choice(control.setting)) {
    return {};
  }
  values.SetChoice(control.setting, kept);
  return Changed(control.setting);
}

/**
 * @brief Takes a list's chosen row again, as Return, Space or a click on it
 *        does: a row the list stands on without its having been taken, as the
 *        network a scan stands on, is taken so.
 * @param values The values.
 * @param control The list.
 * @return `Changed` for its value; nothing for a list with no rows.
 */
Outcome TakeAgain(const MenuValues &values, const Control &control) {
  if (Offered(control, values) == 0) {
    return {};
  }
  return Changed(control.setting);
}

/**
 * @brief The row of a pop-up list the pointer is over.
 * @param target What lies under the pointer.
 * @return The row, from `0`; none for a target that is no row of the list.
 */
std::optional<std::size_t> PopUpRowOf(const Target &target) {
  if (target.kind != Target::Kind::PopUpRow || target.option < 0) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(target.option);
}

/**
 * @brief The kind of blank disk New Blank Disk... makes for the drive the Disks
 *        panel shows.
 * @param values The values, whose list chooses the drive.
 * @return The kind; none for an optical drive.
 */
std::optional<next::BlankKind> BlankKindShown(const MenuValues &values) {
  return next::BlankKindFor(static_cast<std::size_t>(std::max(values.Choice(Setting::Drive), 0)));
}

/**
 * @brief A panel's row in a table by `PanelId`, as each panel's focus.
 * @param panel The panel, any.
 * @return Its row, from `0`.
 */
constexpr std::size_t RowOf(PanelId panel) { return static_cast<std::size_t>(panel); }

/**
 * @brief Whether the question an action asks is an alert, its acting button
 *        alone (`Question::safe` empty).
 * @param action The action, any.
 * @return `true` for an alert; `false` for a question with Cancel and for an
 *         action that asks nothing.
 */
bool IsAlert(Action action) {
  const std::optional<Question> question = QuestionFor(action);
  return question && question->safe.empty();
}

/**
 * @brief The entry an alert gives the keyboard back to once it is closed.
 * @param action The alert's action.
 * @return New Password for `Action::AdminPasswordsDiffer`; none for any
 *         other action, whose panel keeps its focus where it was.
 */
constexpr Setting FocusAfter(Action action) {
  return action == Action::AdminPasswordsDiffer ? Setting::AdminPassword : Setting::None;
}

}  // namespace

bool IsShown(const Control &control, const MenuValues &values) {
  switch (control.shown) {
    case Shown::ScsiDrive:
      return IsScsiDrive(values.Choice(Setting::Drive));
    case Shown::OtherDrive:
      return !IsScsiDrive(values.Choice(Setting::Drive));
    case Shown::ResolutionChoice:
      return values.ResolutionChoice();
    case Shown::Cube:
      return values.Choice(Setting::Model) != static_cast<int>(next::Model::Station);
    case Shown::Dimension:
      return values.On(Setting::Dimension);
    case Shown::ArmBoost:
      return values.ArmBoostChoice();
    case Shown::Embedded:
      return card::mounted_device == card::Device::EmbeddedMmc;
    case Shown::Native:
      return values.On(Setting::EmmcMode) && values.Choice(Setting::EmmcMode) > 0;
    case Shown::Multiple:
      return values.On(Setting::EmmcMode) && values.Choice(Setting::EmmcMode) == 2;
    case Shown::FanConnector:
      return values.FanChoice();
    case Shown::Always:
      break;
  }
  return true;
}

bool IsShown(const Entry &entry, const MenuValues &values) { return IsShown(Control{.shown = entry.shown}, values); }

std::optional<std::size_t> ShownEntries::RowOf(int entry) const {
  const std::span<const std::size_t> shown = std::span{indexes}.first(count);
  const auto found = std::ranges::find(shown, static_cast<std::size_t>(entry));
  if (entry < 0 || found == shown.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - shown.begin());
}

ShownEntries ShownEntriesOf(const MenuValues &values) {
  ShownEntries shown;
  const std::span<const Entry> entries = Entries();
  for (std::size_t index = 0; index < entries.size(); ++index) {
    if (IsShown(At(entries, index), values)) {
      At(std::span{shown.indexes}, shown.count++) = index;
    }
  }
  return shown;
}

const PanelLayout &ShownLayoutOf(PanelId panel, const MenuValues &values) {
  if (panel == PanelId::Emmc) {
    if (!values.On(Setting::EmmcMode)) return generated::kEmmcFull;
    if (values.Choice(Setting::EmmcMode) == 2) return generated::kEmmcMultiple;
    if (values.Choice(Setting::EmmcMode) == 1) return generated::kEmmcSingle;
    return generated::kEmmc;
  }
  const auto shown = [&values](Shown when) { return IsShown(Control{.shown = when}, values); };
  return LayoutOf(panel, {.other_drive = shown(Shown::OtherDrive),
                          .dimension = shown(Shown::Dimension),
                          .cube = shown(Shown::Cube),
                          .boost = shown(Shown::ArmBoost)});
}

bool IsEnabled(const Control &control, const MenuValues &values) {
  switch (control.enabled) {
    case Enabled::CanChoose:
      return values.On(Setting::EmmcMode) && !values.On(Setting::EmmcIds);
    case Enabled::CanApply:
      return values.On(Setting::EmmcUsed);
    case Enabled::DiskInDrive:
      return values.DiskInDrive();
    case Enabled::BlankDiskDrive:
      return BlankKindShown(values).has_value();
    case Enabled::NotStartDisk:
      return values.On(Setting::WriteProtected) ||
             !IsStartDisk(values.Choice(Setting::StartFrom), values.Choice(Setting::Drive), values.Choice(Setting::DriveKind));
    case Enabled::BootScreenOn:
      return values.On(Setting::BootScreen);
    case Enabled::FixedSpeed:
      return !values.On(Setting::VariableSpeed);
    case Enabled::FanHold:
      return values.Choice(Setting::Fan) == static_cast<int>(FanMode::Hold);
    case Enabled::FanOnOff:
      return values.Choice(Setting::Fan) == static_cast<int>(FanMode::OnOff);
    case Enabled::AdminPasswordLength:
      return AdminPasswordsLongEnough(values.Text(Setting::AdminPassword), values.Text(Setting::AdminPasswordAgain));
    case Enabled::Always:
      break;
  }
  return true;
}

Focusable FocusableOf(const Panel &panel, const MenuValues &values) {
  Focusable focusable;
  const auto add = [&focusable, &values](const Control &control) {
    if (control.kind != Kind::Reading && IsShown(control, values) && IsEnabled(control, values) &&
        focusable.count < kMaxFocusable) {
      At(std::span{focusable.controls}, focusable.count++) = &control;
    }
  };
  for (const Group &group : panel.groups) {
    std::ranges::for_each(group.controls, add);
  }
  std::ranges::for_each(panel.buttons, add);
  return focusable;
}

std::size_t Offered(const Control &control, const MenuValues &values) {
  const auto rows = static_cast<std::size_t>(std::max(values.Rows(control.setting), 0));
  if (control.options.empty()) {
    return rows;
  }
  return rows == 0 ? control.options.size() : std::min(rows, control.options.size());
}

const Control *ButtonOf(PanelId panel, Action action) {
  const Panel &shown = PanelOf(panel);
  const auto does = [action](const Control &control) { return control.kind == Kind::Button && control.action == action; };
  for (const Group &group : shown.groups) {
    if (const auto found = std::ranges::find_if(group.controls, does); found != group.controls.end()) {
      return &*found;
    }
  }
  const auto found = std::ranges::find_if(shown.buttons, does);
  return found != shown.buttons.end() ? &*found : nullptr;
}

void MenuInput::Forget() {
  m_Asking.reset();
  m_bActingFocused = false;
  m_Choosing.reset();
  m_ChooserFocus = ChooserFocus::Choices;
  m_pDragging = nullptr;
  m_pPopUp = nullptr;
  m_PopUpLit.reset();
  m_bPopUpHeld = false;
}

void MenuInput::Open() {
  Forget();
  if (m_Panels.Key()) {
    FollowKey();
    return;
  }
  m_Place = Place::Menu;
  m_nLit = kNoEntry;
}

void MenuInput::Show(PanelId panel) {
  Forget();
  const int entry = EntryOf(panel);
  if (!IsShown(At(Entries(), static_cast<std::size_t>(entry)), *m_pValues)) {
    Open();
    return;
  }
  m_nLit = entry;
  static_cast<void>(OpenLit());
}

const Control *MenuInput::Focused() const {
  const std::optional<PanelId> key = m_Panels.Key();
  if (m_Place != Place::Panel || !key) {
    return nullptr;
  }
  const Focusable focusable = FocusableOf(PanelOf(*key), *m_pValues);
  if (focusable.count == 0) {
    return nullptr;
  }
  return At(std::span{focusable.controls}, std::min(At(std::span{m_Focus}, RowOf(*key)), focusable.count - 1));
}

Outcome MenuInput::Key(const KeyPress &key) {
  if (key.usage == PRVSLY_USAGE_F12) {
    return kLeave;
  }
  if (key.usage == PRVSLY_USAGE_POWER && m_Place != Place::Question) {
    return {.kind = Outcome::Kind::Act, .action = Action::PowerOff};
  }
  if (m_pPopUp != nullptr) {
    return PopUpKey(key.usage);
  }
  switch (m_Place) {
    case Place::Menu:
      return MenuKey(key.usage);
    case Place::Panel:
      return PanelKey(key);
    case Place::Question:
      return QuestionKey(key.usage);
    case Place::Chooser:
      return ChooserKey(key);
  }
  return {};
}

Outcome MenuInput::MenuKey(unsigned usage) {
  if (usage == PRVSLY_USAGE_UP || usage == PRVSLY_USAGE_DOWN) {
    // The arrows walk the entries there now, so one left out is passed over.
    const ShownEntries shown = ShownEntriesOf(*m_pValues);
    const auto rows = static_cast<int>(shown.count);
    const bool up = usage == PRVSLY_USAGE_UP;
    const std::optional<std::size_t> row = shown.RowOf(m_nLit);
    int next = 0;
    if (!row) {
      // From no entry lit, the arrows light the nearer end.
      next = up ? rows - 1 : 0;
    } else {
      next = (static_cast<int>(*row) + rows + (up ? kBack : kForward)) % rows;
    }
    m_nLit = static_cast<int>(At(std::span{shown.indexes}, static_cast<std::size_t>(next)));
    return kMoved;
  }
  if (IsReturn(usage) || usage == PRVSLY_USAGE_RIGHT || usage == PRVSLY_USAGE_SPACE) {
    return OpenLit();
  }
  if (usage == PRVSLY_USAGE_ESCAPE) {
    return kLeave;
  }
  if (usage == PRVSLY_USAGE_F10 && m_Panels.Key()) {
    FollowKey();
    return kMoved;
  }
  return {};
}

Outcome MenuInput::OpenLit() {
  if (m_nLit == kNoEntry) {
    return {};
  }
  const Entry &entry = At(Entries(), static_cast<std::size_t>(m_nLit));
  if (!IsShown(entry, *m_pValues)) {
    return {};
  }
  if (entry.opens) {
    // The key window's own entry chosen again changes nothing, yet redraws as
    // any opening does.
    static_cast<void>(Raise(*entry.opens));
    return kMoved;
  }
  if (entry.action == Action::Hide) {
    return kLeave;
  }
  return Press(entry.action);
}

Outcome MenuInput::Raise(PanelId panel) {
  if (!m_Panels.IsOpen(panel)) {
    At(std::span{m_Focus}, RowOf(panel)) = 0;
  }
  const Place before = m_Place;
  const bool raised = m_Panels.Raise(panel);
  FollowKey();
  // The key window raised from the menu takes the keys back, which redraws
  // its title bar.
  return raised || m_Place != before ? kMoved : Outcome{};
}

Outcome MenuInput::Close(PanelId panel) {
  if (!m_Panels.Close(panel)) {
    return {};
  }
  FollowKey();
  return kMoved;
}

void MenuInput::FollowKey() {
  if (const std::optional<PanelId> key = m_Panels.Key()) {
    m_Place = Place::Panel;
    m_nLit = EntryOf(*key);
    return;
  }
  m_Place = Place::Menu;
}

Outcome MenuInput::Press(Action action) {
  if (action == Action::CancelEmmc) return Close(PanelId::Emmc);
  if (action == Action::SetAdminPassword &&
      ValidateAdminPassword(m_pValues->Text(Setting::AdminPassword), m_pValues->Text(Setting::AdminPasswordAgain)) ==
          AdminPasswordProblem::kMismatch) {
    return Ask(Action::AdminPasswordsDiffer);
  }
  if (QuestionFor(action)) {
    return Ask(action);
  }
  if (!ChooserLayout(action).parts.empty()) {
    return OpenChooser(action);
  }
  return {.kind = Outcome::Kind::Act, .action = action};
}

Outcome MenuInput::Ask(Action action) {
  m_Asking = action;
  // A question's Cancel has the focus first, an alert's only button has it.
  m_bActingFocused = IsAlert(action);
  m_Place = Place::Question;
  return kMoved;
}

Outcome MenuInput::PanelKey(const KeyPress &key) {
  if (key.usage == PRVSLY_USAGE_ESCAPE) {
    const std::optional<PanelId> panel = m_Panels.Key();
    return panel ? Close(*panel) : Outcome{};
  }
  if (key.usage == PRVSLY_USAGE_TAB) {
    return Walk((key.modifiers & kShift) != 0 ? kBack : kForward);
  }
  if (key.usage == PRVSLY_USAGE_F10) {
    // The key window stays in front and keeps its focus for F10 back.
    m_Place = Place::Menu;
    return kMoved;
  }
  const Control *control = Focused();
  if (control == nullptr) {
    return {};
  }
  return ControlKey(*control, key);
}

Outcome MenuInput::ControlKey(const Control &control, const KeyPress &key) {
  MenuValues &values = *m_pValues;
  const unsigned usage = key.usage;
  const char32_t typed = key.typed;
  if (control.kind == Kind::Switch && usage == PRVSLY_USAGE_SPACE) {
    return Toggle(values, control);
  }
  if (control.kind == Kind::Button && (usage == PRVSLY_USAGE_SPACE || IsReturn(usage))) {
    return Press(control.action);
  }
  if (Chooses(control.kind) && ChoiceStep(usage) != 0) {
    return Choose(values, control, values.Choice(control.setting) + ChoiceStep(usage));
  }
  if (control.kind == Kind::List && (usage == PRVSLY_USAGE_SPACE || IsReturn(usage))) {
    return TakeAgain(values, control);
  }
  if (control.kind == Kind::PopUp && (usage == PRVSLY_USAGE_SPACE || IsReturn(usage) || ColumnStep(usage) != 0)) {
    return OpenPopUp(control, false);
  }
  if (control.kind == Kind::Entry) {
    if (IsReturn(usage)) {
      return Walk(kForward);
    }
    if (usage == PRVSLY_USAGE_BACKSPACE) {
      return values.Erase(control.setting) ? Changed(control.setting) : Outcome{};
    }
    if (usage == PRVSLY_USAGE_DELETE) {
      return values.SetText(control.setting, {}) ? Changed(control.setting) : Outcome{};
    }
    if (typed != 0) {
      return values.Type(control, typed) ? Changed(control.setting) : Outcome{};
    }
  }
  return {};
}

Outcome MenuInput::Walk(int step) {
  const std::optional<PanelId> key = m_Panels.Key();
  if (!key) {
    return {};
  }
  const Focusable focusable = FocusableOf(PanelOf(*key), *m_pValues);
  if (focusable.count == 0) {
    return {};
  }
  std::size_t &focus = At(std::span{m_Focus}, RowOf(*key));
  const auto count = static_cast<int>(focusable.count);
  const int at = static_cast<int>(std::min(focus, focusable.count - 1));
  focus = static_cast<std::size_t>((at + count + step) % count);
  return kMoved;
}

Outcome MenuInput::OpenPopUp(const Control &control, bool held) {
  const int chosen = m_pValues->Choice(control.setting);
  m_pPopUp = &control;
  m_bPopUpHeld = held;
  m_PopUpLit = chosen == kNoChoice ? std::size_t{0} : static_cast<std::size_t>(chosen);
  return kMoved;
}

Outcome MenuInput::ClosePopUp(std::optional<std::size_t> chosen) {
  const Control *control = m_pPopUp;
  m_pPopUp = nullptr;
  m_PopUpLit.reset();
  m_bPopUpHeld = false;
  if (control == nullptr || !chosen) {
    return kMoved;
  }
  const Outcome changed = Choose(*m_pValues, *control, static_cast<int>(*chosen));
  return changed.kind == Outcome::Kind::None ? kMoved : changed;
}

Outcome MenuInput::PopUpKey(unsigned usage) {
  const auto rows = static_cast<int>(Offered(*m_pPopUp, *m_pValues));
  if (usage == PRVSLY_USAGE_ESCAPE || usage == PRVSLY_USAGE_TAB) {
    return ClosePopUp(std::nullopt);
  }
  if (usage == PRVSLY_USAGE_SPACE || IsReturn(usage)) {
    return ClosePopUp(m_PopUpLit);
  }
  if (rows == 0) {
    return {};
  }
  int next = 0;
  if (const int step = ColumnStep(usage); step != 0) {
    // From no row lit, down goes to the first and up to the last; the arrows
    // come round at the ends.
    const int from = m_PopUpLit ? static_cast<int>(*m_PopUpLit) : (step > 0 ? kBack : 0);
    next = (from + step + rows) % rows;
  } else if (usage == PRVSLY_USAGE_HOME) {
    next = 0;
  } else if (usage == PRVSLY_USAGE_END) {
    next = rows - 1;
  } else {
    return {};
  }
  m_PopUpLit = static_cast<std::size_t>(next);
  return kMoved;
}

Outcome MenuInput::QuestionKey(unsigned usage) {
  if (usage == PRVSLY_USAGE_ESCAPE) {
    return Answer(false);
  }
  const bool alert = IsAlert(m_Asking.value_or(Action::None));
  if (!alert && (usage == PRVSLY_USAGE_TAB || usage == PRVSLY_USAGE_LEFT || usage == PRVSLY_USAGE_RIGHT)) {
    m_bActingFocused = !m_bActingFocused;
    return kMoved;
  }
  if (usage == PRVSLY_USAGE_SPACE) {
    return Answer(m_bActingFocused);
  }
  // Return presses an alert's OK, which costs nothing, and nothing in a
  // question: every question the menu asks costs something that does not
  // come back, and the kit lets such a button take no Return.
  if (alert && IsReturn(usage)) {
    return Answer(true);
  }
  return {};
}

Outcome MenuInput::OpenChooser(Action action) {
  if (IsRomChooser(action)) {
    OpenRoms();
  } else if (ChoosesFromList(action)) {
    const std::optional<next::BlankKind> kind = BlankKindShown(*m_pValues);
    if (!kind) {
      return {};
    }
    m_BlankKind = *kind;
    m_Sizes.Clear();
    static_cast<void>(m_Sizes.Pick(next::DefaultBlankOf(*kind), SizeList()));
  } else {
    m_Browser.Open();
  }
  m_Choosing = action;
  m_ChooserFocus = ChooserFocus::Choices;
  m_Place = Place::Chooser;
  return kMoved;
}

Outcome MenuInput::CloseChooser(bool act) {
  const Action action = m_Choosing.value_or(Action::None);
  if (act && !ChoosesFromList(action)) {
    m_Browser.Remember();
  }
  m_Choosing.reset();
  m_ChooserFocus = ChooserFocus::Choices;
  FollowKey();
  return act ? Outcome{.kind = Outcome::Kind::Act, .action = action} : kMoved;
}

next::RowList MenuInput::SizeList() const { return {.rows = BlankDisks().size(), .in_view = m_nSizeRows}; }

next::RowList MenuInput::RomList() const { return {.rows = m_Roms.Names().size(), .in_view = m_nRomRows}; }

next::RowList MenuInput::ActiveList() const { return m_Choosing && IsRomChooser(*m_Choosing) ? RomList() : SizeList(); }

next::RowChoice &MenuInput::ActiveChoice() { return m_Choosing && IsRomChooser(*m_Choosing) ? m_RomChoice : m_Sizes; }

const next::RowChoice &MenuInput::ListChoice() const { return m_Choosing && IsRomChooser(*m_Choosing) ? m_RomChoice : m_Sizes; }

std::span<const std::string_view> MenuInput::ListNames() const { return m_Choosing && IsRomChooser(*m_Choosing) ? m_Roms.Names() : BlankNames(); }

std::span<const std::string_view> MenuInput::ListNotes() const {
  return m_Choosing && IsRomChooser(*m_Choosing) ? m_Roms.Notes() : std::span<const std::string_view>{};
}

std::string_view MenuInput::ChosenRom() const {
  const std::optional<std::size_t> chosen = m_RomChoice.Chosen();
  const std::span<const std::string_view> names = m_Roms.Names();
  return chosen && *chosen < names.size() ? At(names, *chosen) : std::string_view{};
}

void MenuInput::OpenRoms() {
  if (m_ReadRoms == nullptr ||
      !m_ReadRoms(next::kRomsFolder, ChosenMachine(*m_pValues), m_pValues->On(Setting::Dimension), m_Roms)) {
    m_Roms.Clear();
  }
  m_RomChoice.Clear();
  if (const std::optional<std::size_t> in_use = m_RomInUse.View().empty() ? std::nullopt : m_Roms.Find(m_RomInUse.View())) {
    static_cast<void>(m_RomChoice.Pick(*in_use, RomList()));
  }
}

bool MenuInput::CanAct() const {
  if (!m_Choosing) {
    return false;
  }
  return ChoosesFromList(*m_Choosing) ? ListChoice().Chosen().has_value() : m_Browser.ImageChosen();
}

const next::BlankDisk *MenuInput::ChosenBlank() const {
  const std::optional<std::size_t> chosen = m_Sizes.Chosen();
  const std::span<const next::BlankDisk> blanks = BlankDisks();
  return chosen && *chosen < blanks.size() ? &At(blanks, *chosen) : nullptr;
}

Outcome MenuInput::WalkChooser(int step) {
  constexpr std::array<ChooserFocus, 3> kOrder{ChooserFocus::Choices, ChooserFocus::Cancel, ChooserFocus::Acting};
  const std::span<const ChooserFocus> order = std::span{kOrder}.first(CanAct() ? kOrder.size() : kOrder.size() - 1);
  const auto count = static_cast<int>(order.size());
  const auto at = static_cast<int>(std::ranges::find(order, m_ChooserFocus) - order.begin());
  m_ChooserFocus = At(order, static_cast<std::size_t>((at + count + step) % count));
  return kMoved;
}

Outcome MenuInput::MoveChoice(unsigned usage) {
  const bool up = usage == PRVSLY_USAGE_UP;
  if (m_Choosing && ChoosesFromList(*m_Choosing)) {
    // A list has one column: only up and down move through it.
    if (!up && usage != PRVSLY_USAGE_DOWN) {
      return {};
    }
    const next::RowList list = ActiveList();
    return ActiveChoice().Step(up ? next::Move::Up : next::Move::Down, list) ? kMoved : Outcome{};
  }
  std::optional<next::Move> move;
  if (up) {
    move = next::Move::Up;
  } else if (usage == PRVSLY_USAGE_DOWN) {
    move = next::Move::Down;
  } else if (usage == PRVSLY_USAGE_LEFT) {
    move = next::Move::Left;
  } else if (usage == PRVSLY_USAGE_RIGHT) {
    move = next::Move::Right;
  }
  return move && m_Browser.Go(*move) ? kMoved : Outcome{};
}

Outcome MenuInput::ChooserKey(const KeyPress &key) {
  const unsigned usage = key.usage;
  const bool actable = CanAct();
  if (usage == PRVSLY_USAGE_ESCAPE) {
    return CloseChooser(false);
  }
  if (IsReturn(usage)) {
    return actable ? CloseChooser(true) : Outcome{};
  }
  if (usage == PRVSLY_USAGE_TAB) {
    return WalkChooser((key.modifiers & kShift) != 0 ? kBack : kForward);
  }
  if (m_ChooserFocus == ChooserFocus::Choices) {
    return MoveChoice(usage);
  }
  if (usage == PRVSLY_USAGE_SPACE) {
    return m_ChooserFocus == ChooserFocus::Acting ? CloseChooser(true) : CloseChooser(false);
  }
  if (ChoiceStep(usage) != 0 && actable) {
    m_ChooserFocus = m_ChooserFocus == ChooserFocus::Cancel ? ChooserFocus::Acting : ChooserFocus::Cancel;
    return kMoved;
  }
  return {};
}

Outcome MenuInput::ChooserClick(const Target &target) {
  const std::size_t column = target.column < 0 ? 0 : static_cast<std::size_t>(target.column);
  const bool listed = m_Choosing && ChoosesFromList(*m_Choosing);
  const next::RowList list = ActiveList();
  switch (target.kind) {
    case Target::Kind::Cancel:
      return CloseChooser(false);
    case Target::Kind::Acting:
      return CanAct() ? CloseChooser(true) : Outcome{};
    case Target::Kind::ChoiceRow: {
      m_ChooserFocus = ChooserFocus::Choices;
      if (target.option < 0) {
        return {};
      }
      const auto row = static_cast<std::size_t>(target.option);
      return (listed ? ActiveChoice().Pick(row, list) : m_Browser.Choose(column, row)) ? kMoved : Outcome{};
    }
    case Target::Kind::ChoiceArrow: {
      const next::Move move = target.option < 0 ? next::Move::Up : next::Move::Down;
      return (listed ? ActiveChoice().Scroll(move, list) : m_Browser.ScrollRows(column, move)) ? kMoved : Outcome{};
    }
    case Target::Kind::StripArrow:
      return !listed && m_Browser.ScrollView(target.option < 0 ? next::Move::Left : next::Move::Right) ? kMoved : Outcome{};
    default:
      return {};
  }
}

Outcome MenuInput::Answer(bool acting) {
  const Action action = m_Asking.value_or(Action::None);
  m_Asking.reset();
  FollowKey();
  if (IsAlert(action)) {
    // An alert only says something: closing it acts on nothing.
    FocusOn(FocusAfter(action));
    return kMoved;
  }
  return acting ? Outcome{.kind = Outcome::Kind::Act, .action = action} : kMoved;
}

void MenuInput::FocusOn(Setting setting) {
  const std::optional<PanelId> key = m_Panels.Key();
  if (!key || setting == Setting::None) {
    return;
  }
  const Focusable focusable = FocusableOf(PanelOf(*key), *m_pValues);
  const std::span<const Control *const> controls = std::span{focusable.controls}.first(focusable.count);
  const auto found = std::ranges::find_if(controls, [setting](const Control *control) { return control->setting == setting; });
  if (found != controls.end()) {
    At(std::span{m_Focus}, RowOf(*key)) = static_cast<std::size_t>(found - controls.begin());
  }
}

Outcome MenuInput::Click(const Target &target) {
  if (m_pPopUp != nullptr) {
    // A list the keyboard brought up: a click on a row chooses it, and one
    // anywhere else takes it away and does nothing more.
    return ClosePopUp(PopUpRowOf(target));
  }
  if (m_Place == Place::Chooser) {
    return ChooserClick(target);
  }
  if (m_Place == Place::Question) {
    if (target.kind == Target::Kind::Cancel || target.kind == Target::Kind::Acting) {
      return Answer(target.kind == Target::Kind::Acting);
    }
    return {};
  }
  if (target.kind == Target::Kind::Entry && ShownEntriesOf(*m_pValues).RowOf(target.entry)) {
    m_nLit = target.entry;
    return OpenLit();
  }
  if (target.kind == Target::Kind::Control && target.control != nullptr) {
    return ControlClick(*target.control, target.option);
  }
  if (!target.panel) {
    return {};
  }
  if (target.kind == Target::Kind::Close) {
    return Close(*target.panel);
  }
  if ((target.kind == Target::Kind::TitleBar || target.kind == Target::Kind::Window) && m_Panels.IsOpen(*target.panel)) {
    return Raise(*target.panel);
  }
  return {};
}

Outcome MenuInput::ControlClick(const Control &control, int option) {
  const std::optional<PanelId> key = m_Panels.Key();
  if (!key) {
    return {};
  }
  const Focusable focusable = FocusableOf(PanelOf(*key), *m_pValues);
  const std::span<const Control *const> controls = std::span{focusable.controls}.first(focusable.count);
  const auto found = std::ranges::find(controls, &control);
  if (found == controls.end()) {
    return {};
  }
  m_Place = Place::Panel;
  At(std::span{m_Focus}, RowOf(*key)) = static_cast<std::size_t>(found - controls.begin());
  MenuValues &values = *m_pValues;
  if (control.kind == Kind::Switch) {
    return Toggle(values, control);
  }
  if (control.kind == Kind::Button) {
    return Press(control.action);
  }
  if (control.kind == Kind::PopUp) {
    // A press on the button holds the list up; a click on the map chooses
    // the zone it picks.
    if (option < 0) {
      return OpenPopUp(control, true);
    }
    const Outcome chosen = Choose(values, control, option);
    return chosen.kind == Outcome::Kind::None ? kMoved : chosen;
  }
  if (Chooses(control.kind) && option >= 0) {
    // An option the control doesn't offer now, as a model the board doesn't
    // come in, is drawn disabled and takes no click.
    if (static_cast<std::size_t>(option) >= Offered(control, values)) {
      return kMoved;
    }
    if (control.kind == Kind::Slider) {
      m_pDragging = &control;
    }
    if (control.kind == Kind::List && option == values.Choice(control.setting)) {
      const Outcome again = TakeAgain(values, control);
      return again.kind == Outcome::Kind::None ? kMoved : again;
    }
    const Outcome chosen = Choose(values, control, option);
    return chosen.kind == Outcome::Kind::None ? kMoved : chosen;
  }
  return kMoved;
}

Outcome MenuInput::Drag(const Target &target) {
  if (m_pPopUp != nullptr && m_bPopUpHeld) {
    const std::optional<std::size_t> lit = PopUpRowOf(target);
    if (lit == m_PopUpLit) {
      return {};
    }
    m_PopUpLit = lit;
    return kMoved;
  }
  if (m_pDragging == nullptr || target.kind != Target::Kind::Control || target.control != m_pDragging || target.option < 0) {
    return {};
  }
  return Choose(*m_pValues, *m_pDragging, target.option);
}

Outcome MenuInput::Release(const Target &target) {
  m_pDragging = nullptr;
  if (m_pPopUp == nullptr || !m_bPopUpHeld) {
    return {};
  }
  return ClosePopUp(PopUpRowOf(target));
}

}  // namespace prvsly::f12
