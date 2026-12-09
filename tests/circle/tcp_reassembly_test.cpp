//
// tcp_reassembly_test.cpp
//
// Tests of the reassembly of out-of-order segments in Circle's TCP connections
// (lib/net/tcpconnection.cpp and lib/net/reassemblyqueue.cpp in the pinned
// integration). A segment after a gap waits in the reassembly queue until the
// gap is filled. A peer may fill the gap with a retransmission that reaches
// past the gap into the segments that wait, as Linux does when it collapses
// segments into one on retransmission. The connection then has to take what
// waits beyond the retransmission's end, and acknowledge up to the end of
// everything it holds in order.
//
// The real transport layer and TCP connections run against a fake network layer
// that takes the segments the test delivers and keeps the ones sent, so every
// check reads what the peer on the other side of the wire would see
// (tests/circle/tcp_network.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/tcpconnection.h>
#include <circle/types.h>

#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_network.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::kPeerMss;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP reassembly";

/// The receive window the connections are given, in segments of 1460 bytes: `44`, Circle's largest without window
/// scaling, so the test runs against Circle's develop branch as well.
constexpr unsigned kWindowSegments = 44;

constexpr u16 kPort = 8810;            ///< The port the listening connection waits on.
constexpr u16 kClientPort = 40000;     ///< The port of the client that connects.
constexpr u32 kClientSequence = 1000;  ///< The sequence number of the client's SYN.
constexpr int kHandle = 0;             ///< The handle of the only connection.

/// The segments that wait behind the gap: `3`.
constexpr u32 kWaitingSegments = 3;

/// @brief Opens a connection from a client to the Pi.
/// @param network The network, with no connection yet.
/// @param acknowledgment Set to what the client acknowledges of the Pi's sequence.
/// @return The sequence number of the client's first byte of data.
u32 Accept(Network &network, u32 &acknowledgment) {
  Check(network.Listen() == kHandle, kName, "the connection waits with the handle 0");
  const std::vector<Segment> synack = network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0);
  Check(synack.size() == 1, kName, "the SYN is answered");
  acknowledgment = synack.empty() ? 0 : synack.at(0).sequence + 1;
  network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, acknowledgment);
  Check(network.HasPeer(kHandle), kName, "the handshake completes");
  return kClientSequence + 1;
}

/// The bytes of the segment that is lost: `500`, less than a full segment, as a sender's last segment of a write or
/// of a TLS record is.
constexpr u32 kShortBytes = 500;

/// @brief Sends data from the client.
/// @param network The network.
/// @param sequence The data's sequence number.
/// @param acknowledgment What the client acknowledges.
/// @param bytes How many bytes of data the segment holds, `kPeerMss` at most.
/// @return What the Pi acknowledges in its last answer; `0` without one.
u32 SendData(Network &network, u32 sequence, u32 acknowledgment, u32 bytes) {
  const std::vector<u8> data(bytes);
  const std::vector<Segment> answer = network.ClientSends(kClientPort, kFlagAck, sequence, acknowledgment, data);
  return answer.empty() ? 0 : answer.back().acknowledgment;
}

/// @brief A retransmission that fills the gap and reaches into the first waiting segment lets every waiting one
/// through.
void TestACollapsedRetransmissionTakesWhatWaits() {
  Network network(kPort);
  u32 acknowledgment = 0;
  const u32 first = Accept(network, acknowledgment);
  const u32 gap = first + kPeerMss;
  Check(SendData(network, first, acknowledgment, kPeerMss) == gap, kName, "the first segment is acknowledged");
  const u32 behind = gap + kShortBytes;
  for (u32 index = 0; index < kWaitingSegments; ++index) {
    Check(SendData(network, behind + (index * kPeerMss), acknowledgment, kPeerMss) == gap, kName,
          "a segment behind the gap waits, and the ACK stays at the gap");
  }
  const u32 end = behind + (kWaitingSegments * kPeerMss);
  Check(SendData(network, gap, acknowledgment, kPeerMss) == end, kName,
        "a full retransmission of the short lost segment and the start of the next lets every waiting segment "
        "through");
}

/// @brief A retransmission that covers a short waiting segment whole and reaches into the next lets the rest through.
void TestARetransmissionCoveringAWaitingSegmentTakesTheRest() {
  Network network(kPort);
  u32 acknowledgment = 0;
  const u32 first = Accept(network, acknowledgment);
  const u32 gap = first + kPeerMss;
  Check(SendData(network, first, acknowledgment, kPeerMss) == gap, kName, "the first segment is acknowledged");
  const u32 covered = gap + kShortBytes;
  const u32 last = covered + kShortBytes;
  Check(SendData(network, covered, acknowledgment, kShortBytes) == gap, kName, "a short segment behind the gap waits");
  Check(SendData(network, last, acknowledgment, kPeerMss) == gap, kName, "a full segment behind it waits too");
  Check(SendData(network, gap, acknowledgment, kPeerMss) == last + kPeerMss, kName,
        "a retransmission covering the short waiting segment whole lets the full one behind it through");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  CTCPConnection::SetReceiveWindow(kWindowSegments);
  TestACollapsedRetransmissionTakesWhatWaits();
  TestARetransmissionCoveringAWaitingSegmentTakesTheRest();
  return prvsly::test::Finish();
}
