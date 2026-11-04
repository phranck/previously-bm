//
// networklayer.h
//
// Stands in for Circle's `CNetworkLayer` in the TCP tests,
// `patches/circle/tcp_repeated_syn_test.cpp` and
// `patches/circle/tcp_reset_timer_test.cpp`. The transport layer and its
// connections only receive packets from the network layer and send packets
// to it (`lib/net/transportlayer.cpp`, `lib/net/tcpconnection.cpp`). This one
// takes the packets the test puts in and keeps the ones sent, so the test sees
// what a peer on the other side of the wire sees.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_NETWORKLAYER_H_
#define PRVSLY_TOOLS_PATCHES_NETWORKLAYER_H_

#include <circle/net/icmphandler.h>
#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/netbuffer.h>
#include <circle/net/netconfig.h>
#include <circle/net/sizes.h>
#include <circle/types.h>

#include <cstddef>
#include <deque>
#include <vector>

/// @brief The size of the options of an IP header, as Circle's `networklayer.h`
/// defines it: `0`, as Circle sends none. The TCP connection takes it off
/// the size of the segment it offers (`lib/net/tcpconnection.cpp`).
#define IP_OPTION_SIZE 0

/// @brief Circle's network layer, as a wire the test holds both ends of.
class CNetworkLayer {
 public:
  /// @brief A packet the layer received from the wire and has not yet
  /// handed to the transport layer.
  struct TReceived {
    /// Who sent it; default is the address of no host.
    CIPAddress sender;
    /// Who it was sent to; default is the address of no host.
    CIPAddress receiver;
    /// The packet, a TCP segment, which the transport layer deletes; default
    /// `nullptr`.
    CNetBuffer *packet = nullptr;
  };

  /// @brief What `Send()` kept of a sent packet.
  struct TSent {
    /// Who it was sent to; default is the address of no host.
    CIPAddress receiver;
    /// The packet's bytes, the TCP header and the data after it; default empty.
    std::vector<u8> bytes;
  };

  /// @brief Puts a packet on the wire towards the transport layer.
  /// @param sender Who sent it.
  /// @param receiver Who it is for.
  /// @param packet The TCP segment, a receive buffer; the transport layer
  /// takes it over.
  void Deliver(const CIPAddress &sender, const CIPAddress &receiver, CNetBuffer *packet) {
    m_Received.push_back({sender, receiver, packet});
  }

  /// @brief Takes the packets sent so far.
  /// @return The packets in the order they were sent; the layer holds none
  /// of them afterwards.
  std::vector<TSent> TakeSent() {
    std::vector<TSent> sent;
    sent.swap(m_Sent);
    return sent;
  }

  /// @brief Sends a packet, as Circle's layer does: keeps its bytes and
  /// deletes it.
  /// @param receiver Who the packet is for.
  /// @param packet The packet, which the layer takes over.
  /// @param protocol The IP protocol, unused.
  /// @param routerAlert Whether the router is to look at it, unused; default
  /// `FALSE`.
  /// @return `TRUE`, as Circle's layer does when it sent the packet.
  boolean Send(const CIPAddress &receiver, CNetBuffer *packet, [[maybe_unused]] int protocol,
               [[maybe_unused]] boolean routerAlert = FALSE) {
    const auto *bytes = static_cast<const u8 *>(packet->GetPtr());
    m_Sent.push_back({receiver, std::vector<u8>(bytes, bytes + packet->GetLength())});
    delete packet;
    return TRUE;
  }

  /// @brief Hands out the next packet the test delivered.
  /// @param sender Receives who sent it.
  /// @param receiver Receives who it was for.
  /// @param protocol Receives the IP protocol, always `IPPROTO_TCP`.
  /// @return The packet, which the caller deletes, or `nullptr` when none is
  /// waiting.
  CNetBuffer *Receive(CIPAddress *sender, CIPAddress *receiver, int *protocol) {
    if (m_Received.empty()) {
      return nullptr;
    }
    const TReceived next = m_Received.front();
    m_Received.pop_front();
    sender->Set(next.sender);
    receiver->Set(next.receiver);
    *protocol = IPPROTO_TCP;
    return next.packet;
  }

  /// @brief Hands out an ICMP notification; the test delivers none.
  /// @param type Unused.
  /// @param sender Unused.
  /// @param receiver Unused.
  /// @param sendPort Unused.
  /// @param receivePort Unused.
  /// @param protocol Unused.
  /// @return `FALSE`, there is none.
  boolean ReceiveNotification([[maybe_unused]] TICMPNotificationType *type, [[maybe_unused]] CIPAddress *sender,
                              [[maybe_unused]] CIPAddress *receiver, [[maybe_unused]] u16 *sendPort,
                              [[maybe_unused]] u16 *receivePort, [[maybe_unused]] int *protocol) {
    return FALSE;
  }

  /// @brief Joins a multicast group, which a UDP connection does; the wire
  /// has none.
  /// @param groupAddress The group; unused.
  /// @return `TRUE`, as Circle's layer does when it joined.
  boolean JoinHostGroup([[maybe_unused]] const CIPAddress &groupAddress) { return TRUE; }

  /// @brief Leaves a multicast group, which a UDP connection does; the wire
  /// has none.
  /// @param groupAddress The group; unused.
  /// @return `TRUE`, as Circle's layer does when it left.
  boolean LeaveHostGroup([[maybe_unused]] const CIPAddress &groupAddress) { return TRUE; }

 private:
  /// The packets delivered and not yet received; default empty.
  std::deque<TReceived> m_Received;
  /// The packets sent and not yet taken; default empty.
  std::vector<TSent> m_Sent;
};

#endif  // PRVSLY_TOOLS_PATCHES_NETWORKLAYER_H_
