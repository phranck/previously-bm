/**
 * @file menu_layout.hpp
 * @brief Where every part of the Control Board stands in the mockup's 800 by 600
 *        picture. A larger picture keeps the menu and its panels there and
 *        moves the attention panels (`AttentionOffset()` in `menu_area.hpp`).
 *
 * The places are the approved mockup's as WebKit lays it out with the kit
 * (`docs/f12-mockup/layout.json`, measured by
 * `tools/f12-mockup/measure.mjs`), generated into
 * `build/generated/prvsly_f12_layout.hpp` by `scripts/build/f12_layout.py`,
 * so nothing here is a place copied by hand. Each part is a group, a control
 * or a text of a panel, with its box to the fraction WebKit gives, and the
 * value or action it is bound to (`menu_structure.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_LAYOUT_HPP_
#define PRVSLY_INTERFACE_F12_MENU_LAYOUT_HPP_

#include "emulator/previous/machine/front_calls.h"
#include "interface/f12/menu_structure.hpp"
#include "interface/nextstep/canvas.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::f12 {

/// The menu's picture's width: `800` pixels, which F12 shows in place of
/// the NeXT's (P005).
constexpr int kPictureWidth = 800;
/// Its height: `600` rows.
constexpr int kPictureHeight = 600;
/// The lines of the Info panel's portrait's caption, from the top: the
/// product, its release and the Control Board's release, `3`.
constexpr std::size_t kPortraitLines = 3;

/** @brief A box in the menu's picture, to the fraction of a pixel WebKit lays it out at. */
struct Box {
  float left = 0.0F;    ///< Its left edge, in pixels from the picture's left; `0` by default.
  float top = 0.0F;     ///< Its top edge, in rows from the picture's top; `0` by default.
  float width = 0.0F;   ///< Its width; `0` by default, nothing.
  float height = 0.0F;  ///< Its height; `0` by default, nothing.
};

/** @brief What a part of a panel is, and so how it is drawn. */
enum class PartKind : std::uint8_t {
  Label,     ///< A name before a reading or an entry: bold, at the left. The default.
  Group,     ///< A titled group: its groove, and its legend's box in `Part::inner`.
  Radio,     ///< A radio button and its words, the option `Part::option` of `Part::setting`.
  Switch,    ///< A switch and its words.
  Slider,    ///< A slider: its unit, ticks and trough.
  Figure,    ///< The words beside a slider saying what it is set to, at the left of the box.
  /// A thing on a shelf, the option `Part::option` of `Part::setting`: its
  /// box the whole thing, its slot and its name's mark in `Part::boxes`, and
  /// the words under its name in `Part::caption`.
  Thing,
  List,      ///< A scroller round a selection list: the list in `Part::inner`, its rows in `Part::boxes`.
  Reading,   ///< A reading: text on the window's gray, cut with an ellipsis.
  RowLabel,  ///< A name in a column of names before their readings or entries (`nx-row`): bold, at the right of its box.
  Entry,     ///< A text field.
  Button,    ///< A push button, doing `Part::action`.
  /// A note in the small type, wrapped: the one under a panel's groups, or
  /// one under a switch (`Part::setting`), which says `Part::text` while the
  /// switch is on and `Part::off_text` while it is off.
  Note,
  Portrait,  ///< The Info panel's well: the board's drawing's box in `Part::inner`, its caption's `kPortraitLines` lines in `Part::boxes`.
  Icon,      ///< An attention panel's icon, its picture's name in `Part::text`; the Workspace's where that is empty.
  Name,      ///< An attention panel's name beside its icon.
  Line,      ///< One paragraph of what an attention panel says.
  Pane,      ///< An attention panel's lower part, the groove along its top.
  Subtitle,  ///< The line under an attention panel's name, in the kit's text.
  Browser,   ///< A browser (`browser.css`): its box is the whole, its columns, titles and rows the kit's tokens.
  /// A row of lamps lighting from the left for a share of `Part::setting`, as
  /// the kit's `nx-leds` draws it: its box the sunken field, its lamps in
  /// `Part::boxes` from the left, and the figure beside it in `Part::caption`,
  /// `Part::text` its sample.
  Leds,
  /// A chart of lamps for the history of `Part::setting`, as the kit's
  /// `nx-chart` draws it: its box the sunken field, and its lamps in
  /// `Part::boxes`, column by column from the left and each column's from the
  /// bottom.
  Chart,
  /// A pop-up list's button, as the kit's `nx-popup` draws it: the choice of
  /// `Part::setting` at the left, NeXT's pop-up mark at the right, and the
  /// list over it while it is up.
  PopUp,
  /// A map of the world in a sunken bezel, its box the bezel and the picture
  /// in `Part::inner`, the band of `Part::setting`'s zone lit; a click on it
  /// chooses the zone of the city nearest to it.
  Map,
  /// An attention panel's progress bar, as the mockup's `bar()` draws it: its
  /// box the sunken well, white, filled in `Part::fill` from the left for the
  /// share done.
  Bar,
};

/** @brief One part of a panel, as the mockup has it. */
struct Part {
  PartKind kind = PartKind::Label;  ///< What it is; a label by default.
  Box box{};                        ///< Where it stands; nothing by default.
  /// The words the mockup gives it: a label's, a button's, a note's, an
  /// entry's placeholder, a slider's unit beside its trough, and a reading's
  /// sample, which a value given at run time replaces; for a note bound to a
  /// switch (`setting`), what it says while the switch is on. Empty by
  /// default.
  std::string_view text{};
  /// What a note bound to a switch says while the switch is off, as the
  /// mockup's `data-off` has it; empty by default and for every other part.
  std::string_view off_text{};
  Setting setting = Setting::None;  ///< The value it shows or changes; none by default.
  /// The option of `setting` a radio button or a thing stands for, from
  /// `0`; `-1`, the default, for every other part.
  int option = -1;
  Action action = Action::None;     ///< What a button does; nothing by default.
  /// A second box: a group's legend, a list's rows' view, the portrait's
  /// icon, the map's picture; nothing by default.
  Box inner{};
  /// The words under a thing's name, the figure beside a row of lamps;
  /// nothing by default and for every other part.
  Box caption{};
  /// The rows of `List`, the slot and the name's mark of `Thing` in that
  /// order, the lamps of `Leds` and `Chart`, the caption's lines of
  /// `Portrait`; none by default.
  std::span<const Box> boxes{};
  /// The words of `Slider`'s steps, each step's figure from the lowest, and
  /// of `List`'s rows, each row's first words from the top, as the mockup
  /// shows them; none by default and for every other part.
  std::span<const std::string_view> words{};
  /// `Slider`'s tick marks, one a step from the lowest, the figure under a
  /// step's mark or empty for a step without one; none by default and for
  /// every other part.
  std::span<const std::string_view> ticks{};
  /// `Bar`'s fill as `0xRRGGBB`, the mockup's; `0` by default and for every
  /// other part.
  std::uint32_t fill = 0;
};

/** @brief A panel, or an attention panel, as the mockup lays it out. */
struct PanelLayout {
  Box frame{};                      ///< Its frame, title bar included; nothing by default.
  std::string_view title{};         ///< Its title; empty by default and for an attention panel.
  std::span<const Part> parts{};    ///< Its parts, in the mockup's order; none by default.
};

/**
 * @brief A box put on whole pixels, as a browser draws a box laid out at a
 *        fraction: each edge rounded to the nearest pixel. The picture draws
 *        a part in it, and a click finds the slider's step in it.
 * @param box The box.
 * @return Its pixels.
 */
nextstep::Rect Snapped(const Box &box);

/**
 * @brief Whether a pixel of the picture lies in a box.
 * @param box The box, to a fraction.
 * @param pixel The pixel.
 * @return `true` if the pixel's middle is inside the box, its left and top
 *         edges included and its right and bottom ones not.
 */
bool Contains(const Box &box, nextstep::Point pixel);

/**
 * @brief Whether a pixel of the picture lies in a rectangle of whole pixels,
 *        as a button or a scroller's content is drawn in.
 * @param rect The rectangle.
 * @param pixel The pixel.
 * @return `true` if it is one of the rectangle's pixels.
 */
bool Contains(const nextstep::Rect &rect, nextstep::Point pixel);

/**
 * @brief Where the menu stands.
 * @return Its frame, the title bar and every entry inside it.
 */
Box MenuFrame();

/**
 * @brief Where each entry of the menu stands, every entry shown.
 * @return Their rows, in `Entries()`'s order. Where an entry is left out,
 *         the entries shown take these rows from the top
 *         (`ShownEntriesOf()` in `menu_input.hpp`).
 */
std::span<const Box> MenuEntryBoxes();

/**
 * @brief What each entry of the menu says in the mockup.
 * @return Their words, in `MenuEntryBoxes()`'s order, the ellipsis of an
 *         entry that opens a panel included.
 */
std::span<const std::string_view> MenuEntryWords();

/** @brief Which of a panel's layouts is meant; each field counts for one
 *         panel only, and the defaults name the Disks panel for a SCSI target
 *         and the Machine panel for a cube without a NeXTdimension on a board
 *         that does not boost. */
struct LayoutVariant {
  /// For the Disks panel, `true` for an optical or floppy drive, whose Drive
  /// Connected stands in place of the kinds; `false`, the default, for a
  /// SCSI target.
  bool other_drive = false;
  /// For the Machine panel, `true` while a cube holds a NeXTdimension, which
  /// shows the board's group; `false`, the default, otherwise.
  bool dimension = false;
  /// For the Machine panel, `false` for a NeXTstation, which has no
  /// NeXTdimension switch and so no group for it either; `true`, the
  /// default, for a cube.
  bool cube = true;
  /// For the Machine panel, `true` on a board that boosts, whose Running
  /// group shows the ARM switch (`Shown::ArmBoost`); `false`, the default,
  /// otherwise.
  bool boost = false;
};

/**
 * @brief How a panel is laid out.
 * @param id The panel, any.
 * @param variant Which of its layouts; the default one by default.
 * @return Its layout.
 */
const PanelLayout &LayoutOf(PanelId id, LayoutVariant variant = {});

/**
 * @brief How the question an entry or a button asks before it acts is laid
 *        out, with the mockup's words in its name, lines and buttons.
 * @param action The entry's or the button's action, any.
 * @return Its layout, icon, name, one or two paragraphs and two buttons, for
 *         `RestartNext`, `RestartPreviously`, `PowerOff`, `Eject` and
 *         `SetAdminPassword`; for any other action, which acts without
 *         asking, a layout of no parts, which draws nothing and has no
 *         buttons.
 */
const PanelLayout &QuestionLayout(Action action);

/**
 * @brief How the panel an entry or a button offers something to choose in is
 *        laid out, with the mockup's words in its name, subtitle and buttons.
 * @param action The button's action, any.
 * @return Its layout, icon, name, subtitle, browser and two buttons, for
 *         `InsertDisk`; icon, name, subtitle, list of sizes and two buttons
 *         for `NewBlankDisk`; icon, name, subtitle, list of ROMs and two
 *         buttons for `ChooseRom`; for any other action a layout of no parts.
 */
const PanelLayout &ChooserLayout(Action action);

/**
 * @brief The part of a chooser a choice is made in.
 * @param layout The chooser's layout (`ChooserLayout()`).
 * @return Its browser or its list; none for a layout with neither.
 */
const Part *ChoicesPartOf(const PanelLayout &layout);

/**
 * @brief Whether a chooser offers a list of sizes to choose from rather than
 *        the card's folders.
 * @param action The button's action, any.
 * @return `true` if its layout (`ChooserLayout()`) has a list, as New Blank
 *         Disk...'s and Choose ROM...'s have; `false` for Insert Disk...,
 *         which has a browser, and for an action with no chooser.
 */
bool ChoosesFromList(Action action);

/**
 * @brief The words of the panel an entry or a button offers something to
 *        choose in.
 * @param action The button's action, any.
 * @return Its words as its layout has them (`ChooserLayout()`): the name, the
 *         safe button and the acting button, whose Return-key symbol shows
 *         because Return presses it while it can be pressed; none for an
 *         action that offers nothing to choose in (`Question`'s defaults).
 */
Question ChooserFor(Action action);

/**
 * @brief An attention panel's words as its layout has them.
 * @param layout The layout.
 * @return Its name, its two paragraphs, and its buttons' words, the safe
 *         one first and the acting one last; for no action, Return pressing
 *         nothing (`Question`'s defaults).
 */
Question WordsOf(const PanelLayout &layout);

/**
 * @brief The question an entry or a button asks before it acts.
 * @param action The entry's or the button's action, any.
 * @return Its words as its layout has them (`QuestionLayout()`), Return
 *         pressing nothing; none for an action that asks none.
 */
std::optional<Question> QuestionFor(Action action);

/**
 * @brief How a message why the NeXT stopped is laid out, with the mockup's
 *        words in its name, lines and buttons.
 * @param stop Why: `PRVSLY_STOP_SWITCHED_OFF` gives Switched Off,
 *        `PRVSLY_STOP_HALTED` CPU Halted, and `PRVSLY_STOP_PREVIOUS` and any
 *        other value Previous Stopped, whose first line is the mockup's
 *        sample of a reason.
 * @return Its layout: icon, name, two paragraphs and two buttons.
 */
const PanelLayout &MessageLayout(prvsly_stop stop);

/**
 * @brief How the message before the NeXT starts from a disk no drive holds is
 *        laid out, with the mockup's words in its name, lines and buttons.
 * @param disk The disk: `PRVSLY_START_DISK_SCSI` gives the message that names
 *        SCSI Disk and the SCSI drives, `PRVSLY_START_DISK_OPTICAL` Optical
 *        Disk and the optical drives, and `PRVSLY_START_DISK_FLOPPY` and any
 *        other value Floppy Disk and the floppy drive.
 * @return Its layout: icon, name, two paragraphs and two buttons, Start NeXT
 *         and Previously Menu....
 */
const PanelLayout &NoStartDiskLayout(prvsly_start_disk disk);

/** @brief Which message a card's first start shows (`docs/f12-mockup/desk.html`'s `fs-` messages). */
enum class FirstStartMessage : std::uint8_t {
  Waiting,    ///< The network has no address yet; the default.
  Fetching,   ///< The system's archive arrives, with the bar.
  Unpacking,  ///< Its disk is unpacked onto the card, with the bar.
  NoNetwork,  ///< No Ethernet cable is plugged in, and the card holds no Wi-Fi settings.
  NoWifi,     ///< The Pi has not joined the card's Wi-Fi network within `kFirstStartWifiSeconds`.
  Failed,     ///< The fetch failed.
};

/**
 * @brief How a message of a card's first start is laid out, with the
 *        mockup's words, its system's name and figures its samples.
 * @param message The message.
 * @return Its layout: icon, name, two paragraphs, the bar between them for
 *         `Fetching` and `Unpacking`, and two buttons.
 */
const PanelLayout &FirstStartLayout(FirstStartMessage message);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_LAYOUT_HPP_
