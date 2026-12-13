/**
 * @file yaml_line.hpp
 * @brief Reads the YAML Raspberry Pi Imager writes into cloud-init's files a
 *        line at a time, without a YAML library: a line's indentation and
 *        text, a key's value, and a value in double quotes with YAML's
 *        escapes.
 *
 * The Wi-Fi network (`core/network/imager_network.hpp`), the keyboard
 * layout (`core/input/imager_keyboard.hpp`), the hostname
 * (`core/network/first_start_hostname.hpp`) and the admin password
 * (`core/settings/first_start_password.hpp`) the Imager wrote are read with
 * it. A double-quoted value takes YAML's escapes; `\xHH` gives the byte, as
 * the Imager writes a name that is not UTF-8 one byte at a time. Pure
 * computation, the host tests of its readers cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_YAML_LINE_HPP_
#define PRVSLY_CORE_TEXT_YAML_LINE_HPP_

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/// What a line's indentation and its end are made of: spaces, tabs and a
/// Windows line's carriage return.
inline constexpr std::string_view kYamlBlanks = " \t\r";
/// What ends a key: `':'`.
inline constexpr char kYamlKeyEnd = ':';

/** @brief One line of a YAML file: how far it is indented, and its text. */
struct YamlLine {
  std::size_t indent = 0;   ///< The blanks before its text; `0` by default.
  std::string_view text{};  ///< Its text without the blanks around it; empty by default.
};

/**
 * @brief Takes the next line off a text.
 * @param rest The text, which loses the line and its `'\n'`.
 * @return The line; a line of blanks alone has empty text.
 */
[[nodiscard]] YamlLine TakeYamlLine(std::string_view &rest);

/**
 * @brief Whether a line's text starts with a key.
 * @param line The line's text.
 * @param key The key, with its colon.
 * @return `true` where @p line starts with @p key and a blank or nothing
 *         follows, as YAML ends a key; `false` for `"key:value"`, which YAML
 *         reads as one word.
 */
[[nodiscard]] bool StartsWithYamlKey(std::string_view line, std::string_view key);

/**
 * @brief The value after a key on a line.
 * @param line The line's text, starting with the key.
 * @param key The key, with its colon, no longer than @p line.
 * @return What follows it, without the blanks around it.
 */
[[nodiscard]] std::string_view YamlValueAfter(std::string_view line, std::string_view key);

/**
 * @brief A value as YAML writes it: in double quotes with its escapes, or
 *        plain.
 * @param text The value, from its first character; a key's value keeps its
 *        colon out, so a quoted key ends at its closing quote.
 * @param out Where its bytes go.
 * @return How many; none where it does not fit, a quote is not closed or an
 *         escape is not YAML's.
 */
[[nodiscard]] std::optional<std::size_t> ReadYamlValue(std::string_view text, std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_YAML_LINE_HPP_
