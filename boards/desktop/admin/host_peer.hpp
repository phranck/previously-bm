/**
 * @file host_peer.hpp
 * @brief The admin's clients on the host's sockets: a connected socket as a `Peer`, and the listening socket as a `Listener`.
 *
 * A connection that ends is closed after its peer's remaining bytes are read
 * for up to `kDrainMilliseconds`, so a body that was not read cannot turn into a
 * reset that destroys the answer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_ADMIN_HOST_PEER_HPP_
#define PRVSLY_BOARDS_DESKTOP_ADMIN_HOST_PEER_HPP_

#include "boards/desktop/network/host_network.hpp"
#include "interface/admin-frame/peer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::desktop {

/// The longest a closing connection's peer is read for before the socket is closed, in milliseconds: `100`.
inline constexpr int kDrainMilliseconds = 100;

/// The bytes read and thrown away at a time while a connection is drained: `512`.
inline constexpr std::size_t kDrainChunkBytes = 512;

/** @brief One client's connected socket. */
class HostPeer final : public admin::Peer {
public:
  /**
   * @brief A peer over a socket the host accepted.
   * @param socket The connected socket, which the peer closes; `0` or more.
   */
  explicit HostPeer(int socket) : m_nSocket(socket) {}
  HostPeer(const HostPeer &) = delete;
  HostPeer &operator=(const HostPeer &) = delete;
  HostPeer(HostPeer &&) = delete;
  HostPeer &operator=(HostPeer &&) = delete;

  /** @brief Closes the socket. */
  ~HostPeer() override;

  /**
   * @brief Takes what the socket received, without waiting.
   * @param room Where it goes.
   * @return The bytes taken; `broken` once the socket is closed or failed.
   */
  [[nodiscard]] admin::Transfer Receive(std::span<char> room) override;

  /**
   * @brief Sends over the socket, without waiting.
   * @param data What to send.
   * @return The bytes the socket took; `broken` if it failed.
   */
  [[nodiscard]] admin::Transfer Send(std::span<const char> data) override;

  /** @brief Shuts the sending side, then reads and throws away what the peer still sends for up to `kDrainMilliseconds`. */
  void Finish() override;

  /**
   * @brief The descriptor a poll loop waits on.
   * @return The socket.
   */
  [[nodiscard]] int Handle() const override { return m_nSocket; }

private:
  int m_nSocket;  ///< The connected socket; `kNoSocket` is never held.
};

/** @brief The listening socket on the loopback. */
class HostListener final : public admin::Listener {
public:
  HostListener() = default;
  HostListener(const HostListener &) = delete;
  HostListener &operator=(const HostListener &) = delete;
  HostListener(HostListener &&) = delete;
  HostListener &operator=(HostListener &&) = delete;

  /** @brief Closes the listening socket. */
  ~HostListener() override;

  /**
   * @brief Starts listening on the loopback.
   * @param port The port; `0` for any port that is free, which `Port()` then names.
   * @return `false` if the socket cannot be made, bound or put to listen.
   */
  [[nodiscard]] bool Listen(std::uint16_t port);

  /**
   * @brief The port the socket listens on.
   * @return The port after a successful `Listen()`; `0` before.
   */
  [[nodiscard]] std::uint16_t Port() const { return m_nPort; }

  /**
   * @brief The descriptor a poll loop waits on.
   * @return The listening socket; `kNoSocket` before `Listen()`.
   */
  [[nodiscard]] int Handle() const { return m_nListener; }

  /**
   * @brief Takes one client that is waiting, without waiting for one.
   * @return The client, its address in host byte order; `std::nullopt` if none is waiting.
   */
  [[nodiscard]] std::optional<admin::Arrival> Accept() override;

private:
  int m_nListener = kNoSocket;  ///< The listening socket; `kNoSocket` before `Listen()`.
  std::uint16_t m_nPort = 0;    ///< The port it listens on; `0` before `Listen()`.
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_ADMIN_HOST_PEER_HPP_
