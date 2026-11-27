/**
 * @file recording.cpp
 * @brief The header of a recording: see `recording.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/profiler/recording.hpp"

#include <algorithm>

namespace prvsly::profiler {

namespace {

/// The bits in a byte: `8`. A number's next byte is the number shifted down by them.
constexpr unsigned kByteBits = 8;

/** @brief Writes a header's fields one after the other into room that is known to be large enough. */
class Fields {
public:
  /**
   * @brief Starts at the room's first byte.
   * @param out The room, at least as long as everything put into it.
   */
  explicit Fields(std::span<std::byte> out) : m_Out(out) {}

  /**
   * @brief Puts a number, its low byte first.
   * @param number The number, of 32 or of 64 bits.
   */
  template <typename Number>
  void Put(Number number) {
    for (std::byte &byte : m_Out.subspan(m_At, sizeof(Number))) {
      byte = static_cast<std::byte>(number);
      number = static_cast<Number>(number >> kByteBits);
    }
    m_At += sizeof(Number);
  }

  /**
   * @brief Puts a text into a field of `kTextBytes` bytes.
   * @param text The text; one longer than the field is cut to it, and a shorter one is followed by `NUL`s.
   */
  void PutText(std::string_view text) {
    const std::span<std::byte> field = m_Out.subspan(m_At, kTextBytes);
    std::ranges::fill(field, std::byte{0});
    std::ranges::transform(text.substr(0, kTextBytes), field.begin(), [](char character) { return static_cast<std::byte>(character); });
    m_At += kTextBytes;
  }

  /**
   * @brief How much was put.
   * @return The bytes written so far.
   */
  [[nodiscard]] std::size_t Written() const { return m_At; }

private:
  std::span<std::byte> m_Out;  ///< The room, from the constructor.
  std::size_t m_At = 0;        ///< Where the next field goes; `0` at the start.
};

}  // namespace

std::size_t WriteHeader(const Header &header, std::span<std::byte> out) {
  const std::size_t length = HeaderBytes(header.cores.size(), header.marks.size());
  if (out.size() < length) {
    return 0;
  }
  Fields fields(out);
  for (const char character : kMagic) {
    fields.Put(static_cast<std::uint8_t>(character));
  }
  fields.Put(kFormatVersion);
  fields.Put(static_cast<std::uint32_t>(length));
  fields.Put(static_cast<std::uint32_t>(header.cores.size()));
  fields.Put(static_cast<std::uint32_t>(header.marks.size()));
  fields.Put(header.period_us);
  fields.Put(header.clock_hz);
  fields.PutText(header.commit);
  fields.PutText(header.board);
  for (const CoreFigures &core : header.cores) {
    fields.Put(core.words_written);
    fields.Put(core.records_overwritten);
    fields.Put(core.words_held);
    fields.Put(static_cast<std::uint32_t>(core.guest));
  }
  for (const std::string_view mark : header.marks) {
    fields.PutText(mark);
  }
  return fields.Written();
}

}  // namespace prvsly::profiler
