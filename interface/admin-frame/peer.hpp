/**
 * @file peer.hpp
 * @brief What the admin's server asks of a network stack: a client's connection that never waits, and the socket that accepts them.
 *
 * The desktop's host sockets and the Pi's Circle sockets both implement these
 * two interfaces, so the server that moves the bytes between the connections
 * and the sockets (`server.hpp`) is written once. Every call returns at once:
 * a call that cannot go on says so in its result and the server tries again at
 * its next step.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_PEER_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_PEER_HPP_

#include "interface/admin-access/source_address.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>

namespace prvsly::admin {

/// What `Peer::Handle()` answers for a peer the stack gives nothing to wait on: `-1`. The server then relies on being stepped often.
inline constexpr int kNoHandle = -1;

/** @brief How many bytes a call moved, and whether the connection is gone. */
struct Transfer {
  std::size_t bytes = 0;  ///< The bytes moved, from `0` to the size of the buffer; `0` when none could go just now. `0` by default.
  bool broken = false;    ///< Whether the connection is closed by the peer or failed, so nothing more moves. `false` by default.
};

/** @brief One client's connection on the stack's sockets. */
class Peer {
public:
  Peer() = default;
  Peer(const Peer &) = delete;
  Peer &operator=(const Peer &) = delete;
  Peer(Peer &&) = delete;
  Peer &operator=(Peer &&) = delete;

  /** @brief Closes the connection if it is still open. */
  virtual ~Peer() = default;

  /**
   * @brief Takes the bytes that have arrived, without waiting.
   * @param room Where they go; the most taken is its size.
   * @return The bytes taken, `0` if none have arrived; `broken` once the peer closed its end and everything it sent was taken.
   */
  [[nodiscard]] virtual Transfer Receive(std::span<char> room) = 0;

  /**
   * @brief Hands bytes to the stack, without waiting.
   * @param data What to send.
   * @return The bytes the stack took, from `0` to the size of @p data; `broken` if the connection failed.
   */
  [[nodiscard]] virtual Transfer Send(std::span<const char> data) = 0;

  /** @brief Ends the connection after the last answer, so the peer reads it whole; the server closes it by destroying the peer afterwards. */
  virtual void Finish() = 0;

  /**
   * @brief What a poll loop waits on for this peer.
   * @return The stack's descriptor for the connection; `kNoHandle` if the stack has none.
   */
  [[nodiscard]] virtual int Handle() const = 0;
};

/** @brief A client that has just connected. */
struct Arrival {
  std::unique_ptr<Peer> peer;  ///< The client's connection; null if the stack could not keep it and has closed it. Null by default.
  SourceAddress source = 0;    ///< The address it connected from, in host byte order; `0` by default.
};

/** @brief The socket that waits for clients. */
class Listener {
public:
  Listener() = default;
  Listener(const Listener &) = delete;
  Listener &operator=(const Listener &) = delete;
  Listener(Listener &&) = delete;
  Listener &operator=(Listener &&) = delete;
  virtual ~Listener() = default;

  /**
   * @brief Takes one client that is waiting, without waiting for one.
   * @return The client; `std::nullopt` if none is waiting.
   */
  [[nodiscard]] virtual std::optional<Arrival> Accept() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_PEER_HPP_
