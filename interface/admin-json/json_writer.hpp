/**
 * @file json_writer.hpp
 * @brief A JSON writer for the admin's answers, into a buffer the caller owns.
 *
 * Writes compact JSON on one line, as the answers go out, or indented as
 * Python's `json.dumps(..., indent=n)` writes it, as a file the admin keeps on
 * the card is written: each member and element on a line of its own, `n`
 * spaces deeper than its container, a key followed by `": "`, and an empty
 * array or object as `[]` or `{}`. It escapes `"`, `\` and every control
 * character, writes text that is not UTF-8 with U+FFFD in its place (a byte
 * of a file name on the card must not lose an answer), and refuses a call
 * that would make invalid JSON: a key outside an object, a value without a
 * key inside one, a close of the other kind, a second value at the top, more
 * than `kWriteDepthMax` levels. Once it ran out of room or was misused it
 * writes nothing more and `Failed()` says so. Pure, so `json_writer_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_JSON_JSON_WRITER_HPP_
#define PRVSLY_INTERFACE_ADMIN_JSON_JSON_WRITER_HPP_

#include "core/text/span_writer.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::json {

/// The most levels of arrays and objects inside one another the writer
/// writes: `10`. The File Viewer's tree is nine deep (the root, its entries,
/// Machines, its entries, System, its entries, a machine, its configuration,
/// and an array in that), more than the reader takes, since the admin never
/// reads it back. A deeper call fails the writer.
inline constexpr std::size_t kWriteDepthMax = 10;

/// The most places after the point `Writer::Decimal()` writes: `6`. A page
/// shows a reading with one or two, so this is room to spare.
inline constexpr unsigned kDecimalPlacesMax = 6;

/// The largest size of a number `Writer::Decimal()` writes, before its
/// sign: `1e12`. A double holds fifteen digits, and this leaves it all
/// `kDecimalPlacesMax` places after the point.
inline constexpr double kDecimalValueMax = 1e12;

/** @brief Writes one JSON value into a buffer. */
class Writer {
public:
  /**
   * @brief A writer into a buffer.
   * @param out The buffer, any size; it outlives the writer. The text is not
   *        NUL-terminated.
   * @param indent The spaces each level is indented by: `kCompact`, the
   *        default, writes everything on one line; any other count writes
   *        each member and element on a line of its own.
   */
  explicit Writer(std::span<char> out, std::size_t indent = kCompact) : m_Out(out), m_nIndent(indent) {}

  /// The indent of a writer that writes on one line: `0`, the default.
  static constexpr std::size_t kCompact = 0;

  /** @brief Opens an object; `Key()` and a value follow, then `EndObject()`. */
  void BeginObject();

  /** @brief Closes the object that is open. */
  void EndObject();

  /** @brief Opens an array; values follow, then `EndArray()`. */
  void BeginArray();

  /** @brief Closes the array that is open. */
  void EndArray();

  /**
   * @brief Writes a member's name in the object that is open.
   * @param key Any text; invalid UTF-8 is written as U+FFFD.
   */
  void Key(std::string_view key);

  /**
   * @brief Writes a string.
   * @param text Any text; invalid UTF-8 is written as U+FFFD.
   */
  void String(std::string_view text);

  /**
   * @brief Writes a whole number.
   * @param value Any `int64_t`.
   */
  void Integer(std::int64_t value);

  /**
   * @brief Writes a number with a fixed count of places after the point, such as `52.1` or `0.50`.
   *
   * The number is rounded to the places, half away from zero, and a negative
   * number that rounds to zero is written without its sign. The writer fails
   * for a number JSON cannot hold or this writer cannot round exactly.
   *
   * @param value Any finite number from `-kDecimalValueMax` to `kDecimalValueMax`.
   * @param places From `0` to `kDecimalPlacesMax`; `0` writes no point.
   */
  void Decimal(double value, unsigned places);

  /**
   * @brief Writes `true` or `false`.
   * @param value The value to write.
   */
  void Bool(bool value);

  /** @brief Writes `null`. */
  void Null();

  /**
   * @brief What was written so far.
   * @return The text, a prefix of the buffer; of a writer that failed, not
   *         valid JSON.
   */
  [[nodiscard]] std::string_view Written() const { return m_Out.Written(); }

  /**
   * @brief Whether the writer ran out of room or was misused.
   * @return `true` after the first call that did not fit or was not allowed;
   *         `false` before and by default.
   */
  [[nodiscard]] bool Failed() const { return m_Out.Failed(); }

private:
  /** @brief What is open at one level. */
  struct Level {
    bool is_object = false;   ///< `true` for an object, `false` for an array; `false` by default.
    bool has_item = false;    ///< `true` once an element or a member was written; `false` by default.
  };

  /**
   * @brief Writes what comes before a value: its comma.
   * @return `true` if a value may be written here; `false` (and the writer has
   *         failed) if not.
   */
  bool BeforeValue();

  /**
   * @brief Opens an object or an array.
   * @param is_object `true` for an object, `false` for an array.
   */
  void Open(bool is_object);

  /**
   * @brief Closes the object or array that is open.
   * @param is_object `true` if the call closes an object, `false` an array.
   */
  void Close(bool is_object);

  /**
   * @brief Appends a string in quotes, escaped.
   * @param text Any text.
   */
  void AppendQuoted(std::string_view text);

  /**
   * @brief Starts a new line indented for a level, where the writer indents.
   * @param levels How many levels deep the line is; a compact writer
   *        appends nothing.
   */
  void AppendLineAt(std::size_t levels);

  /** @brief Fails the writer for good. */
  void Fail() { m_Out.Fail(); }

  SpanWriter m_Out;                            ///< The buffer and what is written into it; it fails on the first piece that does not fit.
  std::size_t m_nIndent = kCompact;            ///< The spaces a level is indented by; `kCompact` writes on one line.
  bool m_bAfterKey = false;                    ///< `true` between a key and its value; `false` at the start.
  bool m_bRootWritten = false;                 ///< `true` once the top-level value was started; `false` at the start.
  std::size_t m_nDepth = 0;                    ///< The levels open; `0` at the start.
  std::array<Level, kWriteDepthMax> m_Levels{};  ///< What each open level holds.
};

/**
 * @brief Writes a text, or `null` where it is empty, as the admin answers a fact the machine may not name.
 * @param writer A writer at a value's place.
 * @param text The text; empty for `null`.
 */
inline void WriteTextOrNull(Writer &writer, std::string_view text) {
  if (text.empty()) {
    writer.Null();
  } else {
    writer.String(text);
  }
}

}  // namespace prvsly::json

#endif  // PRVSLY_INTERFACE_ADMIN_JSON_JSON_WRITER_HPP_
