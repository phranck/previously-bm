//
// tcp_receive_window_test.cpp
//
// Tests of the receive window Circle's TCP connections advertise
// (lib/net/tcpconnection.cpp in the pinned integration). A connection queues
// the data it receives until the user takes it. The window it advertises
// shrinks by the data that waits and opens again when the user takes it, so a
// sender that is faster than the user waits for the user (RFC 793 section 3.7)
// and never has more than one window outstanding. Without the change the
// window stays at its full size and the connection takes all data the sender
// has, however much of it waits.
//
// The real transport layer and TCP connections run against a fake network layer
// that takes the segments the test delivers and keeps the ones sent, so every
// check reads what the client on the other side of the wire would see
// (tests/circle/tcp_network.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/netbuffer.h>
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

constexpr const char *kName = "TCP receive window";
constexpr u16 kPort = 8810;            ///< The port the listening connection waits on.
constexpr u16 kClientPort = 40000;     ///< The port of the client that sends the data.
constexpr u32 kClientSequence = 1000;  ///< The sequence number of the client's SYN.
constexpr int kHandle = 0;             ///< The handle of the only connection.

/// @brief The connection seen from the client, after the handshake.
struct Connection {
  u32 window = 0;           ///< The window of the Pi's SYN/ACK, the largest it advertises, in bytes; default `0`.
  u32 acknowledgment = 0;   ///< What the client acknowledges of the Pi's sequence; default `0`.
  u32 next_sequence = 0;    ///< The sequence number of the client's next byte of data; default `0`.
};

/// @brief Opens a connection from the client to the Pi.
/// @param network The network, with no connection yet.
/// @return The connection, with no data sent yet.
Connection Connect(Network &network) {
  Check(network.Listen() == kHandle, kName, "the connection waits with the handle 0");
  const std::vector<Segment> synack = network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "the SYN is answered with a SYN/ACK");
  Connection connection;
  connection.window = synack.empty() ? 0 : synack.at(0).window;
  connection.acknowledgment = synack.empty() ? 0 : synack.at(0).sequence + 1;
  connection.next_sequence = kClientSequence + 1;
  network.ClientSends(kClientPort, kFlagAck, connection.next_sequence, connection.acknowledgment);
  Check(network.HasPeer(kHandle), kName, "the handshake completes");
  Check(connection.window >= kPeerMss, kName, "the SYN/ACK advertises a window of at least one segment");
  return connection;
}

/// @brief Sends one full segment of data from the client.
/// @param network The network.
/// @param connection The connection; its next sequence number moves past the data.
/// @return The segments the Pi sent in answer.
std::vector<Segment> SendSegment(Network &network, Connection &connection) {
  const std::vector<u8> data(kPeerMss);
  std::vector<Segment> answer =
      network.ClientSends(kClientPort, kFlagAck, connection.next_sequence, connection.acknowledgment, data);
  connection.next_sequence += kPeerMss;
  return answer;
}

/// @brief Sends as many full segments as the window of the SYN/ACK holds.
/// @param network The network.
/// @param connection The connection, with no data sent yet.
/// @return The number of segments sent.
u32 FillTheWindow(Network &network, Connection &connection) {
  const u32 segments = connection.window / kPeerMss;
  for (u32 index = 0; index < segments; ++index) {
    SendSegment(network, connection);
  }
  return segments;
}

/// @brief Takes all data that waits on the connection, as the user does.
/// @param network The network.
/// @return The bytes taken.
u32 TakeAllData(Network &network) {
  u32 taken = 0;
  CNetBuffer *buffer = nullptr;
  int length = 0;
  while ((length = network.Transport().Receive(&buffer, MSG_DONTWAIT, kHandle)) > 0) {
    taken += static_cast<u32>(length);
    delete buffer;
    buffer = nullptr;
  }
  return taken;
}

/// @brief Each segment of data that waits shrinks the advertised window by its length.
void TestTheWindowShrinksWhileDataWaits() {
  Network network(kPort);
  Connection connection = Connect(network);
  const u32 segments = connection.window / kPeerMss;
  bool shrinks = true;
  for (u32 index = 1; index <= segments; ++index) {
    const std::vector<Segment> answer = SendSegment(network, connection);
    const bool acknowledged = !answer.empty() && answer.back().acknowledgment == connection.next_sequence;
    shrinks = shrinks && acknowledged && answer.back().window == connection.window - index * kPeerMss;
  }
  Check(shrinks, kName, "each acknowledged segment shrinks the window by its length");
}

/// @brief A segment the closed window has no room for is not taken.
void TestASegmentBeyondAClosedWindowIsNotTaken() {
  Network network(kPort);
  Connection connection = Connect(network);
  FillTheWindow(network, connection);
  const u32 window_end = connection.next_sequence;
  const std::vector<Segment> answer = SendSegment(network, connection);
  Check(!answer.empty() && answer.back().acknowledgment == window_end, kName,
        "the segment past the closed window is not acknowledged");
  Check(!answer.empty() && answer.back().window == 0, kName, "the answer advertises a closed window");
  Check(TakeAllData(network) == connection.window / kPeerMss * kPeerMss, kName,
        "only the data the window had room for waits");
}

/// @brief Taking the data opens the window again and tells the sender at once.
void TestTakingTheDataOpensTheWindow() {
  Network network(kPort);
  Connection connection = Connect(network);
  FillTheWindow(network, connection);
  Check(network.Pass().empty(), kName, "nothing is sent while the data waits");
  TakeAllData(network);
  const std::vector<Segment> update = network.Pass();
  Check(update.size() == 1 && update.at(0).flags == kFlagAck && update.at(0).data_length == 0, kName,
        "taking the data sends one ACK");
  Check(!update.empty() && update.at(0).window == connection.window, kName, "which opens the window to its full size");
  Check(!update.empty() && update.at(0).acknowledgment == connection.next_sequence, kName,
        "and acknowledges all data");
  const std::vector<Segment> answer = SendSegment(network, connection);
  Check(!answer.empty() && answer.back().acknowledgment == connection.next_sequence, kName,
        "the next segment is taken");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestTheWindowShrinksWhileDataWaits();
  TestASegmentBeyondAClosedWindowIsNotTaken();
  TestTakingTheDataOpensTheWindow();
  return prvsly::test::Finish();
}
