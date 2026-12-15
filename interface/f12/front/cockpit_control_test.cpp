/**
 * @file cockpit_control_test.cpp
 * @brief Drive the F12 model with an isolated mounted layout and local input.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "interface/f12/front/cockpit_control.hpp"
#include "core/testing/check.hpp"

int main() {
  using namespace prvsly;
  using namespace prvsly::f12;
  using Command = cockpit::Action;
  using test::Check;
  constexpr auto name = "Cockpit control";
  MenuValues values;
  MenuInput input(values);
  machine::Drives drives{};
  drives.at(0).inserted = true;
  card::mounted_device = card::Device::EmbeddedMmc;
  const emmc::Plan original{29824 * emmc::unit, 3584 * emmc::unit};
  emmc::medium.layout = {emmc::State::Available, original};
  values.SetChoice(Setting::EmmcSize, 2);
  values.SetChoice(Setting::EmmcCount, 2);
  cockpit::Channel channel;
  channel.Publish({.storage = cockpit::MountedStorage()});
  Check(!channel.Take() && channel.Read().view.storage.free == 26240, name, "mounted geometry before first open");
  const auto draw = [&](bool local = false) {
    MenuTexts texts;
    EmmcPreview preview;
    if (input.Windows().IsOpen(PanelId::Emmc)) preview.Show(values, drives, texts);
    channel.Publish(CockpitView(input, values, preview), local);
  };
  const auto act = [&](Command command) {
    const auto revision = channel.Read().revision;
    Check(channel.Post(revision, command) && !channel.Post(revision, command), name, "one pending action");
    Check(channel.Take() == command && !channel.Take(), name, "consumed once");
    if (command == Command::Open) {
      input.Open();
    } else {
      const auto outcome = Operate(command, input, values);
      Check(outcome.kind != Outcome::Kind::Act, name, "no irreversible outcome");
      if (outcome.kind == Outcome::Kind::Leave) {
        channel.Publish();
        return;
      }
    }
    draw();
    Check(channel.Read().applied == revision && !channel.Post(revision, command), name, "old revision rejected");
  };
  act(Command::Open);
  act(Command::Next);
  act(Command::Confirm);
  Check(channel.Read().view.panel == "Info", name, "confirm opens only a panel");
  act(Command::Cancel);
  act(Command::Emmc);
  for (const auto mode : {Command::Images, Command::Single, Command::Multiple}) {
    act(mode);
    const auto before = channel.Read().view;
    Check(before.offered && before.mode == cockpit::names.at(static_cast<unsigned>(mode)) &&
          before.storage.capacity == 29824 && before.storage.boot == 3584 && before.storage.free == 26240,
          name, "real offer and mounted readings");
    Check(before.used == (mode == Command::Images ? 26240U : mode == Command::Single ? 2048U : 8189U), name, "extent");
    act(Command::Preview);
    const auto question = channel.Read();
    Check(question.view.dialog == "emmc" && question.view.focus == "cancel" && question.view.targets == before.targets &&
          !channel.Post(question.revision, Command::Confirm) && !channel.Post(question.revision, Command::Close),
          name, "Cancel alone is offered");
    act(Command::Cancel);
    Check(!input.Asking() && !emmc::medium.confirmed && emmc::medium.layout.plan == original &&
          channel.Read().view.storage.free == before.storage.free, name, "Cancel leaves storage untouched");
  }
  act(Command::Smaller);
  act(Command::Fewer);
  Check(channel.Read().view.used == 3073, name, "size and count use the local controls");
  act(Command::More);
  act(Command::Larger);
  act(Command::Cancel);
  act(Command::Close);
  act(Command::Open);
  act(Command::Emmc);
  act(Command::Preview);
  const auto stale = channel.Read().revision;
  Check(channel.Post(stale, Command::Cancel), name, "queued before local interaction");
  static_cast<void>(input.Key({.usage = PRVSLY_USAGE_TAB}));
  draw(true);
  Check(!channel.Take() && !channel.Read().remote && channel.Read().applied != stale &&
        !channel.Post(channel.Read().revision, Command::Cancel) && input.ActingFocused(), name, "local user has priority");
  Check(Operate(Command::Confirm, input, values).kind == Outcome::Kind::None && input.Asking(), name, "no acting answer");
  static_cast<void>(input.Key({.usage = PRVSLY_USAGE_ESCAPE}));
  channel.Publish();
  input.Open();
  draw();
  Check(!channel.Post(channel.Read().revision, Command::Close), name, "local opening cannot be taken over");
  channel.Publish();
  Check(channel.Post(channel.Read().revision, Command::Open), name, "queued while enabled");
  SetUtcpOpen(false);
  Check(!channel.Take() && !channel.Read().pending, name, "disabled before dispatch");
  const emmc::Plan exact{4097 * emmc::unit, 3584 * emmc::unit, 512, 2};
  for (const auto state : {emmc::State::Ready, emmc::State::Interrupted}) {
    emmc::medium.layout = {state, exact};
    MenuTexts texts;
    EmmcPreview preview;
    preview.Show(values, drives, texts);
    const auto view = CockpitView(input, values, preview);
    Check(view.storage.free == view.used && view.used == (state == emmc::State::Ready ? 0U : 513U) &&
          !view.actions.at(static_cast<unsigned>(Command::Preview)), name, "exact fit has zero remaining and no remote recovery");
  }
  return test::Finish();
}
