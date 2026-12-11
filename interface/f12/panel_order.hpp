/**
 * @file panel_order.hpp
 * @brief Which of the Control Board's panels are open, from the front one back,
 *        and which entry of the menu each one selects.
 *
 * Several panels stand open at once, as windows do on the NeXTSTEP Workspace,
 * and overlap. The one in front is the key window: the keyboard's input goes
 * to it, its title bar is drawn as a key window's, and the menu's selection is
 * its entry (`EntryOf()`). Choosing an entry or clicking into a panel behind
 * brings that panel to the front (`PanelOrder::Raise()`), and closing the key
 * window makes the next one in front the key window (`PanelOrder::Close()`).
 * The menu's input keeps the order (`menu_input.hpp`), the picture draws the
 * panels from the back (`menu_picture.hpp`), and a click finds the front one
 * under the pointer (`menu_target.hpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_PANEL_ORDER_HPP_
#define PRVSLY_INTERFACE_F12_PANEL_ORDER_HPP_

#include "interface/f12/menu_structure.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::f12 {

/** @brief The open panels, the front one first. */
class PanelOrder {
public:
  /**
   * @brief The key window.
   * @return The panel in front; none while no panel is open, as at the start.
   */
  [[nodiscard]] std::optional<PanelId> Key() const;

  /**
   * @brief Whether a panel is open.
   * @param panel The panel, any.
   * @return `true` where it stands anywhere in the order.
   */
  [[nodiscard]] bool IsOpen(PanelId panel) const;

  /**
   * @brief The open panels.
   * @return Them, the key window first and the one furthest back last; none
   *         at the start.
   */
  [[nodiscard]] std::span<const PanelId> FrontToBack() const { return std::span{m_Panels}.first(m_nCount); }

  /**
   * @brief Opens a panel in front, or brings an open one there, which makes
   *        it the key window; the others keep their order behind it.
   * @param panel The panel, any.
   * @return `true` where the order changed; `false` where the panel was the
   *         key window already.
   */
  bool Raise(PanelId panel);

  /**
   * @brief Closes a panel; the others keep their order.
   * @param panel The panel, any.
   * @return `true` where it was open; `false` otherwise, which changes
   *         nothing.
   */
  bool Close(PanelId panel);

private:
  /// The open panels, the first `m_nCount` of them, the key window first;
  /// none at the start.
  std::array<PanelId, kPanelCount> m_Panels{};
  /// How many are open, from `0` to `kPanelCount`; `0` at the start.
  std::size_t m_nCount = 0;
};

/**
 * @brief The menu's entry that opens a panel, which the menu selects while
 *        the panel is the key window.
 * @param panel The panel, any.
 * @return Its entry's index in `Entries()`, from `0`.
 */
[[nodiscard]] int EntryOf(PanelId panel);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_PANEL_ORDER_HPP_
