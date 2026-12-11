/**
 * @file menu_input.hpp
 * @brief The Cockpit's keyboard: where the focus is, and what each key does
 *        there.
 *
 * The menu, a panel or an attention panel has the focus. Several panels stand
 * open at once, the front one the key window (`panel_order.hpp`), which has
 * the focus while any panel is open, and the menu's lit entry is the key
 * window's. F10 gives the focus from the key window to the menu, its entry
 * lit, and back to the key window at the control it had; with no panel open
 * F10 does nothing. In the menu the arrow keys light an entry and Return,
 * Right or Space opens its panel in front as the key window or asks its
 * question; a click on an entry does the same, also while panels are open,
 * and brings an open panel to the front. A click into a panel behind or on
 * its title bar brings it to the front, and its close button closes it.
 * Escape in a panel closes the key window, the next one in front then has the
 * focus, and after the last the menu has it again, its entry still lit;
 * Escape in the menu closes the menu.
 * In a panel Tab walks the controls, the arrow keys move a choice, Space
 * turns a switch over or presses a button, which may ask its question
 * first, Return or Space takes a list's chosen row again, and typing goes
 * into an entry up to its length (`Control::length_max`); a disabled control
 * (`Enabled`) takes neither the focus nor a click;
 * in a question Escape is the safe answer and Space presses the button with
 * the focus, and an alert, whose OK alone has the focus, closes for Return,
 * Space or Escape and gives the keyboard back to the entry it is about. Set
 * Password... shows its alert in place of its question where the two admin
 * password entries differ. A press on a slider starts a drag of it, which the pointer moving
 * with the button held carries on and the button letting go ends. A pop-up
 * list comes up over its button: a press holds it up, the pointer lights the
 * row under it, and the button letting go over a row chooses it; Return,
 * Space or an up or down arrow brings it up for the keyboard, whose arrows
 * then walk its rows and come round at the ends, Home and End go to the first
 * and the last, Return or Space choose, and Escape or Tab take it away, as
 * the kit's `nx-popup` does. A click on the Network panel's map chooses the
 * zone of the city nearest to it. In Insert Disk...'s panel the arrow keys move through the card's
 * folders as NeXTSTEP's Open panel does (`core/next/next_browser.hpp`), Return
 * presses Insert while a disk image is chosen and Tab walks the browser and
 * the two buttons. In New Blank Disk...'s panel the up and down keys move the
 * choice through the list of sizes, Return presses Create and Tab walks the
 * list and the two buttons. Choose ROM...'s panel lists the card's ROMs that
 * start the machine chosen the same way, the one in use chosen, and Return
 * presses Choose. Escape in a question or a chooser goes back to where the
 * focus was, F12 leaves. The keys are the mockup's
 * (`docs/f12-mockup/index.html`), and a keyboard alone reaches everything,
 * as P030 asks.
 *
 * The values the controls show are `MenuValues`, which a key changes; what
 * a change means is the caller's (P068), told through `Outcome`.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_INPUT_HPP_
#define PRVSLY_INTERFACE_F12_MENU_INPUT_HPP_

#include "core/next/next_blanks.hpp"
#include "core/next/next_browser.hpp"
#include "core/next/next_folder.hpp"
#include "core/next/next_images.hpp"
#include "core/next/next_rows.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_values.hpp"
#include "interface/f12/panel_order.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::f12 {

/** @brief What has the focus. */
enum class Place : std::uint8_t {
  Menu,      ///< The menu, one entry lit: while no panel is open, and after F10 from the key window. Where the menu opens without a panel.
  Panel,     ///< The key window, one of its controls focused, or none on Info.
  Question,  ///< An attention panel, asked before an entry or a button acts.
  Chooser,   ///< An attention panel holding something to choose from: Insert Disk...'s browser, New Blank Disk...'s list of sizes or Choose ROM...'s list of ROMs.
};

/** @brief What has the focus in a chooser. */
enum class ChooserFocus : std::uint8_t {
  /// What is chosen from: Insert Disk...'s browser, whose arrow keys move
  /// through the folders, or New Blank Disk...'s list of sizes and Choose
  /// ROM...'s list of ROMs, whose up and down keys move the choice. Where a
  /// chooser opens.
  Choices,
  Cancel,  ///< The Cancel button.
  /// The acting button, Insert, Create or Choose, only while there is
  /// something to act on: a disk image chosen in the browser, a size or a ROM
  /// chosen in the list.
  Acting,
};

/** @brief What a key did, for the caller to act on. */
struct Outcome {
  /** @brief Which of them. */
  enum class Kind : std::uint8_t {
    None,     ///< Nothing: a key with no meaning where the focus is. The default.
    Moved,    ///< The focus, the lit entry or the open panel changed: draw again.
    Changed,  ///< A value changed in `MenuValues`: `setting` says which.
    Act,      ///< A button without a question was pressed, a question answered yes, or Insert pressed in a chooser: `action` says which.
    Leave,    ///< The menu closes.
  };
  Kind kind = Kind::None;          ///< What happened; nothing by default.
  Setting setting = Setting::None; ///< With `Changed`, the value; none otherwise and by default.
  Action action = Action::None;    ///< With `Act`, the action; none otherwise and by default.
};

/** @brief One key press, as the keyboard gives it. */
struct KeyPress {
  /// The key's USB HID usage (`core/input/usages.h`); `0`, no key, by
  /// default.
  unsigned usage = 0;
  /// The modifier byte held with it; Shift turns Tab back. None by default.
  unsigned modifiers = 0;
  /// The character the key types with those modifiers, from `0x20`, which
  /// goes into an entry with the focus; `0`, none, by default.
  char32_t typed = 0;
};

/// The most controls of one panel that take the focus: `16`, more than the
/// Machine panel's eleven with a NeXTdimension and the Startup panel's
/// eleven, which have the most (`TestShownControls()` in
/// `menu_input_test.cpp` checks every panel against it).
constexpr std::size_t kMaxFocusable = 16;

/** @brief The controls of a panel that take the focus, in Tab's order. */
struct Focusable {
  std::array<const Control *, kMaxFocusable> controls{};  ///< The first `count` of them; none at the start.
  std::size_t count = 0;                                  ///< How many, from `0` to `kMaxFocusable`; `0` at the start.
};

/**
 * @brief The controls of a panel that take the focus now.
 *
 * Every control but a reading, groups first and then the buttons along the
 * foot, leaving out one not there for the drive chosen or without the
 * resolution choice (`Shown`) and one disabled (`Enabled`).
 *
 * @param panel The panel.
 * @param values The values, for the drive chosen and the resolution choice.
 * @return Them, in order.
 */
Focusable FocusableOf(const Panel &panel, const MenuValues &values);

/**
 * @brief Whether a control is there now (`Shown`).
 * @param control The control.
 * @param values The values, for the drive chosen and the resolution choice.
 * @return `true` if it is always there, or its condition holds.
 */
bool IsShown(const Control &control, const MenuValues &values);

/**
 * @brief Whether a menu entry is there now (`Entry::shown`).
 * @param entry The entry.
 * @param values The values, for whether the board has a fan connector.
 * @return `true` if it is always there, or its condition holds.
 */
bool IsShown(const Entry &entry, const MenuValues &values);

/** @brief The menu's entries that are there now, from the top. */
struct ShownEntries {
  /// The first `count` of them, each its index in `Entries()`; all `0` at the
  /// start.
  std::array<std::size_t, kEntryCount> indexes{};
  /// How many, from `0` to `kEntryCount`; `0` at the start.
  std::size_t count = 0;

  /**
   * @brief Where an entry stands in the menu as it is drawn.
   * @param entry Its index in `Entries()`, any.
   * @return Its row from the top, from `0`, which is the row of
   *         `MenuEntryBoxes()` it takes; none for an entry not there now and
   *         for `kNoEntry`.
   */
  [[nodiscard]] std::optional<std::size_t> RowOf(int entry) const;
};

/**
 * @brief The menu's entries that are there now (`IsShown()`), which the
 *        arrow keys walk, a click lands on and the picture draws, one row of
 *        `MenuEntryBoxes()` each from the top, so an entry left out takes no
 *        room.
 * @param values The values.
 * @return Them, in `Entries()`'s order.
 */
ShownEntries ShownEntriesOf(const MenuValues &values);

/**
 * @brief The layout a panel has now, the one whose parts are those
 *        `IsShown()` lets stand: the Disks panel's for the drive chosen, the
 *        Machine panel's for the board chosen, its NeXTdimension and the ARM
 *        switch (`LayoutOf()`).
 * @param panel The panel, any.
 * @param values The values.
 * @return Its layout.
 */
const PanelLayout &ShownLayoutOf(PanelId panel, const MenuValues &values);

/**
 * @brief Whether a control can be used now (`Enabled`).
 * @param control The control.
 * @param values The values, for the drive chosen, its kind, whether it has a
 *        disk and is write protected, and what the NeXT starts from.
 * @return `true` if it is always enabled, or its condition holds.
 */
bool IsEnabled(const Control &control, const MenuValues &values);

/**
 * @brief How many of a control's options it offers now, the first ones.
 * @param control The control.
 * @param values The values, for `MenuValues::Rows()`.
 * @return For a control without options of its own, a list the machine
 *         fills, the rows filled; for one with options, all of them, or the
 *         first `Rows()` where that is set and fewer, as the memory a machine
 *         takes.
 */
std::size_t Offered(const Control &control, const MenuValues &values);

/**
 * @brief The button of a panel that does an action.
 * @param panel The panel.
 * @param action The action, other than `Action::None`.
 * @return The button, in a group or along the panel's foot; none where the
 *         panel has none for it.
 */
const Control *ButtonOf(PanelId panel, Action action);

/** @brief What a click lands on (`TargetAt()` in `menu_target.hpp`). */
struct Target {
  /** @brief Which kind of thing. */
  enum class Kind : std::uint8_t {
    None,     ///< Nothing a click does anything to; the default.
    Entry,    ///< An entry of the menu, `entry`.
    Control,  ///< A control of the open panel, `control`, and its `option` where it has one.
    Cancel,   ///< The question's or the chooser's Cancel.
    Acting,   ///< The question's acting button, or the chooser's Insert or Create.
    ChoiceRow,     ///< A row of a column of the chooser's browser, or of the size list (column `0`): `column` and `option`, its row.
    ChoiceArrow,   ///< An arrow of a browser column's or the size list's scroller: `column`, and `option` the rows to scroll, `-1` up or `1` down.
    StripArrow,    ///< An arrow of the strip along the browser's foot: `option` the columns to move the view, `-1` left or `1` right.
    /// The title bar of an open panel, `panel`, which drags the panel
    /// (`panel_place.hpp`) and brings it to the front.
    TitleBar,
    /// The close button at the right of an open panel's title bar, `panel`.
    Close,
    /// An open panel behind the key window, `panel`, anywhere inside its
    /// frame but its title bar: a click there brings it to the front and
    /// does nothing to the control under it, as NeXTSTEP's first click into a
    /// window that is not the key window does.
    Window,
    /// Anywhere while a pop-up list is up (`MenuInput::PopUp()`): its row
    /// under the pointer, `option`, or `-1` for a pixel off the list.
    PopUpRow,
  };
  Kind kind = Kind::None;  ///< What it is; nothing by default.
  /// With `Kind::Entry`, its index in `Entries()`; `-1` otherwise and by
  /// default.
  int entry = -1;
  /// With `Kind::Control`, the control; none otherwise and by default.
  const Control *control = nullptr;
  /// With `Kind::Control`, what the click picks: the radio button's option,
  /// the thing, the list's row, the slider's step or, on the Network panel's
  /// map, the zone of the city nearest to it, from `0`; `-1` where it picks
  /// none, as on a switch, a button, an entry or a pop-up list's button, and
  /// by default. With `Kind::PopUpRow`, the row, `-1` for none.
  int option = -1;
  /// With `ChoiceRow` and `ChoiceArrow`, the browser's column, from `0`; `-1`
  /// otherwise and by default.
  int column = -1;
  /// With `TitleBar`, `Close` and `Window`, the panel; none otherwise and by
  /// default.
  std::optional<PanelId> panel{};
};

/**
 * @brief How the card's ROMs that start a machine are read, as
 *        `machine::ReadRomFolder()` reads them.
 * @param folder The folder, from the card's root.
 * @param machine The machine the ROMs are to start.
 * @param dimension `true` to list only the NeXTdimension's ROMs.
 * @param out Where the ROMs go, each with the machines it starts as its note;
 *        emptied first.
 * @return `true` once the folder is read; `false` where it can't be, and
 *         then @p out is empty.
 */
using ReadRoms = bool (*)(std::string_view folder, const next::Machine &machine, bool dimension, next::CardFolder &out);

/** @brief How the menu's choosers read the card, each a reader of its own. */
struct CardReaders {
  /// How the card's folders are read for Insert Disk...'s browser
  /// (`machine::ReadCardFolder()`); null, the default, reads nothing.
  next::ReadFolder folders = nullptr;
  /// How the card's ROMs are read for Choose ROM...'s list, from
  /// `next::kRomsFolder`, those that start the machine the Machine panel has
  /// chosen (`machine::ReadRomFolder()`); null, the default, reads none.
  ReadRoms roms = nullptr;
};

/// The menu's lit entry while none is lit: `-1`, as the menu opens without a
/// panel (`MenuInput::Open()`).
inline constexpr int kNoEntry = -1;

/** @brief The Cockpit's focus, moved by keys. */
class MenuInput {
public:
  /**
   * @brief The menu's input over values that outlive it.
   * @param values The values the controls show, which keys change.
   * @param readers How the choosers read the card; none, the default, reads
   *        nothing.
   */
  explicit MenuInput(MenuValues &values, CardReaders readers = {}) noexcept
      : m_pValues(&values), m_Browser(readers.folders), m_ReadRoms(readers.roms) {}

  /**
   * @brief Starts as F12 opens the menu, as it was left: the panels open as
   *        it last closed open again in their order, the key window's entry
   *        lit and each panel's focus where it was; without one the menu alone
   *        shows, no entry lit (`kNoEntry`). A question or a chooser open as
   *        it closed, and a slider dragged, are gone.
   */
  void Open();

  /**
   * @brief Starts with a panel in front as the key window and its entry lit,
   *        as a message's Previously Menu... opens the Machine panel
   *        (`menu_message.hpp`), the panels open as the menu last closed
   *        behind it. A panel whose entry is not there now (`IsShown()`) opens
   *        none, and the menu then starts as `Open()` starts it.
   * @param panel The panel.
   */
  void Show(PanelId panel);

  /**
   * @brief Takes one key press.
   * @param key The key, its modifiers and what it types.
   * @return What it did.
   */
  Outcome Key(const KeyPress &key);

  /**
   * @brief Takes one click.
   *
   * A click on an entry there now lights it and opens it, as Return does: its
   * panel in front as the key window, also while other panels are open, or
   * its question. A click on a control of the key window gives it the focus
   * and does what Space does
   * there, or picks its `option`: a switch turns over, a button acts or asks
   * its question, a radio button, a thing on a shelf, a list's row or a
   * slider's step is chosen, and a list's chosen row is taken again. An
   * option the control doesn't offer now (`Offered()`) is not chosen. A click
   * into a panel behind or on its title bar brings it to the front as the key
   * window, and one on a panel's close button closes it, as Escape closes the
   * key window. While a
   * question is asked only its two buttons answer, as Space on them does.
   *
   * @param target What it lands on.
   * @return What it did.
   */
  Outcome Click(const Target &target);

  /**
   * @brief Takes the pointer moving with the left button held, which drags
   *        the slider a press started on, or lights the row of the pop-up
   *        list a press holds up that the pointer is over.
   *
   * The knob follows the pointer step by step, whether or not the pointer is
   * still over the slider.
   *
   * @param target As `DragTargetAt()` in `menu_target.hpp` gives it: the step
   *        the pointer's column is on, the dragged control and its step; or
   *        the list's row under the pointer, `-1` off it.
   * @return `Changed` where the step is another; `Moved` where another row,
   *         or none, is lit now; nothing where it is the same, where no drag
   *         is on and no list held up, and for a target of another control
   *         or no step.
   */
  Outcome Drag(const Target &target);

  /**
   * @brief Takes the left button letting go, which ends a drag wherever the
   *        pointer is, and chooses the row of a pop-up list a press held up
   *        that the pointer is over, taking the list away.
   * @param target What lies under the pointer (`TargetAt()`).
   * @return `Changed` where a row of a held list chose another option;
   *         `Moved` where a held list went away choosing nothing new; nothing
   *         otherwise.
   */
  Outcome Release(const Target &target);

  /**
   * @brief The slider being dragged.
   * @return It; none while no drag is on, which is until a press on a slider.
   */
  [[nodiscard]] const Control *Dragging() const { return m_pDragging; }

  /**
   * @brief The pop-up list that is up.
   * @return Its control, in the key window; none while no list is up.
   */
  [[nodiscard]] const Control *PopUp() const { return m_pPopUp; }

  /**
   * @brief The row of the pop-up list that is lit.
   * @return It, from `0`: the one under the pointer or the keyboard; none
   *         while the pointer is off a held list and while no list is up.
   */
  [[nodiscard]] std::optional<std::size_t> PopUpLit() const { return m_PopUpLit; }

  /**
   * @brief What has the focus.
   * @return The menu, a panel or a question.
   */
  [[nodiscard]] Place Where() const { return m_Place; }

  /**
   * @brief The entry lit in the menu.
   * @return Its index in `Entries()`, from `0`: the key window's while a
   *         panel has the focus, and the one the arrows lit while the menu
   *         has it over open panels; the entry's while its question is
   *         asked; `kNoEntry` while none is lit, as at the start.
   */
  [[nodiscard]] int Lit() const { return m_nLit; }

  /**
   * @brief The key window, the panel in front.
   * @return It; none while the menu alone shows.
   */
  [[nodiscard]] std::optional<PanelId> KeyPanel() const { return m_Panels.Key(); }

  /**
   * @brief The panels open beside the menu.
   * @return Their order, the key window first.
   */
  [[nodiscard]] const PanelOrder &Windows() const { return m_Panels; }

  /**
   * @brief The control with the focus in the key window.
   * @return It; none outside a panel, and on a panel with no control that
   *         takes the focus.
   */
  [[nodiscard]] const Control *Focused() const;

  /**
   * @brief The question asked.
   * @return Its action; none outside a question.
   */
  [[nodiscard]] std::optional<Action> Asking() const { return m_Asking; }

  /**
   * @brief Whether the question's acting button has the focus.
   * @return `true` once Tab or an arrow moved the focus to it; `false` while
   *         Cancel has it, which it has first.
   */
  [[nodiscard]] bool ActingFocused() const { return m_bActingFocused; }

  /**
   * @brief The chooser open.
   * @return Its action, `Action::InsertDisk`, `Action::NewBlankDisk` or
   *         `Action::ChooseRom`; none outside a chooser.
   */
  [[nodiscard]] std::optional<Action> Choosing() const { return m_Choosing; }

  /**
   * @brief What has the focus in the chooser.
   * @return What is chosen from until Tab or an arrow moved it to a button.
   */
  [[nodiscard]] ChooserFocus ChooserAt() const { return m_ChooserFocus; }

  /**
   * @brief Whether the chooser's acting button can be pressed.
   * @return `true` while Insert Disk...'s browser has a disk image chosen,
   *         while New Blank Disk...'s list has a size chosen, which it has from
   *         the start, and while Choose ROM...'s list has a ROM chosen;
   *         `false` otherwise, and outside a chooser.
   */
  [[nodiscard]] bool CanAct() const;

  /**
   * @brief The chooser's browser, which keeps what was chosen after the
   *        chooser closed, so Insert's image can be asked for.
   * @return It.
   */
  [[nodiscard]] const next::CardBrowser &Browser() const { return m_Browser; }

  /**
   * @brief Tells the browser how many rows a column's list shows.
   * @param rows The rows (`ChooserRowsInView()` in `menu_picture.hpp`).
   */
  void SetBrowserRows(std::size_t rows) { m_Browser.SetRowsInView(rows); }

  /**
   * @brief The blank disks New Blank Disk...'s list offers.
   * @return The hard disks or the floppies of the drive it was opened for
   *         (`next::BlanksOf()`); the hard disks until a chooser was opened.
   */
  [[nodiscard]] std::span<const next::BlankDisk> BlankDisks() const { return next::BlanksOf(m_BlankKind); }

  /**
   * @brief The names of the blank disks New Blank Disk...'s list shows.
   * @return Each one's name, in the order of `BlankDisks()`.
   */
  [[nodiscard]] std::span<const std::string_view> BlankNames() const { return next::BlankNamesOf(m_BlankKind); }

  /**
   * @brief The size chosen in New Blank Disk...'s list and how far the list
   *        is scrolled, which stay after the chooser closed, so Create's disk
   *        can be asked for.
   * @return The choice; nothing chosen until a chooser was opened.
   */
  [[nodiscard]] const next::RowChoice &Sizes() const { return m_Sizes; }

  /**
   * @brief The blank disk chosen in New Blank Disk...'s list.
   * @return It; none until a chooser was opened.
   */
  [[nodiscard]] const next::BlankDisk *ChosenBlank() const;

  /**
   * @brief Tells New Blank Disk...'s list how many rows it shows at once.
   * @param rows The rows (`ChooserRowsInView()` in `menu_picture.hpp`), from
   *        `1`; `0` counts as `1`.
   */
  void SetSizeRows(std::size_t rows) { m_nSizeRows = std::max<std::size_t>(rows, 1); }

  /**
   * @brief Tells Choose ROM...'s list how many rows it shows at once.
   * @param rows The rows (`ChooserRowsInView()` in `menu_picture.hpp`), from
   *        `1`; `0` counts as `1`.
   */
  void SetRomRows(std::size_t rows) { m_nRomRows = std::max<std::size_t>(rows, 1); }

  /**
   * @brief Tells Choose ROM... which ROM the machine in use starts from, which
   *        its list has chosen as it opens.
   * @param name The ROM's file name, without its folder; one of
   *        `next::kCardPathBytes` bytes or more, and an empty one, choose
   *        nothing.
   */
  void SetRomInUse(std::string_view name) {
    if (!m_RomInUse.Set(name)) {
      m_RomInUse.Clear();
    }
  }

  /**
   * @brief The rows of the list the chooser open chooses from.
   * @return Choose ROM...'s ROMs while it is open, New Blank Disk...'s sizes
   *         otherwise (`BlankNames()`).
   */
  [[nodiscard]] std::span<const std::string_view> ListNames() const;

  /**
   * @brief What stands beside each row of that list.
   * @return The machines each of Choose ROM...'s ROMs starts while it is open;
   *         none otherwise.
   */
  [[nodiscard]] std::span<const std::string_view> ListNotes() const;

  /**
   * @brief The row chosen in that list and how far it is scrolled.
   * @return Choose ROM...'s while it is open, New Blank Disk...'s otherwise
   *         (`Sizes()`).
   */
  [[nodiscard]] const next::RowChoice &ListChoice() const;

  /**
   * @brief The ROM chosen in Choose ROM...'s list, which stays after the
   *        chooser closed, so Choose's ROM can be asked for.
   * @return Its file name, from `next::kRomsFolder`; empty while none is
   *         chosen. Valid until Choose ROM... opens again.
   */
  [[nodiscard]] std::string_view ChosenRom() const;

private:
  /**
   * @brief A key while the menu has the focus.
   * @param usage The key's usage.
   * @return What it did.
   */
  Outcome MenuKey(unsigned usage);

  /**
   * @brief A key while a panel has the focus.
   * @param key The key, its modifiers and what it types.
   * @return What it did.
   */
  Outcome PanelKey(const KeyPress &key);

  /**
   * @brief A key while a pop-up list is up for the keyboard.
   * @param usage The key's usage.
   * @return What it did; every key other than those the list answers does
   *         nothing while it is up.
   */
  Outcome PopUpKey(unsigned usage);

  /**
   * @brief Brings a pop-up list up, its chosen row lit, or its first where
   *        none of its options is chosen (`kNoChoice`).
   * @param control The pop-up list.
   * @param held `true` for a press, which keeps it up while the button is
   *        held; `false` for the keyboard, which keeps it up until a key or a
   *        click takes it away.
   * @return `Moved`.
   */
  Outcome OpenPopUp(const Control &control, bool held);

  /**
   * @brief Takes the pop-up list away, choosing a row of it.
   * @param chosen The row chosen; none chooses nothing.
   * @return `Changed` where the row is another option than the one chosen,
   *         `Moved` otherwise.
   */
  Outcome ClosePopUp(std::optional<std::size_t> chosen);

  /**
   * @brief A key while a question has the focus.
   * @param usage The key's usage.
   * @return What it did.
   */
  Outcome QuestionKey(unsigned usage);

  /**
   * @brief A key on the control with the focus.
   * @param control The control.
   * @param key The key and what it types.
   * @return What it did.
   */
  Outcome ControlKey(const Control &control, const KeyPress &key);

  /**
   * @brief A click on a control of the open panel.
   * @param control The control.
   * @param option What the click picks, or `-1` for nothing.
   * @return What it did: `Moved` where only the focus came to it.
   */
  Outcome ControlClick(const Control &control, int option);

  /**
   * @brief A key while a chooser has the focus.
   * @param key The key and its modifiers.
   * @return What it did.
   */
  Outcome ChooserKey(const KeyPress &key);

  /**
   * @brief A click while a chooser is open.
   * @param target What it lands on.
   * @return What it did.
   */
  Outcome ChooserClick(const Target &target);

  /**
   * @brief Opens the chooser of a button: Insert Disk...'s browser on the
   *        folder last used, or New Blank Disk...'s list of sizes of the
   *        drive the Disks panel shows on its default size.
   * @param action The button's action, one with a chooser.
   * @return `Moved`; nothing for New Blank Disk... on a drive no blank disk
   *         is made for, such as an optical drive.
   */
  Outcome OpenChooser(Action action);

  /**
   * @brief Closes the chooser, the focus back where it was.
   * @param act `true` for Insert or Create, which for Insert remembers the
   *        folder.
   * @return `Act` with the chooser's action for Insert or Create, `Moved` for
   *         Cancel.
   */
  Outcome CloseChooser(bool act);

  /**
   * @brief Moves the focus along what the chooser chooses from and its
   *        buttons.
   * @param step `1` forward, `-1` back; it wraps, and leaves out the acting
   *        button while it can't be pressed (`CanAct()`).
   * @return `Moved`.
   */
  Outcome WalkChooser(int step);

  /**
   * @brief Moves the choice in what the chooser chooses from, for an arrow key.
   * @param usage The key's usage.
   * @return `Moved` where the choice or the view moved; nothing otherwise.
   */
  Outcome MoveChoice(unsigned usage);

  /**
   * @brief New Blank Disk...'s list as `RowChoice` takes it.
   * @return Its rows and how many show at once.
   */
  [[nodiscard]] next::RowList SizeList() const;

  /**
   * @brief Choose ROM...'s list as `RowChoice` takes it.
   * @return Its rows and how many show at once.
   */
  [[nodiscard]] next::RowList RomList() const;

  /**
   * @brief The list the chooser open chooses from, as `RowChoice` takes it.
   * @return `RomList()` while Choose ROM... is open, `SizeList()` otherwise.
   */
  [[nodiscard]] next::RowList ActiveList() const;

  /**
   * @brief The row chosen in that list, for changing it.
   * @return Choose ROM...'s while it is open, New Blank Disk...'s otherwise.
   */
  next::RowChoice &ActiveChoice();

  /** @brief Reads the card's ROMs that start the machine the Machine panel has
   *         chosen (`ChosenMachine()`) for Choose ROM...'s list, and chooses
   *         the one in use (`SetRomInUse()`) where the card holds it. */
  void OpenRoms();

  /**
   * @brief Answers the question asked, the focus back where it was, or on the
   *        entry an alert gives it back to.
   * @param acting `true` for the acting button, `false` for Cancel or Escape.
   * @return `Act` with the question's action, or `Moved` for Cancel and for
   *         an alert, which acts on nothing.
   */
  Outcome Answer(bool acting);

  /**
   * @brief Gives the focus in the key window to the control that changes a
   *        value.
   * @param setting The value; `Setting::None` leaves the focus where it is,
   *        as does a value no control of the key window that takes the focus
   *        changes.
   */
  void FocusOn(Setting setting);

  /**
   * @brief Opens the lit entry: its panel in front as the key window, its
   *        question, or Hide.
   * @return What it did; nothing while no entry is lit (`kNoEntry`).
   */
  Outcome OpenLit();

  /**
   * @brief Brings a panel to the front as the key window, opening it with the
   *        focus on its first control where it was not open.
   * @param panel The panel.
   * @return `Moved`; nothing where it was the key window already and had
   *         the focus.
   */
  Outcome Raise(PanelId panel);

  /**
   * @brief Closes a panel, by Escape or its close button.
   * @param panel The panel.
   * @return `Moved`; nothing where it was not open.
   */
  Outcome Close(PanelId panel);

  /** @brief Gives the focus back after the key window changed, a question
   *         was answered or a chooser closed: to the key window, whose entry
   *         the menu then lights, or to the menu while no panel is open, its
   *         lit entry as it was. */
  void FollowKey();

  /** @brief Lets go of what stands over a panel or the menu for one opening
   *         only: the question asked, the chooser open, the slider dragged and
   *         the pop-up list up. */
  void Forget();

  /**
   * @brief Presses an entry or a button: it asks its question, or acts.
   * @param action Its action.
   * @return `Moved` where it asks (`QuestionFor()`); `Act` with the action
   *         otherwise.
   */
  Outcome Press(Action action);

  /**
   * @brief Asks the question of an entry or a button.
   * @param action Its action, one with a question.
   * @return `Moved`.
   */
  Outcome Ask(Action action);

  /**
   * @brief Moves the focus along the open panel's controls.
   * @param step `1` forward, `-1` back; it wraps at either end.
   * @return `Moved`, or nothing on a panel with no control to focus.
   */
  Outcome Walk(int step);

  MenuValues *m_pValues;                 ///< The values, never null.
  Place m_Place = Place::Menu;           ///< What has the focus; the menu at the start.
  int m_nLit = kNoEntry;                 ///< The entry lit, from `0`; none, `kNoEntry`, at the start.
  PanelOrder m_Panels;                   ///< The panels open, the key window first; none at the start.
  /// Each panel's focused control, its index among `FocusableOf()`, by
  /// `PanelId`; `0`, the first, at the start and as a panel opens.
  std::array<std::size_t, kPanelCount> m_Focus{};
  std::optional<Action> m_Asking;        ///< The question asked; none at the start.
  bool m_bActingFocused = false;         ///< The question's acting button focused; Cancel at the start.
  next::CardBrowser m_Browser;           ///< The chooser's browser; reads nothing without a function, on the root alone at the start.
  const Control *m_pDragging = nullptr;  ///< The slider a press started a drag of; none at the start and once let go.
  std::optional<Action> m_Choosing;      ///< The chooser open; none at the start.
  ChooserFocus m_ChooserFocus = ChooserFocus::Choices;  ///< What has the focus in the chooser; what it chooses from at the start.
  const Control *m_pPopUp = nullptr;       ///< The pop-up list up; none at the start and once taken away.
  std::optional<std::size_t> m_PopUpLit;   ///< Its row lit; none at the start.
  bool m_bPopUpHeld = false;               ///< Whether a press holds it up rather than the keyboard; `false` at the start.
  next::RowChoice m_Sizes;                 ///< New Blank Disk...'s chosen size and first row shown; nothing chosen at the top at the start.
  next::BlankKind m_BlankKind = next::BlankKind::HardDisk;  ///< The kind of blank disk its list offers; the hard disks at the start.
  std::size_t m_nSizeRows = 1;             ///< The rows its list shows at once, from `1`; `1` until set.
  ReadRoms m_ReadRoms;                     ///< How the card's ROMs are read; null reads none.
  next::CardFolder m_Roms;                 ///< Choose ROM...'s ROMs, as last read; none at the start.
  next::RowChoice m_RomChoice;             ///< Choose ROM...'s chosen ROM and first row shown; nothing chosen at the top at the start.
  std::size_t m_nRomRows = 1;              ///< The rows its list shows at once, from `1`; `1` until set.
  next::ImagePath m_RomInUse;              ///< The file name of the ROM the machine in use starts from; empty, none, at the start.
};

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_INPUT_HPP_
