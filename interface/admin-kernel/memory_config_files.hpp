/**
 * @file memory_config_files.hpp
 * @brief A card whose files are in memory, for the tests of `config.txt`'s switches (`prefix_switch_test.cpp`, `arm_boost_test.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_MEMORY_CONFIG_FILES_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_MEMORY_CONFIG_FILES_HPP_

#include "interface/admin-kernel/prefix_switch.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief `config.txt` and any other file in memory, read whole and written over in place as `ConfigFiles` asks. */
class MemoryConfigFiles final : public ConfigFiles {
public:
  std::map<std::string, std::string, std::less<>> files;  ///< The files by path; none at the start.
  bool write_fails = false;                                ///< Whether `WriteAt()` refuses, as a card that cannot be written; `false` by default.

  /**
   * @brief Reads a file whole.
   * @param path The path.
   * @param room Where its bytes go.
   * @return A view of them in @p room; `std::nullopt` if the file is missing or larger than @p room.
   */
  std::optional<std::string_view> ReadWhole(std::string_view path, std::span<char> room) override {
    const auto found = files.find(path);
    if (found == files.end() || found->second.size() > room.size()) {
      return std::nullopt;
    }
    std::ranges::copy(found->second, room.begin());
    return std::string_view{room.data(), found->second.size()};
  }

  /**
   * @brief Writes over a file in place.
   * @param path The path.
   * @param edit Where and what.
   * @return `false` for a missing file and while `write_fails`; otherwise `true`, with the bytes written.
   */
  bool WriteAt(std::string_view path, const ConfigEdit &edit) override {
    const auto found = files.find(path);
    if (write_fails || found == files.end()) {
      return false;
    }
    found->second.replace(edit.offset, edit.bytes.size(), edit.bytes);
    return true;
  }

  /**
   * @brief `config.txt` as it is now.
   * @return Its text at `kConfigPath`; empty without one.
   */
  [[nodiscard]] std::string Config() const {
    const auto found = files.find(kConfigPath);
    return found == files.end() ? std::string{} : found->second;
  }
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_MEMORY_CONFIG_FILES_HPP_
