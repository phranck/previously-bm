/**
 * @file tcp_network.hpp
 * @brief Circle's transport layer with its clients' view of the wire.
 *
 * The TCP tests, `tests/circle/tcp_repeated_syn_test.cpp`,
 * `tests/circle/tcp_receive_window_test.cpp`,
 * `tests/circle/tcp_window_scale_test.cpp`,
 * `tests/circle/tcp_reassembly_test.cpp` and
 * `tests/circle/tcp_half_close_test.cpp`, and the socket test,
 * `tests/circle/socket_send_yield_test.cpp`, run Circle's real
 * `CTransportLayer` and TCP connections (`lib/net/transportlayer.cpp`,
 * `lib/net/tcpconnection.cpp`) against the fake network layer of
 * `stubs/circle/net/networklayer.h`, through `tests/circle/tcp_wire.hpp`. Each
 * segment a client sends gets a pass of the transport layer's `Process()`, as
 * the network task gives it on the Pi.
 *
 * Only calls that Circle's `develop` branch has are made here, so a test built
 * on this header also builds from the Circle commit before the change it checks
 * (`tests/circle/red_run.py`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_TCP_NETWORK_HPP_
#define PRVSLY_TESTS_CIRCLE_TCP_NETWORK_HPP_

#include <circle/net/in.h>
#include <circle/net/transportlayer.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <vector>

#include "tests/circle/tcp_wire.hpp"

namespace prvsly::test::tcp_network {

/// @brief The network and the transport layer under test, with the clients' view of the wire.
class Network {
 public:
  /// @brief Makes the network with the Pi's address set, no connection, and the clock at
  /// `tcp_wire::kClockSeconds` and `tcp_wire::kClockTicks`.
  /// @param port The Pi's port, which the listening connections wait on and every client sends to.
  explicit Network(u16 port) : m_Port(port), m_Transport(m_Wire.Config(), m_Wire.Layer()) {
    CTimer::Get()->SetClock(tcp_wire::kClockSeconds, tcp_wire::kClockTicks);
  }

  /// @brief Opens a listening connection on the Pi's port, as `CSocket::Listen()` does for each entry of its table.
  /// @return The connection's handle, the lowest free one.
  int Listen() { return m_Transport.Listen(m_Port, IPPROTO_TCP); }

  /// @brief Gives up a handle, as a socket does before it forgets one, and lets the transport layer handle it.
  /// @param handle The handle.
  void Disconnect(int handle) {
    m_Transport.Disconnect(handle);
    Process();
  }

  /// @brief Gives the transport layer a pass, which deletes the connections it is done with, and forgets what the
  /// Pi sent meanwhile.
  void Process() {
    m_Transport.Process();
    m_Wire.TakeSent();
  }

  /// @brief Sends a segment from a client to the Pi and lets the transport layer handle it.
  /// @param client_port The client's port.
  /// @param flags The segment's flags, `tcp_wire::kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when `tcp_wire::kFlagAck` is not set.
  /// @param data The data after the header; default none.
  /// @param peer_window The window the segment advertises, and the window scale option of a SYN; default
  /// `tcp_wire::kPeerWindow` and none.
  /// @return The segments the Pi sent in answer, in the order it sent them.
  std::vector<tcp_wire::Segment> ClientSends(u16 client_port, u16 flags, u32 sequence, u32 acknowledgment,
                                             const std::vector<u8> &data = {},
                                             const tcp_wire::PeerWindow &peer_window = {}) {
    m_Wire.Deliver(client_port, m_Port, flags, sequence, acknowledgment, data, peer_window);
    return Pass();
  }

  /// @brief Gives the transport layer a pass without a new segment, as the network task does between two.
  /// @return The segments the Pi sent in the pass, in the order it sent them.
  std::vector<tcp_wire::Segment> Pass() {
    m_Transport.Process();
    return m_Wire.TakeSent();
  }

  /// @brief Moves the clock, as time passes between two segments of a client.
  /// @param ticks The tick the clock shows afterwards, at `tcp_wire::kClockSeconds`.
  void SetTick(unsigned ticks) { CTimer::Get()->SetClock(tcp_wire::kClockSeconds, ticks); }

  /// @brief Whether the connection with a handle has a peer, as `CTransportLayer::IsConnected()` says: it has
  /// passed the SYN.
  /// @param handle The connection's handle.
  /// @return `true` for a connection past SYN-SENT that is not in TIME-WAIT, `false` for a listening one.
  bool HasPeer(int handle) const { return m_Transport.IsConnected(handle) != FALSE; }

  /// @brief The transport layer itself, for a call this class does not make, or for a socket on top of it.
  /// @return The transport layer.
  CTransportLayer &Transport() { return m_Transport; }

  /// @brief The peers' address, for a connection the Pi opens.
  /// @return The address, `tcp_wire::Addresses::peer`.
  CIPAddress Peer() const { return m_Wire.Peer(); }

  /// @brief The Pi's network configuration, for a socket on top of the transport layer.
  /// @return The configuration; only its address is set.
  CNetConfig *Config() { return m_Wire.Config(); }

 private:
  u16 m_Port = 0;               ///< The Pi's port; set by the constructor.
  tcp_wire::Wire m_Wire;        ///< The wire to the clients, with the Pi's network configuration.
  CTransportLayer m_Transport;  ///< The transport layer under test.
};

}  // namespace prvsly::test::tcp_network

#endif  // PRVSLY_TESTS_CIRCLE_TCP_NETWORK_HPP_
