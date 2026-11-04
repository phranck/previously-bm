/**
 * @file rpc_record.cpp
 * @brief The length of an RPC record over TCP: see `rpc_record.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/network/rpc_record.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>

namespace prvsly {

namespace {

constexpr unsigned kBitsPerByte = 8;      ///< A byte's bits: `8`, a mark's byte's shift.
constexpr std::uint32_t kByteMask = 0xFFU;  ///< A byte's bits in a mark: `0xFF`.

/** @brief A fragment's mark, as RFC 5531 lays it out. */
struct Mark {
  std::size_t length = 0;  ///< The fragment's bytes after the mark, `0` to `0x7FFFFFFF`.
  bool last = false;       ///< Whether the fragment is the record's last.
};

/**
 * @brief Reads a fragment's mark.
 * @param received What arrived.
 * @param at Where the mark starts, with `kRecordMarkBytes` bytes after it.
 * @return The mark.
 */
Mark ReadMark(std::span<const std::uint8_t> received, std::size_t at) {
  std::uint32_t mark = 0;
  for (std::size_t index = 0; index < kRecordMarkBytes; ++index) {
    mark = (mark << kBitsPerByte) | At(received, at + index);
  }
  return {.length = mark & ~kRecordLastFragment, .last = (mark & kRecordLastFragment) != 0};
}

/**
 * @brief Writes a mark at the start of a record, big endian.
 * @param record The record, at least `kRecordMarkBytes` long.
 * @param mark The mark: a length, `kRecordLastFragment` with it or not.
 */
void WriteMark(std::span<std::uint8_t> record, std::uint32_t mark) {
  for (std::size_t index = kRecordMarkBytes; index > 0; --index) {
    At(record, index - 1) = static_cast<std::uint8_t>(mark & kByteMask);
    mark >>= kBitsPerByte;
  }
}

/**
 * @brief Where a record ends, once its last fragment has arrived whole.
 * @param received What arrived, from the record's first mark.
 * @return The bytes up to the end of its last fragment, or `std::nullopt`
 *         while a mark or a fragment is still missing.
 */
std::optional<std::size_t> RecordEnd(std::span<const std::uint8_t> received) {
  std::size_t at = 0;
  for (;;) {
    if (received.size() - at < kRecordMarkBytes) {
      return std::nullopt;
    }
    const Mark mark = ReadMark(received, at);
    at += kRecordMarkBytes;
    if (received.size() - at < mark.length) {
      return std::nullopt;
    }
    at += mark.length;
    if (mark.last) {
      return at;
    }
  }
}

}  // namespace

std::optional<JoinedRecord> JoinRecord(std::span<std::uint8_t> received) {
  const std::optional<std::size_t> end = RecordEnd(received);
  if (!end) {
    return std::nullopt;
  }
  std::size_t from = 0;
  std::size_t joined = kRecordMarkBytes;
  while (from < *end) {
    const Mark mark = ReadMark(received, from);
    from += kRecordMarkBytes;
    // Down the buffer, never up: what is joined never passes what is read.
    if (joined != from) {
      const std::span<std::uint8_t> fragment = received.subspan(from, mark.length);
      std::ranges::copy(fragment, received.subspan(joined).begin());
    }
    joined += mark.length;
    from += mark.length;
  }
  WriteMark(received, static_cast<std::uint32_t>(joined - kRecordMarkBytes) | kRecordLastFragment);
  return JoinedRecord{.received = *end, .joined = joined};
}

}  // namespace prvsly
