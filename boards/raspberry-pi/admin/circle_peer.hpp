/**
 * @file circle_peer.hpp
 * @brief The admin's clients on Circle's sockets: a connected socket as a `Peer`, and the listening socket as a `Listener`.
 *
 * Circle's calls that could wait are never made while they would: a client is
 * accepted only when the listening socket says one is connected, bytes are
 * received with `MSG_DONTWAIT`, and bytes are sent with it only when the socket
 * says its transmit queue has room. A closed connection sends its last answer
 * and then a `FIN`, since Circle queues the `FIN` behind the bytes it still has
 * to send.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CIRCLE_PEER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CIRCLE_PEER_HPP_

#include "boards/raspberry-pi/circle/headers.hpp"
#include "interface/admin-frame/peer.hpp"

#include <circle/net/in.h>
#include <circle/netdevice.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>

namespace prvsly {

/// The most connections the listening socket keeps waiting before the admin accepts them: `16`, as many as the admin has slots (`admin::kConnectionSlots`), and no more than Circle's `SOCKET_MAX_LISTEN_BACKLOG`, `32`.
inline constexpr unsigned kAdminBacklog = 16;

/** @brief One client's connected socket. */
class CirclePeer final : public admin::Peer {
public:
  /**
   * @brief A peer over a socket Circle accepted.
   * @param socket The connected socket, which the peer closes; not null.
   */
  explicit CirclePeer(std::unique_ptr<CSocket> socket) : m_pSocket(std::move(socket)) {}

  /**
   * @brief Takes what the socket received, without waiting.
   *
   * Circle hands a received segment over whole and loses what a smaller buffer
   * cannot take, so each segment is received into a staging buffer of
   * `FRAME_BUFFER_SIZE` bytes and handed on as far as @p room takes it; the rest
   * stays staged for the next call.
   *
   * @param room Where the bytes go.
   * @return The bytes taken, `0` if none have arrived; `broken` once the peer has closed its end or the connection failed, and everything staged was handed on.
   */
  [[nodiscard]] admin::Transfer Receive(std::span<char> room) override;

  /**
   * @brief Hands bytes to the socket, without waiting.
   *
   * With `MSG_DONTWAIT` Circle's `CSocket::Send()` queues all of @p data and
   * then yields once, so a step that sends a whole piece of the wire
   * (`admin::kWireBytesMax`) waits for one round of the other tasks, and not
   * for one round after each segment (`lib/net/socket.cpp` in the pinned
   * integration).
   *
   * @param data What to send.
   * @return The bytes taken, which are all of @p data or none: none while the socket's transmit queue is full; `broken` if the connection failed.
   */
  [[nodiscard]] admin::Transfer Send(std::span<const char> data) override;

  /** @brief Nothing to do: closing the socket queues the `FIN` behind the answer, and Circle sends no reset for bytes it did not read. */
  void Finish() override {}

  /**
   * @brief What a poll loop waits on.
   * @return `admin::kNoHandle`; the admin's task steps every few milliseconds.
   */
  [[nodiscard]] int Handle() const override { return admin::kNoHandle; }

private:
  std::unique_ptr<CSocket> m_pSocket;                    ///< The connected socket; never null.
  std::array<char, FRAME_BUFFER_SIZE> m_Staged{};        ///< The segment last received, of which `m_nStagedLength` bytes count; all `0` at the start.
  std::size_t m_nStagedLength = 0;                       ///< The bytes of `m_Staged` that count, from `0` to its size; `0` at the start.
  std::size_t m_nStagedUsed = 0;                         ///< The bytes of them already handed on, from `0` to `m_nStagedLength`; `0` at the start.
};

/** @brief The listening socket. */
class CircleListener final : public admin::Listener {
public:
  /**
   * @brief A listener that does not listen yet.
   * @param network Circle's network, which is up; it outlives the listener.
   */
  explicit CircleListener(CNetSubSystem &network) : m_Socket(&network, IPPROTO_TCP) {}

  /**
   * @brief Starts listening.
   * @param port The port.
   * @return `false` if the port cannot be bound or the socket put to listen.
   */
  [[nodiscard]] bool Listen(std::uint16_t port);

  /**
   * @brief Takes one client that is connected, without waiting for one.
   * @return The client with its address in host byte order, whose `peer` is null if the peer could not be made; `std::nullopt` if no client is connected.
   */
  [[nodiscard]] std::optional<admin::Arrival> Accept() override;

private:
  CSocket m_Socket;  ///< The listening socket.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CIRCLE_PEER_HPP_
