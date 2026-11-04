/**
 * @file desktop_settings.cpp
 * @brief The desktop simulator's settings: see `desktop_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/settings/desktop_settings.hpp"

#include <cstdio>
#include <fstream>
#include <utility>

namespace prvsly::desktop {

namespace {

/// What the new file is called while `Save()` writes it, after the file's
/// own path: `".new"`, so `previously.cfg` is written as
/// `previously.cfg.new` first. `Save()` removes it again when its write
/// fails, and `Load()` never reads it.
constexpr std::string_view kNewSuffix = ".new";

}  // namespace

SettingsLeftOut DesktopSettings::Load(std::string_view command_line, std::string path) {
  m_Path = std::move(path);
  SettingsLeftOut left_out{.command_line = LoadCommandLine(command_line)};
  std::ifstream file(m_Path, std::ios::binary);
  if (!file) {
    return left_out;
  }
  file.read(m_Buffer.data(), static_cast<std::streamsize>(m_Buffer.size()));
  left_out.file = LoadFile(std::string_view{m_Buffer.data(), static_cast<std::size_t>(file.gcount())});
  return left_out;
}

bool DesktopSettings::Save() {
  if (m_Path.empty()) {
    return false;
  }
  const std::size_t length = SaveFile(m_Buffer);
  const std::string new_path = m_Path + std::string{kNewSuffix};
  if (length == 0) {
    return false;
  }
  std::ofstream file(new_path, std::ios::binary | std::ios::trunc);
  file.write(m_Buffer.data(), static_cast<std::streamsize>(length));
  file.close();
  if (file.fail()) {
    static_cast<void>(std::remove(new_path.c_str()));  // a broken new file is never read: the old one is still there
    return false;
  }
  // rename() puts the new file in the old one's place in one step.
  return std::rename(new_path.c_str(), m_Path.c_str()) == 0;
}

}  // namespace prvsly::desktop
