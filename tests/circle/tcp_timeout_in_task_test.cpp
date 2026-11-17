//
// tcp_timeout_in_task_test.cpp
//
// Tests of the timeouts that end a closing TCP connection of Circle's
// (lib/net/tcpconnection.cpp in the pinned integration): the wait in
// TIME-WAIT and the FIN timeout in FIN-WAIT-2. Their timer runs out in the
// timer interrupt, which can come in the middle of the network task handing
// the connection a segment. So the timer only marks that it ran out, and the
// connection enters CLOSED in its next pass of Process(), in the task, where
// no segment is being handled.
//
// Each test drives one real CTCPConnection as the transport layer does
// (tests/circle/tcp_connection.hpp). The timer stub (stubs/circle/timer.h)
// runs the connection's timers only when a test lets them run out, and
// TimersRunOutAlone() lets them run out without a pass of Process().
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
using prvsly::test::tcp_connection::kStateFinWait2;
using prvsly::test::tcp_connection::kStateTimeWait;
using prvsly::test::tcp_connection::LiveTimers;
using prvsly::test::tcp_connection::Open;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP timeout in the task";
constexpr u16 kOwnPort = 80;         ///< The Pi's port, the one of its web server.
constexpr u16 kPeerPort = 40000;     ///< The peer's port.
constexpr u32 kPeerSequence = 5000;  ///< The sequence number of the peer's SYN.

/// @brief The peer opens the connection, the Pi closes it first, and the peer acknowledges the Pi's FIN, which leaves
/// the connection in FIN-WAIT-2 with its FIN timeout running.
/// @param connection A connection opened with `Open::kPassive`.
/// @return The Pi's initial sequence number.
u32 PiClosesFirst(Connection &connection) {
  const std::vector<Segment> synack = connection.PeerSends(kFlagSyn, kPeerSequence, 0);
  const u32 initial = synack.size() == 1 ? synack.at(0).sequence : 0;
  connection.PeerSends(kFlagAck, kPeerSequence + 1, initial + 1);
  connection.PiCloses();
  connection.PeerSends(kFlagAck, kPeerSequence + 1, initial + 2);
  Check(connection.IsIn(kStateFinWait2), kName, "the peer's ACK of the Pi's FIN leaves the connection in FIN-WAIT-2");
  return initial;
}

/// @brief The wait in TIME-WAIT that runs out closes the connection in the task's next pass, not in the timer.
void TestTimeWaitEndsInTheTask() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  const u32 initial = PiClosesFirst(connection);
  connection.PeerSends(kFlagFin | kFlagAck, kPeerSequence + 1, initial + 2);
  Check(connection.IsIn(kStateTimeWait), kName, "the peer's FIN makes the connection wait in TIME-WAIT");

  connection.TimersRunOutAlone();
  Check(connection.IsIn(kStateTimeWait), kName, "the TIME-WAIT timer that runs out changes no state in the interrupt");
  connection.TimersRunOut();
  Check(connection.IsClosed(), kName, "the next pass of the task closes the connection");
  Check(LiveTimers() == 0, kName, "which runs no timer");
}

/// @brief The FIN timeout in FIN-WAIT-2 that runs out closes the connection in the task's next pass, not in the timer.
void TestTheFinTimeoutEndsInTheTask() {
  Connection connection(kName, Open::kPassive, kOwnPort, kPeerPort);
  PiClosesFirst(connection);

  connection.TimersRunOutAlone();
  Check(connection.IsIn(kStateFinWait2), kName, "the FIN timeout that runs out changes no state in the interrupt");
  connection.TimersRunOut();
  Check(connection.IsClosed(), kName, "the next pass of the task closes the connection");
  Check(LiveTimers() == 0, kName, "which runs no timer");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestTimeWaitEndsInTheTask();
  TestTheFinTimeoutEndsInTheTask();
  return prvsly::test::Finish();
}
