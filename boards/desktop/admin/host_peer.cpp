/**
 * @file host_peer.cpp
 * @brief The admin's clients on the host's sockets: see `host_peer.hpp`.
 *
 * The listening socket and the connections it accepts are the desktop
 * network's (`boards/desktop/network/host_network.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/admin/host_peer.hpp"

#include "boards/desktop/network/host_network.hpp"
#include "interface/admin-access/source_address.hpp"
#include "interface/admin-frame/connection_table.hpp"

#include <poll.h>
#include <sys/socket.h>

#include <array>
#include <chrono>
#include <memory>
#include <new>
#include <utility>

namespace prvsly::desktop {

namespace {

/**
 * @brief Reads and throws away what a peer sends, for a limited time.
 * @param socket The socket, whose sending side is already shut.
 */
void DrainPeer(int socket) {
  std::array<std::byte, kDrainChunkBytes> sink{};
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(kDrainMilliseconds);
  while (true) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
    pollfd waiting{.fd = socket, .events = POLLIN, .revents = 0};
    if (left <= 0 || poll(&waiting, 1, static_cast<int>(left)) <= 0 || TcpReceive(socket, sink) == kBroken) {
      return;
    }
  }
}

}  // namespace

HostPeer::~HostPeer() { CloseSocket(m_nSocket); }

admin::Transfer HostPeer::Receive(std::span<char> room) {
  const int received = TcpReceive(m_nSocket, std::as_writable_bytes(room));
  return received == kBroken ? admin::Transfer{.bytes = 0, .broken = true} : admin::Transfer{.bytes = static_cast<std::size_t>(received), .broken = false};
}

admin::Transfer HostPeer::Send(std::span<const char> data) {
  const int sent = TcpSend(m_nSocket, std::as_bytes(data));
  return sent == kBroken ? admin::Transfer{.bytes = 0, .broken = true} : admin::Transfer{.bytes = static_cast<std::size_t>(sent), .broken = false};
}

void HostPeer::Finish() {
  static_cast<void>(shutdown(m_nSocket, SHUT_WR));  // a peer that is gone needs no goodbye
  DrainPeer(m_nSocket);
}

HostListener::~HostListener() { CloseSocket(m_nListener); }

bool HostListener::Listen(std::uint16_t port) {
  const std::optional<LoopbackListener> listening = ListenOnLoopback(port, static_cast<int>(admin::kConnectionSlots));
  if (!listening) {
    return false;
  }
  m_nListener = listening->socket;
  m_nPort = listening->port;
  return true;
}

std::optional<admin::Arrival> HostListener::Accept() {
  const std::optional<AcceptedConnection> accepted = AcceptWaiting(m_nListener);
  if (!accepted) {
    return std::nullopt;
  }
  admin::Arrival arrival{.peer = std::unique_ptr<admin::Peer>(new (std::nothrow) HostPeer(accepted->connection)), .source = accepted->source};  // NOLINT(cppcoreguidelines-owning-memory): the unique_ptr takes it at once
  if (arrival.peer == nullptr) {
    CloseSocket(accepted->connection);
  }
  return arrival;
}

}  // namespace prvsly::desktop
