/**
 * @file wifi_file.cpp
 * @brief The Wi-Fi file on the card: see `wifi_file.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/wifi_file.hpp"

#include "core/concurrency/turn.hpp"
#include "core/storage/open_file.hpp"
#include "core/storage/shared_files.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::f12 {

std::string_view ReadWifiFile(const char *path, std::span<char> out) {
  const Turn turn = Turn::Take(SharedFilesTurn());
  OpenFile file(path, FileUse::Read);
  return {out.data(), file.Read(std::as_writable_bytes(out))};
}

bool WriteWifiFile(const char *path, const WifiConfig &config) {
  std::array<char, kWifiConfigBytesMax> text{};
  const std::size_t length = FormatWifiConfig(config, text);
  if (length == 0) {
    return false;
  }
  const Turn turn = Turn::Take(SharedFilesTurn());
  OpenFile file(path, FileUse::Write);
  const bool whole = file.Write(std::as_bytes(std::span{text}.first(length)));
  return file.Close() && whole;
}

}  // namespace prvsly::f12
