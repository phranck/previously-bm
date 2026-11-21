/**
 * @file card_config_files.cpp
 * @brief The card's files as `config.txt`'s switches ask them: see `card_config_files.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/card_config_files.hpp"

#include "boards/raspberry-pi/storage/card.hpp"

#include <cstddef>

namespace prvsly {

std::optional<std::string_view> CardConfigFiles::ReadWhole(std::string_view path, std::span<char> room) {
  card::File file;
  std::size_t length = 0;
  if (file.Open(path, card::Mode::Read) != card::Result::Ok || file.Read(room, length) != card::Result::Ok || !file.AtEnd()) {
    return std::nullopt;
  }
  return std::string_view{room.data(), length};
}

bool CardConfigFiles::WriteAt(std::string_view path, const admin::ConfigEdit &edit) {
  // Opened to write at the end rather than emptied, then moved back to the edit's place.
  card::File file;
  const bool written = file.Open(path, card::Mode::Append) == card::Result::Ok && file.Seek(edit.offset) == card::Result::Ok &&
                       file.Write(edit.bytes) == card::Result::Ok;
  const bool closed = file.Close() == card::Result::Ok;
  return written && closed;
}

}  // namespace prvsly
