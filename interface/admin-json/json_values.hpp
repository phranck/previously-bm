/**
 * @file json_values.hpp
 * @brief A request's values as the admin's routes read them and hand them back: a string's text, and a value sent echoed in an answer, as the Python admin echoes it.
 *
 * Every route that names what it was asked for in a refusal, such as
 * `asked` in `saved.no-such` or `software.no-such`, writes it through
 * `WriteEchoed()`, so the page reads the same shape from each. Pure, so the
 * tests of those routes test it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_JSON_JSON_VALUES_HPP_
#define PRVSLY_INTERFACE_ADMIN_JSON_JSON_VALUES_HPP_

#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace prvsly::json {

/**
 * @brief A JSON string's text.
 * @param value Any value, `std::nullopt` for a member that is not there.
 * @return The text, its escapes resolved; `std::nullopt` for anything that is no string.
 */
[[nodiscard]] inline std::optional<std::string> TextOf(const std::optional<Value> &value) {
  if (!value || value->GetKind() != Kind::kString) {
    return std::nullopt;
  }
  // A string's text takes no more bytes than it does written.
  std::string text(kStringBytesMax, '\0');
  const std::optional<std::size_t> length = value->Text(text);
  if (!length) {
    return std::nullopt;
  }
  text.resize(*length);
  return text;
}

/**
 * @brief Writes a value a request sent, handed back as the Python admin hands it back.
 *
 * `null`, `true`, `false`, a whole number and a string come back as they
 * were sent, and none as `null`. An array, an object and a number with a
 * fraction or an exponent come back as `null`, since a name or an
 * identifier is none of them.
 *
 * @param writer A writer at a value's place.
 * @param value What the request sent, none for nothing.
 */
inline void WriteEchoed(Writer &writer, const std::optional<Value> &value) {
  if (!value) {
    writer.Null();
    return;
  }
  const Kind kind = value->GetKind();
  if (kind == Kind::kTrue || kind == Kind::kFalse) {
    writer.Bool(kind == Kind::kTrue);
    return;
  }
  if (const std::optional<std::int64_t> number = value->Integer()) {
    writer.Integer(*number);
    return;
  }
  if (const std::optional<std::string> text = TextOf(value)) {
    writer.String(*text);
    return;
  }
  writer.Null();
}

}  // namespace prvsly::json

#endif  // PRVSLY_INTERFACE_ADMIN_JSON_JSON_VALUES_HPP_
