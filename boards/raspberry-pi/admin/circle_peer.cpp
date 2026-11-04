/**
 * @file circle_peer.cpp
 * @brief The admin's clients on Circle's sockets: see `circle_peer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/circle_peer.hpp"

#include <circle/net/in.h>
#include <circle/net/ipaddress.h>

#include <algorithm>
#include <cstring>
#include <new>

namespace prvsly {

namespace {

/// Bits in a byte: `8`, for building an address from its bytes.
constexpr unsigned kBitsPerByte = 8;

/**
 * @brief An address as the admin counts it.
 * @param address The client's address, set.
 * @return Its four bytes as one number, the first byte the most significant.
 */
admin::SourceAddress SourceOf(const CIPAddress &address) {
  const u8 *bytes = address.Get();
  admin::SourceAddress source = 0;
  for (unsigned index = 0; index < IP_ADDRESS_SIZE; ++index) {
    source = (source << kBitsPerByte) | bytes[index];  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): Circle hands the address over as four bytes
  }
  return source;
}

}  // namespace

admin::Transfer CirclePeer::Receive(std::span<char> room) {
  if (m_nStagedUsed == m_nStagedLength) {
    const int received = m_pSocket->Receive(m_Staged.data(), static_cast<unsigned>(m_Staged.size()), MSG_DONTWAIT);
    if (received < 0) {
      return {.bytes = 0, .broken = true};
    }
    m_nStagedLength = static_cast<std::size_t>(received);
    m_nStagedUsed = 0;
  }
  const std::size_t count = std::min(room.size(), m_nStagedLength - m_nStagedUsed);
  std::ranges::copy(std::span<const char>(m_Staged).subspan(m_nStagedUsed, count), room.begin());
  m_nStagedUsed += count;
  return {.bytes = count, .broken = false};
}

admin::Transfer CirclePeer::Send(std::span<const char> data) {
  if (data.empty()) {
    return {};
  }
  const CSocket::TStatus status = m_pSocket->GetStatus();
  if (!status.bConnected) {
    return {.bytes = 0, .broken = true};
  }
  if (!status.bTxReady) {
    return {};
  }
  const int sent = m_pSocket->Send(data.data(), static_cast<unsigned>(data.size()), MSG_DONTWAIT);
  if (sent < 0) {
    return {.bytes = 0, .broken = true};
  }
  return {.bytes = static_cast<std::size_t>(sent), .broken = false};
}

bool CircleListener::Listen(std::uint16_t port) { return m_Socket.Bind(port) >= 0 && m_Socket.Listen(kAdminBacklog) >= 0; }

std::optional<admin::Arrival> CircleListener::Accept() {
  // Circle's Accept() waits until a connection is made, so it is called only for one that is.
  if (!m_Socket.GetStatus().bRxReady) {
    return std::nullopt;
  }
  CIPAddress address;
  u16 port = 0;
  std::unique_ptr<CSocket> socket{m_Socket.Accept(&address, &port)};
  if (!socket) {
    return std::nullopt;
  }
  admin::Arrival arrival{.peer = nullptr, .source = SourceOf(address)};
  // A peer that cannot be made leaves the socket to close on its way out. `new` without the nothrow tag would stop the Pi where this must answer.
  arrival.peer.reset(new (std::nothrow) CirclePeer(std::move(socket)));  // NOLINT(cppcoreguidelines-owning-memory): a smart pointer takes it at once, and `make_unique` cannot refuse
  return arrival;
}

}  // namespace prvsly
