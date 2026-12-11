/**
 * @file administration_panel.hpp
 * @brief The Control Board's Administration panel beyond its values: its switches
 *        as the menu opened, and the HTTP admin's start counter it resets as
 *        the menu closes.
 *
 * The menu's turn (`interface/f12/front/menu_front.cpp`) holds one
 * `AdministrationPanel` from one opening to the next. It shows the panel's
 * switches as the menu opens (`AdministrationPanel::Show()`) and has it reset
 * the start counter once the menu has closed (`AdministrationPanel::Write()`).
 * The switches' settings themselves, `admin`, `admin_address` and `utcp`, are
 * saved by the menu's turn as each changes. The values, and what they mean,
 * are `interface/f12/menu_settings.hpp`'s; the admin password's request is the
 * menu's turn's as well. Only the emulator's thread touches it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_ADMINISTRATION_ADMINISTRATION_PANEL_HPP_
#define PRVSLY_INTERFACE_F12_ADMINISTRATION_ADMINISTRATION_PANEL_HPP_

#include "interface/f12/menu_values.hpp"

namespace prvsly::f12 {

/** @brief What the Administration panel keeps besides its values, and what it does with the start counter. */
class AdministrationPanel {
public:
  /**
   * @brief Fills the panel's switches as the menu opens: the web UI, its
   *        address at each start and UTCP from Previously's own settings, the
   *        web UI off while the HTTP admin's start counter keeps the admin
   *        off, which is read only where the admin is wanted.
   * @param values Where they go (`ShowAdministrationSettings()`).
   */
  void Show(MenuValues &values);

  /**
   * @brief Resets the HTTP admin's start counter as the menu closes, where
   *        the web UI's switch was off as the menu opened and is on now
   *        (`AdminStartsToReset()`), so an admin the counter kept off starts
   *        again after Previously restarts. The log hears of a counter the
   *        card did not take.
   * @param values The values, as the menu leaves them.
   */
  void Write(const MenuValues &values) const;

private:
  bool m_bWebUiShown = false;  ///< Whether the web UI's switch was on as the menu opened, for `AdminStartsToReset()`; off at the start.
};

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_ADMINISTRATION_ADMINISTRATION_PANEL_HPP_
