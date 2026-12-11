//
// menu_layout_test.cpp
//
// Tests where the Cockpit's parts stand (interface/f12/menu_layout.hpp)
// against its structure (interface/f12/menu_structure.hpp): every panel laid
// out under its own title inside the picture, and every control of the
// structure given a place, each radio button for its option and each button
// for its action, so a control the mockup lost or a key it misspells fails
// here rather than leaving a gap on the screen; every menu entry, switch,
// button, radio button, thing, group, label, slider and the list of drives
// saying the structure's words in every layout, so a word changed on one side
// fails here rather than showing two different words for one thing; the
// Network panel's labels
// and fields standing in columns, the Administration panel's switches beside
// its password entries, note and button, the Cooling panel's radio buttons
// above its slider, each panel's note, and the groups
// side by side ending on one edge; and the questions asked first and the
// panels that offer something to choose, each laid out with the mockup's
// words.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_layout.hpp"

#include "interface/f12/menu_structure.hpp"
#include "interface/f12/test_layout.hpp"

#include "core/testing/check.hpp"

#include "prvsly_f12_layout.hpp"
#include "prvsly_kit_meters.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "cockpit layout";

/**
 * @brief Whether a box lies inside the menu's picture.
 * @param box The box.
 * @return `true` if every edge is inside it.
 */
bool Inside(const f12::Box &box) {
  return box.left >= 0.0F && box.top >= 0.0F && box.width > 0.0F && box.height > 0.0F &&
         box.left + box.width <= static_cast<float>(f12::kPictureWidth) &&
         box.top + box.height <= static_cast<float>(f12::kPictureHeight);
}

/**
 * @brief Whether a layout has a part of a kind for a value.
 * @param layout The layout.
 * @param kind The part's kind.
 * @param setting The value it shows.
 * @param option For a radio button, its option; `-1` for every other part.
 * @return `true` if one part matches.
 */
bool Has(const f12::PanelLayout &layout, f12::PartKind kind, f12::Setting setting, int option) {
  return std::ranges::any_of(layout.parts, [&](const f12::Part &part) {
    return part.kind == kind && part.setting == setting && part.option == option;
  });
}

/**
 * @brief Whether a layout has a button doing an action.
 * @param layout The layout.
 * @param action The action.
 * @return `true` if one button does it.
 */
bool HasButton(const f12::PanelLayout &layout, f12::Action action) {
  return std::ranges::any_of(layout.parts, [&](const f12::Part &part) {
    return part.kind == f12::PartKind::Button && part.action == action;
  });
}

/**
 * @brief Whether a control has its place in a layout.
 * @param layout The layout.
 * @param control The control.
 * @return `true` if every part the control is drawn as is there.
 */
bool Placed(const f12::PanelLayout &layout, const f12::Control &control) {
  switch (control.kind) {
    case f12::Kind::Button:
      return HasButton(layout, control.action);
    case f12::Kind::Radio:
    case f12::Kind::Shelf:
      for (std::size_t option = 0; option < control.options.size(); option++) {
        const f12::PartKind part = control.kind == f12::Kind::Radio ? f12::PartKind::Radio : f12::PartKind::Thing;
        if (!Has(layout, part, control.setting, static_cast<int>(option))) {
          return false;
        }
      }
      return true;
    case f12::Kind::Switch:
      return Has(layout, f12::PartKind::Switch, control.setting, -1);
    case f12::Kind::Slider:
      return Has(layout, f12::PartKind::Slider, control.setting, -1) &&
             Has(layout, f12::PartKind::Figure, control.setting, -1);
    case f12::Kind::List:
      return Has(layout, f12::PartKind::List, control.setting, -1);
    case f12::Kind::Entry:
      return Has(layout, f12::PartKind::Entry, control.setting, -1);
    case f12::Kind::PopUp:
      // The time zone is chosen on its map as well.
      return Has(layout, f12::PartKind::PopUp, control.setting, -1) &&
             (control.setting != f12::Setting::TimeZone || Has(layout, f12::PartKind::Map, control.setting, -1));
    case f12::Kind::Reading:
      return Has(layout, f12::PartKind::Reading, control.setting, -1) ||
             Has(layout, f12::PartKind::Portrait, control.setting, -1) || Has(layout, f12::PartKind::Leds, control.setting, -1) ||
             Has(layout, f12::PartKind::Chart, control.setting, -1);
  }
  return false;
}

void TestPanels() {
  bool titled = true;
  bool inside = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const bool other_drive : {false, true}) {
      const f12::PanelLayout &layout = f12::LayoutOf(panel.id, {.other_drive = other_drive});
      titled = titled && layout.title == panel.title;
      inside = inside && Inside(layout.frame) &&
               std::ranges::all_of(layout.parts, [](const f12::Part &part) { return Inside(part.box); });
    }
  }
  Check(titled, kName, "each panel under its own title");
  Check(inside, kName, "every panel and every part inside the 800 by 600 picture");
  const f12::PanelLayout &dimension = f12::LayoutOf(f12::PanelId::Machine, {.dimension = true});
  Check(std::ranges::all_of(dimension.parts, [](const f12::Part &part) { return Inside(part.box); }), kName,
        "every part of the Machine panel with a NeXTdimension is inside the picture too");
  Check(&f12::LayoutOf(f12::PanelId::Disks, {.other_drive = true}) != &f12::LayoutOf(f12::PanelId::Disks) &&
            &dimension != &f12::LayoutOf(f12::PanelId::Machine) &&
            &f12::LayoutOf(f12::PanelId::Info, {.other_drive = true, .dimension = true, .boost = true}) == &f12::LayoutOf(f12::PanelId::Info),
        kName, "the Disks panel stands otherwise for another drive, and the Machine panel for a NeXTdimension");
}

void TestDimensionLayouts() {
  const f12::PanelLayout &cube = f12::LayoutOf(f12::PanelId::Machine);
  const f12::PanelLayout &station = f12::LayoutOf(f12::PanelId::Machine, {.cube = false});
  const f12::PanelLayout &enabled = f12::LayoutOf(f12::PanelId::Machine, {.dimension = true});
  Check(Has(cube, f12::PartKind::Switch, f12::Setting::Dimension, -1) &&
            !Has(station, f12::PartKind::Switch, f12::Setting::Dimension, -1) &&
            Has(enabled, f12::PartKind::Switch, f12::Setting::Dimension, -1) &&
            Has(enabled, f12::PartKind::Reading, f12::Setting::DimensionProcessor, -1),
        kName, "a cube shows the NeXTdimension switch whether its group is open or not, a station shows neither");
  Check(&f12::LayoutOf(f12::PanelId::Machine, {.dimension = true, .cube = false}) == &station, kName,
        "a station never selects the NeXTdimension layout, even if a caller enables the flag");
}

void TestShelf() {
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  std::size_t things = 0;
  bool laid_out = true;
  for (const f12::Part &part : machine.parts) {
    if (part.kind != f12::PartKind::Thing) {
      continue;
    }
    ++things;
    // The slot, then the name's mark under it, both inside the thing, and the
    // words under the name below both.
    laid_out = laid_out && part.boxes.size() == 2 && part.boxes[0].top >= part.box.top &&
               part.boxes[1].top == part.boxes[0].top + part.boxes[0].height && part.boxes[1].width >= part.boxes[0].width &&
               part.caption.top >= part.boxes[1].top + part.boxes[1].height &&
               part.caption.top + part.caption.height <= part.box.top + part.box.height && !part.text.empty();
  }
  Check(things == prvsly::next::kModels.size() && laid_out, kName,
        "a thing for each board on the shelf, its slot above its name's mark and the words under them, inside it");
}

void TestMenu() {
  Check(Inside(f12::MenuFrame()) && f12::MenuEntryBoxes().size() == f12::Entries().size() &&
            std::ranges::all_of(f12::MenuEntryBoxes(), Inside),
        kName, "the menu and a row for each of its entries");
  Check(std::ranges::equal(f12::MenuEntryWords(), f12::Entries(), {}, {}, &f12::Entry::label), kName,
        "each of the menu's rows says its entry's words");
  const f12::Box panel = f12::LayoutOf(f12::PanelId::Info).frame;
  Check(f12::MenuFrame().left + f12::MenuFrame().width <= panel.left, kName, "the panels stand right of the menu");
}

/**
 * @brief The layout of a panel that a control of it stands in.
 *
 * A drive's kinds stand only where a SCSI target is chosen, its connection
 * only where another drive is, the ARM switch only on a board that boosts,
 * and the NeXTdimension's group only while a cube holds one.
 *
 * @param panel The panel.
 * @param control One of its controls.
 * @return The panel's layout for another drive where the control shows only
 *         there, for a board that boosts where it shows only there, and for
 *         the Machine panel the one with a NeXTdimension.
 */
const f12::PanelLayout &LayoutShowing(const f12::Panel &panel, const f12::Control &control) {
  return f12::LayoutOf(panel.id, {.other_drive = control.shown == f12::Shown::OtherDrive,
                                  .dimension = panel.id == f12::PanelId::Machine,
                                  .boost = control.shown == f12::Shown::ArmBoost});
}

void TestControlsPlaced() {
  bool placed = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const f12::Group &group : panel.groups) {
      for (const f12::Control &control : group.controls) {
        placed = placed && Placed(LayoutShowing(panel, control), control);
      }
    }
    for (const f12::Control &button : panel.buttons) {
      placed = placed && HasButton(f12::LayoutOf(panel.id), button.action);
    }
  }
  Check(placed, kName, "every control of every panel has its place");
}

/// How far two edges read from the mockup may lie apart and still be one
/// edge: `0.002` pixels. `measure.mjs` writes each edge to three decimals, so
/// each is off by at most half a thousandth of a pixel, and the difference of
/// two by at most a thousandth; twice that is the slack.
constexpr float kSameEdge = 0.002F;

/**
 * @brief Whether two lengths read from the mockup are one.
 * @param first The first, in pixels.
 * @param second The second, in pixels.
 * @return `true` if they lie no more than `kSameEdge` apart.
 */
bool Same(float first, float second) { return std::abs(first - second) <= kSameEdge; }

/**
 * @brief A box's right edge.
 * @param box The box.
 * @return Its left edge and its width, in pixels from the picture's left.
 */
float Right(const f12::Box &box) { return box.left + box.width; }

/**
 * @brief A box's bottom edge.
 * @param box The box.
 * @return Its top edge and its height, in rows from the picture's top.
 */
float Bottom(const f12::Box &box) { return box.top + box.height; }

/**
 * @brief Whether two boxes stand in one column.
 * @param first The first box.
 * @param second The second box.
 * @return `true` if both have a width and their left edges and their right
 *         edges are one.
 */
bool SameColumn(const f12::Box &first, const f12::Box &second) {
  return first.width > 0.0F && second.width > 0.0F && Same(first.left, second.left) && Same(Right(first), Right(second));
}

/**
 * @brief The box of a label in a column of labels, which the picture draws at
 *        the right of its box (`PartKind::RowLabel`).
 * @param layout The panel's layout.
 * @param text The label's words.
 * @return Its box; nothing where the layout has no such label, as it has none
 *         for a label drawn at the left of its box (`PartKind::Label`).
 */
f12::Box ColumnLabelOf(const f12::PanelLayout &layout, std::string_view text) {
  const auto found = std::ranges::find_if(
      layout.parts, [&](const f12::Part &part) { return part.kind == f12::PartKind::RowLabel && part.text == text; });
  return found == layout.parts.end() ? f12::Box{} : found->box;
}

/**
 * @brief The box of the button doing an action.
 * @param layout The panel's layout.
 * @param action The action.
 * @return Its box; nothing where the layout has no such button.
 */
f12::Box ButtonBoxOf(const f12::PanelLayout &layout, f12::Action action) {
  const auto found = std::ranges::find_if(
      layout.parts, [&](const f12::Part &part) { return part.kind == f12::PartKind::Button && part.action == action; });
  return found == layout.parts.end() ? f12::Box{} : found->box;
}

/**
 * @brief The box round the parts of one row.
 * @param parts The parts' boxes.
 * @return The smallest box holding them all.
 */
f12::Box RowOf(std::initializer_list<f12::Box> parts) {
  float left = static_cast<float>(f12::kPictureWidth);
  float top = static_cast<float>(f12::kPictureHeight);
  float right = 0.0F;
  float bottom = 0.0F;
  for (const f12::Box &part : parts) {
    left = std::min(left, part.left);
    top = std::min(top, part.top);
    right = std::max(right, Right(part));
    bottom = std::max(bottom, Bottom(part));
  }
  return {.left = left, .top = top, .width = right - left, .height = bottom - top};
}

/**
 * @brief Whether the second of two rows stands the kit's step between two
 *        readings (`--reading-gap`) under the first.
 * @param first The first row's box.
 * @param second The second row's box.
 * @return `true` if the second row's top is `kit::kReadingGap` rows under the
 *         first row's bottom.
 */
bool ReadingGapApart(const f12::Box &first, const f12::Box &second) {
  return Same(second.top - Bottom(first), static_cast<float>(prvsly::kit::kReadingGap));
}

/**
 * @brief Whether two boxes stand side by side.
 * @param first The first box.
 * @param second The second box.
 * @return `true` if one stands left of the other and some row holds both.
 */
bool SideBySide(const f12::Box &first, const f12::Box &second) {
  const bool apart = Right(first) <= second.left || Right(second) <= first.left;
  return apart && first.top < Bottom(second) && second.top < Bottom(first);
}

/**
 * @brief Whether a box stands under another, in the same column.
 * @param upper The box above.
 * @param lower The box that may stand under it.
 * @return `true` if some column holds both and `lower` begins below `upper`.
 */
bool Under(const f12::Box &upper, const f12::Box &lower) {
  return upper.left < Right(lower) && lower.left < Right(upper) && lower.top >= Bottom(upper);
}

/**
 * @brief Whether a group has another group under it that stands beside a
 *        third, so that the column goes on below it and its bottom is not
 *        the column's.
 * @param layout The panel's layout.
 * @param group The group.
 * @param beside The group beside it.
 * @return `true` if a group of the layout stands under `group` and beside `beside`.
 */
bool ColumnGoesOn(const f12::PanelLayout &layout, const f12::Box &group, const f12::Box &beside) {
  return std::ranges::any_of(layout.parts, [&](const f12::Part &part) {
    return part.kind == f12::PartKind::Group && Under(group, part.box) && SideBySide(part.box, beside);
  });
}

/**
 * @brief Whether the groups of a panel that stand side by side end on one
 *        bottom edge, the lowest group of each column on the bottom of the
 *        tallest column.
 * @param layout The panel's layout.
 * @return `true` if every two groups side by side, neither with its column
 *         going on below it beside the other, end on one edge.
 */
bool GroupsEndTogether(const f12::PanelLayout &layout) {
  return std::ranges::all_of(layout.parts, [&](const f12::Part &first) {
    return first.kind != f12::PartKind::Group || std::ranges::all_of(layout.parts, [&](const f12::Part &second) {
             if (second.kind != f12::PartKind::Group || !SideBySide(first.box, second.box) ||
                 ColumnGoesOn(layout, first.box, second.box) || ColumnGoesOn(layout, second.box, first.box)) {
               return true;
             }
             return Same(Bottom(first.box), Bottom(second.box));
           });
  });
}

/** @brief Each Machine layout has a twin for a board that boosts, which alone shows the ARM switch, inside the picture. */
void TestBoostLayouts() {
  constexpr std::array<f12::LayoutVariant, 3> kBases{{{}, {.dimension = true}, {.cube = false}}};
  bool twinned = true;
  for (f12::LayoutVariant variant : kBases) {
    const f12::PanelLayout &plain = f12::LayoutOf(f12::PanelId::Machine, variant);
    variant.boost = true;
    const f12::PanelLayout &boost = f12::LayoutOf(f12::PanelId::Machine, variant);
    twinned = twinned && &plain != &boost && !Has(plain, f12::PartKind::Switch, f12::Setting::ArmBoost, -1) &&
              Has(boost, f12::PartKind::Switch, f12::Setting::ArmBoost, -1) &&
              Has(boost, f12::PartKind::Note, f12::Setting::ArmBoost, -1) && Inside(boost.frame) &&
              std::ranges::all_of(boost.parts, [](const f12::Part &part) { return Inside(part.box); }) && GroupsEndTogether(boost);
  }
  Check(twinned, kName,
        "the cube, the cube with a NeXTdimension and the station each show the ARM switch and its note only where the board boosts");
}

void TestGroupsEndTogether() {
  bool together = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const bool other_drive : {false, true}) {
      together = together && GroupsEndTogether(f12::LayoutOf(panel.id, {.other_drive = other_drive}));
    }
  }
  Check(together, kName, "in every panel the groups side by side end on one bottom edge");
}

/**
 * @brief The box of a group of a panel, by its legend.
 * @param layout The panel's layout.
 * @param legend The legend's words.
 * @return Its box; nothing where the layout has no such group.
 */
f12::Box GroupBoxOf(const f12::PanelLayout &layout, std::string_view legend) {
  const auto found = std::ranges::find_if(
      layout.parts, [&](const f12::Part &part) { return part.kind == f12::PartKind::Group && part.text == legend; });
  return found == layout.parts.end() ? f12::Box{} : found->box;
}

/**
 * @brief Whether one box holds another whole.
 * @param outer The box that may hold it.
 * @param inner The box held.
 * @return `true` if both have a width and every edge of `inner` lies on or within `outer`'s.
 */
bool Holds(const f12::Box &outer, const f12::Box &inner) {
  return outer.width > 0.0F && inner.width > 0.0F && inner.left >= outer.left && inner.top >= outer.top &&
         Right(inner) <= Right(outer) && Bottom(inner) <= Bottom(outer);
}

/**
 * @brief The words of a panel's note under its groups, the one bound to no value.
 * @param layout The panel's layout.
 * @return Its words; empty where the layout has no such note.
 */
std::string_view NoteOf(const f12::PanelLayout &layout) {
  const auto found = std::ranges::find_if(
      layout.parts, [](const f12::Part &part) { return part.kind == f12::PartKind::Note && part.setting == f12::Setting::None; });
  return found == layout.parts.end() ? std::string_view{} : found->text;
}

/**
 * @brief The control of a panel that does an action.
 * @param panel The panel.
 * @param action The action, other than `Action::None`.
 * @return The control among its groups' or along its foot that does it; none
 *         where no control of the panel does.
 */
const f12::Control *ActingOf(const f12::Panel &panel, f12::Action action) {
  for (const f12::Group &group : panel.groups) {
    const auto found = std::ranges::find(group.controls, action, &f12::Control::action);
    if (found != group.controls.end()) {
      return &*found;
    }
  }
  const auto found = std::ranges::find(panel.buttons, action, &f12::Control::action);
  return found == panel.buttons.end() ? nullptr : &*found;
}

/**
 * @brief The structure's words for one choice of a control.
 * @param control The control; none for a value no control of the panel shows.
 * @param option The choice, from `0`.
 * @return Its words in `Control::options`; empty where there is no control or
 *         no such choice.
 */
std::string_view OptionOf(const f12::Control *control, int option) {
  if (control == nullptr || option < 0 || static_cast<std::size_t>(option) >= control->options.size()) {
    return {};
  }
  return control->options[static_cast<std::size_t>(option)];
}

/**
 * @brief Whether a list of words holds some words.
 * @param words The list.
 * @param text The words looked for.
 * @return `true` if one entry of `words` is `text`.
 */
bool HasWords(std::span<const std::string_view> words, std::string_view text) {
  return std::ranges::find(words, text) != words.end();
}

/**
 * @brief Whether the words the mockup gives a part are the ones the
 *        structure gives what the part stands for.
 *
 * A switch and a button say their control's label, a radio button and a
 * thing their choice of its options, a group its legend, the drive group the
 * name of a drive (`DriveNames()`), a label the label of the control whose
 * reading or entry follows it, the time zone's reading one of its steps, a
 * slider its control's unit, steps and ticks, and the list of drives every
 * drive's name in order. Every other part's words are the mockup's alone: a
 * note, a question's line, a reading's sample or the rows of the list of
 * networks, which values given at run time replace.
 *
 * @param panel The panel the layout lays out.
 * @param layout One of its layouts.
 * @param at The part's place in `layout.parts`.
 * @return `true` where the words agree, and for a part whose words the
 *         structure does not hold.
 */
bool SaysTheStructuresWords(const f12::Panel &panel, const f12::PanelLayout &layout, std::size_t at) {
  const f12::Part &part = layout.parts[at];
  const f12::Control *control = part.setting == f12::Setting::None ? nullptr : f12::ControlOf(panel.id, part.setting);
  switch (part.kind) {
    case f12::PartKind::Switch:
      return control != nullptr && control->label == part.text;
    case f12::PartKind::Radio:
    case f12::PartKind::Thing:
      return !part.text.empty() && part.text == OptionOf(control, part.option);
    case f12::PartKind::Button: {
      const f12::Control *button = ActingOf(panel, part.action);
      return button != nullptr && button->label == part.text;
    }
    case f12::PartKind::Group:
      return part.setting == f12::Setting::Drive
                 ? HasWords(f12::DriveNames(), part.text)
                 : std::ranges::any_of(panel.groups, [&](const f12::Group &group) { return !group.legend.empty() && group.legend == part.text; });
    case f12::PartKind::Label:
    case f12::PartKind::RowLabel: {
      if (at + 1 >= layout.parts.size()) {
        return false;
      }
      const f12::Control *named = f12::ControlOf(panel.id, layout.parts[at + 1].setting);
      return named != nullptr && named->label == part.text;
    }
    case f12::PartKind::Slider:
      return control != nullptr && control->unit == part.text && std::ranges::equal(part.words, control->options) &&
             std::ranges::equal(part.ticks, control->ticks);
    case f12::PartKind::List:
      return part.setting != f12::Setting::Drive || std::ranges::equal(part.words, f12::DriveNames());
    default:
      return true;
  }
}

/**
 * @brief Whether a reading or an entry the structure names stands after its
 *        name in a layout.
 * @param layout The layout the control stands in (`LayoutShowing()`).
 * @param control The control.
 * @return `true` if its reading, entry, row of lamps or chart, the first of
 *         them, has a label or a label of a column
 *         before it with the control's label as its words, and for a control
 *         that has no label or is neither a reading nor an entry.
 */
bool NamedBeforeIt(const f12::PanelLayout &layout, const f12::Control &control) {
  const bool named = control.kind == f12::Kind::Reading || control.kind == f12::Kind::Entry;
  if (!named || control.label.empty()) {
    return true;
  }
  const auto found = std::ranges::find_if(layout.parts, [&](const f12::Part &part) {
    return (part.kind == f12::PartKind::Reading || part.kind == f12::PartKind::Entry || part.kind == f12::PartKind::Leds ||
            part.kind == f12::PartKind::Chart) &&
           part.setting == control.setting;
  });
  if (found == layout.parts.begin() || found == layout.parts.end()) {
    return false;
  }
  const f12::Part &before = *(found - 1);
  return (before.kind == f12::PartKind::Label || before.kind == f12::PartKind::RowLabel) && before.text == control.label;
}

/** @brief The mockup's words for every switch, button, choice, group and label are the structure's, in every layout of every panel. */
void TestWordsAreTheStructures() {
  bool same = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const bool other_drive : {false, true}) {
      for (const bool dimension : {false, true}) {
        for (const bool cube : {false, true}) {
          for (const bool boost : {false, true}) {
            const f12::PanelLayout &layout =
                f12::LayoutOf(panel.id, {.other_drive = other_drive, .dimension = dimension, .cube = cube, .boost = boost});
            for (std::size_t at = 0; at < layout.parts.size(); at++) {
              same = same && SaysTheStructuresWords(panel, layout, at);
            }
          }
        }
      }
    }
  }
  Check(same, kName, "every switch, button, radio button, thing, group, label, slider and list of drives of every layout says the structure's words");
  const f12::PanelLayout &disks = f12::LayoutOf(f12::PanelId::Disks);
  Check(std::ranges::any_of(disks.parts, [](const f12::Part &part) {
          return part.kind == f12::PartKind::List && part.setting == f12::Setting::Drive && !part.words.empty();
        }),
        kName, "the Disks panel's list of drives names its rows");
  bool named = true;
  bool legends = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const f12::Group &group : panel.groups) {
      for (const f12::Control &control : group.controls) {
        named = named && NamedBeforeIt(LayoutShowing(panel, control), control);
      }
      legends = legends && (group.legend.empty() || group.controls.empty() ||
                            GroupBoxOf(LayoutShowing(panel, group.controls.front()), group.legend).width > 0.0F);
    }
  }
  Check(named, kName, "every reading and entry the structure names stands after its name");
  Check(legends, kName, "every legend of the structure stands over its group");
}

/** @brief The Network panel's labels and fields stand in columns, and its groups end on one edge. */
void TestNetworkColumns() {
  using f12::testing::BoxOf;
  const f12::PanelLayout &network = f12::LayoutOf(f12::PanelId::Network);
  const f12::Box name = BoxOf(network, f12::PartKind::Entry, f12::Setting::WifiName, -1);
  const f12::Box password = BoxOf(network, f12::PartKind::Entry, f12::Setting::WifiPassword, -1);
  const f12::Box country = BoxOf(network, f12::PartKind::Entry, f12::Setting::WifiCountry, -1);
  const f12::Box scan = ButtonBoxOf(network, f12::Action::ScanWifi);
  const f12::Box name_label = ColumnLabelOf(network, "Name");
  const f12::Box password_label = ColumnLabelOf(network, "Password");
  const f12::Box country_label = ColumnLabelOf(network, "Country");
  Check(SameColumn(name, password), kName, "the Wi-Fi Name and Password fields start and end at one x");
  Check(SameColumn(name_label, password_label) && Right(name_label) < name.left, kName,
        "Name and Password stand in one column of labels, ending on one line before their fields");
  Check(SameColumn(country, scan), kName, "the Wi-Fi Country field and Scan share their left and right edges");
  Check(country_label.width > 0.0F && Right(name) < country_label.left && Right(country_label) < country.left, kName,
        "Country stands between the Name field and its own, as a label of the column");
  Check(ReadingGapApart(RowOf({name_label, name, country_label, country}), RowOf({password_label, password, scan})), kName,
        "the Password row stands the kit's reading gap under the Name row");

  const f12::Box map = BoxOf(network, f12::PartKind::Map, f12::Setting::TimeZone, -1);
  const f12::Box city = BoxOf(network, f12::PartKind::PopUp, f12::Setting::TimeZone, -1);
  const f12::Box apply = BoxOf(network, f12::PartKind::Switch, f12::Setting::TimeZoneNextstep, -1);
  const f12::Box connection = GroupBoxOf(network, "Connection");
  const f12::Box time = GroupBoxOf(network, "Time Zone");
  const f12::Box wifi = GroupBoxOf(network, "Wi-Fi");
  Check(Holds(time, map) && Holds(time, city) && Holds(time, apply) && Under(connection, time) && Under(wifi, time), kName,
        "the Time Zone group, holding the map, the pop-up list and the switch, stands under Connection and Wi-Fi");
  Check(Same(map.left + (map.width / 2.0F), time.left + (time.width / 2.0F)) && Under(map, city) &&
            Same(city.top + (city.height / 2.0F), apply.top + (apply.height / 2.0F)) && Right(city) < apply.left,
        kName, "the map stands in the group's middle, the pop-up list under it and the switch in the pop-up list's row");
  Check(GroupsEndTogether(network), kName, "Connection ends on Wi-Fi's bottom edge");
  Check(NoteOf(network) == "Previously takes connection and time zone changes after it restarts.", kName,
        "the Network panel's note names what it still holds");
}

/// How far a row of buttons stands under what is above it, in rows: `19`,
/// the kit's margin above `.buttons` (`previously-admin/interface/nextstep.css`),
/// which `docs/f12-mockup/desk.html` names `--buttons-top` (#817).
constexpr float kButtonsTop = 19.0F;

/** @brief The Administration panel: Remote Control's switches beside Admin Password's entries, note and button. */
void TestAdministrationColumns() {
  using f12::testing::BoxOf;
  const f12::PanelLayout &administration = f12::LayoutOf(f12::PanelId::Administration);
  const f12::Box remote = GroupBoxOf(administration, "Remote Control");
  const f12::Box password = GroupBoxOf(administration, "Admin Password");
  Check(remote.width > 0.0F && password.width > 0.0F && SideBySide(remote, password) && Right(remote) <= password.left, kName,
        "Remote Control stands at the left and Admin Password beside it");
  const f12::Box web_ui = BoxOf(administration, f12::PartKind::Switch, f12::Setting::WebUi, -1);
  const f12::Box address = BoxOf(administration, f12::PartKind::Switch, f12::Setting::AdminAddress, -1);
  const f12::Box utcp = BoxOf(administration, f12::PartKind::Switch, f12::Setting::Utcp, -1);
  Check(Holds(remote, web_ui) && Holds(remote, address) && Holds(remote, utcp) && Under(web_ui, address) && Under(address, utcp) &&
            Same(web_ui.left, address.left) && Same(address.left, utcp.left),
        kName, "Activate Web UI, Show Address at Start and UTCP stand one under the other in Remote Control");
  const auto utcp_note = std::ranges::find_if(administration.parts, [](const f12::Part &part) {
    return part.kind == f12::PartKind::Note && part.setting == f12::Setting::Utcp;
  });
  Check(utcp_note != administration.parts.end() && Holds(remote, utcp_note->box) && Under(utcp, utcp_note->box) &&
            Same(utcp_note->box.left, utcp.left) && !utcp_note->text.empty() && !utcp_note->off_text.empty(),
        kName, "a note under UTCP, inside Remote Control, says what the switch opens, on and off (#818)");

  const f12::Box first = BoxOf(administration, f12::PartKind::Entry, f12::Setting::AdminPassword, -1);
  const f12::Box again = BoxOf(administration, f12::PartKind::Entry, f12::Setting::AdminPasswordAgain, -1);
  const f12::Box rule = BoxOf(administration, f12::PartKind::Note, f12::Setting::AdminPassword, -1);
  const f12::Box set = ButtonBoxOf(administration, f12::Action::SetAdminPassword);
  const f12::Box first_label = ColumnLabelOf(administration, "New Password");
  const f12::Box again_label = ColumnLabelOf(administration, "Repeat Password");
  Check(Holds(password, first) && Holds(password, again) && Holds(password, rule) && Holds(password, set), kName,
        "both entries, the note and the button stand in Admin Password");
  Check(SameColumn(first, again) && SameColumn(first_label, again_label) && Right(first_label) < first.left, kName,
        "New Password and Repeat Password stand in one column of labels before their fields, which share both edges");
  Check(Same(rule.left, first.left) && ReadingGapApart(first, rule) && ReadingGapApart(rule, RowOf({again_label, again})), kName,
        "the note stands under the first entry at its left edge, and the second entry under the note, a reading gap apart");
  Check(Same(Right(set), Right(again)) && Same(set.top - Bottom(again), kButtonsTop) && set.left > again.left, kName,
        "Set Password... stands under the second entry at its right, as far under it as the kit's row of buttons stands");
  Check(NoteOf(administration) ==
            "Web UI and address changes take effect after Previously restarts. UTCP and a new admin password take effect at once.",
        kName, "the panel's note says when each change takes effect");
  const auto rule_part = std::ranges::find_if(administration.parts, [](const f12::Part &part) {
    return part.kind == f12::PartKind::Note && part.setting == f12::Setting::AdminPassword;
  });
  Check(rule_part != administration.parts.end() && rule_part->text == "8 to 128 characters." && rule_part->off_text.empty(), kName,
        "the note under the first entry gives the password's rule");
}

/** @brief The Cooling panel: the fan's radio buttons and its three sliders, one under another, in the Fan group. */
void TestCoolingColumns() {
  using f12::testing::BoxOf;
  const f12::PanelLayout &cooling = f12::LayoutOf(f12::PanelId::Cooling);
  const f12::Box fan = GroupBoxOf(cooling, "Fan");
  const f12::Box hold = BoxOf(cooling, f12::PartKind::Radio, f12::Setting::Fan, 0);
  const f12::Box on_off = BoxOf(cooling, f12::PartKind::Radio, f12::Setting::Fan, 1);
  constexpr std::array kSliders{f12::Setting::FanTarget, f12::Setting::FanOnTemp, f12::Setting::FanOffTemp};
  bool held = Holds(fan, hold) && Holds(fan, on_off);
  f12::Box above = on_off;
  bool stacked = Under(hold, BoxOf(cooling, f12::PartKind::Slider, kSliders.front(), -1));
  for (const f12::Setting setting : kSliders) {
    const f12::Box slider = BoxOf(cooling, f12::PartKind::Slider, setting, -1);
    held = held && Holds(fan, slider) && Holds(fan, BoxOf(cooling, f12::PartKind::Figure, setting, -1));
    stacked = stacked && Under(above, slider);
    above = slider;
  }
  Check(held, kName, "Hold Temperature, On/Off, the three sliders and their figures stand in the Fan group");
  Check(stacked, kName, "Target stands under the radio buttons, On under Target and Off under On");
  Check(Inside(cooling.frame) && GroupsEndTogether(cooling), kName, "the Cooling panel stands inside the picture");
}

/**
 * @brief How many parts of a kind a layout has.
 * @param layout The layout.
 * @param kind The kind.
 * @return The count.
 */
std::ptrdiff_t CountOf(const f12::PanelLayout &layout, f12::PartKind kind) {
  return std::ranges::count_if(layout.parts, [&](const f12::Part &part) { return part.kind == kind; });
}

/// The height of a paragraph on one line, as the mockup measures it: `16`
/// rows, the kit's line height.
constexpr float kOneLine = 16.0F;

/** @brief A question and how many paragraphs it says, as the mockup has it. */
struct AskedLines {
  f12::Action action = f12::Action::None;  ///< What asks; none by default.
  long lines = 0;                          ///< Its paragraphs, a line each; `0` by default.
};

void TestQuestions() {
  // Restart NeXT and Eject say what is lost in a second paragraph, and Set
  // Admin Password says there who signs in again; Restart Previously and
  // Power Off say in one that NeXTSTEP shuts down first.
  constexpr std::array<AskedLines, 5> kAsked{{{.action = f12::Action::RestartNext, .lines = 2},
                                              {.action = f12::Action::RestartPreviously, .lines = 1},
                                              {.action = f12::Action::PowerOff, .lines = 1},
                                              {.action = f12::Action::Eject, .lines = 2},
                                              {.action = f12::Action::SetAdminPassword, .lines = 2}}};
  bool laid_out = true;
  for (const AskedLines &asked : kAsked) {
    const f12::PanelLayout &question = f12::QuestionLayout(asked.action);
    const auto count = [&](f12::PartKind kind) {
      return std::ranges::count_if(question.parts, [&](const f12::Part &part) { return part.kind == kind; });
    };
    const bool lines_one_each = std::ranges::all_of(question.parts, [](const f12::Part &part) {
      return part.kind != f12::PartKind::Line || part.box.height == kOneLine;
    });
    laid_out = laid_out && Inside(question.frame) && count(f12::PartKind::Icon) == 1 && count(f12::PartKind::Name) == 1 &&
               count(f12::PartKind::Pane) == 1 && count(f12::PartKind::Line) == asked.lines &&
               count(f12::PartKind::Button) == 2 && lines_one_each;
  }
  Check(laid_out, kName, "each question: icon, name, pane, its paragraphs of a line each, two buttons");
  const std::optional<f12::Question> restart = f12::QuestionFor(f12::Action::RestartNext);
  Check(restart && restart->action == f12::Action::RestartNext && restart->name == "Restart NeXT" &&
            restart->safe == f12::kCancel && restart->confirm == "Restart" && !restart->warning.empty() && !restart->returns,
        kName, "Restart NeXT asks first, in the mockup's words, Return pressing nothing");
  const std::optional<f12::Question> eject = f12::QuestionFor(f12::Action::Eject);
  Check(eject && eject->name == "Eject" && eject->confirm == "Eject" && !eject->text.empty() && !eject->warning.empty(),
        kName, "Eject asks first, as Previous's own dialogs do");
  const std::optional<f12::Question> restart_previously = f12::QuestionFor(f12::Action::RestartPreviously);
  Check(restart_previously && restart_previously->name == "Restart Previously" &&
            restart_previously->text == "NeXTSTEP shuts down first, then Previously restarts." &&
            restart_previously->warning.empty() && restart_previously->safe == f12::kCancel &&
            restart_previously->confirm == "Restart" && !restart_previously->returns,
        kName, "Restart Previously asks first, in the mockup's words, Return pressing nothing");
  const std::optional<f12::Question> power_off = f12::QuestionFor(f12::Action::PowerOff);
  Check(power_off && power_off->name == "Power Off" &&
            power_off->text == "NeXTSTEP shuts down first, then the Pi switches off." && power_off->warning.empty() &&
            power_off->safe == f12::kCancel && power_off->confirm == "Power Off" && !power_off->returns,
        kName, "Power Off asks first, in the mockup's words, Return pressing nothing");
  const std::optional<f12::Question> password = f12::QuestionFor(f12::Action::SetAdminPassword);
  Check(password && password->action == f12::Action::SetAdminPassword && password->name == "Set Admin Password" &&
            password->text == "The new password replaces the current admin password." &&
            password->warning == "Every browser has to sign in again." && password->safe == f12::kCancel &&
            password->confirm == "Set Password" && !password->returns,
        kName, "Set Password... asks first, in the approved words, Return pressing nothing");
  const f12::PanelLayout &differ = f12::QuestionLayout(f12::Action::AdminPasswordsDiffer);
  Check(Inside(differ.frame) && CountOf(differ, f12::PartKind::Icon) == 1 && CountOf(differ, f12::PartKind::Name) == 1 &&
            CountOf(differ, f12::PartKind::Pane) == 1 && CountOf(differ, f12::PartKind::Line) == 2 &&
            CountOf(differ, f12::PartKind::Button) == 1,
        kName, "Passwords Differ: icon, name, pane, two paragraphs and one button");
  const std::optional<f12::Question> alert = f12::QuestionFor(f12::Action::AdminPasswordsDiffer);
  Check(alert && alert->name == "Passwords Differ" && alert->text == "New Password and Repeat Password are not the same." &&
            alert->warning == "Type the new password into both again." && alert->safe.empty() && alert->confirm == "OK" &&
            alert->returns,
        kName, "Passwords Differ is an alert in the approved words, OK its only button, Return pressing it");
  Check(!f12::QuestionFor(f12::Action::Hide) && !f12::QuestionFor(f12::Action::InsertDisk) &&
            f12::QuestionLayout(f12::Action::Hide).parts.empty(),
        kName, "nothing else asks");
}

void TestChooser() {
  const f12::PanelLayout &insert = f12::ChooserLayout(f12::Action::InsertDisk);
  const auto icon = std::ranges::find(insert.parts, f12::PartKind::Icon, &f12::Part::kind);
  Check(Inside(insert.frame) && icon != insert.parts.end() && icon->text == "winchester" && CountOf(insert, f12::PartKind::Name) == 1 &&
            CountOf(insert, f12::PartKind::Subtitle) == 1 && CountOf(insert, f12::PartKind::Pane) == 1 &&
            CountOf(insert, f12::PartKind::Browser) == 1 && CountOf(insert, f12::PartKind::Button) == 2,
        kName, "Insert Disk...'s panel: the hard disk's icon, its name and the line under it, a browser and two buttons");
  const f12::Question words = f12::WordsOf(insert);
  Check(words.name == "Insert Disk" && words.safe == f12::kCancel && words.confirm == "Insert", kName, "in the mockup's words");
  const f12::PanelLayout &blank = f12::ChooserLayout(f12::Action::NewBlankDisk);
  Check(Inside(blank.frame) && CountOf(blank, f12::PartKind::Icon) == 1 && CountOf(blank, f12::PartKind::Name) == 1 &&
            CountOf(blank, f12::PartKind::Subtitle) == 1 && CountOf(blank, f12::PartKind::Pane) == 1 &&
            CountOf(blank, f12::PartKind::List) == 1 && CountOf(blank, f12::PartKind::Button) == 2,
        kName, "New Blank Disk...'s panel: its icon, its name and the line under it, a list of sizes and two buttons");
  const f12::Question blank_words = f12::ChooserFor(f12::Action::NewBlankDisk);
  Check(blank_words.name == "New Blank Disk" && blank_words.safe == f12::kCancel && blank_words.confirm == "Create" && blank_words.returns, kName,
        "in the mockup's words, Return pressing Create");
  Check(f12::ChoicesPartOf(insert) != nullptr && f12::ChoicesPartOf(insert)->kind == f12::PartKind::Browser && f12::ChoicesPartOf(blank) != nullptr &&
            f12::ChoicesPartOf(blank)->kind == f12::PartKind::List && f12::ChoicesPartOf(f12::ChooserLayout(f12::Action::Eject)) == nullptr,
        kName, "a chooser chooses in its browser or its list");
  Check(f12::ChoosesFromList(f12::Action::NewBlankDisk) && f12::ChoosesFromList(f12::Action::ChooseRom) &&
            !f12::ChoosesFromList(f12::Action::InsertDisk) && !f12::ChoosesFromList(f12::Action::Eject),
        kName, "only New Blank Disk... and Choose ROM... choose from a list");
  Check(f12::ChooserLayout(f12::Action::Eject).parts.empty() && f12::ChooserLayout(f12::Action::Hide).parts.empty(), kName,
        "no other button offers something to choose from");
}

void TestChooseRomMeasured() {
  const f12::PanelLayout &rom = f12::generated::kChooserChooseRom;
  const auto icon = std::ranges::find(rom.parts, f12::PartKind::Icon, &f12::Part::kind);
  const auto subtitle = std::ranges::find(rom.parts, f12::PartKind::Subtitle, &f12::Part::kind);
  Check(Inside(rom.frame) && icon != rom.parts.end() && icon->text == "nextstation" && subtitle != rom.parts.end() &&
            subtitle->text == "for the NeXTstation Turbo Color" && CountOf(rom, f12::PartKind::Pane) == 1 &&
            CountOf(rom, f12::PartKind::List) == 1 && CountOf(rom, f12::PartKind::Button) == 2,
        kName, "Choose ROM...'s panel as measured: the machine's picture, its name and the machine under it, a list and two buttons");
  const f12::Question words = f12::WordsOf(rom);
  Check(words.name == "Choose ROM" && words.safe == f12::kCancel && words.confirm == "Choose", kName, "in the mockup's words");
  const f12::Question chooser = f12::ChooserFor(f12::Action::ChooseRom);
  Check(&f12::ChooserLayout(f12::Action::ChooseRom) == &rom && chooser.confirm == "Choose" && chooser.returns, kName,
        "Choose ROM... asks in it, Return pressing Choose");
}

}  // namespace

/** @brief The Info panel shows the load as a chart and each core as a row of lamps, with as many lamps as the kit's script draws. */
void TestInfoLamps() {
  const f12::PanelLayout &info = f12::LayoutOf(f12::PanelId::Info);
  const auto lamps = [&info](f12::PartKind kind, f12::Setting setting) {
    const auto found = std::ranges::find_if(info.parts, [&](const f12::Part &part) { return part.kind == kind && part.setting == setting; });
    return found == info.parts.end() ? std::size_t{0} : found->boxes.size();
  };
  const auto row = static_cast<std::size_t>(prvsly::kit::kLedsInARow);
  Check(lamps(f12::PartKind::Leds, f12::Setting::Core0) == row && lamps(f12::PartKind::Leds, f12::Setting::Core1) == row &&
            lamps(f12::PartKind::Leds, f12::Setting::Core2) == row && lamps(f12::PartKind::Leds, f12::Setting::Core3) == row,
        kName, "each core is a row of kit::kLedsInARow lamps");
  Check(lamps(f12::PartKind::Chart, f12::Setting::LoadAverage) ==
            static_cast<std::size_t>(prvsly::kit::kChartColumns) * static_cast<std::size_t>(prvsly::kit::kChartLamps),
        kName, "the load is a chart of kit::kChartColumns columns of kit::kChartLamps lamps");
  Check(Has(info, f12::PartKind::Reading, f12::Setting::LoadAverage, -1), kName, "and its figures still stand under it");
}

int main() {
  TestPanels();
  TestInfoLamps();
  TestDimensionLayouts();
  TestShelf();
  TestMenu();
  TestControlsPlaced();
  TestWordsAreTheStructures();
  TestNetworkColumns();
  TestAdministrationColumns();
  TestCoolingColumns();
  TestGroupsEndTogether();
  TestBoostLayouts();
  TestQuestions();
  TestChooser();
  TestChooseRomMeasured();
  return prvsly::test::Finish();
}
