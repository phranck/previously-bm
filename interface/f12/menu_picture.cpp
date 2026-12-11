/**
 * @file menu_picture.cpp
 * @brief The Cockpit drawn into its picture: see `menu_picture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_picture.hpp"

#include "core/memory/span_at.hpp"
#include "core/network/time_zone.hpp"
#include "core/next/next_choices.hpp"
#include "core/text/text_line.hpp"
#include "core/text/utf8.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/panel_place.hpp"
#include "interface/f12/zone_map.hpp"
#include "interface/nextstep/browser.hpp"
#include "interface/nextstep/button.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/field.hpp"
#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/group.hpp"
#include "interface/nextstep/leds.hpp"
#include "interface/nextstep/list.hpp"
#include "interface/nextstep/menu.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/popup.hpp"
#include "interface/nextstep/scrolled_list.hpp"
#include "interface/nextstep/scroller.hpp"
#include "interface/nextstep/slider.hpp"
#include "interface/nextstep/text.hpp"
#include "interface/nextstep/thing.hpp"
#include "interface/nextstep/two_state.hpp"
#include "interface/nextstep/window.hpp"

#include "prvsly_kit_meters.hpp"
#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>

namespace prvsly::f12 {

namespace {

using nextstep::Canvas;
using nextstep::Color565;
using nextstep::Point;
using nextstep::Rect;
using nextstep::TextStyle;

/// Previously's name: the menu's title, and the portrait's caption while the
/// running machine names no product.
constexpr std::string_view kProductName = "Previously";
/// What a password entry shows for each character: `"•"`, U+2022, in UTF-8,
/// as WebKit draws `type="password"`.
constexpr std::string_view kPasswordDot = "\xE2\x80\xA2";
/// The most bytes of dots a password's characters take: a `kPasswordDot`
/// for each of the `kTextMax` characters it may have.
constexpr std::size_t kDotsMax = kTextMax * kPasswordDot.size();
/// The kit's picture of a cube, which the Machine panel's shelf and Choose
/// ROM...'s panel show for the NeXT Computer and the NeXTcubes: `"nextcube"`,
/// as `--nextcube` names it.
constexpr std::string_view kCubePicture = "nextcube";
/// The kit's picture of a NeXTstation, which they show for the NeXTstations:
/// `"nextstation"`, as the approved mockup shows it.
constexpr std::string_view kStationPicture = "nextstation";
/// Between a board's processor and its clock under its name on the shelf:
/// `", "`, as the mockup's `68040, 33 MHz`.
constexpr std::string_view kClockAfter = ", ";
/// After the clock: `" MHz"`.
constexpr std::string_view kMegahertz = " MHz";
/// The slot's place among a thing's boxes (`Part::boxes`): `0`.
constexpr std::size_t kSlotBox = 0;
/// The name's mark's place: `1`, after the slot.
constexpr std::size_t kNameBox = 1;
/// What Insert Disk...'s subtitle says before the drive: `"into "`, as the
/// mockup's `into SCSI Disk 0`.
constexpr std::string_view kIntoDrive = "into ";
/// What Choose ROM...'s subtitle says before the machine: `"for the "`, as
/// the mockup's `for the NeXTstation Turbo Color`.
constexpr std::string_view kForMachine = "for the ";

/** @brief Where words stand across their box. */
enum class Align : std::uint8_t {
  Left,    ///< At the box's left; the default.
  Right,   ///< At its right.
  Center,  ///< In its middle.
};

/** @brief Words, how they are set, and where across their box. */
struct Words {
  std::string_view text{};  ///< The words, UTF-8; empty by default.
  TextStyle style{};        ///< How they are set; the kit's text by default.
  Align align = Align::Left;  ///< Where across the box; the left by default.
};

/**
 * @brief A box's top left pixel.
 * @param box The box.
 * @return It, rounded.
 */
Point TopLeft(const Box &box) {
  return {.column = static_cast<int>(std::lround(box.left)), .row = static_cast<int>(std::lround(box.top))};
}

/**
 * @brief Draws words on a line of the kit's height at the top of a box.
 * @param canvas Where.
 * @param box The box.
 * @param words The words and how they stand.
 */
void DrawWords(Canvas &canvas, const Box &box, const Words &words) {
  const float width = nextstep::TextWidth(words.text, words.style);
  float column = box.left;
  if (words.align == Align::Right) {
    column = box.left + box.width - width;
  } else if (words.align == Align::Center) {
    column = box.left + ((box.width - width) / static_cast<float>(nextstep::kSides));
  }
  nextstep::DrawText(canvas,
                     {.column = column, .row = nextstep::BaselineRow({.top = box.top, .height = kit::kLine}, words.style)},
                     words.text, words.style);
}

/**
 * @brief Draws a reading: its words on the window's gray, cut with an
 *        ellipsis where they don't fit, as `nx-field` is.
 * @param canvas Where.
 * @param box The reading's box.
 * @param text Its words.
 */
void DrawReading(Canvas &canvas, const Box &box, std::string_view text) {
  const TextStyle style{};
  const std::size_t bytes = nextstep::FittingBytes(text, style, box.width);
  const int baseline = nextstep::BaselineRow({.top = box.top, .height = kit::kLine}, style);
  const float drawn = nextstep::DrawText(canvas, {.column = box.left, .row = baseline}, text.substr(0, bytes), style);
  if (bytes < text.size()) {
    nextstep::DrawText(canvas, {.column = box.left + drawn, .row = baseline}, nextstep::kEllipsis, style);
  }
}

/**
 * @brief Draws a note, its words wrapped at its box's width a line of the
 *        kit's height at a time, as a browser wraps a paragraph.
 * @param canvas Where.
 * @param box The note's box.
 * @param text Its words, separated by single spaces.
 */
void DrawNote(Canvas &canvas, const Box &box, std::string_view text) {
  const TextStyle style{.size = kit::kNoteSize};
  float top = box.top;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::string_view line = nextstep::NextLine(rest, style, box.width);
    DrawWords(canvas, {.left = box.left, .top = top, .width = box.width, .height = kit::kLine}, {.text = line, .style = style});
    top += static_cast<float>(kit::kLine);
  }
}

/** @brief What drawing a panel's parts needs to know. */
struct Scene {
  PanelId panel = PanelId::Info;       ///< The panel open; Info by default.
  const MenuInput *input = nullptr;    ///< Where the focus is; never null once set.
  const MenuValues *values = nullptr;  ///< What the controls show; never null once set.
  const MenuTexts *texts = nullptr;    ///< What the readings show; never null once set.
};

/**
 * @brief Whether a part's control is drawn disabled.
 * @param scene The values.
 * @param control The control the part draws; none for a part drawing none.
 * @return `true` where the control can't be used now (`IsEnabled()`);
 *         `false` for no control.
 */
bool IsDrawnDisabled(const Scene &scene, const Control *control) {
  return control != nullptr && !IsEnabled(*control, *scene.values);
}

/**
 * @brief Whether the keyboard is at a part.
 * @param scene The panel and the focus.
 * @param part The part.
 * @return `true` if the panel is the key window and its focused control
 *         shows the part's value, or does the part's action; `false` in a
 *         panel behind it.
 */
bool HasFocus(const Scene &scene, const Part &part) {
  const Control *focused = scene.input->Focused();
  if (focused == nullptr || scene.input->KeyPanel() != scene.panel) {
    return false;
  }
  if (part.kind == PartKind::Button || focused->kind == Kind::Button) {
    // Choose ROM... changes the ROM the Machine panel's reading shows, and
    // the ring is the button's alone.
    return part.kind == PartKind::Button && focused->kind == Kind::Button && focused->action == part.action;
  }
  return part.setting != Setting::None && focused->setting == part.setting;
}

/**
 * @brief A reading's words.
 * @param scene The panel and the values.
 * @param part The reading.
 * @return The disk in the chosen drive, in the Machine panel the ROM chosen
 *         for its machine (`MenuTexts::chosen_rom`), or the text the running
 *         machine gives; the mockup's sample where it gives none.
 */
std::string_view ReadingOf(const Scene &scene, const Part &part) {
  const MenuValues &values = *scene.values;
  if (part.setting == Setting::DriveDisk) {
    const auto drive = static_cast<std::size_t>(values.Choice(Setting::Drive));
    const std::span<const std::string_view> disks = scene.texts->drive_disks;
    return drive < disks.size() && !At(disks, drive).empty() ? At(disks, drive) : kNoDisk;
  }
  if (part.setting == Setting::Rom && scene.panel == PanelId::Machine && !scene.texts->chosen_rom.empty()) {
    return scene.texts->chosen_rom;
  }
  const std::string_view given = At(std::span{scene.texts->readings}, static_cast<std::size_t>(part.setting));
  return given.empty() ? part.text : given;
}

/**
 * @brief A note's words.
 * @param scene The values and the texts.
 * @param part The note.
 * @return For a note bound to a value, the words the running machine gives
 *         for it (`MenuTexts::notes`), as how the admin password's request
 *         stands; where it gives none, a switch's words for off while the
 *         switch is off; the mockup's words otherwise, for the panel's note
 *         and for a bound note without words for off, as the admin
 *         password's rule.
 */
std::string_view NoteOf(const Scene &scene, const Part &part) {
  if (part.setting == Setting::None) {
    return part.text;
  }
  const std::string_view given = At(std::span{scene.texts->notes}, static_cast<std::size_t>(part.setting));
  if (!given.empty()) {
    return given;
  }
  return part.off_text.empty() || scene.values->On(part.setting) ? part.text : part.off_text;
}

/**
 * @brief Draws a group: its groove and its legend, the chosen drive's name
 *        for the Disks panel's drive group.
 * @param canvas Where.
 * @param scene The panel and the values.
 * @param part The group.
 */
void DrawGroupPart(Canvas &canvas, const Scene &scene, const Part &part) {
  std::string_view legend = part.text;
  if (part.setting == Setting::Drive) {
    const Control *drives = ControlOf(scene.panel, Setting::Drive);
    if (drives != nullptr && !drives->options.empty()) {
      legend = At(drives->options, static_cast<std::size_t>(std::min(scene.values->Choice(Setting::Drive),
                                                                    static_cast<int>(drives->options.size()) - 1)));
    }
  }
  nextstep::DrawGroup(canvas, Snapped(part.box), legend);
}

/**
 * @brief Draws a switch or a radio button, disabled where it can't be used
 *        now or its option isn't offered now, as a model the board doesn't
 *        come in, and the ring round it while the keyboard is at it: round a
 *        radio group's chosen button.
 * @param canvas Where.
 * @param scene The panel, the values and the focus.
 * @param part The switch or the radio button.
 */
void DrawTwoStatePart(Canvas &canvas, const Scene &scene, const Part &part) {
  const bool radio = part.kind == PartKind::Radio;
  const bool on = radio ? scene.values->Choice(part.setting) == part.option : scene.values->On(part.setting);
  const Control *control = ControlOf(scene.panel, part.setting);
  const bool not_offered =
      radio && control != nullptr && part.option >= 0 && static_cast<std::size_t>(part.option) >= Offered(*control, *scene.values);
  const nextstep::TwoState button{.label = part.text,
                                  .kind = radio ? nextstep::TwoStateKind::Radio : nextstep::TwoStateKind::Switch,
                                  .on = on,
                                  .disabled = IsDrawnDisabled(scene, control) || not_offered};
  const Point top_left = TopLeft(part.box);
  nextstep::DrawTwoState(canvas, top_left, button);
  if (HasFocus(scene, part) && (!radio || on)) {
    nextstep::DrawFocusRing(canvas, {.left = top_left.column,
                                     .top = top_left.row,
                                     .width = nextstep::TwoStateWidth(button),
                                     .height = kit::kLine});
  }
}

/**
 * @brief Draws a slider as its value stands, or the words beside it saying
 *        what it is set to, at the left of their column.
 * @param canvas Where.
 * @param scene The panel, the values and the focus.
 * @param part The slider or its figure.
 */
void DrawSliderPart(Canvas &canvas, const Scene &scene, const Part &part) {
  const Control *control = ControlOf(scene.panel, part.setting);
  if (control == nullptr || control->options.empty()) {
    return;
  }
  // A slider offers the first of its steps where fewer than all are
  // offered, as the memory a machine takes, and shows only their ticks.
  const std::size_t offered = std::max<std::size_t>(Offered(*control, *scene.values), 1);
  const int choice = scene.values->Choice(part.setting);
  // No step chosen (`kNoChoice`) stands the knob at the start and leaves the
  // figure out, so the slider names no step the value is not.
  const bool chosen = choice != kNoChoice;
  const auto at = chosen ? std::min(static_cast<std::size_t>(choice), offered - 1) : std::size_t{0};
  const bool disabled = IsDrawnDisabled(scene, control);
  if (part.kind == PartKind::Figure) {
    // At the left of its column, right after the slider, as `.slid .figure`;
    // gray while the slider can't be used, as a disabled switch's words.
    if (chosen) {
      DrawWords(canvas, part.box, {.text = At(control->options, at), .style = {.color = disabled ? kit::kDark : kit::kBlack}});
    }
    return;
  }
  nextstep::DrawSlider(canvas, Snapped(part.box),
                       {.ticks = control->ticks.first(std::min(offered, control->ticks.size())),
                        .at = at,
                        .unit = control->unit,
                        .focused = HasFocus(scene, part),
                        .disabled = disabled});
}

/**
 * @brief Draws what stands beside each row of a list at the row's right, in
 *        the small type, on the line the row's name stands on: the disk in
 *        each drive, the machines each ROM starts, each network's note.
 * @param canvas Where.
 * @param view The list's rows' view, as `DrawScrolledList()` gives it.
 * @param scrolled How far the list is scrolled, in pixels.
 * @param notes Each row's words, by row; an empty one gives @p none.
 * @param none What a row without words says: `kNoDisk` for a drive, empty
 *        for nothing.
 * @param color The words' color, `0xRRGGBB`: `kit::kDark` for the disks and
 *        the ROMs' machines, as `.option .in` sets them, `kit::kBlack` for
 *        the networks' notes, as `.networks .option .strength` sets them.
 */
void DrawRowNotes(Canvas &canvas, const Rect &view, int scrolled, std::span<const std::string_view> notes, std::string_view none,
                  std::uint32_t color) {
  Canvas inside = canvas.Clipped(view);
  const TextStyle style{.size = kit::kStatusSize, .color = color};
  for (std::size_t at = 0; at < notes.size(); at++) {
    const std::string_view note = At(notes, at).empty() ? none : At(notes, at);
    if (note.empty()) {
      continue;
    }
    const Rect row = nextstep::ListRow(view, at, scrolled);
    const nextstep::TextLine line = nextstep::ListRowLine(row);
    DrawWords(inside,
              {.left = static_cast<float>(row.left),
               .top = line.top,
               .width = static_cast<float>(row.width - kit::kListInset),
               .height = static_cast<float>(line.height)},
              {.text = note, .style = style, .align = Align::Right});
  }
}

/**
 * @brief Draws a scroller and the selection list in it: the drives, each
 *        with the disk in it at the row's right, or the Wi-Fi networks, each
 *        with its note there.
 * @param canvas Where.
 * @param scene The panel, the values, the texts and the focus.
 * @param part The list.
 */
void DrawListPart(Canvas &canvas, const Scene &scene, const Part &part) {
  const Control *control = ControlOf(scene.panel, part.setting);
  const std::span<const std::string_view> rows =
      control != nullptr && !control->options.empty() ? control->options : scene.texts->networks;
  const auto chosen = static_cast<std::size_t>(scene.values->Choice(part.setting));
  const Rect view = nextstep::DrawScrolledList(canvas, Snapped(part.box),
                                               {.rows = rows,
                                                .chosen = rows.empty() ? std::nullopt : std::optional<std::size_t>{chosen},
                                                .focused = HasFocus(scene, part)});
  // The disk in each drive, `"empty"` for none; each network's note.
  if (part.setting == Setting::Drive) {
    const std::span<const std::string_view> disks = scene.texts->drive_disks;
    DrawRowNotes(canvas, view, 0, disks.first(std::min(rows.size(), disks.size())), kNoDisk, kit::kDark);
  } else if (part.setting == Setting::WifiNetwork) {
    const std::span<const std::string_view> notes = scene.texts->network_notes;
    DrawRowNotes(canvas, view, 0, notes.first(std::min(rows.size(), notes.size())), {}, kit::kBlack);
  }
}

/**
 * @brief Whether an entry holds a password, which it shows as dots, as WebKit
 *        draws `type="password"`.
 * @param setting The entry's value.
 * @return `true` for the Wi-Fi password and both admin password entries;
 *         `false` for every other value.
 */
constexpr bool IsPassword(Setting setting) {
  return setting == Setting::WifiPassword || setting == Setting::AdminPassword || setting == Setting::AdminPasswordAgain;
}

/**
 * @brief Draws a text entry, its words in dots for a password, and its
 *        insertion point at the end while the keyboard is at it.
 * @param canvas Where.
 * @param scene The panel, the values and the focus.
 * @param part The entry.
 */
void DrawEntryPart(Canvas &canvas, const Scene &scene, const Part &part) {
  std::string_view text = scene.values->Text(part.setting);
  std::array<char, kDotsMax> dots{};
  if (IsPassword(part.setting)) {
    // One dot for each character, as many as the dots' room holds.
    const std::size_t shown = std::min(CountCodePoints(text), dots.size() / kPasswordDot.size());
    std::size_t length = 0;
    for (std::size_t dot = 0; dot < shown; ++dot) {
      std::ranges::copy(kPasswordDot, std::span{dots}.subspan(length).begin());
      length += kPasswordDot.size();
    }
    text = {dots.data(), length};
  }
  const bool focused = HasFocus(scene, part);
  nextstep::DrawField(canvas, Snapped(part.box),
                      {.text = text,
                       .placeholder = part.text,
                       .caret = focused ? std::optional<std::size_t>{text.size()} : std::nullopt,
                       .focused = focused});
}

/**
 * @brief Draws a row of lamps: its sunken field, as many lamps lit from the
 *        left as the share its value gives, and the figure the value reads
 *        at the right of its box, as `nx-leds` does.
 * @param canvas Where.
 * @param scene The texts.
 * @param part The row.
 */
void DrawLedsPart(Canvas &canvas, const Scene &scene, const Part &part) {
  nextstep::DrawLampField(canvas, Snapped(part.box));
  const std::optional<double> share = At(std::span{scene.texts->shares}, static_cast<std::size_t>(part.setting));
  const int count = static_cast<int>(part.boxes.size());
  for (int place = 0; place < count; ++place) {
    nextstep::DrawLamp(canvas, Snapped(At(part.boxes, static_cast<std::size_t>(place))), nextstep::RowLamp(place, count, share.value_or(0.0)));
  }
  DrawWords(canvas, part.caption, {.text = ReadingOf(scene, part), .align = Align::Right});
}

/**
 * @brief Draws the load's chart: its sunken field, and a column of lamps for
 *        each of the latest samples, the newest at the right, lit as high as
 *        the sample is of the top, which is the cores' count or the highest
 *        sample above it, as the admin's Activity window draws it.
 * @param canvas Where.
 * @param scene The texts: the samples and the cores.
 * @param part The chart, its lamps `kit::kChartLamps` a column.
 */
void DrawChartPart(Canvas &canvas, const Scene &scene, const Part &part) {
  nextstep::DrawLampField(canvas, Snapped(part.box));
  const std::size_t lamps = static_cast<std::size_t>(kit::kChartLamps);
  const std::size_t columns = part.boxes.size() / lamps;
  const std::span<const std::optional<double>> history = scene.texts->load_history;
  const std::span<const std::optional<double>> shown = history.last(std::min(columns, history.size()));
  const double cores = static_cast<double>(scene.texts->load_cores);
  const nextstep::ChartScale scale{.top = cores > 0.0 ? nextstep::ChartTop(shown, cores) : 0.0,
                                   .warm = cores * kit::kLoadWarmShare,
                                   .hot = cores};
  // The samples stand at the right, so the columns left of the oldest are empty.
  const std::size_t empty = columns - shown.size();
  for (std::size_t column = 0; column < columns; ++column) {
    const std::optional<double> value = column < empty ? std::nullopt : At(shown, column - empty);
    for (std::size_t place = 0; place < lamps; ++place) {
      nextstep::DrawLamp(canvas, Snapped(At(part.boxes, (column * lamps) + place)),
                         nextstep::ChartLamp(static_cast<int>(place), kit::kChartLamps, value, scale));
    }
  }
}

/**
 * @brief Draws the Info panel's portrait: its well, the drawing of the board
 *        Previously runs on, and the product's name as its caption.
 * @param canvas Where.
 * @param scene The values and the texts.
 * @param part The portrait.
 */
void DrawPortraitPart(Canvas &canvas, const Scene &scene, const Part &part) {
  const Rect well = Snapped(part.box);
  canvas.Fill(well, Color565(kit::kLight));
  nextstep::DrawEdge(canvas, well, nextstep::Edge::Sunken);
  nextstep::DrawArt(canvas, Snapped(part.inner), nextstep::BoardPicture(scene.texts->board));
  const std::string_view caption = At(std::span{scene.texts->readings}, static_cast<std::size_t>(Setting::Product));
  DrawWords(canvas, part.caption, {.text = caption.empty() ? kProductName : caption, .align = Align::Center});
}

/**
 * @brief Draws a push button, disabled where it can't be used now, and the
 *        ring round it while the keyboard is at it.
 * @param canvas Where.
 * @param scene The panel, the values and the focus.
 * @param part The button.
 */
void DrawButtonPart(Canvas &canvas, const Scene &scene, const Part &part) {
  const Point top_left = TopLeft(part.box);
  const bool disabled = IsDrawnDisabled(scene, ButtonOf(scene.panel, part.action));
  const nextstep::Button button{.label = part.text, .state = disabled ? nextstep::ButtonState::Disabled : nextstep::ButtonState::Plain};
  nextstep::DrawButton(canvas, top_left, button);
  if (HasFocus(scene, part)) {
    nextstep::DrawFocusRing(canvas, {.left = top_left.column,
                                     .top = top_left.row,
                                     .width = nextstep::ButtonWidth(button),
                                     .height = nextstep::ButtonHeight()});
  }
}

/// What a fixed time zone's words start with: `"UTC"`, as `"UTC+1"`.
constexpr std::string_view kUtcWords = "UTC";

/// The minutes below which a fixed zone's minutes take a leading zero:
/// `10`, so `"UTC+5:05"` has two digits after its colon.
constexpr int kTwoDigitMinutes = 10;

/**
 * @brief The words of a fixed time zone an older setting names, which the
 *        Network panel's pop-up list shows while none of its zones is chosen.
 * @param words Where they go, at the end of what it holds; an empty line.
 * @param minutes_east The offset, minutes east of UTC: `"UTC"` for `0`,
 *        `"UTC+1"` for `60`, `"UTC-5:30"` for `-330`.
 */
void FixedZoneWords(TextLine &words, int minutes_east) {
  words << kUtcWords;
  if (minutes_east == 0) {
    return;
  }
  const int away = minutes_east < 0 ? -minutes_east : minutes_east;
  const auto per_hour = static_cast<int>(kMinutesPerHour);
  words << (minutes_east < 0 ? '-' : '+') << away / per_hour;
  if (const int minutes = away % per_hour; minutes != 0) {
    words << ':';
    if (minutes < kTwoDigitMinutes) {
      words << '0';
    }
    words << minutes;
  }
}

/**
 * @brief Draws a pop-up list's button, labeled with the option chosen, or with
 *        the fixed time zone an older setting names where none is, and the
 *        ring round it while the keyboard is at it.
 * @param canvas Where.
 * @param scene The panel, the values and the focus.
 * @param part The button.
 */
void DrawPopUpPart(Canvas &canvas, const Scene &scene, const Part &part) {
  const Control *control = ControlOf(scene.panel, part.setting);
  if (control == nullptr || control->options.empty()) {
    return;
  }
  const int choice = scene.values->Choice(part.setting);
  TextLine fixed;
  std::string_view label{};
  if (choice == kNoChoice) {
    FixedZoneWords(fixed, scene.values->FixedZoneMinutes());
    label = fixed.View();
  } else {
    label = At(control->options, std::min(static_cast<std::size_t>(choice), control->options.size() - 1));
  }
  const Rect box = Snapped(part.box);
  nextstep::DrawPopUpButton(canvas, box, {.label = label, .disabled = Offered(*control, *scene.values) < 2});
  if (HasFocus(scene, part)) {
    nextstep::DrawFocusRing(canvas, box);
  }
}

/**
 * @brief Draws the Network panel's map: its sunken bezel and the map in it,
 *        the band of the zone chosen lit, or the band of the fixed zone an
 *        older setting names where none is.
 * @param canvas Where.
 * @param scene The values.
 * @param part The map.
 */
void DrawMapPart(Canvas &canvas, const Scene &scene, const Part &part) {
  nextstep::DrawEdge(canvas, Snapped(part.box), nextstep::Edge::Sunken);
  const int choice = scene.values->Choice(part.setting);
  const MapBand band = choice == kNoChoice ? OffsetBand(scene.values->FixedZoneMinutes()) : ZoneBand(static_cast<std::size_t>(choice));
  DrawZoneMap(canvas, TopLeft(part.inner), band);
}

/// The pictures the attention panels show: the Workspace's, which the
/// questions and the messages show, the hard disk's, which Insert Disk...
/// shows, and the machines', which Choose ROM... shows.
constexpr std::array<nextstep::NamedPicture, 4> kIconPictures{{{.name = "Workspace", .picture = &kit::kWorkspace},
                                                               {.name = "winchester", .picture = &kit::kWinchester},
                                                               {.name = kCubePicture, .picture = &kit::kNextcube},
                                                               {.name = kStationPicture, .picture = &kit::kNextstation}}};

/**
 * @brief An attention panel's icon's picture.
 * @param name The name the mockup gives it, any.
 * @return The picture named; the Workspace's for a name the menu has none of.
 */
const kit::Picture &IconPictureNamed(std::string_view name) {
  const kit::Picture *found = nextstep::PictureNamed(kIconPictures, name);
  return found != nullptr ? *found : kit::kWorkspace;
}

/**
 * @brief The name of a board's picture.
 * @param model The board.
 * @return `kStationPicture` for the NeXTstation, `kCubePicture` for the NeXT
 *         Computer and the NeXTcube.
 */
std::string_view PictureNameOf(next::Model model) { return model == next::Model::Station ? kStationPicture : kCubePicture; }

/**
 * @brief Draws a thing on the Machine panel's shelf: a board's picture and
 *        name, the white mark round them while it is the one chosen, and the
 *        processor and clock it has under its name.
 *
 * The shelf has no keyboard ring: the white mark shows the board chosen,
 * which the arrows move while the keyboard is at the shelf.
 *
 * The clock is the board's in the model it would take if it were chosen now
 * (`next::MachineFor()`), so a Turbo's 33 MHz shows under every board that
 * comes in a Turbo while one is chosen.
 *
 * @param canvas Where.
 * @param scene The panel, the values and the focus.
 * @param part The thing.
 */
void DrawThingPart(Canvas &canvas, const Scene &scene, const Part &part) {
  if (part.boxes.size() <= kNameBox || part.option < 0 || static_cast<std::size_t>(part.option) >= next::kModels.size()) {
    return;
  }
  const next::Model model = At(std::span{next::kModels}, static_cast<std::size_t>(part.option));
  const bool chosen = scene.values->Choice(part.setting) == part.option;
  nextstep::DrawThing(canvas, {.slot = Snapped(At(part.boxes, kSlotBox)), .name = Snapped(At(part.boxes, kNameBox))},
                      {.picture = &IconPictureNamed(PictureNameOf(model)), .name = part.text, .chosen = chosen});
  const next::Machine &taken = At(std::span{next::kMachines},
                                  next::MachineFor(model, static_cast<std::size_t>(scene.values->Choice(Setting::Variant))));
  TextLine processor;
  processor << next::ProcessorOf(model) << kClockAfter << next::MegahertzOf(taken) << kMegahertz;
  DrawWords(canvas, part.caption,
            {.text = processor.View(), .style = {.size = kit::kStatusSize, .color = kit::kDark}, .align = Align::Center});
}

/**
 * @brief Draws an attention panel's icon: its picture at its own size from
 *        the well's outer edge, and the raised edge over its outermost
 *        pixels, as the original draws a bezel over an image.
 * @param canvas Where.
 * @param part The icon, its picture named in its text.
 */
void DrawIconPart(Canvas &canvas, const Part &part) {
  const Rect well = Snapped(part.box);
  nextstep::DrawPicture(canvas, {.column = well.left, .row = well.top}, IconPictureNamed(part.text));
  nextstep::DrawEdge(canvas, well, nextstep::Edge::Raised);
}

/**
 * @brief Draws the groove along the top of an attention panel's pane: the
 *        name's dark line over it, and the pane's white one.
 * @param canvas Where.
 * @param part The pane.
 */
void DrawPanePart(Canvas &canvas, const Part &part) {
  const Rect pane = Snapped(part.box);
  canvas.Fill({.left = pane.left, .top = pane.top - 1, .width = pane.width, .height = 1}, Color565(kit::kDark));
  canvas.Fill({.left = pane.left, .top = pane.top, .width = pane.width, .height = 1}, Color565(kit::kWhite));
}

/**
 * @brief Draws a progress bar: a white sunken well, filled from the left with
 *        the bar's color for the share done, as `bar()` in the mockup draws
 *        it. The fill covers the well inside its outer line, the edge's inner
 *        line too, as the mockup's fills its padding box.
 * @param canvas Where.
 * @param part The bar, its color in `Part::fill`.
 * @param share The share done, from `0` to `1`; a value outside is held to it.
 */
void DrawBarPart(Canvas &canvas, const Part &part, double share) {
  const Rect well = Snapped(part.box);
  canvas.Fill(well, Color565(kit::kWhite));
  nextstep::DrawEdge(canvas, well, nextstep::Edge::Sunken);
  const Rect inside{.left = well.left + 1, .top = well.top + 1, .width = well.width - nextstep::kSides, .height = well.height - nextstep::kSides};
  const int filled = static_cast<int>(std::lround(static_cast<double>(inside.width) * std::clamp(share, 0.0, 1.0)));
  canvas.Fill({.left = inside.left, .top = inside.top, .width = filled, .height = inside.height}, Color565(part.fill));
}

/**
 * @brief Draws one part of an attention panel: its icon, its name, the line
 *        under it, a paragraph cut with an ellipsis where it doesn't fit, or
 *        the groove along its pane.
 * @param canvas Where.
 * @param part The part, with the words it shows.
 */
void DrawAttentionPart(Canvas &canvas, const Part &part) {
  switch (part.kind) {
    case PartKind::Icon:
      DrawIconPart(canvas, part);
      break;
    case PartKind::Name:
      DrawWords(canvas, part.box,
                {.text = part.text, .style = {.weight = nextstep::Weight::Bold, .size = nextstep::kAttentionNameSize}});
      break;
    case PartKind::Line:
      DrawReading(canvas, part.box, part.text);
      break;
    case PartKind::Pane:
      DrawPanePart(canvas, part);
      break;
    case PartKind::Subtitle:
      DrawWords(canvas, part.box, {.text = part.text});
      break;
    default:
      break;
  }
}

/**
 * @brief Draws one part of a panel or of an attention panel.
 * @param canvas Where.
 * @param scene The panel, the values, the texts and the focus.
 * @param part The part; an attention panel's name and lines with the
 *        question's words.
 */
void DrawPart(Canvas &canvas, const Scene &scene, const Part &part) {
  if (part.setting != Setting::None) {
    const Control *control = ControlOf(scene.panel, part.setting);
    if (control != nullptr && !IsShown(*control, *scene.values)) {
      return;
    }
  }
  const TextStyle bold{.weight = nextstep::Weight::Bold};
  switch (part.kind) {
    case PartKind::Group:
      DrawGroupPart(canvas, scene, part);
      break;
    case PartKind::Radio:
    case PartKind::Switch:
      DrawTwoStatePart(canvas, scene, part);
      break;
    case PartKind::Slider:
    case PartKind::Figure:
      DrawSliderPart(canvas, scene, part);
      break;
    case PartKind::Thing:
      DrawThingPart(canvas, scene, part);
      break;
    case PartKind::List:
      DrawListPart(canvas, scene, part);
      break;
    case PartKind::Reading:
      DrawReading(canvas, part.box, ReadingOf(scene, part));
      if (HasFocus(scene, part)) {
        nextstep::DrawFocusRing(canvas, Snapped(part.box));
      }
      break;
    case PartKind::RowLabel: {
      // In the middle of its box, as a name stands beside a row of lamps
      // taller than a line, or beside a chart.
      Box line = part.box;
      line.top += (part.box.height - static_cast<float>(kit::kLine)) / static_cast<float>(nextstep::kSides);
      DrawWords(canvas, line, {.text = part.text, .style = bold, .align = Align::Right});
      break;
    }
    case PartKind::Label:
      DrawWords(canvas, part.box, {.text = part.text, .style = bold});
      break;
    case PartKind::Entry:
      DrawEntryPart(canvas, scene, part);
      break;
    case PartKind::Button:
      DrawButtonPart(canvas, scene, part);
      break;
    case PartKind::Note:
      DrawNote(canvas, part.box, NoteOf(scene, part));
      break;
    case PartKind::Portrait:
      DrawPortraitPart(canvas, scene, part);
      break;
    case PartKind::Leds:
      DrawLedsPart(canvas, scene, part);
      break;
    case PartKind::Chart:
      DrawChartPart(canvas, scene, part);
      break;
    case PartKind::PopUp:
      DrawPopUpPart(canvas, scene, part);
      break;
    case PartKind::Map:
      DrawMapPart(canvas, scene, part);
      break;
    case PartKind::Icon:
    case PartKind::Name:
    case PartKind::Line:
    case PartKind::Pane:
    case PartKind::Subtitle:
    case PartKind::Browser:
    case PartKind::Bar:
      DrawAttentionPart(canvas, part);
      break;
  }
}

/**
 * @brief Draws an attention panel: its frame, its icon and name, the
 *        groove, what it says, and its safe and acting buttons at the right,
 *        the ring round the one the keyboard is at.
 * @param canvas Where.
 * @param layout Where its parts stand: `QuestionLayout()` or
 *        `MessageLayout()`.
 * @param question What it asks or says.
 * @param acting_focused Whether the acting button has the focus rather than
 *        the safe one.
 * @param share How far its progress bar is filled, from `0` to `1`; none,
 *        an empty well, for a panel without one.
 */
void DrawQuestion(Canvas &canvas, const PanelLayout &layout, const Question &question, bool acting_focused,
                  std::optional<double> share) {
  nextstep::DrawAttentionPanel(canvas, Snapped(layout.frame));
  std::size_t line = 0;
  for (const Part &part : layout.parts) {
    // The buttons stand where their words put them, below; the name and the
    // lines say what this question says rather than the mockup's.
    if (part.kind == PartKind::Button) {
      continue;
    }
    if (part.kind == PartKind::Bar) {
      DrawBarPart(canvas, part, share.value_or(0.0));
      continue;
    }
    Part shown = part;
    if (part.kind == PartKind::Name) {
      shown.text = question.name;
    } else if (part.kind == PartKind::Line) {
      shown.text = line++ == 0 ? question.text : question.warning;
    }
    DrawAttentionPart(canvas, shown);
  }
  const QuestionButtons placed = QuestionButtonsOf(layout, question);
  if (placed.acting.width == 0) {
    return;
  }
  if (placed.safe.width != 0) {
    nextstep::DrawButton(canvas, {.column = placed.safe.left, .row = placed.safe.top}, {.label = question.safe});
  }
  nextstep::DrawButton(canvas, {.column = placed.acting.left, .row = placed.acting.top},
                       {.label = question.confirm, .returns = question.returns});
  nextstep::DrawFocusRing(canvas, acting_focused ? placed.acting : placed.safe);
}

/**
 * @brief The name of the drive the Disks panel's list chooses.
 * @param values The values.
 * @return It, as the list shows it; empty where the list has no such row.
 */
std::string_view ChosenDriveName(const MenuValues &values) {
  const Control *drives = ControlOf(PanelId::Disks, Setting::Drive);
  if (drives == nullptr || drives->options.empty()) {
    return {};
  }
  return At(drives->options, std::min(static_cast<std::size_t>(values.Choice(Setting::Drive)), drives->options.size() - 1));
}

/**
 * @brief Draws a chooser, the attention panel holding what Insert Disk...,
 *        New Blank Disk... or Choose ROM... chooses from: its frame, icon,
 *        name, the line under the name, the groove, the browser of disk
 *        images, the list of sizes or the list of ROMs with the machines each
 *        starts, and Cancel and the acting button at the right, the acting
 *        button disabled while nothing can be done (`MenuInput::CanAct()`),
 *        the ring round the browser's active column or the button the
 *        keyboard is at.
 *
 * Insert Disk...'s line under the name names the drive the Disks panel
 * shows; Choose ROM...'s the machine the Machine panel has chosen, whose
 * picture it wears. While the panel writes a disk (`MenuTexts::writing`) it
 * says so under the name, both buttons are disabled, and no ring shows.
 *
 * @param canvas Where.
 * @param scene The input for the focus and what is chosen, the values for the
 *        drive, and the texts for what the panel is writing.
 * @param action The chooser's action.
 */
void DrawChooser(Canvas &canvas, const Scene &scene, Action action) {
  const MenuInput &input = *scene.input;
  const PanelLayout &layout = ChooserLayout(action);
  const Question words = ChooserFor(action);
  const bool writing = !scene.texts->writing.empty();
  const bool choices_focused = input.ChooserAt() == ChooserFocus::Choices && !writing;
  nextstep::DrawAttentionPanel(canvas, Snapped(layout.frame));
  const next::Machine &machine = ChosenMachine(*scene.values);
  TextLine subtitle;
  if (writing) {
    subtitle << scene.texts->writing;
  } else if (action == Action::ChooseDimensionRom) {
    subtitle << "for the NeXTdimension";
  } else if (IsRomChooser(action)) {
    subtitle << kForMachine << machine.name;
  } else {
    subtitle << kIntoDrive << ChosenDriveName(*scene.values);
  }
  for (const Part &part : layout.parts) {
    if (part.kind == PartKind::Button) {
      continue;
    }
    if (part.kind == PartKind::Browser) {
      const BrowserShown shown{input.Browser(), choices_focused};
      nextstep::DrawBrowser(canvas, Snapped(part.box), shown.View());
      continue;
    }
    if (part.kind == PartKind::List) {
      const int scrolled = static_cast<int>(input.ListChoice().Top()) * kit::kListRow;
      const Rect view = nextstep::DrawScrolledList(
          canvas, Snapped(part.box),
          {.rows = input.ListNames(), .chosen = input.ListChoice().Chosen(), .scrolled = scrolled, .focused = choices_focused});
      DrawRowNotes(canvas, view, scrolled, input.ListNotes(), {}, kit::kDark);
      continue;
    }
    Part drawn = part;
    if (part.kind == PartKind::Subtitle && (writing || action == Action::InsertDisk || IsRomChooser(action))) {
      drawn.text = subtitle.CString();
    } else if (part.kind == PartKind::Icon && IsRomChooser(action)) {
      drawn.text = PictureNameOf(machine.model);
    }
    DrawAttentionPart(canvas, drawn);
  }
  const QuestionButtons placed = QuestionButtonsOf(layout, words);
  if (placed.acting.width == 0) {
    return;
  }
  const nextstep::ButtonState safe = writing ? nextstep::ButtonState::Disabled : nextstep::ButtonState::Plain;
  const nextstep::ButtonState acting = input.CanAct() && !writing ? nextstep::ButtonState::Plain : nextstep::ButtonState::Disabled;
  nextstep::DrawButton(canvas, {.column = placed.safe.left, .row = placed.safe.top}, {.label = words.safe, .state = safe});
  nextstep::DrawButton(canvas, {.column = placed.acting.left, .row = placed.acting.top},
                       {.label = words.confirm, .state = acting, .returns = words.returns});
  if (input.ChooserAt() != ChooserFocus::Choices && !writing) {
    nextstep::DrawFocusRing(canvas, input.ChooserAt() == ChooserFocus::Acting ? placed.acting : placed.safe);
  }
}

}  // namespace

BrowserShown::BrowserShown(const next::CardBrowser &browser, bool focused)
    : m_nColumns(std::min(browser.Columns(), m_Columns.size())), m_nFirst(browser.First()) {
  for (std::size_t column = 0; column < m_nColumns; ++column) {
    const next::CardFolder &folder = browser.Folder(column);
    At(std::span{m_Columns}, column) = {.title = browser.Title(column),
                                        .rows = folder.Names(),
                                        .folders = folder.Folders(),
                                        .chosen = browser.Chosen(column),
                                        .scrolled = static_cast<int>(browser.Top(column)) * kit::kListRow,
                                        .focused = focused && column == browser.Active()};
  }
}

nextstep::Rect ChooserChoicesBox(const PanelLayout &layout) {
  const Part *choices = ChoicesPartOf(layout);
  return choices == nullptr ? nextstep::Rect{} : Snapped(choices->box);
}

std::size_t ChooserRowsInView(const PanelLayout &layout) {
  const Part *choices = ChoicesPartOf(layout);
  if (choices == nullptr) {
    return 1;
  }
  const nextstep::Rect box = Snapped(choices->box);
  const int rows = choices->kind == PartKind::List ? nextstep::ScrolledListRowsInView(box) : nextstep::BrowserRowsInView(box);
  return static_cast<std::size_t>(std::max(rows, 1));
}

std::size_t PanelListRowsInView(PanelId panel, Setting setting) {
  const std::span<const Part> parts = LayoutOf(panel).parts;
  const auto list = std::ranges::find_if(parts, [setting](const Part &part) { return part.kind == PartKind::List && part.setting == setting; });
  if (list == parts.end()) {
    return 0;
  }
  return static_cast<std::size_t>(std::max(nextstep::ScrolledListRowsInView(Snapped(list->box)), 0));
}

std::optional<PopUpShown> PopUpShownOf(const MenuInput &input, const MenuValues &values, MenuSize area) {
  const Control *control = input.PopUp();
  const std::optional<PanelId> panel = input.KeyPanel();
  if (control == nullptr || !panel) {
    return std::nullopt;
  }
  const PanelLayout &layout = ShownLayoutOf(*panel, values);
  const std::span<const Part> parts = layout.parts;
  const auto part = std::ranges::find_if(parts, [control](const Part &each) {
    return each.kind == PartKind::PopUp && each.setting == control->setting;
  });
  if (part == parts.end()) {
    return std::nullopt;
  }
  const Point shift = PanelShift(layout, PanelFrame(layout, values.PanelPlace(*panel), area));
  Rect button = Snapped(part->box);
  button.left += shift.column;
  button.top += shift.row;
  const std::span<const std::string_view> rows = control->options.first(Offered(*control, values));
  const int choice = values.Choice(control->setting);
  const auto chosen = choice == kNoChoice ? std::size_t{0} : static_cast<std::size_t>(choice);
  return PopUpShown{.list = nextstep::PopUpListRect(button, rows, chosen, {.left = 0, .top = 0, .width = area.width, .height = area.height}),
                    .rows = rows};
}

QuestionButtons QuestionButtonsOf(const PanelLayout &layout, const Question &question) {
  const std::span<const Part> parts = layout.parts;
  const auto last = std::ranges::find_if(parts | std::views::reverse,
                                         [](const Part &part) { return part.kind == PartKind::Button; });
  if (last == (parts | std::views::reverse).end()) {
    return {};
  }
  // Both buttons stand at the right of the row, the acting one last, so a
  // longer word moves the safe one left as the kit's row does.
  const int right = static_cast<int>(std::lround(last->box.left + last->box.width));
  const int top = static_cast<int>(std::lround(last->box.top));
  const int acting = nextstep::ButtonWidth({.label = question.confirm, .returns = question.returns});
  const QuestionButtons placed{.acting = {.left = right - acting, .top = top, .width = acting, .height = nextstep::ButtonHeight()}};
  if (question.safe.empty()) {
    // An alert: its acting button alone.
    return placed;
  }
  const int safe = nextstep::ButtonWidth({.label = question.safe});
  return {.safe = {.left = right - acting - kit::kButtonsGap - safe, .top = top, .width = safe, .height = nextstep::ButtonHeight()},
          .acting = placed.acting};
}

namespace {

/**
 * @brief The picture as a question, a chooser or a message is drawn into:
 *        their layouts are measured in the mockup's picture, so its corner
 *        moves by `AttentionOffset()`.
 * @param canvas The whole picture.
 * @return The same picture, its `0`, `0` where the mockup's would stand.
 */
nextstep::Canvas AttentionCanvas(const nextstep::Canvas &canvas) {
  return canvas.Shifted(AttentionOffset({.width = canvas.Width(), .height = canvas.Height()}));
}

/**
 * @brief Which title bar a panel wears, as NeXTSTEP chooses it.
 * @param scene The panel, the input and the texts.
 * @return The key window's for the panel in front while the keyboard is in
 *         it; the main window's for the panel in front while the keyboard is
 *         in the menu, a question asks or a disk is written, because commands
 *         still act on it; an ordinary window's for a panel behind it.
 */
nextstep::WindowState StateOf(const Scene &scene) {
  const MenuInput &input = *scene.input;
  if (input.KeyPanel() != scene.panel) {
    return nextstep::WindowState::Ordinary;
  }
  const bool keyboard_here = input.Where() == Place::Panel && scene.texts->writing.empty();
  return keyboard_here ? nextstep::WindowState::Key : nextstep::WindowState::Main;
}

/**
 * @brief Draws an open panel where it stands: its window in the title bar
 *        `StateOf()` chooses, and its parts, the keyboard's ring only in the
 *        key window (`HasFocus()`).
 * @param canvas The whole picture.
 * @param scene The panel, the input, the values and the texts.
 */
void DrawPanel(nextstep::Canvas &canvas, const Scene &scene) {
  const PanelLayout &layout = ShownLayoutOf(scene.panel, *scene.values);
  const Rect frame = PanelFrame(layout, scene.values->PanelPlace(scene.panel), {.width = canvas.Width(), .height = canvas.Height()});
  nextstep::DrawWindow(canvas, frame, layout.title, StateOf(scene));
  // The parts' boxes are measured where the layout puts the panel, so they
  // move with it.
  Canvas moved = canvas.Shifted(PanelShift(layout, frame));
  for (const Part &part : layout.parts) {
    DrawPart(moved, scene, part);
  }
}

}  // namespace

void DrawMenuPicture(nextstep::Canvas &canvas, const MenuInput &input, const MenuValues &values, const MenuTexts &texts) {
  canvas.Fill({.left = 0, .top = 0, .width = canvas.Width(), .height = canvas.Height()}, Color565(kit::kDesktop));

  // Only the entries there now, one row each, so the menu's window is as
  // tall as they need and an entry left out takes no room.
  std::array<nextstep::MenuEntry, kEntryCount> entries{};
  const ShownEntries shown = ShownEntriesOf(values);
  for (std::size_t row = 0; row < shown.count; row++) {
    const std::size_t index = At(std::span{shown.indexes}, row);
    At(std::span{entries}, row) = {.text = At(Entries(), index).label,
                                   .state = static_cast<int>(index) == input.Lit() ? nextstep::EntryState::Lit
                                                                                   : nextstep::EntryState::Plain};
  }
  nextstep::DrawMenu(canvas, TopLeft(MenuFrame()), kProductName, std::span{entries}.first(shown.count));

  // Back to front, so the key window covers the others where they overlap.
  for (const PanelId panel : std::views::reverse(input.Windows().FrontToBack())) {
    DrawPanel(canvas, {.panel = panel, .input = &input, .values = &values, .texts = &texts});
  }
  // A pop-up list stands over everything, as the spring-loaded window it is.
  if (const std::optional<PopUpShown> popup = PopUpShownOf(input, values, {.width = canvas.Width(), .height = canvas.Height()})) {
    nextstep::DrawPopUpList(canvas, popup->list, popup->rows, input.PopUpLit());
  }
  const Scene scene{.panel = input.KeyPanel().value_or(PanelId::Info), .input = &input, .values = &values, .texts = &texts};
  nextstep::Canvas attention = AttentionCanvas(canvas);
  if (const std::optional<Action> asking = input.Asking()) {
    if (const std::optional<Question> question = QuestionFor(*asking)) {
      DrawQuestion(attention, QuestionLayout(*asking), *question, input.ActingFocused(), std::nullopt);
    }
  }
  // New Blank Disk... has closed as it writes, and its panel stays up
  // showing how far.
  const std::optional<Action> choosing = texts.writing.empty() ? input.Choosing() : std::optional<Action>{Action::NewBlankDisk};
  if (choosing) {
    DrawChooser(attention, scene, *choosing);
  }
}

void DrawMessagePicture(nextstep::Canvas &canvas, const PanelLayout &layout, const Question &message, bool acting_focused,
                        std::optional<double> share) {
  canvas.Fill({.left = 0, .top = 0, .width = canvas.Width(), .height = canvas.Height()}, Color565(kit::kDesktop));
  nextstep::Canvas attention = AttentionCanvas(canvas);
  DrawQuestion(attention, layout, message, acting_focused, share);
}

}  // namespace prvsly::f12
