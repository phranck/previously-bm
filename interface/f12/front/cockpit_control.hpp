/**
 * @file cockpit_control.hpp
 * @brief Translate the actual F12 frame and a closed set of safe operations.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_INTERFACE_F12_FRONT_COCKPIT_CONTROL_HPP_
#define PRVSLY_INTERFACE_F12_FRONT_COCKPIT_CONTROL_HPP_

#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "core/storage/boot_medium.hpp"
#include "emulator/previous/machine/cockpit.hpp"
#include "interface/f12/front/emmc_panel.hpp"
#include "interface/f12/menu_input.hpp"

namespace prvsly::f12 {
/// Mounted layout, as distinct from the pending preview.
/// @return Storage figures in the same whole MiB as the panel.
inline cockpit::Storage MountedStorage() {
  if (card::mounted_device != card::Device::EmbeddedMmc) {
    return {};
  }
  const auto &layout = emmc::medium.layout;
  constexpr std::array<std::string_view, 5> states{"unsafe", "available", "full", "interrupted", "ready"};
  cockpit::Storage storage{.state = states.at(static_cast<unsigned>(layout.state))};
  if (layout.state != emmc::State::Unsafe) {
    const auto &plan = layout.plan;
    storage.capacity = plan.capacity / emmc::unit;
    storage.boot = plan.start / emmc::unit;
    storage.free = (plan.capacity - plan.start) / emmc::unit;
    if (layout.state == emmc::State::Ready) {
      storage.free -= plan.Partition().length / emmc::unit;
      storage.allocated = plan.targets;
    }
  }
  storage.confirmed = emmc::medium.confirmed.has_value();
  return storage;
}

/// Describe the exact proposal used to draw the panel.
/// @param view Destination.
/// @param values Choices after validation.
/// @param preview The current frame's offer.
inline void DescribeOffer(cockpit::View &view, const MenuValues &values, const EmmcPreview &preview) {
  constexpr std::array<std::string_view, 3> modes{"images", "single", "multiple"};
  const auto mode = static_cast<unsigned>(values.Choice(Setting::EmmcMode));
  view.mode = modes.at(mode);
  if (preview.plan) {
    view.offered = true;
    view.used = preview.plan->Partition().length / emmc::unit;
    view.targets = preview.plan->targets;
    view.disk = preview.plan->disk;
  }
  if (view.storage.state != "available" || view.storage.confirmed || !view.dialog.empty()) {
    return;
  }
  using Command = cockpit::Action;
  view.Allow(Command::Images);
  view.Allow(Command::Single);
  view.Allow(Command::Multiple);
  if (mode != 0) {
    const auto size = static_cast<unsigned>(values.Choice(Setting::EmmcSize));
    if (size > 0) view.Allow(Command::Smaller);
    if (size + 1 < emmc::sizes.size()) view.Allow(Command::Larger);
  }
  if (mode == 2) {
    const auto count = values.Choice(Setting::EmmcCount);
    if (count > 0) view.Allow(Command::Fewer);
    if (count + 1 < values.Rows(Setting::EmmcCount)) view.Allow(Command::More);
  }
  if (preview.plan) view.Allow(Command::Preview);
}

/// Publish only static UI labels and the validated eMMC selection.
/// @param input Local focus and windows.
/// @param values Current values.
/// @param preview The offer drawn on this frame.
/// @return A copy safe for the admin core.
inline cockpit::View CockpitView(const MenuInput &input, const MenuValues &values, const EmmcPreview &preview) {
  using Command = cockpit::Action;
  cockpit::View view{.open = true, .storage = MountedStorage()};
  const auto panel = input.KeyPanel();
  if (panel) {
    view.panel = PanelOf(*panel).title;
    const auto controls = FocusableOf(PanelOf(*panel), values);
    static_assert(kMaxFocusable <= view.controls.size());
    for (std::size_t i = 0; i < controls.count; ++i) {
      const auto *control = controls.controls.at(i);
      const auto label = control->setting == Setting::EmmcMode ? "Mode" :
                         control->label.empty() ? "Choice" : control->label;
      view.controls.at(i) = label;
      if (control == input.Focused()) view.focus = label;
    }
  }
  if (input.Lit() >= 0) {
    const auto &entry = At(Entries(), static_cast<unsigned>(input.Lit()));
    view.selection = entry.label;
    if (input.Where() == Place::Menu && entry.opens) view.Allow(Command::Confirm);
  }
  if (input.Asking()) {
    view.dialog = input.Asking() == Action::ApplyEmmc ? "emmc" : "question";
    view.focus = input.ActingFocused() ? "confirm" : "cancel";
  } else if (input.Choosing()) {
    view.dialog = "chooser";
    view.focus = input.ChooserAt() == ChooserFocus::Choices ? "choices" :
                 input.ChooserAt() == ChooserFocus::Cancel ? "cancel" : "confirm";
  } else if (input.PopUp()) {
    view.dialog = "popup";
  }
  if (panel == PanelId::Emmc) DescribeOffer(view, values, preview);
  if (!view.dialog.empty()) {
    view.actions.fill(false);
    view.Allow(Command::Cancel);
    return view;
  }
  view.Allow(Command::Close);
  if (view.storage.state != "absent") view.Allow(Command::Emmc);
  if (input.Where() == Place::Panel) {
    view.Allow(Command::Menu);
    view.Allow(Command::Cancel);
  } else {
    view.focus = "menu";
  }
  if (input.Where() == Place::Menu || input.Focused()) {
    view.Allow(Command::Next);
    view.Allow(Command::Previous);
  }
  return view;
}

/// Dispatch only prevalidated operations through MenuInput. No acting answer.
/// @param command Operation reserved on this frame.
/// @param input Local F12 state.
/// @param values Current choices.
/// @return Same outcome as local input.
inline Outcome Operate(cockpit::Action command, MenuInput &input, const MenuValues &values) {
  using Command = cockpit::Action;
  const auto choose = [&](Setting setting, int option) {
    return input.Click({.kind = Target::Kind::Control, .control = ControlOf(PanelId::Emmc, setting), .option = option});
  };
  if (input.Asking() || input.Choosing() || input.PopUp()) {
    return command == Command::Cancel ? input.Key({.usage = PRVSLY_USAGE_ESCAPE}) : Outcome{};
  }
  switch (command) {
    case Command::Open: return {};
    case Command::Close: return input.Key({.usage = PRVSLY_USAGE_F12});
    case Command::Menu: return input.Key({.usage = PRVSLY_USAGE_F10});
    case Command::Cancel: return input.Key({.usage = PRVSLY_USAGE_ESCAPE});
    case Command::Next:
    case Command::Previous:
      if (input.Where() == Place::Menu) {
        return input.Key({.usage = static_cast<unsigned>(command == Command::Next ? PRVSLY_USAGE_DOWN : PRVSLY_USAGE_UP)});
      }
      return input.Key({.usage = PRVSLY_USAGE_TAB, .modifiers = command == Command::Next ? 0U : PRVSLY_MODIFIER_LEFT_SHIFT});
    case Command::Confirm:
      if (input.Where() == Place::Menu && input.Lit() >= 0 && At(Entries(), static_cast<unsigned>(input.Lit())).opens) {
        return input.Key({.usage = PRVSLY_USAGE_RETURN});
      }
      return {};
    case Command::Emmc:
      return input.Click({.kind = Target::Kind::Entry, .entry = EntryOf(PanelId::Emmc)});
    case Command::Images: return choose(Setting::EmmcMode, 0);
    case Command::Single: return choose(Setting::EmmcMode, 1);
    case Command::Multiple: return choose(Setting::EmmcMode, 2);
    case Command::Smaller:
    case Command::Larger:
      return choose(Setting::EmmcSize, values.Choice(Setting::EmmcSize) + (command == Command::Smaller ? -1 : 1));
    case Command::Fewer:
    case Command::More:
      return choose(Setting::EmmcCount, values.Choice(Setting::EmmcCount) + (command == Command::Fewer ? -1 : 1));
    case Command::Preview:
      return input.Click({.kind = Target::Kind::Control, .control = ButtonOf(PanelId::Emmc, Action::ApplyEmmc)});
  }
  return {};
}
} // namespace prvsly::f12
#endif
