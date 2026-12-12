/**
 * @file card_settings.cpp
 * @brief The Pi's settings: see `card_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/settings/card_settings.hpp"

#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"

#include <circle/bcmpropertytags.h>

#include <algorithm>
#include <span>
#include <string_view>

namespace prvsly {

namespace {

/// The name the settings' lines carry in the log: `"settings"`. Its lines
/// are warnings about what was left out: `"cmdline.txt: "`, the file's
/// path and `" is larger than "`, and the file's path and `": "` with the
/// count.
constexpr const char *kLogSource = "settings";

}  // namespace

CardSettings *CardSettings::s_pThis = nullptr;

CardSettings::CardSettings() {
  s_pThis = this;
  CBcmPropertyTags tags;
  TPropertyTagCommandLine command_line{};
  if (!tags.GetTag(PROPTAG_GET_COMMAND_LINE, &command_line, sizeof command_line)) {
    return;
  }
  const std::span<const u8> text{command_line.String};
  const std::size_t length = std::min<std::size_t>(command_line.Tag.nValueLength, text.size());
  m_nCommandLineLeftOut =
      LoadCommandLine(std::string_view{reinterpret_cast<const char *>(text.data()), length});  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the firmware's text is bytes
}

void CardSettings::Load(const char *path) {
  m_pPath = path;
  if (m_nCommandLineLeftOut != 0) {
    LogLine(kLogSource, LogWarning) << "cmdline.txt: " << m_nCommandLineLeftOut << " options too long or too many, left out";
  }
  const card::ReplacedRead read = card::ReadReplaced(path, m_Buffer);
  m_bFileFound = !read.absent;
  if (!read.opened) {
    return;
  }
  const std::string_view suffix = read.from_new_file ? card::kNewSuffix : std::string_view{};
  if (read.truncated) {
    LogLine(kLogSource, LogWarning) << path << suffix << " is larger than " << m_Buffer.size() << " bytes; the rest is left out";
  }
  const std::size_t left_out = LoadFile(std::string_view{m_Buffer.data(), read.length});
  if (left_out != 0) {
    LogLine(kLogSource, LogWarning) << path << suffix << ": " << left_out << " settings too long or too many, left out";
  }
}

bool CardSettings::Save() {
  if (m_pPath == nullptr) {
    return false;
  }
  const std::size_t length = SaveFile(m_Buffer);
  return length != 0 && card::WriteReplaced(m_pPath, std::span<const char>{m_Buffer}.first(length));
}

}  // namespace prvsly
