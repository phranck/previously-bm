//
// tcp_handle_ownership_test.cpp
//
// Tests of when Circle's transport layer deletes a connection
// (lib/net/transportlayer.cpp in the pinned integration). A socket keeps the
// handle of its connection and passes it to every call. When the peer resets
// the connection, the transport layer used to delete it at once, so the next
// Listen() or Connect() got the same handle for a new connection, and the
// socket then read, sent and closed on a connection that was not its own.
// With the patch a connection that has terminated stays until its socket gives
// the handle up with Disconnect(), and it takes no more segments meanwhile.
//
// The real transport layer and TCP connections run against a fake network layer
// that takes the segments the test delivers and keeps the ones sent, so every
// check reads what the client on the other side of the wire would see
// (tests/circle/tcp_network.hpp). The test calls only what the transport layer
// had before the patch, so it also builds from the Circle commit before it
// (tests/circle/red_run.py).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/types.h>

#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_network.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::AnyHas;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP handle ownership";
constexpr u16 kPort = 8810;                ///< The port the listening connections wait on.
constexpr u16 kResetClientPort = 40000;    ///< The port of the client that connects and resets.
constexpr u32 kClientSequence = 1000;      ///< The sequence number of the client's first SYN.
constexpr u32 kNextClientSequence = 9000;  ///< The sequence number of the client's SYN after its reset.

/// @brief A client connects to the waiting connection and then resets the connection.
/// @param network The network, with a connection waiting.
/// @param client_port The client's port.
void ClientConnectsAndResets(Network &network, u16 client_port) {
  const std::vector<Segment> synack = network.ClientSends(client_port, kFlagSyn, kClientSequence, 0);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "a client's SYN is answered with a SYN/ACK");
  const u32 acknowledgment = synack.empty() ? 0 : synack.at(0).sequence + 1;
  network.ClientSends(client_port, kFlagAck, kClientSequence + 1, acknowledgment);
  network.ClientSends(client_port, kFlagReset | kFlagAck, kClientSequence + 1, acknowledgment);
}

/// @brief A connection the peer reset keeps its handle until its owner gives it up.
void TestAResetConnectionKeepsItsHandle() {
  Network network(kPort);
  Check(network.Listen() == 0, kName, "a connection waits with the handle 0");
  ClientConnectsAndResets(network, kResetClientPort);
  Check(!network.HasPeer(0), kName, "the reset connection has no peer");
  Check(network.Listen() != 0, kName, "a new connection does not get the handle of the reset one");
  network.Disconnect(0);
  Check(network.Listen() == 0, kName, "once its owner gives the handle up, a new connection gets it");
}

/// @brief A terminated connection whose handle is still held takes no segment, not even one from its own client and port.
void TestATerminatedConnectionTakesNoSegments() {
  Network network(kPort);
  Check(network.Listen() == 0, kName, "a connection waits with the handle 0");
  ClientConnectsAndResets(network, kResetClientPort);
  const int waiting = network.Listen();
  const std::vector<Segment> answer = network.ClientSends(kResetClientPort, kFlagSyn, kNextClientSequence, 0);
  Check(!AnyHas(answer, kFlagReset), kName, "the client's new SYN from the same port is not answered with a RST");
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, "but with a SYN/ACK");
  Check(network.HasPeer(waiting), kName, "by the waiting connection");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAResetConnectionKeepsItsHandle();
  TestATerminatedConnectionTakesNoSegments();
  return prvsly::test::Finish();
}
