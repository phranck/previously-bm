//
// tcp_repeated_syn_test.cpp
//
// Tests of how Circle's transport layer and TCP connections answer a SYN that
// a client sends again (lib/net/transportlayer.cpp and lib/net/tcpconnection.cpp
// in the pinned integration). A client repeats its SYN
// when the SYN/ACK is late. Circle offers every segment to its connections in
// the order of their handles, and a listening connection takes any SYN, so a
// listening connection with a lower handle than the one the first SYN made
// answers the repeat as a new connection with a new sequence number. The
// client's ACK of the first SYN/ACK then falls outside that connection's
// window, and the connection answers it with a RST. With the patch the repeat
// reaches the connection it belongs to, which sends the same SYN/ACK again.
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

constexpr const char *kName = "TCP repeated SYN";
constexpr u16 kPort = 8810;                 ///< The port the listening connections wait on.
constexpr u16 kFirstClientPort = 40000;     ///< The port of the client whose SYN is repeated.
constexpr u16 kSecondClientPort = 50000;    ///< The port of the client that frees the first slot.
constexpr u16 kThirdClientPort = 50001;     ///< The port of a client that connects after the repeat.
constexpr u32 kFirstClientSequence = 5000;  ///< The sequence number of the first client's SYN.
constexpr u32 kOtherClientSequence = 1000;  ///< The sequence number of the SYNs of the other clients.
/// The tick when the repeated SYN arrives, half a second after the first SYN at `tcp_wire::kClockTicks`.
constexpr unsigned kClockTicksLater = 60;

/// @brief Makes the state a busy socket has: a connection that is in SYN-RECEIVED has a higher handle than a listening one.
///
/// Two connections wait. A client connects to the first one and resets, and its handle is given up, which frees the first slot. A second
/// client's SYN goes to the second connection. `CSocket::Accept()` then opens a new listening connection, which takes the free first slot.
/// @param network The network, with no connection yet.
/// @return What the Pi answered the second client's SYN with.
Segment ArrangeSynReceivedAboveAListener(Network &network) {
  Check(network.Listen() == 0 && network.Listen() == 1, kName, "two connections wait, with the handles 0 and 1");
  const std::vector<Segment> synack = network.ClientSends(kSecondClientPort, kFlagSyn, kOtherClientSequence, 0);
  Check(synack.size() == 1, kName, "the first client's SYN is answered once");
  network.ClientSends(kSecondClientPort, kFlagAck, kOtherClientSequence + 1, synack.at(0).sequence + 1);
  network.ClientSends(kSecondClientPort, kFlagReset | kFlagAck, kOtherClientSequence + 1, synack.at(0).sequence + 1);
  Check(!network.HasPeer(0), kName, "the reset connection is gone");
  network.Disconnect(0);

  const std::vector<Segment> answer = network.ClientSends(kFirstClientPort, kFlagSyn, kFirstClientSequence, 0);
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck) && answer.at(0).acknowledgment == kFirstClientSequence + 1, kName,
        "a SYN is answered with a SYN/ACK");
  Check(network.HasPeer(1), kName, "the connection with the handle 1 took the SYN");
  Check(network.Listen() == 0, kName, "the new waiting connection takes the free handle 0, below the one in SYN-RECEIVED");
  return answer.at(0);
}

/// @brief A repeated SYN reaches the connection in SYN-RECEIVED, which answers it with its first SYN/ACK.
void TestARepeatedSynIsAnsweredWithTheSameSynAck() {
  Network network(kPort);
  const Segment first = ArrangeSynReceivedAboveAListener(network);

  network.SetTick(kClockTicksLater);
  const std::vector<Segment> answer = network.ClientSends(kFirstClientPort, kFlagSyn, kFirstClientSequence, 0);
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, "the repeated SYN is answered with one SYN/ACK");
  Check(!answer.empty() && answer.at(0).sequence == first.sequence, kName, "the SYN/ACK has the sequence number of the first");
  Check(!answer.empty() && answer.at(0).acknowledgment == kFirstClientSequence + 1, kName, "and acknowledges the SYN");
  Check(!network.HasPeer(0), kName, "the repeated SYN makes no second connection: the waiting one still waits");
}

/// @brief After a repeated SYN, the client's ACK of the first SYN/ACK completes the connection.
void TestTheAckOfTheFirstSynAckIsNotReset() {
  Network network(kPort);
  const Segment first = ArrangeSynReceivedAboveAListener(network);

  network.SetTick(kClockTicksLater);
  network.ClientSends(kFirstClientPort, kFlagSyn, kFirstClientSequence, 0);
  const std::vector<Segment> answer = network.ClientSends(kFirstClientPort, kFlagAck, kFirstClientSequence + 1, first.sequence + 1);
  Check(!AnyHas(answer, kFlagReset), kName, "the client's ACK of the first SYN/ACK is not answered with a RST");
  Check(!network.HasPeer(0), kName, "and no second connection exists");
}

/// @brief A SYN from another client still reaches the waiting connection.
void TestANewClientStillReachesAWaitingConnection() {
  Network network(kPort);
  ArrangeSynReceivedAboveAListener(network);

  const std::vector<Segment> answer = network.ClientSends(kThirdClientPort, kFlagSyn, kOtherClientSequence, 0);
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, "a SYN from another client is answered with a SYN/ACK");
  Check(network.HasPeer(0), kName, "by the waiting connection");
}

/// @brief A client resets its connection and connects again from the same port; the new SYN reaches a listening connection and not the one the reset closed.
void TestASynAfterAResetReachesAListener() {
  Network network(kPort);
  Check(network.Listen() == 0 && network.Listen() == 1, kName, "two connections wait, with the handles 0 and 1");
  const std::vector<Segment> synack = network.ClientSends(kFirstClientPort, kFlagSyn, kFirstClientSequence, 0);
  const u32 acknowledgment = synack.empty() ? 0 : synack.at(0).sequence + 1;
  network.ClientSends(kFirstClientPort, kFlagAck, kFirstClientSequence + 1, acknowledgment);
  const std::vector<Segment> answer =
      network.ClientSendsTwo(kFirstClientPort, {kFlagReset | kFlagAck, kFirstClientSequence + 1, acknowledgment, 0},
                             {kFlagSyn, kOtherClientSequence, 0, 0});
  Check(!AnyHas(answer, kFlagReset), kName, "the new SYN after the reset is not answered with a RST");
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, "but with a SYN/ACK");
  Check(network.HasPeer(1), kName, "by the connection that waited");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestARepeatedSynIsAnsweredWithTheSameSynAck();
  TestTheAckOfTheFirstSynAckIsNotReset();
  TestANewClientStillReachesAWaitingConnection();
  TestASynAfterAResetReachesAListener();
  return prvsly::test::Finish();
}
