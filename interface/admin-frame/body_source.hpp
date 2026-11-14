/**
 * @file body_source.hpp
 * @brief Where the body of an answer comes from when it is larger than the answer's own buffer: a file of the interface, a screenshot, the tree of files.
 *
 * The connection reads a source piece by piece as the socket takes the bytes,
 * so a body of any size goes out through the one buffer every answer has.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_BODY_SOURCE_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_BODY_SOURCE_HPP_

#include "core/memory/heap_array.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief A body of known size that is read piece by piece. */
class BodySource {
public:
  constexpr BodySource() = default;
  BodySource(const BodySource &) = delete;
  BodySource &operator=(const BodySource &) = delete;
  BodySource(BodySource &&) = delete;
  BodySource &operator=(BodySource &&) = delete;
  constexpr virtual ~BodySource() = default;

  /**
   * @brief How many bytes the body has.
   * @return The size, which stays the same for as long as the source is read.
   */
  [[nodiscard]] virtual std::size_t Size() const = 0;

  /**
   * @brief Reads a piece of the body.
   * @param offset Where the piece starts, from `0` to `Size()`.
   * @param out Where the piece goes.
   * @return How many bytes were written, at most the size of @p out and at most what is left after @p offset; `0` if the source cannot read on, which ends the answer.
   */
  [[nodiscard]] virtual std::size_t Read(std::size_t offset, std::span<char> out) const = 0;

  /**
   * @brief Tells the source that the connection that sent it is done with it: it was read whole, the connection stopped reading it, or the connection ended.
   *
   * The connection calls it once for each answer it took the source from
   * (`Connection`). A body lent to one answer at a time takes itself back
   * here (`BodyLeases`), so no other answer is given it while a connection
   * still reads it. It does nothing unless the source says otherwise, which
   * is right for a body that never changes, such as a file of the interface.
   */
  virtual void Release() const {}
};

/** @brief A body that lies in memory whole, such as a file linked into the program. */
class BytesBody : public BodySource {
public:
  /**
   * @brief A body over bytes.
   * @param bytes The bytes; they outlive the body.
   */
  constexpr explicit BytesBody(std::span<const std::uint8_t> bytes) : m_Bytes(bytes) {}

  /**
   * @brief How many bytes the body has.
   * @return The size of the bytes it was made over.
   */
  [[nodiscard]] std::size_t Size() const override { return m_Bytes.size(); }

  /**
   * @brief Copies a piece of the bytes.
   * @param offset Where the piece starts.
   * @param out Where the piece goes.
   * @return The bytes copied; `0` if @p offset is not inside the body.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override {
    if (offset >= m_Bytes.size()) {
      return 0;
    }
    const std::size_t count = std::min(out.size(), m_Bytes.size() - offset);
    std::ranges::transform(m_Bytes.subspan(offset, count), out.begin(), [](std::uint8_t byte) { return static_cast<char>(byte); });
    return count;
  }

private:
  std::span<const std::uint8_t> m_Bytes;  ///< The bytes of the body; empty by default.
};

/**
 * @brief A body that is text the program keeps, such as an answer larger than the answer's own buffer.
 *
 * It reads the text where it stands at each piece, so the text must not
 * change while an answer is read from it.
 */
class TextBody : public BodySource {
public:
  /**
   * @brief A body over a text.
   * @param text The text; it outlives the body.
   */
  explicit TextBody(const std::string &text) : m_pText(&text) {}

  /**
   * @brief How many bytes the body has.
   * @return The size of the text now.
   */
  [[nodiscard]] std::size_t Size() const override { return m_pText->size(); }

  /**
   * @brief Copies a piece of the text.
   * @param offset Where the piece starts.
   * @param out Where the piece goes.
   * @return The bytes copied; `0` if @p offset is not inside the text.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override {
    if (offset >= m_pText->size()) {
      return 0;
    }
    return m_pText->copy(out.data(), out.size(), offset);
  }

private:
  const std::string *m_pText;  ///< The text; never null.
};

/**
 * @brief A body that holds its own copy of its bytes, such as a picture of the screen, so it stays as it is while other answers are made.
 *
 * Its room grows to the largest body it was given and is kept for the next,
 * so a body lent again and again (`BodyLeases`) allocates only when a larger
 * one comes.
 */
class HeldBytesBody : public BodySource {
public:
  /**
   * @brief Makes room for a new body, which holds nothing until `Hold()` says how much of the room it is.
   * @param bytes The most the new body can be.
   * @return The room, @p bytes long and valid until the next call, or empty if the buffer cannot be allocated.
   */
  [[nodiscard]] std::span<std::uint8_t> Room(std::size_t bytes) {
    if (m_Bytes.Span().size() < bytes && !m_Bytes.Allocate(bytes)) {
      m_nSize = 0;
      return {};
    }
    m_nSize = 0;
    return m_Bytes.Span().first(bytes);
  }

  /**
   * @brief Says how much of the room `Room()` gave is the body.
   * @param bytes The body's bytes from the start of the room; more than the room is taken as the room.
   */
  void Hold(std::size_t bytes) { m_nSize = std::min(bytes, m_Bytes.Span().size()); }

  /**
   * @brief Makes the body a copy of bytes.
   * @param bytes The bytes.
   * @return `false` if the buffer cannot be allocated, which leaves the body empty; `true` otherwise.
   */
  [[nodiscard]] bool Assign(std::span<const std::uint8_t> bytes) {
    const std::span<std::uint8_t> out = Room(bytes.size());
    if (out.size() != bytes.size()) {
      return false;
    }
    std::ranges::copy(bytes, out.begin());
    Hold(bytes.size());
    return true;
  }

  /**
   * @brief Makes the body a copy of a text.
   * @param text The text.
   * @return `false` if the buffer cannot be allocated, which leaves the body empty; `true` otherwise.
   */
  [[nodiscard]] bool Assign(std::string_view text) {
    const std::span<std::uint8_t> out = Room(text.size());
    if (out.size() != text.size()) {
      return false;
    }
    std::ranges::transform(text, out.begin(), [](char character) { return static_cast<std::uint8_t>(character); });
    Hold(text.size());
    return true;
  }

  /**
   * @brief How many bytes the body has.
   * @return What `Hold()` or `Assign()` said; `0` at the start and after `Room()`.
   */
  [[nodiscard]] std::size_t Size() const override { return m_nSize; }

  /**
   * @brief Copies a piece of the body.
   * @param offset Where the piece starts.
   * @param out Where the piece goes.
   * @return The bytes copied; `0` if @p offset is not inside the body.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override {
    if (offset >= m_nSize) {
      return 0;
    }
    const std::size_t count = std::min(out.size(), m_nSize - offset);
    std::ranges::transform(m_Bytes.Span().subspan(offset, count), out.begin(), [](std::uint8_t byte) { return static_cast<char>(byte); });
    return count;
  }

private:
  HeapArray<std::uint8_t> m_Bytes{};  ///< The room; empty at the start.
  std::size_t m_nSize = 0;            ///< How much of the room is the body; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_BODY_SOURCE_HPP_
