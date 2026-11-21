/**
 * @file arm_boost.cpp
 * @brief `config.txt`'s boost line, read and turned: see `arm_boost.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/arm_boost.hpp"

#include "interface/admin-kernel/config_lines.hpp"

namespace prvsly::admin {

namespace {

constexpr char kSectionStart = '[';  ///< What a `config.txt` line that starts a section begins with.

/**
 * @brief The boost line that counts in a `config.txt`.
 * @param config The file's text.
 * @return The last line of the `kArmBoostSection` section that reads `kArmBoostLineOn` or `kArmBoostLineOff`; `std::nullopt` if it has none.
 */
std::optional<ConfigLine> BoostLineOf(std::string_view config) {
  std::optional<ConfigLine> found;
  bool in_section = false;
  EachConfigLine(config, [&](ConfigLine line) {
    if (line.text.starts_with(kSectionStart)) {
      in_section = line.text == kArmBoostSection;
    } else if (in_section && (line.text == kArmBoostLineOn || line.text == kArmBoostLineOff)) {
      found = line;
    }
    return false;
  });
  return found;
}

}  // namespace

std::optional<bool> ArmBoostOf(std::string_view config) {
  const std::optional<ConfigLine> line = BoostLineOf(config);
  if (!line) {
    return std::nullopt;
  }
  return line->text == kArmBoostLineOn;
}

std::optional<ConfigEdit> ArmBoostLineEdit(std::string_view config, bool on) {
  const std::optional<ConfigLine> line = BoostLineOf(config);
  const std::string_view wanted = on ? kArmBoostLineOn : kArmBoostLineOff;
  if (!line || line->text == wanted) {
    return std::nullopt;
  }
  const ConfigEdit edit{.offset = line->start, .bytes = wanted};
  return EditInOneSector(edit) ? std::optional<ConfigEdit>{edit} : std::nullopt;
}

std::optional<bool> ArmBoostSwitch::State() {
  const std::optional<std::string_view> config = m_pFiles->ReadWhole(kConfigPath, m_Read);
  return config ? ArmBoostOf(*config) : std::nullopt;
}

bool ArmBoostSwitch::Turn(bool on) {
  const std::optional<std::string_view> config = m_pFiles->ReadWhole(kConfigPath, m_Read);
  if (!config) {
    return false;
  }
  if (ArmBoostOf(*config) == on) {
    return true;
  }
  const std::optional<ConfigEdit> edit = ArmBoostLineEdit(*config, on);
  return edit && m_pFiles->WriteAt(kConfigPath, *edit) && State() == on;
}

}  // namespace prvsly::admin
