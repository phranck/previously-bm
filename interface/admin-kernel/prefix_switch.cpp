/**
 * @file prefix_switch.cpp
 * @brief `config.txt`'s prefix line as the switch: see `prefix_switch.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/prefix_switch.hpp"

namespace prvsly::admin {

std::optional<std::string_view> PrefixSwitch::ReadConfig() { return m_pFiles->ReadWhole(kConfigPath, m_Read); }

PrefixState PrefixSwitch::State() {
  const std::optional<std::string_view> config = ReadConfig();
  if (!config) {
    return PrefixState::kUnreadable;
  }
  const std::optional<std::string_view> prefix = OsPrefixOf(*config);
  if (!prefix) {
    return PrefixState::kNone;
  }
  if (!BootFolder(*config).empty()) {
    return prefix->ends_with("b/") ? PrefixState::kKernelFolder : PrefixState::kNone;
  }
  return *prefix == kPrefixFolder ? PrefixState::kKernelFolder : PrefixState::kOther;
}

bool PrefixSwitch::Ready() {
  const std::optional<std::string_view> config = ReadConfig();
  return config && CardConfigReady(*config);
}

bool PrefixSwitch::TurnInPlace(const ConfigEdit &edit) { return EditInOneSector(edit) && m_pFiles->WriteAt(kConfigPath, edit); }

bool PrefixSwitch::Name() {
  const std::optional<std::string_view> config = ReadConfig();
  if (!config) {
    return false;
  }
  if (OsPrefixOf(*config) == kPrefixFolder || (!BootFolder(*config).empty() && OsPrefixOf(*config).value_or("").ends_with("b/"))) {
    return true;
  }
  const std::optional<ConfigEdit> edit = PrefixLineEdit(*config, true);
  return edit && TurnInPlace(*edit) && State() == PrefixState::kKernelFolder;
}

bool PrefixSwitch::Unname() {
  const std::optional<std::string_view> config = ReadConfig();
  if (!config) {
    return false;
  }
  if (!OsPrefixOf(*config).has_value() || (!BootFolder(*config).empty() && OsPrefixOf(*config).value_or("").ends_with("a/"))) {
    return true;
  }
  const std::optional<ConfigEdit> edit = PrefixLineEdit(*config, false);
  return edit && TurnInPlace(*edit) && State() == PrefixState::kNone;
}

}  // namespace prvsly::admin
