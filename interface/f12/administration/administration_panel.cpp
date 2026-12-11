/**
 * @file administration_panel.cpp
 * @brief The Administration panel beyond its values: see `administration_panel.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/administration/administration_panel.hpp"

#include "core/settings/settings.h"
#include "host/admin.h"
#include "host/log.h"
#include "host/settings.h"
#include "interface/admin-frame/start_guard.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/menu_structure.hpp"

namespace prvsly::f12 {

void AdministrationPanel::Show(MenuValues &values) {
  // The counter is read from the card only where the admin is wanted, since
  // it keeps nothing off otherwise.
  const bool admin_on = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN, nullptr), PRVSLY_SETTING_ADMIN_DEFAULT);
  ShowAdministrationSettings({.web_ui = admin_on,
                              .admin_held_off = admin_on && admin::HeldOffByStarts(admin_on, prvsly_admin_starts()),
                              .admin_address = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN_ADDRESS, nullptr),
                                                                 PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT),
                              .utcp = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_UTCP, nullptr), PRVSLY_SETTING_UTCP_DEFAULT)},
                             values);
  m_bWebUiShown = values.On(Setting::WebUi);
}

void AdministrationPanel::Write(const MenuValues &values) const {
  if (AdminStartsToReset(m_bWebUiShown, values) && prvsly_admin_reset_starts() == 0) {
    prvsly_log("Control Board: " PRVSLY_ADMIN_STARTS_FILE " could not be written");
  }
}

}  // namespace prvsly::f12
