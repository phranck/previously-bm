/**
 * @file settings_store.cpp
 * @brief The settings of a machine: see `settings_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/settings_store.hpp"

#include "core/settings/settings.h"

namespace prvsly {

std::size_t SettingsStore::LoadCommandLine(std::string_view text) { return ReadCommandLine(text, m_CommandLine); }

std::size_t SettingsStore::LoadFile(std::string_view text) { return ReadSettingsFile(text, m_File); }

std::size_t SettingsStore::SaveFile(std::span<char> out) const { return WriteSettingsFile(m_File, out); }

const char *SettingsStore::Text(std::string_view key, const char *fallback) const {
  const char *value = FindSetting(m_File, m_CommandLine, key);
  return value != nullptr ? value : fallback;
}

int SettingsStore::Integer(std::string_view key, int fallback) const {
  return ParseSettingInteger(FindSetting(m_File, m_CommandLine, key), fallback);
}

double SettingsStore::Real(std::string_view key, double fallback) const {
  return ParseSettingReal(FindSetting(m_File, m_CommandLine, key), fallback);
}

bool SettingsStore::On(std::string_view key, bool fallback) const {
  return prvsly_setting_on(FindSetting(m_File, m_CommandLine, key), fallback);
}

bool SettingsStore::Set(std::string_view key, std::string_view value) { return m_File.Set(key, value); }

}  // namespace prvsly
