/**
 * @file menu_target.cpp
 * @brief What a click on the Control Board's picture lands on: see `menu_target.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_target.hpp"

#include "core/memory/span_at.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/panel_place.hpp"
#include "interface/f12/zone_map.hpp"
#include "interface/nextstep/browser.hpp"
#include "interface/nextstep/popup.hpp"
#include "interface/nextstep/scrolled_list.hpp"
#include "interface/nextstep/slider.hpp"
#include "interface/nextstep/window.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::f12 {

namespace {

/// A click that picks no option: on a switch, a button, an entry, a figure.
constexpr int kNoOption = -1;
/// A pixel's middle, half a pixel in from its left edge, where a click on a
/// slider is measured from.
constexpr float kPixelMiddle = 0.5F;

/**
 * @brief A click on a control, where it is one a click does something to.
 * @param control The control, or none.
 * @param option What the click picks, or `kNoOption`.
 * @param values The values, for whether the control is there now and can be
 *        used.
 * @return The target; nothing for none, a control not there now, a disabled
 *         one, a reading, or an option the control doesn't offer now, as a
 *         model the board doesn't come in.
 */
Target Clicked(const Control *control, int option, const MenuValues &values) {
  if (control == nullptr || control->kind == Kind::Reading || !IsShown(*control, values) || !IsEnabled(*control, values)) {
    return {};
  }
  if (option != kNoOption && static_cast<std::size_t>(option) >= Offered(*control, values)) {
    return {};
  }
  return {.kind = Target::Kind::Control, .control = control, .option = option};
}

/**
 * @brief The step of a slider a pixel's column is nearest.
 * @param part The slider's part.
 * @param control Its control.
 * @param values The values, for how many steps it offers now.
 * @param pixel The pixel; only its column counts.
 * @return The step, from `0`.
 */
int SliderStep(const Part &part, const Control &control, const MenuValues &values, nextstep::Point pixel) {
  const std::size_t offered = std::min(Offered(control, values), control.ticks.size());
  return static_cast<int>(nextstep::SliderStepAt(Snapped(part.box), {.ticks = control.ticks.first(offered), .unit = control.unit},
                                                 static_cast<float>(pixel.column) + kPixelMiddle));
}

/**
 * @brief The row of a selection list a pixel lies in.
 * @param part The list's part.
 * @param control Its control.
 * @param values The values, for the rows of a list the machine fills.
 * @param pixel The pixel, inside the part.
 * @return The row, from `0`; `kNoOption` on the scroller's bar or below the
 *         last row.
 */
int ListRowAt(const Part &part, const Control &control, const MenuValues &values, nextstep::Point pixel) {
  const std::size_t rows = control.options.empty() ? static_cast<std::size_t>(std::max(values.Rows(control.setting), 0)) : control.options.size();
  const std::optional<std::size_t> row = nextstep::ScrolledListRowAt(Snapped(part.box), {.count = rows}, pixel);
  return row ? static_cast<int>(*row) : kNoOption;
}

/**
 * @brief What a click on a part of a panel lands on.
 * @param panel The panel.
 * @param values The values.
 * @param part The part, which holds the pixel.
 * @param pixel The pixel.
 * @return The target; nothing for a part a click does nothing to.
 */
Target PartTarget(PanelId panel, const MenuValues &values, const Part &part, nextstep::Point pixel) {
  switch (part.kind) {
    case PartKind::Button:
      return Clicked(ButtonOf(panel, part.action), kNoOption, values);
    case PartKind::Radio:
    case PartKind::Thing:
      return Clicked(ControlOf(panel, part.setting), part.option, values);
    case PartKind::Switch:
    case PartKind::Entry:
    case PartKind::Figure:
    case PartKind::PopUp:
      return Clicked(ControlOf(panel, part.setting), kNoOption, values);
    case PartKind::Map: {
      // Only the map itself picks a zone, not its bezel.
      const nextstep::Rect map = Snapped(part.inner);
      if (!Contains(map, pixel)) {
        return {};
      }
      const std::size_t zone = NearestZone({.column = pixel.column - map.left, .row = pixel.row - map.top});
      return Clicked(ControlOf(panel, part.setting), static_cast<int>(zone), values);
    }
    case PartKind::Slider: {
      const Control *control = ControlOf(panel, part.setting);
      return control == nullptr ? Target{} : Clicked(control, SliderStep(part, *control, values, pixel), values);
    }
    case PartKind::List: {
      const Control *control = ControlOf(panel, part.setting);
      return control == nullptr ? Target{} : Clicked(control, ListRowAt(part, *control, values, pixel), values);
    }
    default:
      return {};
  }
}

/**
 * @brief What a click lands on while a question is asked: one of its two
 *        buttons, or nothing.
 * @param action The question's action.
 * @param pixel The pixel.
 * @return The target.
 */
Target QuestionTarget(Action action, nextstep::Point pixel) {
  const std::optional<Question> question = QuestionFor(action);
  if (!question) {
    return {};
  }
  const QuestionButtons buttons = QuestionButtonsOf(QuestionLayout(action), *question);
  if (Contains(buttons.safe, pixel)) {
    return {.kind = Target::Kind::Cancel};
  }
  if (Contains(buttons.acting, pixel)) {
    return {.kind = Target::Kind::Acting};
  }
  return {};
}

/// A scroller's first arrow scrolls back, its second forward: `-1` and `1`.
constexpr int kBackward = -1;
constexpr int kForwardStep = 1;  ///< As `kBackward`.

/**
 * @brief The direction a click on a scroller's arrow scrolls.
 * @param arrow The arrow, either.
 * @return `kBackward` for the first arrow, `kForwardStep` for the second.
 */
int ArrowStep(nextstep::BarArrow arrow) { return arrow == nextstep::BarArrow::Back ? kBackward : kForwardStep; }

/**
 * @brief What a click lands on in the chooser's browser: a row of a column in
 *        view, a column's scroller arrow, or the strip's arrow.
 * @param box The browser's box.
 * @param browser The browser.
 * @param pixel The pixel.
 * @return The target; nothing for a pixel on none of them.
 */
Target BrowserTarget(const nextstep::Rect &box, const next::CardBrowser &browser, nextstep::Point pixel) {
  const BrowserShown shown{browser, false};
  const nextstep::BrowserView view = shown.View();
  for (std::size_t place = 0; place < nextstep::kBrowserColumnsInView && view.first + place < view.columns.size(); ++place) {
    const std::size_t column = view.first + place;
    const nextstep::BrowserColumn &drawn = At(view.columns, column);
    if (const std::optional<std::size_t> row = nextstep::BrowserRowAt(box, place, drawn, pixel)) {
      return {.kind = Target::Kind::ChoiceRow, .option = static_cast<int>(*row), .column = static_cast<int>(column)};
    }
    const nextstep::BarArrow arrow = nextstep::BrowserColumnArrowAt(box, place, drawn, pixel);
    if (arrow != nextstep::BarArrow::None) {
      return {.kind = Target::Kind::ChoiceArrow, .option = ArrowStep(arrow), .column = static_cast<int>(column)};
    }
  }
  const nextstep::BarArrow arrow = nextstep::BrowserStripArrowAt(box, view, pixel);
  if (arrow != nextstep::BarArrow::None) {
    return {.kind = Target::Kind::StripArrow, .option = ArrowStep(arrow)};
  }
  return {};
}

/**
 * @brief What a click lands on in the chooser's list of sizes or of ROMs: a
 *        row, or one of the scroller's arrows.
 * @param box The list's box.
 * @param input What the list holds and how far it is scrolled.
 * @param pixel The pixel.
 * @return The target, in the list's only column; nothing for a pixel on
 *         neither.
 */
Target ListTarget(const nextstep::Rect &box, const MenuInput &input, nextstep::Point pixel) {
  const nextstep::ScrolledRows rows{.count = input.ListNames().size(), .scrolled = static_cast<int>(input.ListChoice().Top()) * kit::kListRow};
  if (const std::optional<std::size_t> row = nextstep::ScrolledListRowAt(box, rows, pixel)) {
    return {.kind = Target::Kind::ChoiceRow, .option = static_cast<int>(*row), .column = 0};
  }
  const nextstep::BarArrow arrow = nextstep::ScrolledListArrowAt(box, rows, pixel);
  return arrow == nextstep::BarArrow::None ? Target{} : Target{.kind = Target::Kind::ChoiceArrow, .option = ArrowStep(arrow), .column = 0};
}

/**
 * @brief What a click lands on while a chooser is open: its browser or list,
 *        Cancel, or the acting button where it can be pressed
 *        (`MenuInput::CanAct()`).
 * @param input Where the focus is and what the chooser holds.
 * @param action The chooser's action.
 * @param pixel The pixel.
 * @return The target.
 */
Target ChooserTarget(const MenuInput &input, Action action, nextstep::Point pixel) {
  const PanelLayout &layout = ChooserLayout(action);
  const QuestionButtons buttons = QuestionButtonsOf(layout, ChooserFor(action));
  if (Contains(buttons.safe, pixel)) {
    return {.kind = Target::Kind::Cancel};
  }
  if (Contains(buttons.acting, pixel)) {
    return input.CanAct() ? Target{.kind = Target::Kind::Acting} : Target{};
  }
  const nextstep::Rect box = ChooserChoicesBox(layout);
  if (!Contains(box, pixel)) {
    return {};
  }
  return ChoosesFromList(action) ? ListTarget(box, input, pixel) : BrowserTarget(box, input.Browser(), pixel);
}

/**
 * @brief Where a pixel of the picture lies in a panel's layout, which may
 *        stand moved (`panel_place.hpp`).
 * @param layout The panel's layout.
 * @param frame Where its frame stands (`PanelFrame()`).
 * @param pixel The pixel, in the picture.
 * @return It moved back by the panel's shift (`PanelShift()`).
 */
nextstep::Point InLayout(const PanelLayout &layout, const nextstep::Rect &frame, nextstep::Point pixel) {
  const nextstep::Point shift = PanelShift(layout, frame);
  return {.column = pixel.column - shift.column, .row = pixel.row - shift.row};
}

/**
 * @brief What a press inside a panel's frame lands on.
 * @param panel The panel.
 * @param values The values.
 * @param layout Its layout as it is shown.
 * @param pixel The pixel, in the layout (`InLayout()`).
 * @return The target of the first part under it that takes a press; nothing
 *         for none.
 */
Target PanelTarget(PanelId panel, const MenuValues &values, const PanelLayout &layout, nextstep::Point pixel) {
  for (const Part &part : layout.parts) {
    if (Contains(part.box, pixel)) {
      if (const Target target = PartTarget(panel, values, part, pixel); target.kind != Target::Kind::None) {
        return target;
      }
    }
  }
  return {};
}

/**
 * @brief What a press inside an open panel's frame lands on, where it is the
 *        front one under the pixel.
 * @param input Which panel is the key window.
 * @param values The values.
 * @param panel The panel.
 * @param area The picture's size, from `MenuArea()`.
 * @param pixel The pixel, in the picture.
 * @return Its close button, its title bar, a part of the key window
 *         (`PanelTarget()`), or the panel itself where it is behind the key
 *         window; none where the pixel lies outside its frame.
 */
std::optional<Target> WindowTarget(const MenuInput &input, const MenuValues &values, PanelId panel, MenuSize area,
                                   nextstep::Point pixel) {
  const PanelLayout &layout = ShownLayoutOf(panel, values);
  const nextstep::Rect frame = PanelFrame(layout, values.PanelPlace(panel), area);
  if (!Contains(frame, pixel)) {
    return std::nullopt;
  }
  if (Contains(nextstep::CloseButtonOf(frame), pixel)) {
    return Target{.kind = Target::Kind::Close, .panel = panel};
  }
  if (Contains(nextstep::TitleBarOf(frame), pixel)) {
    return Target{.kind = Target::Kind::TitleBar, .panel = panel};
  }
  if (input.KeyPanel() != panel) {
    return Target{.kind = Target::Kind::Window, .panel = panel};
  }
  return PanelTarget(panel, values, layout, InLayout(layout, frame, pixel));
}

/**
 * @brief What lies under a pixel while a pop-up list is up: its row there.
 * @param input Which list is up.
 * @param values The values, for its rows and where it stands.
 * @param area The picture's size, from `MenuArea()`.
 * @param pixel The pixel, in the picture.
 * @return `PopUpRow` with the row, `-1` for a pixel off the list; none while
 *         no list is up.
 */
std::optional<Target> PopUpTarget(const MenuInput &input, const MenuValues &values, MenuSize area, nextstep::Point pixel) {
  const std::optional<PopUpShown> shown = PopUpShownOf(input, values, area);
  if (!shown) {
    return std::nullopt;
  }
  const std::optional<std::size_t> row = nextstep::PopUpRowAt(shown->list, shown->rows.size(), pixel);
  return Target{.kind = Target::Kind::PopUpRow, .option = row ? static_cast<int>(*row) : kNoOption};
}

}  // namespace

Target DragTargetAt(const MenuInput &input, const MenuValues &values, MenuSize area, nextstep::Point pixel) {
  if (const std::optional<Target> row = PopUpTarget(input, values, area, pixel)) {
    return *row;
  }
  const Control *dragged = input.Dragging();
  const std::optional<PanelId> panel = input.KeyPanel();
  if (dragged == nullptr || !panel) {
    return {};
  }
  const PanelLayout &layout = ShownLayoutOf(*panel, values);
  const nextstep::Point in_layout = InLayout(layout, PanelFrame(layout, values.PanelPlace(*panel), area), pixel);
  for (const Part &part : layout.parts) {
    if (part.kind == PartKind::Slider && ControlOf(*panel, part.setting) == dragged) {
      return Clicked(dragged, SliderStep(part, *dragged, values, in_layout), values);
    }
  }
  return {};
}

Target TargetAt(const MenuInput &input, const MenuValues &values, MenuSize area, nextstep::Point pixel) {
  const nextstep::Point offset = AttentionOffset(area);
  const nextstep::Point in_mockup{.column = pixel.column - offset.column, .row = pixel.row - offset.row};
  if (const std::optional<Target> row = PopUpTarget(input, values, area, pixel)) {
    return *row;
  }
  if (const std::optional<Action> asking = input.Asking()) {
    return QuestionTarget(*asking, in_mockup);
  }
  if (const std::optional<Action> choosing = input.Choosing()) {
    return ChooserTarget(input, *choosing, in_mockup);
  }
  // The panels are drawn over the menu, the key window over the others, so
  // the front one under the pixel takes the press, also over the menu's
  // entries.
  for (const PanelId panel : input.Windows().FrontToBack()) {
    if (const std::optional<Target> target = WindowTarget(input, values, panel, area, pixel)) {
      return *target;
    }
  }
  // The entries there now stand one a row from the top, so a row's box is
  // the entry shown at that row, and the rows past the last shown are none.
  const std::span<const Box> rows = MenuEntryBoxes();
  const ShownEntries shown = ShownEntriesOf(values);
  for (std::size_t row = 0; row < rows.size() && row < shown.count; ++row) {
    if (Contains(At(rows, row), pixel)) {
      return {.kind = Target::Kind::Entry, .entry = static_cast<int>(At(std::span{shown.indexes}, row))};
    }
  }
  return {};
}

}  // namespace prvsly::f12
