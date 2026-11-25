/**
 * @file json_text.hpp
 * @brief JSON written into a text whose room doubles until it fits: the File Viewer's tree, the software catalog's file and its answers, which have no small bound.
 *
 * The writer writes into a buffer the caller owns and fails once it runs out
 * of room (`json_writer.hpp`). A text that may be large is therefore written
 * whole into a room, and written again into twice the room while it does
 * not fit, up to a most the caller names. Pure, so the tests of the routes
 * that use it test it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_JSON_JSON_TEXT_HPP_
#define PRVSLY_INTERFACE_ADMIN_JSON_JSON_TEXT_HPP_

#include "interface/admin-json/json_writer.hpp"

#include <cstddef>
#include <string>

namespace prvsly::json {

/// The factor the room grows by after a text did not fit: `2`.
inline constexpr std::size_t kRoomGrowth = 2;

/** @brief How much room a text is written into. */
struct TextRoom {
  std::size_t start = 0;                    ///< The room of the first attempt, in bytes, at least `1`; `0` by default, which writes nothing.
  std::size_t most = 0;                     ///< The most room, in bytes; a text that does not fit it is not written. `0` by default.
  std::size_t indent = Writer::kCompact;    ///< The spaces each level is indented by (`Writer`); `Writer::kCompact`, one line, by default.
};

/**
 * @brief Writes one JSON value into a text, in a room that doubles from `room.start` while the value does not fit, up to `room.most`.
 * @tparam WriteValue Something callable with a `Writer &` at a value's place, which writes the whole value each time it is called.
 * @param text Where the value goes; it holds the value alone afterwards, or is empty where it did not fit.
 * @param room The room to start with, the most room, and the indent.
 * @param write_value Writes the value; it is called once for each room tried, so it writes the same value each time.
 * @return `true` once the value fits a room of at most `room.most` bytes; `false` if it fits none, or the writer was misused.
 */
template <typename WriteValue>
[[nodiscard]] bool WriteGrowingText(std::string &text, const TextRoom &room, const WriteValue &write_value) {
  for (std::size_t size = room.start; size != 0 && size <= room.most; size *= kRoomGrowth) {
    text.assign(size, '\0');
    Writer writer(text, room.indent);
    write_value(writer);
    if (!writer.Failed()) {
      text.resize(writer.Written().size());
      return true;
    }
  }
  text.clear();
  return false;
}

}  // namespace prvsly::json

#endif  // PRVSLY_INTERFACE_ADMIN_JSON_JSON_TEXT_HPP_
