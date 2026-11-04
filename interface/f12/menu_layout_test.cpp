//
// menu_layout_test.cpp
//
// Tests where the F12 menu's parts stand (interface/f12/menu_layout.hpp)
// against its structure (interface/f12/menu_structure.hpp): every panel laid
// out under its own title inside the picture, and every control of the
// structure given a place, each radio button for its option and each button
// for its action, so a control the mockup lost or a key it misspells fails
// here rather than leaving a gap on the screen; and the questions asked
// first, each laid out with the mockup's words.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_layout.hpp"

#include "interface/f12/menu_structure.hpp"

#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "f12 menu layout";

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
      for (std::size_t option = 0; option < control.options.size(); option++) {
        if (!Has(layout, f12::PartKind::Radio, control.setting, static_cast<int>(option))) {
          return false;
        }
      }
      return true;
    case f12::Kind::Switch:
      return Has(layout, f12::PartKind::Switch, control.setting, -1);
    case f12::Kind::Slider:
      return Has(layout, f12::PartKind::Slider, control.setting, -1) &&
             Has(layout, f12::PartKind::Figure, control.setting, -1);
    case f12::Kind::Cells:
      return Has(layout, f12::PartKind::Cells, control.setting, -1);
    case f12::Kind::List:
      return Has(layout, f12::PartKind::List, control.setting, -1);
    case f12::Kind::Entry:
      return Has(layout, f12::PartKind::Entry, control.setting, -1);
    case f12::Kind::Reading:
    case f12::Kind::Stepper:
      return Has(layout, f12::PartKind::Reading, control.setting, -1) ||
             Has(layout, f12::PartKind::Portrait, control.setting, -1);
  }
  return false;
}

void TestPanels() {
  bool titled = true;
  bool inside = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const bool other_drive : {false, true}) {
      const f12::PanelLayout &layout = f12::LayoutOf(panel.id, other_drive);
      titled = titled && layout.title == panel.title;
      inside = inside && Inside(layout.frame) &&
               std::ranges::all_of(layout.parts, [](const f12::Part &part) { return Inside(part.box); });
    }
  }
  Check(titled, kName, "each panel under its own title");
  Check(inside, kName, "every panel and every part inside the 800 by 600 picture");
  Check(&f12::LayoutOf(f12::PanelId::Disks, true) != &f12::LayoutOf(f12::PanelId::Disks, false) &&
            &f12::LayoutOf(f12::PanelId::Info, true) == &f12::LayoutOf(f12::PanelId::Info, false),
        kName, "only the Disks panel stands otherwise for an optical or floppy drive");
}

void TestMenu() {
  Check(Inside(f12::MenuFrame()) && f12::MenuEntryBoxes().size() == f12::Entries().size() &&
            std::ranges::all_of(f12::MenuEntryBoxes(), Inside),
        kName, "the menu and a row for each of its entries");
  const f12::Box panel = f12::LayoutOf(f12::PanelId::Info, false).frame;
  Check(f12::MenuFrame().left + f12::MenuFrame().width <= panel.left, kName, "the panels stand right of the menu");
}

void TestControlsPlaced() {
  bool placed = true;
  for (const f12::Panel &panel : f12::Panels()) {
    for (const f12::Group &group : panel.groups) {
      for (const f12::Control &control : group.controls) {
        // A drive's kinds stand only where a SCSI target is chosen, its
        // connection only where another drive is.
        const bool other_drive = control.shown == f12::Shown::OtherDrive;
        placed = placed && Placed(f12::LayoutOf(panel.id, other_drive), control);
      }
    }
    for (const f12::Control &button : panel.buttons) {
      placed = placed && HasButton(f12::LayoutOf(panel.id, false), button.action);
    }
  }
  Check(placed, kName, "every control of every panel has its place");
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
  // Restart NeXT and Eject say what is lost in a second paragraph; Restart
  // Previously and Power Off say in one that NeXTSTEP shuts down first.
  constexpr std::array<AskedLines, 4> kAsked{{{.action = f12::Action::RestartNext, .lines = 2},
                                              {.action = f12::Action::RestartPreviously, .lines = 1},
                                              {.action = f12::Action::PowerOff, .lines = 1},
                                              {.action = f12::Action::Eject, .lines = 2}}};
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
  Check(!f12::QuestionFor(f12::Action::Hide) && !f12::QuestionFor(f12::Action::InsertDisk) &&
            f12::QuestionLayout(f12::Action::Hide).parts.empty(),
        kName, "nothing else asks");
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
  Check(f12::ChoosesFromList(f12::Action::NewBlankDisk) && !f12::ChoosesFromList(f12::Action::InsertDisk) && !f12::ChoosesFromList(f12::Action::Eject), kName,
        "only New Blank Disk... chooses from a list");
  Check(f12::ChooserLayout(f12::Action::Eject).parts.empty() && f12::ChooserLayout(f12::Action::Hide).parts.empty(), kName,
        "no other button offers something to choose from");
}

}  // namespace

int main() {
  TestPanels();
  TestMenu();
  TestControlsPlaced();
  TestQuestions();
  TestChooser();
  return prvsly::test::Finish();
}
