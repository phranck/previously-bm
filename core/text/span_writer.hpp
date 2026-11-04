/**
 * @file span_writer.hpp
 * @brief Text and numbers written one after another into a buffer the caller owns.
 *
 * The JSON writer, the head of an HTTP answer and the frames of an event
 * stream all build their bytes this way: a piece that does not fit is not
 * written in part but fails the writer for good, so the caller checks once at
 * the end whether everything is there. Pure, so `span_writer_test.cpp` tests
 * it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_SPAN_WRITER_HPP_
#define PRVSLY_CORE_TEXT_SPAN_WRITER_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief Writes into a buffer, and fails for good on the first piece that does not fit. */
class SpanWriter {
public:
  /**
   * @brief A writer into a buffer.
   * @param out The buffer, any size, also none; it outlives the writer. The
   *        text is not NUL-terminated.
   */
  explicit SpanWriter(std::span<char> out) : m_Out(out) {}

  /**
   * @brief Appends text.
   * @param text Any text, also none. Nothing of it is written if it does not
   *        fit or if the writer failed, and then the writer fails.
   */
  void Append(std::string_view text);

  /**
   * @brief Appends an unsigned number in decimal.
   * @param value Any `uint64_t`.
   */
  void AppendUnsigned(std::uint64_t value);

  /**
   * @brief Appends a signed number in decimal, with a `-` before a negative one.
   * @param value Any `int64_t`, the most negative one too.
   */
  void AppendSigned(std::int64_t value);

  /** @brief Fails the writer for good; whatever follows is not written. */
  void Fail() { m_bFailed = true; }

  /**
   * @brief What was written so far.
   * @return The text, a prefix of the buffer.
   */
  [[nodiscard]] std::string_view Written() const { return {m_Out.data(), m_nSize}; }

  /**
   * @brief Whether a piece did not fit or the writer was failed.
   * @return `true` from the first such call on; `false` before and by default.
   */
  [[nodiscard]] bool Failed() const { return m_bFailed; }

private:
  std::span<char> m_Out;    ///< The buffer.
  std::size_t m_nSize = 0;  ///< The bytes written; `0` at the start.
  bool m_bFailed = false;   ///< Whether the writer failed; `false` at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_SPAN_WRITER_HPP_
