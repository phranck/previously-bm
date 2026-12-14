/**
 * @file desktop_admin.cpp
 * @brief The admin on the desktop: see `desktop_admin.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/admin/desktop_admin.hpp"

#include "host/system.h"
#include "interface/admin-crypto/scrypt.hpp"

#include <utility>

namespace prvsly::desktop {

DesktopAdmin::DesktopAdmin(std::string config_path, admin::LogSink &log, admin::RequestDeadlines deadlines, crypto::ScryptCost cost)
    : m_Platform(std::move(config_path)),
      m_Workspace(admin::PasswordWorkspaceBytes(cost)),
      m_Password(m_File, m_Workspace, nullptr, cost),
      m_FolderParts{&m_Disks},
      m_Software(m_SoftwareStore, m_DiscStore, &m_Disks, {.log = &log}),
      m_AfterParts{&m_Software},
      m_Configuration(m_MachineStore, m_FolderParts, &m_Disks, m_AfterParts, &m_Emulator, PRVSLY_DESKTOP_ARM_MEGAHERTZ),
      m_StatusParts{&m_EmulatorRoutes, &m_Configuration, &m_Capabilities},
      m_Machine(m_Platform, m_StatusParts),
      m_EmulatorRoutes(m_Emulator, m_Pictures, m_Machine, nullptr),
      m_Pi(m_Platform, m_Board),
      m_Activity(m_Platform, m_Board),
      m_Disks(m_DiskStore, m_Platform, m_Machine, m_Capabilities),
      m_Listed(m_ListedStore),
      m_DimensionRom(m_ListedStore, m_RomBodies),
      m_Update(m_Platform, m_UpdateChoice, {}),
      m_RouteSets{&m_Machine, &m_Configuration, &m_Software, &m_EmulatorRoutes, &m_Pi, &m_Activity, &m_Disks, &m_Listed, &m_DimensionRom, &m_Update},
      m_Capabilities(m_RouteSets),
      m_Frame(m_Platform, &m_Password, m_Sessions, m_Attempts, m_RouteSets),
      m_Server(m_Frame, log, deadlines) {}

}  // namespace prvsly::desktop
