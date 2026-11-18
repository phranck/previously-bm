//
// tcp_handshake_ack_test.cpp
//
// Tests of the ACK that completes a passive TCP handshake of Circle's
// (lib/net/tcpconnection.cpp in the pinned integration). In SYN-RECEIVED only
// an ACK of the SYN, SND.UNA < SEG.ACK =< SND.NXT, makes the connection
// ESTABLISHED, as RFC 9293 section 3.10.7.4 says; any other ACK is answered
// with a RST that carries its acknowledgment number as the sequence number,
// and the connection stays in SYN-RECEIVED with the SYN/ACK's timer running.
// An ACK of the ISS acknowledges nothing, and a connection that took it as the
// end of the handshake ran the SYN/ACK's retransmission timer in ESTABLISHED.
//
// Each test drives one real CTCPConnection as the transport layer does
// (tests/circle/tcp_connection.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/types.h>

#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_connection.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_connection::Connection;
using prvsly::test::tcp_connection::kStateEstablished;
using prvsly::test::tcp_connection::kStateSynReceived;
using prvsly::test::tcp_connection::LiveTimers;
using prvsly::test::tcp_connection::Open;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP handshake ACK";
constexpr u16 kOwnPort = 80;         ///< The Pi's port, the one of its web server.
constexpr u16 kPeerPort = 40000;     ///< The peer's port.
constexpr u32 kPeerSequence = 5000;  ///< The sequence number of the peer's SYN.

/// @brief An ACK of the ISS acknowledges nothing: it is answered with a RST, and the handshake goes on.
void TestAnAckOfTheIssDoesNotCompleteTheHandshake() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const std::vector<Segment> synack = connection.PeerSends(kFlagSyn, kPeerSequence, 0);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName,
        "the Pi answers the peer's SYN with a SYN/ACK");
  const u32 initial = synack.size() == 1 ? synack.at(0).sequence : 0;

  const std::vector<Segment> answer = connection.PeerSends(kFlagAck, kPeerSequence + 1, initial);
  Check(answer.size() == 1 && answer.at(0).flags == kFlagReset && answer.at(0).sequence == initial, kName,
        "an ACK of the ISS is answered with a RST whose sequence number is that acknowledgment number");
  Check(connection.IsIn(kStateSynReceived), kName, "and the connection stays in SYN-RECEIVED");
  Check(LiveTimers() > 0, kName, "with the SYN/ACK's timer running");

  connection.PeerSends(kFlagAck, kPeerSequence + 1, initial + 1);
  Check(connection.IsIn(kStateEstablished), kName, "the ACK of the SYN then makes the connection ESTABLISHED");
  Check(LiveTimers() == 0, kName, "and stops the SYN/ACK's timer");
  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAnAckOfTheIssDoesNotCompleteTheHandshake();
  return prvsly::test::Finish();
}
