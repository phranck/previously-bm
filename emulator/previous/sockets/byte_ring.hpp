/**
 * @file byte_ring.hpp
 * @brief A ring of bytes: what one end of a 127.0.0.1 TCP connection has
 *        sent and the other hasn't read yet.
 *
 * Its memory is taken from the heap on the first write and given back on
 * `Clear()`, or when the ring is replaced, so the many sockets that never
 * carry a byte cost nothing. Each socket keeps one, which on 127.0.0.1 the
 * other end of its TCP connection writes into, and the socket table
 * replaces it as it frees the socket (`Socket::ring` and `Release` in
 * `socket_table.hpp`). Pure, so `sockets_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOCKETS_BYTE_RING_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_SOCKETS_BYTE_RING_HPP_

#include "core/memory/heap_array.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/** @brief A ring of bytes of a fixed size. */
class ByteRing {
public:
  /// The bytes it holds at most: 64 KiB, `65536`, what a 127.0.0.1 TCP
  /// socket buffers. While it is full, a send to it fails with `EAGAIN` and
  /// the sending socket is not writable (`SocketTable::Writable`).
  static constexpr std::size_t kCapacity = std::size_t{64} * std::size_t{1024};

  /**
   * @brief Adds bytes, as many as fit.
   * @param bytes The bytes, any number.
   * @return How many it took, from `0` to `kCapacity`; `0` when it is full,
   *         or without the memory.
   */
  std::size_t Put(std::span<const std::uint8_t> bytes);

  /**
   * @brief Takes bytes, the oldest first.
   * @param bytes Where they go, any size.
   * @return How many it gave, at most what it held; `0` when it is empty.
   */
  std::size_t Take(std::span<std::uint8_t> bytes);

  /**
   * @brief The bytes it holds.
   * @return Them, from `0` to `kCapacity`.
   */
  [[nodiscard]] std::size_t Size() const { return m_nSize; }

  /**
   * @brief Whether it holds as much as it can.
   * @return `true` at `kCapacity`, `false` below.
   */
  [[nodiscard]] bool Full() const { return m_nSize == kCapacity; }

  /** @brief Forgets what it holds, and gives its memory back. */
  void Clear();

private:
  /// The ring, `kCapacity` bytes once allocated; empty at the start and
  /// after `Clear()`.
  HeapArray<std::uint8_t> m_Bytes;
  /// Where the oldest byte is, from `0` to `kCapacity` less one; `0` at the
  /// start and after `Clear()`.
  std::size_t m_nFirst = 0;
  /// How many it holds, from `0` to `kCapacity`; `0` at the start and after
  /// `Clear()`.
  std::size_t m_nSize = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_SOCKETS_BYTE_RING_HPP_
