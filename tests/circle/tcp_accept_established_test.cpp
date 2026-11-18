//
// tcp_accept_established_test.cpp
//
// Tests of Accept() on a passive TCP connection of Circle's
// (lib/net/tcpconnection.cpp in the pinned integration). Accept() hands the
// connection out only once its handshake is complete, so a task that serves
// it never gets a handshake that a port scanner or a broken client abandons.
// While the handshake is in SYN-RECEIVED, or back in LISTEN after its peer
// reset it, Accept() goes on waiting; it ends when the peer's ACK completes a
// handshake, and fails when one times out. A connection whose peer sent its
// request and its FIN before the accepting task ran is handed out with the
// request.
//
// Each test drives one real CTCPConnection as the transport layer does
// (tests/circle/tcp_connection.hpp). While Accept() waits, the event stub
// (stubs/circle/sched/synchronizationevent.h) runs what the test does as the
// network task, as PiAcceptsWhile() sets it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/error.h>
#include <circle/types.h>

#include <optional>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_connection.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_connection::Connection;
using prvsly::test::tcp_connection::kStateCloseWait;
using prvsly::test::tcp_connection::kStateEstablished;
using prvsly::test::tcp_connection::Open;
using prvsly::test::tcp_wire::Extras;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP accept established";
constexpr u16 kOwnPort = 80;          ///< The Pi's port, the one of its web server.
constexpr u16 kPeerPort = 40000;      ///< The port of the first peer.
constexpr u16 kNextPeerPort = 40001;  ///< The port of the next peer, after the first one reset its handshake.
constexpr u32 kPeerSequence = 5000;   ///< The sequence number of the first peer's SYN.
constexpr u32 kNextSequence = 9000;   ///< The sequence number of the next peer's SYN.

/// @brief The Pi's initial sequence number from the SYN/ACK the Pi answered a SYN with.
/// @param synack The segments the Pi sent in answer to the SYN.
/// @return The SYN/ACK's sequence number; `0` when the Pi did not send exactly one SYN/ACK.
u32 InitialOf(const std::vector<Segment> &synack) {
  const bool one_synack = synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck);
  Check(one_synack, kName, "the Pi answers a SYN with a SYN/ACK");
  return one_synack ? synack.at(0).sequence : 0;
}

/// @brief Accept() waits through SYN-RECEIVED and hands the connection out once the peer's ACK completes the handshake.
void TestAcceptWaitsForTheHandshake() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const u32 initial = InitialOf(connection.PeerSends(kFlagSyn, kPeerSequence, 0));
  const Connection::Accepted accepted = connection.PiAcceptsWhile([&connection, initial](unsigned wait) {
    if (wait == 0) {
      connection.PeerSends(kFlagAck, kPeerSequence + 1, initial + 1);
    }
  });
  Check(accepted.waits > 0, kName, "Accept() waits while the handshake is in SYN-RECEIVED");
  Check(accepted.result >= 0 && connection.IsIn(kStateEstablished), kName,
        "and hands the connection out once the peer's ACK completed it");
  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
}

/// @brief A handshake its peer resets does not end the wait, and the next peer's completed handshake does.
void TestAResetHandshakeDoesNotEndTheWait() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  InitialOf(connection.PeerSends(kFlagSyn, kPeerSequence, 0));
  u32 next_initial = 0;
  const Connection::Accepted accepted = connection.PiAcceptsWhile([&connection, &next_initial](unsigned wait) {
    if (wait == 0) {
      connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
    } else if (wait == 1) {
      next_initial = InitialOf(connection.PeerSendsFrom(kNextPeerPort, kFlagSyn, kNextSequence, 0));
    } else if (wait == 2) {
      connection.PeerSendsFrom(kNextPeerPort, kFlagAck, kNextSequence + 1, next_initial + 1);
    }
  });
  Check(accepted.waits == 3, kName, "Accept() waits through a handshake the peer reset and the next peer's SYN");
  Check(accepted.result >= 0 && connection.IsIn(kStateEstablished), kName,
        "and hands the connection out once the next peer completed its handshake");
  connection.PeerSendsFrom(kNextPeerPort, kFlagReset, kNextSequence + 1, 0);
  Check(connection.IsClosed(), kName, "the connection it handed out is the next peer's");
}

/// @brief A handshake that times out while Accept() waits ends the wait with the timeout.
void TestAHandshakeThatTimesOutFailsTheAccept() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  InitialOf(connection.PeerSends(kFlagSyn, kPeerSequence, 0));
  const Connection::Accepted accepted =
      connection.PiAcceptsWhile([&connection](unsigned /* wait */) { connection.TimersRunOut(); });
  Check(accepted.result == -NET_ERROR_CONNECTION_TIMED_OUT, kName,
        "Accept() of a handshake that times out fails with the timeout");
  Check(connection.IsClosed(), kName, "and the connection is closed");
}

/// @brief A connection whose peer sent its request and its FIN before the accepting task ran is handed out with them.
void TestAConnectionClosedByItsPeerIsHandedOutWithItsData() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const u32 initial = InitialOf(connection.PeerSends(kFlagSyn, kPeerSequence, 0));
  connection.PeerSends(kFlagAck, kPeerSequence + 1, initial + 1);
  const Extras request{.mss = std::nullopt, .data = {'G', 'E', 'T'}};
  connection.PeerSendsFrom(kPeerPort, kFlagAck | kFlagFin, kPeerSequence + 1, initial + 1, request);
  Check(connection.IsIn(kStateCloseWait), kName, "the peer's request and FIN leave the connection in CLOSE-WAIT");
  Check(connection.PiAccepts() >= 0, kName, "Accept() hands a connection out in CLOSE-WAIT");
  Check(connection.PiReceives() == static_cast<int>(request.data.size()), kName, "with the peer's request");

  connection.PiCloses();
  const u32 after_request = kPeerSequence + 1 + static_cast<u32>(request.data.size()) + 1;
  connection.PeerSends(kFlagAck, after_request, initial + 2);
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAcceptWaitsForTheHandshake();
  TestAResetHandshakeDoesNotEndTheWait();
  TestAHandshakeThatTimesOutFailsTheAccept();
  TestAConnectionClosedByItsPeerIsHandedOutWithItsData();
  return prvsly::test::Finish();
}
