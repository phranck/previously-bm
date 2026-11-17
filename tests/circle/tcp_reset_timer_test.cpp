//
// tcp_reset_timer_test.cpp
//
// Tests that a TCP connection of Circle's (lib/net/tcpconnection.cpp in the
// pinned integration) runs no retransmission timer
// once it is closed. A connection that is closed by a reset, or by the ACK
// of its last FIN, stays in Circle's table until the transport layer's next
// pass deletes it (CTransportLayer::Process() in lib/net/transportlayer.cpp).
// A retransmission timer that runs out in between finds the connection in
// CLOSED, a state the timer's handler does not expect, and Circle stops the
// kernel with a panic. With the patch every step into CLOSED that can leave
// the timer running stops it first.
//
// Each test drives one real CTCPConnection as the transport layer does, a
// segment and then a pass of Process(), against the fake network layer
// (tests/circle/tcp_connection.hpp). The connection is not deleted when it
// closes, so the test sees the timers it left behind. The timer stub
// (stubs/circle/timer.h) records every kernel timer that is started and not
// cancelled, and runs none of them.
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
using prvsly::test::tcp_connection::kStateCloseWait;
using prvsly::test::tcp_connection::kStateEstablished;
using prvsly::test::tcp_connection::kStateLastAck;
using prvsly::test::tcp_connection::kStateSynReceived;
using prvsly::test::tcp_connection::LiveTimers;
using prvsly::test::tcp_connection::Open;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP reset timer";
constexpr u16 kOwnPort = 80;               ///< The Pi's port, the one of its web server.
constexpr u16 kPeerPort = 40000;           ///< The peer's port.
constexpr u32 kPeerSequence = 5000;        ///< The sequence number of the peer's SYN.
constexpr unsigned kPayloadBytes = 100;    ///< The data the Pi sends in one segment, less than an MSS.
constexpr u32 kResetSequence = 0;          ///< The sequence number of a RST that SYN-SENT takes; it checks only the ACK.

/// @brief Opens a passive connection: the peer's SYN, the Pi's SYN/ACK, the peer's ACK.
/// @param connection A connection opened with `Open::kPassive`.
/// @return The Pi's initial sequence number, which its SYN/ACK carries.
u32 Establish(Connection &connection) {
  const std::vector<Segment> synack = connection.PeerSends(kFlagSyn, kPeerSequence, 0);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "the Pi answers the peer's SYN with a SYN/ACK");
  const u32 initial = synack.empty() ? 0 : synack.at(0).sequence;
  connection.PeerSends(kFlagAck, kPeerSequence + 1, initial + 1);
  Check(connection.IsIn(kStateEstablished), kName, "the peer's ACK of the SYN/ACK makes the connection ESTABLISHED");
  return initial;
}

/// @brief A reset of an ESTABLISHED connection with data in flight stops the retransmission timer that data started.
void TestAResetEstablishedConnectionRunsNoTimer() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const u32 initial = Establish(connection);

  const std::vector<Segment> data = connection.PiSends(kPayloadBytes);
  Check(data.size() == 1 && data.at(0).data_length == kPayloadBytes, kName, "the Pi sends its data in one segment");
  Check(LiveTimers() > 0, kName, "a retransmission timer runs for the data the peer has not acknowledged");

  connection.PeerSends(kFlagReset | kFlagAck, kPeerSequence + 1, initial + 1);
  Check(connection.IsClosed(), kName, "the peer's RST in the window closes the ESTABLISHED connection: it has no peer");
  Check(LiveTimers() == 0, kName, "the connection the RST closed runs no timer");
}

/// @brief A reset that refuses an active open in SYN-SENT stops the timer of the SYN.
void TestAResetInSynSentRunsNoTimer() {
  Connection connection(kName, Open::kActive, kOwnPort, kPeerPort);
  const std::vector<Segment> syn = connection.TakeSent();
  Check(syn.size() == 1 && syn.at(0).flags == kFlagSyn, kName, "the active open sends a SYN");
  Check(LiveTimers() > 0, kName, "a retransmission timer runs for the SYN");

  connection.PeerSends(kFlagReset | kFlagAck, kResetSequence, syn.empty() ? 0 : syn.at(0).sequence + 1);
  Check(connection.IsClosed(), kName, "the peer's RST with the ACK of the SYN refuses the connection: it has no peer");
  Check(LiveTimers() == 0, kName, "the connection the RST refused in SYN-SENT runs no timer");
}

/// @brief A reset in SYN-RECEIVED after a simultaneous open stops the timer of the SYN/ACK.
void TestAResetInSynReceivedRunsNoTimer() {
  Connection connection(kName, Open::kActive, kOwnPort, kPeerPort);
  connection.TakeSent();

  const std::vector<Segment> synack = connection.PeerSends(kFlagSyn, kPeerSequence, 0);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "the peer's own SYN is answered with a SYN/ACK");
  Check(connection.IsIn(kStateSynReceived), kName, "and the connection is in SYN-RECEIVED");
  Check(LiveTimers() > 0, kName, "a retransmission timer runs for the SYN/ACK");

  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
  Check(connection.IsClosed(), kName, "the peer's RST in the window closes the connection in SYN-RECEIVED: it has no peer");
  Check(LiveTimers() == 0, kName, "the connection the RST closed in SYN-RECEIVED runs no timer");
}

/// @brief The normal close after the peer's FIN: the ACK of the Pi's FIN in LAST-ACK stops the FIN's timer.
void TestTheAckOfTheLastFinRunsNoTimer() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const u32 initial = Establish(connection);

  const std::vector<Segment> ack = connection.PeerSends(kFlagFin | kFlagAck, kPeerSequence + 1, initial + 1);
  Check(ack.size() == 1 && ack.at(0).flags == kFlagAck && ack.at(0).acknowledgment == kPeerSequence + 2, kName,
        "the Pi acknowledges the peer's FIN");
  Check(connection.IsIn(kStateCloseWait), kName, "and the connection is in CLOSE-WAIT");

  const std::vector<Segment> fin = connection.PiCloses();
  Check(fin.size() == 1 && fin.at(0).flags == (kFlagFin | kFlagAck), kName, "the Pi's close sends its FIN");
  Check(connection.IsIn(kStateLastAck), kName, "and the connection is in LAST-ACK");
  Check(LiveTimers() > 0, kName, "a retransmission timer runs for the FIN");

  connection.PeerSends(kFlagAck, kPeerSequence + 2, initial + 2);
  Check(connection.IsClosed(), kName, "the peer's ACK of the FIN closes the connection: it has no peer");
  Check(LiveTimers() == 0, kName, "the connection the ACK of its FIN closed runs no timer");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAResetEstablishedConnectionRunsNoTimer();
  TestAResetInSynSentRunsNoTimer();
  TestAResetInSynReceivedRunsNoTimer();
  TestTheAckOfTheLastFinRunsNoTimer();
  return prvsly::test::Finish();
}
