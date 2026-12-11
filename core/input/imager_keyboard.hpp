/**
 * @file imager_keyboard.hpp
 * @brief The keyboard layout Raspberry Pi Imager wrote onto a card, read from
 *        the cloud-init file `user-data` in the card's root.
 *
 * With a keyboard layout set in its customization, Imager 2 writes into
 * `user-data` (`CustomisationGenerator::generateCloudInitUserData()` in
 * `src/customization_generator.cpp` of rpi-imager v2.0.12, which
 * `src/downloadthread.cpp` writes as `user-data` into the card's root):
 *
 *     keyboard:
 *       model: pc105
 *       layout: "de"
 *
 * the layout being XKB's name, one of `src/keymap-layouts.txt`. The first
 * `layout:` under the first `keyboard:` counts, wherever the lines stand,
 * plain or in double quotes with YAML's escapes (`core/text/yaml_line.hpp`).
 * Pure computation, so `core/input/imager_keyboard_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_IMAGER_KEYBOARD_HPP_
#define PRVSLY_CORE_INPUT_IMAGER_KEYBOARD_HPP_

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::input {

/// The most bytes of `user-data` that are read: `16384`, many times what the
/// Imager writes with a user, a password's hash, keys and a hostname.
inline constexpr std::size_t kImagerUserDataBytesMax = 16384;
/// The most bytes of a layout's name that are kept: `32`, more than any of
/// XKB's names; the longest of Imager's list is `"latam"`.
inline constexpr std::size_t kImagerLayoutBytesMax = 32;

/** @brief The layout the Imager wrote: its name, and the layout of
 *         `kLayoutNames` it is. */
class ImagerKeyboard {
public:
  /**
   * @brief Reads `user-data`.
   * @param text The file's text, any; empty for no file.
   * @return The layout; none where the file names no layout under
   *         `keyboard:`, or names an empty one, one longer than
   *         `kImagerLayoutBytesMax` or one with an escape YAML does not have.
   */
  [[nodiscard]] static std::optional<ImagerKeyboard> Read(std::string_view text);

  /**
   * @brief The layout's name as the Imager wrote it.
   * @return A view into this object, as `"de"`.
   */
  [[nodiscard]] std::string_view Name() const { return {m_Name.data(), m_nName}; }

  /**
   * @brief The layout the Control Board types with for it.
   * @return Its index in `kLayoutNames`; none for a name that is none of its
   *         layouts, which the caller takes as `kUsLayout`.
   */
  [[nodiscard]] std::optional<std::size_t> Layout() const;

private:
  std::array<char, kImagerLayoutBytesMax> m_Name{};  ///< The name's bytes; all `0` at the start.
  std::size_t m_nName = 0;                           ///< How many; `0` at the start.
};

}  // namespace prvsly::input

#endif  // PRVSLY_CORE_INPUT_IMAGER_KEYBOARD_HPP_
