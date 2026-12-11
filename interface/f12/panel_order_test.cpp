//
// panel_order_test.cpp
//
// Tests the order of the Control Board's open panels
// (interface/f12/panel_order.hpp): none open at the start, a panel opened in
// front as the key window, an open one brought to the front with the others
// keeping their order, the key window closed and the next one in front taking
// its place, a panel behind closed with the key window staying, and each
// panel's entry of the menu.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/panel_order.hpp"

#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "f12 panel order";

/**
 * @brief Whether the open panels stand in an order.
 * @param order The order.
 * @param expected The panels, the front one first.
 * @return `true` where they are the same, in the same order.
 */
bool Holds(const f12::PanelOrder &order, std::span<const f12::PanelId> expected) {
  return std::ranges::equal(order.FrontToBack(), expected);
}

void TestEmpty() {
  const f12::PanelOrder order;
  Check(!order.Key() && order.FrontToBack().empty() && !order.IsOpen(f12::PanelId::Info), kName, "no panel is open at the start");
}

void TestRaise() {
  f12::PanelOrder order;
  Check(order.Raise(f12::PanelId::Disks) && order.Key() == f12::PanelId::Disks && order.IsOpen(f12::PanelId::Disks), kName,
        "a panel opens in front as the key window");
  Check(order.Raise(f12::PanelId::Machine) && order.Key() == f12::PanelId::Machine, kName, "a second opens in front of it");
  order.Raise(f12::PanelId::Sound);
  constexpr std::array kThree{f12::PanelId::Sound, f12::PanelId::Machine, f12::PanelId::Disks};
  Check(Holds(order, kThree), kName, "the panels stand from the last opened back to the first");
  Check(!order.Raise(f12::PanelId::Sound) && Holds(order, kThree), kName, "the key window raised again changes nothing");
  Check(order.Raise(f12::PanelId::Disks) && order.Key() == f12::PanelId::Disks, kName, "a panel behind comes to the front as the key window");
  constexpr std::array kRaised{f12::PanelId::Disks, f12::PanelId::Sound, f12::PanelId::Machine};
  Check(Holds(order, kRaised), kName, "and the others keep their order behind it");
}

void TestClose() {
  f12::PanelOrder order;
  order.Raise(f12::PanelId::Info);
  order.Raise(f12::PanelId::Network);
  order.Raise(f12::PanelId::Startup);
  Check(order.Close(f12::PanelId::Startup) && order.Key() == f12::PanelId::Network && !order.IsOpen(f12::PanelId::Startup), kName,
        "the key window closed, the next one in front becomes the key window");
  order.Raise(f12::PanelId::Startup);
  Check(order.Close(f12::PanelId::Network) && order.Key() == f12::PanelId::Startup, kName,
        "a panel behind closed, the key window stays");
  constexpr std::array kLeft{f12::PanelId::Startup, f12::PanelId::Info};
  Check(Holds(order, kLeft) && !order.Close(f12::PanelId::Network) && Holds(order, kLeft), kName,
        "and a panel not open closes nothing");
  order.Close(f12::PanelId::Startup);
  order.Close(f12::PanelId::Info);
  Check(!order.Key() && order.FrontToBack().empty(), kName, "once the last closes none is open");
}

void TestEveryPanel() {
  f12::PanelOrder order;
  for (std::size_t index = 0; index < f12::kPanelCount; ++index) {
    order.Raise(static_cast<f12::PanelId>(index));
  }
  Check(order.FrontToBack().size() == f12::kPanelCount && order.Key() == f12::PanelId::Cooling, kName, "every panel can be open at once");
}

void TestEntries() {
  bool each = true;
  for (std::size_t index = 0; index < f12::kPanelCount; ++index) {
    const auto panel = static_cast<f12::PanelId>(index);
    each = each && prvsly::At(f12::Entries(), static_cast<std::size_t>(f12::EntryOf(panel))).opens == panel;
  }
  Check(each, kName, "each panel's entry is the one that opens it");
}

}  // namespace

int main() {
  TestEmpty();
  TestRaise();
  TestClose();
  TestEveryPanel();
  TestEntries();
  return prvsly::test::Finish();
}
