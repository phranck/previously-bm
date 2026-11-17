//
// tcp_half_open_test.cpp
//
// Tests of the passive TCP handshake of Circle's (lib/net/tcpconnection.cpp in
// the pinned integration) when it does not complete. A listening connection
// that answers a SYN with its SYN/ACK repeats that SYN/ACK on a timer and ends
// in CLOSED once the peer has not answered after the last repeat, so a client
// that never sends its ACK, such as a port scanner, does not hold a connection
// for good. A peer's RST, or a SYN that opens another connection, sends a
// connection in SYN-RECEIVED back to LISTEN only while nobody has taken it
// over: once Accept() has handed it out or Close() was called, it ends in
// CLOSED and tells the task that holds it, and never takes another client.
//
// Each test drives one real CTCPConnection as the transport layer does
// (tests/circle/tcp_connection.hpp). The timer stub (stubs/circle/timer.h)
// runs the connection's timers only when a test lets them run out.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/error.h>
#include <circle/types.h>

#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_connection.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_connection::Connection;
using prvsly::test::tcp_connection::kStateEstablished;
using prvsly::test::tcp_connection::kStateListen;
using prvsly::test::tcp_connection::kStateSynReceived;
using prvsly::test::tcp_connection::LiveTimers;
using prvsly::test::tcp_connection::Open;
using prvsly::test::tcp_wire::AnyHas;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP half-open handshake";
constexpr u16 kOwnPort = 80;            ///< The Pi's port, the one of its web server.
constexpr u16 kPeerPort = 40000;        ///< The port of the peer whose handshake does not complete.
constexpr u16 kNextPeerPort = 40001;    ///< The port of the next client of the same address.
constexpr u32 kPeerSequence = 5000;     ///< The sequence number of the peer's SYN.
constexpr u32 kOtherSequence = 9000;    ///< The sequence number of a SYN that opens another connection.
/// How often the test lets the timers run out before it counts a handshake as one that never ends: more than
/// Circle repeats any segment (`MAX_RETRANSMISSIONS` in `tcpconnection.cpp`).
constexpr unsigned kRunOutLimit = 20;

/// @brief The peer's SYN, answered with the Pi's SYN/ACK.
/// @param connection A connection opened with `Open::kPassive`.
/// @return The SYN/ACK; all `0` when the Pi did not send exactly one.
Segment PeerOpens(Connection &connection) {
  const std::vector<Segment> synack = connection.PeerSends(kFlagSyn, kPeerSequence, 0);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "the Pi answers the peer's SYN with a SYN/ACK");
  return synack.size() == 1 ? synack.at(0) : Segment{};
}

/// @brief A SYN/ACK the peer does not acknowledge is repeated, and the handshake ends in CLOSED after the last repeat.
void TestAnUnansweredSynAckIsRepeatedAndTimesOut() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const Segment synack = PeerOpens(connection);
  Check(LiveTimers() > 0, kName, "a retransmission timer runs for the SYN/ACK of a passive open");

  const std::vector<Segment> repeat = connection.TimersRunOut();
  Check(repeat.size() == 1 && repeat.at(0).flags == (kFlagSyn | kFlagAck) && repeat.at(0).sequence == synack.sequence,
        kName, "when it runs out, the Pi sends the same SYN/ACK again");

  for (unsigned run = 0; run < kRunOutLimit && !connection.IsClosed(); ++run) {
    connection.TimersRunOut();
  }
  Check(connection.IsClosed(), kName, "a handshake the peer never completes ends in CLOSED");
  Check(LiveTimers() == 0, kName, "and runs no timer");
  Check(connection.PiReceives() == -NET_ERROR_CONNECTION_TIMED_OUT, kName, "a task that reads from it learns that it timed out");
}

/// @brief The peer's ACK of the SYN/ACK stops the SYN/ACK's timer.
void TestTheHandshakeStopsTheTimer() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const Segment synack = PeerOpens(connection);
  connection.PeerSends(kFlagAck, kPeerSequence + 1, synack.sequence + 1);
  Check(connection.IsIn(kStateEstablished), kName, "the peer's ACK of the SYN/ACK makes the connection ESTABLISHED");
  Check(LiveTimers() == 0, kName, "and stops the timer of the SYN/ACK");
  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
}

/// @brief A RST before anybody took the connection over sends it back to LISTEN, without a timer, for the next client.
void TestAResetBeforeAcceptReturnsToListen() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PeerOpens(connection);
  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
  Check(connection.IsIn(kStateListen), kName, "a RST before Accept() sends the connection back to LISTEN");
  Check(LiveTimers() == 0, kName, "with no timer");

  const std::vector<Segment> next = connection.PeerSendsFrom(kNextPeerPort, kFlagSyn, kOtherSequence, 0);
  Check(next.size() == 1 && next.at(0).flags == (kFlagSyn | kFlagAck), kName, "and it answers the next client's SYN");
  connection.PeerSendsFrom(kNextPeerPort, kFlagReset, kOtherSequence + 1, 0);
}

/// @brief A SYN that opens another connection, before anybody took this one over, sends it back to LISTEN without a timer.
void TestAnotherSynBeforeAcceptReturnsToListen() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PeerOpens(connection);
  connection.PeerSends(kFlagSyn, kOtherSequence, 0);
  Check(connection.IsIn(kStateListen), kName, "a SYN with another sequence number before Accept() sends the connection back to LISTEN");
  Check(LiveTimers() == 0, kName, "with no timer");
}

/// @brief A RST after Accept() handed the connection out closes it and tells its task; it never takes another client.
void TestAResetAfterAcceptClosesTheConnection() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PeerOpens(connection);
  Check(connection.PiAccepts() >= 0, kName, "Accept() hands the connection out in SYN-RECEIVED");

  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
  Check(connection.IsClosed(), kName, "a RST after Accept() closes the connection");
  Check(LiveTimers() == 0, kName, "which runs no timer");
  Check(connection.PiReceives() == -NET_ERROR_CONNECTION_RESET, kName, "a task that reads from it learns that it was reset");

  const std::vector<Segment> next = connection.PeerSendsFrom(kNextPeerPort, kFlagSyn, kOtherSequence, 0);
  Check(!AnyHas(next, kFlagSyn), kName, "the connection answers no other client's SYN");
}

/// @brief A RST after Close() was called closes the connection; a connection its owner gave up never listens again.
void TestAResetAfterCloseClosesTheConnection() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PeerOpens(connection);
  connection.PiCloses();
  Check(connection.IsIn(kStateSynReceived), kName, "Close() in SYN-RECEIVED waits for the handshake to send its FIN");

  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
  Check(connection.IsClosed(), kName, "a RST after Close() closes the connection");
  Check(LiveTimers() == 0, kName, "which runs no timer");
}

/// @brief A SYN that opens another connection after Accept() is answered with a RST and closes the handed-out connection.
void TestAnotherSynAfterAcceptClosesTheConnection() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PeerOpens(connection);
  Check(connection.PiAccepts() >= 0, kName, "Accept() hands the connection out in SYN-RECEIVED");

  const std::vector<Segment> answer = connection.PeerSends(kFlagSyn, kOtherSequence, 0);
  Check(AnyHas(answer, kFlagReset) && !AnyHas(answer, kFlagSyn), kName, "a SYN with another sequence number after Accept() is answered with a RST");
  Check(connection.IsClosed(), kName, "and closes the connection");
  Check(LiveTimers() == 0, kName, "which runs no timer");
}

/// @brief Accept() of a connection whose handshake went back to LISTEN before the accepting task ran again fails.
void TestAnAcceptAfterTheHandshakeWasResetFails() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PeerOpens(connection);
  connection.PeerSends(kFlagReset, kPeerSequence + 1, 0);
  Check(connection.PiAccepts() == -NET_ERROR_CONNECTION_RESET, kName, "Accept() of a connection that is back in LISTEN fails with a reset");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAnUnansweredSynAckIsRepeatedAndTimesOut();
  TestTheHandshakeStopsTheTimer();
  TestAResetBeforeAcceptReturnsToListen();
  TestAnotherSynBeforeAcceptReturnsToListen();
  TestAResetAfterAcceptClosesTheConnection();
  TestAResetAfterCloseClosesTheConnection();
  TestAnotherSynAfterAcceptClosesTheConnection();
  TestAnAcceptAfterTheHandshakeWasResetFails();
  return prvsly::test::Finish();
}
