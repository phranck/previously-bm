/**
 * @file prefix_switch.hpp
 * @brief `config.txt`'s prefix line as the switch between the card's two kernels: read, checked, and turned in place.
 *
 * Everything here decides from `config.txt`'s text and asks the card only to
 * read and write files (`ConfigFiles`), so the Pi (`CardKernelFiles` in
 * `boards/raspberry-pi/admin/card_kernel_store.hpp`) and the host tests
 * (`kernel_install_test.cpp`, over a card with the release's `config.txt`)
 * run the same switch. The switch only turns a line that is there: a card
 * whose `config.txt` lacks it (`CardConfigReady()`) is not changed.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_PREFIX_SWITCH_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_PREFIX_SWITCH_HPP_

#include "interface/admin-kernel/kernel_place.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The firmware's settings on the card: `"/config.txt"`.
inline constexpr std::string_view kConfigPath = "/config.txt";

/// The most bytes of `config.txt` the switch reads: `8192`, more than three times what `sdcard/config.txt` holds. A longer file counts as unreadable, and no install changes it.
inline constexpr std::size_t kConfigBytesMax = 8192;

/** @brief The file operations the switch asks of the card. */
class ConfigFiles {
public:
  ConfigFiles() = default;
  ConfigFiles(const ConfigFiles &) = delete;
  ConfigFiles &operator=(const ConfigFiles &) = delete;
  ConfigFiles(ConfigFiles &&) = delete;
  ConfigFiles &operator=(ConfigFiles &&) = delete;
  virtual ~ConfigFiles() = default;

  /**
   * @brief Reads a file whole.
   * @param path Its path on the card.
   * @param room Where its bytes go.
   * @return A view of them in @p room; `std::nullopt` if it is not there, cannot be read, or holds more than @p room.
   */
  [[nodiscard]] virtual std::optional<std::string_view> ReadWhole(std::string_view path, std::span<char> room) = 0;

  /**
   * @brief Writes bytes over a file where it stands; the file keeps its length and every other byte.
   * @param path Its path.
   * @param edit Where and what.
   * @return `true` once the card took them; `false` otherwise.
   */
  [[nodiscard]] virtual bool WriteAt(std::string_view path, const ConfigEdit &edit) = 0;
};

/** @brief `config.txt`'s prefix line, read, checked and turned. */
class PrefixSwitch {
public:
  /**
   * @brief A switch over a card.
   * @param files The card; it outlives the switch.
   */
  explicit PrefixSwitch(ConfigFiles &files) : m_pFiles(&files) {}
  PrefixSwitch(const PrefixSwitch &) = delete;
  PrefixSwitch &operator=(const PrefixSwitch &) = delete;
  PrefixSwitch(PrefixSwitch &&) = delete;
  PrefixSwitch &operator=(PrefixSwitch &&) = delete;
  ~PrefixSwitch() = default;

  /**
   * @brief What `config.txt` names as `os_prefix` now.
   * @return `PrefixState`'s answer for the file as it is on the card.
   */
  [[nodiscard]] PrefixState State();

  /**
   * @brief Whether `config.txt` has the layout an install needs (`CardConfigReady()`).
   * @return `true` if it has; `false` if not, and if it cannot be read whole.
   */
  [[nodiscard]] bool Ready();

  /**
   * @brief Turns `config.txt`'s prefix line on in place, so it names `kPrefixFolder`.
   * @return `true` once it names `kPrefixFolder`, also if it did before; `false` if it has no `kPrefixLineOff` to turn, the line lies across two sectors, or the card refused.
   */
  [[nodiscard]] bool Name();

  /**
   * @brief Turns `config.txt`'s prefix line off in place, so it names no prefix.
   * @return `true` once it names none, also if it named none; `false` if it names one by a line other than `kPrefixLineOn`, the line lies across two sectors, or the card refused.
   */
  [[nodiscard]] bool Unname();

private:
  /**
   * @brief Reads `config.txt` into `m_Read`.
   * @return Its text; `std::nullopt` if it cannot be read whole.
   */
  [[nodiscard]] std::optional<std::string_view> ReadConfig();

  /**
   * @brief Writes an edit of the prefix line over `config.txt`, if it lies in one sector.
   * @param edit The edit, `PrefixLineEdit()`'s.
   * @return `true` once the card took it; `false` otherwise.
   */
  [[nodiscard]] bool TurnInPlace(const ConfigEdit &edit);

  ConfigFiles *m_pFiles;                      ///< The card, from the constructor.
  std::array<char, kConfigBytesMax> m_Read{};  ///< Where `config.txt` is read to; all `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_PREFIX_SWITCH_HPP_
