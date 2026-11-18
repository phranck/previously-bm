//
// tcp_listen_again_test.cpp
//
// Tests of a passive TCP connection of Circle's (lib/net/tcpconnection.cpp in
// the pinned integration) that goes back to LISTEN after a handshake that did
// not complete. Nothing of that handshake may reach the next peer: neither the
// data its SYN carried, which the connection queued for the task that will
// read from it, nor the MSS its SYN named, which the connection would send
// the next peer's data with.
//
// Each test drives one real CTCPConnection as the transport layer does
// (tests/circle/tcp_connection.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/types.h>

#include <optional>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_connection.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_connection::Connection;
using prvsly::test::tcp_connection::kStateEstablished;
using prvsly::test::tcp_connection::kStateListen;
using prvsly::test::tcp_connection::Open;
using prvsly::test::tcp_wire::Extras;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP listen again";
constexpr u16 kOwnPort = 80;           ///< The Pi's port, the one of its web server.
constexpr u16 kFirstPeerPort = 40000;  ///< The port of the peer whose handshake does not complete.
constexpr u16 kNextPeerPort = 40001;   ///< The port of the next peer, whose handshake completes.
constexpr u32 kFirstSequence = 5000;   ///< The sequence number of the first peer's SYN.
constexpr u32 kOtherSequence = 7000;   ///< The sequence number of the first peer's second SYN, which opens another connection.
constexpr u32 kNextSequence = 9000;    ///< The sequence number of the next peer's SYN.
/// The MSS the first peer's SYN names, in bytes: `100`, far below the MSS of RFC 1122 the next peer gets.
constexpr u16 kFirstPeerMss = 100;
/// The MSS the Pi sends with to a peer whose SYN names none, in bytes: `536`, RFC 1122 section 4.2.2.6.
constexpr u16 kDefaultMss = 536;

/// @brief The first peer's SYN, which names `kFirstPeerMss` and carries three bytes of data, answered with a SYN/ACK.
/// @param connection A connection opened with `Open::kPassive`.
void FirstPeerOpensWithData(Connection &connection) {
  const Extras extras{.mss = kFirstPeerMss, .data = {'s', 'y', 'n'}};
  const std::vector<Segment> synack = connection.PeerSendsFrom(kFirstPeerPort, kFlagSyn, kFirstSequence, 0, extras);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName,
        "the Pi answers the first peer's SYN with a SYN/ACK");
}

/// @brief The next peer completes its handshake with the connection, its SYN naming no MSS, and the Pi takes it over;
/// then the test checks that nothing of the first peer's handshake reached it, and the next peer resets.
/// @param connection The connection, back in LISTEN.
void NextPeerFindsNothingOfTheFirst(Connection &connection) {
  Check(connection.IsIn(kStateListen), kName, "the connection waits in LISTEN for the next peer");
  const std::vector<Segment> synack =
      connection.PeerSendsFrom(kNextPeerPort, kFlagSyn, kNextSequence, 0, Extras{.mss = std::nullopt, .data = {}});
  const u32 acknowledgment = synack.size() == 1 ? synack.at(0).sequence + 1 : 0;
  connection.PeerSendsFrom(kNextPeerPort, kFlagAck, kNextSequence + 1, acknowledgment);
  Check(connection.IsIn(kStateEstablished), kName, "the next peer completes its handshake");
  Check(connection.PiAccepts() >= 0, kName, "and the Pi takes the connection over");
  Check(connection.PiReceives() == 0, kName, "the next peer's connection holds no byte of the first peer's SYN");
  Check(connection.PiMss() == kDefaultMss, kName,
        "and sends with RFC 1122's MSS, as the next peer's SYN names none, not with the first peer's");
  connection.PeerSendsFrom(kNextPeerPort, kFlagReset, kNextSequence + 1, 0);
}

/// @brief A handshake the peer resets leaves nothing for the next peer.
void TestAResetHandshakeLeavesNothing() {
  Connection connection(kName, Open::kPassive, kOwnPort, kFirstPeerPort);
  FirstPeerOpensWithData(connection);
  connection.PeerSendsFrom(kFirstPeerPort, kFlagReset, kFirstSequence + 1, 0);
  NextPeerFindsNothingOfTheFirst(connection);
}

/// @brief A handshake that a SYN opening another connection replaces leaves nothing for the next peer.
void TestAReplacedHandshakeLeavesNothing() {
  Connection connection(kName, Open::kPassive, kOwnPort, kFirstPeerPort);
  FirstPeerOpensWithData(connection);
  connection.PeerSendsFrom(kFirstPeerPort, kFlagSyn, kOtherSequence, 0);
  NextPeerFindsNothingOfTheFirst(connection);
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAResetHandshakeLeavesNothing();
  TestAReplacedHandshakeLeavesNothing();
  return prvsly::test::Finish();
}
