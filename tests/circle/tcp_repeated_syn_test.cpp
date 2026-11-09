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
// (stubs/circle/net/networklayer.h) that takes the segments the test delivers
// and keeps the ones sent, so every check reads what the client on the other
// side of the wire would see (tests/circle/tcp_wire.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/transportlayer.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_wire::AnyHas;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;
using prvsly::test::tcp_wire::Wire;

constexpr const char *kName = "TCP repeated SYN";
constexpr u16 kPort = 8810;                 ///< The port the listening connections wait on.
constexpr u16 kFirstClientPort = 40000;     ///< The port of the client whose SYN is repeated.
constexpr u16 kSecondClientPort = 50000;    ///< The port of the client that frees the first slot.
constexpr u16 kThirdClientPort = 50001;     ///< The port of a client that connects after the repeat.
constexpr u32 kFirstClientSequence = 5000;  ///< The sequence number of the first client's SYN.
constexpr u32 kOtherClientSequence = 1000;  ///< The sequence number of the SYNs of the other clients.
constexpr unsigned kClockSeconds = 1000;    ///< The time of the clock when the first SYN arrives.
constexpr unsigned kClockTicksFirst = 10;   ///< The tick of the clock when the first SYN arrives.
constexpr unsigned kClockTicksLater = 60;   ///< The tick when the repeated SYN arrives, half a second later.

/// @brief The network and the transport layer under test, with a client's view of the wire.
class Network {
 public:
  /// @brief Makes the network with the Pi's address set and no connection.
  Network() : m_Transport(m_Wire.Config(), m_Wire.Layer()) { CTimer::Get()->SetClock(kClockSeconds, kClockTicksFirst); }

  /// @brief Opens a listening connection, as `CSocket` does for each entry of its table.
  /// @return The connection's handle, the lowest free one.
  int Listen() { return m_Transport.Listen(kPort, IPPROTO_TCP); }

  /// @brief Gives up a handle, as `CSocket::Accept()` does for a waiting connection that has terminated.
  /// @param handle The handle.
  void Disconnect(int handle) {
    m_Transport.Disconnect(handle);
    m_Transport.Process();
    m_Wire.TakeSent();
  }

  /// @brief Sends a segment from a client to the Pi and lets the transport layer handle it.
  /// @param client_port The client's port.
  /// @param flags The segment's flags, `kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when `kFlagAck` is not set.
  /// @return The segments the Pi sent in answer, in the order it sent them.
  std::vector<Segment> ClientSends(u16 client_port, u16 flags, u32 sequence, u32 acknowledgment) {
    m_Wire.Deliver(client_port, kPort, flags, sequence, acknowledgment);
    m_Transport.Process();
    return m_Wire.TakeSent();
  }

  /// @brief Sends two segments from a client to the Pi before the transport layer handles either, as when both wait in its queue.
  /// @param client_port The client's port.
  /// @param first The first segment's flags, sequence number and acknowledgment number.
  /// @param second The second segment's flags, sequence number and acknowledgment number.
  /// @return The segments the Pi sent in answer to both, in the order it sent them.
  std::vector<Segment> ClientSendsTwo(u16 client_port, const Segment &first, const Segment &second) {
    m_Wire.Deliver(client_port, kPort, first.flags, first.sequence, first.acknowledgment);
    m_Wire.Deliver(client_port, kPort, second.flags, second.sequence, second.acknowledgment);
    m_Transport.Process();
    return m_Wire.TakeSent();
  }

  /// @brief Moves the clock, as time passes between a client's SYN and its repeat.
  /// @param ticks The tick the clock shows afterwards.
  void SetTick(unsigned ticks) { CTimer::Get()->SetClock(kClockSeconds, ticks); }

  /// @brief Whether the connection with a handle has a peer, as `CTransportLayer::IsConnected()` says: it has passed the SYN.
  /// @param handle The connection's handle.
  /// @return `true` for a connection past SYN-SENT that is not in TIME-WAIT, `false` for a listening one.
  bool HasPeer(int handle) const { return m_Transport.IsConnected(handle) != FALSE; }

 private:
  Wire m_Wire;                  ///< The wire to the clients, with the Pi's network configuration.
  CTransportLayer m_Transport;  ///< The transport layer under test.
};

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
  Network network;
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
  Network network;
  const Segment first = ArrangeSynReceivedAboveAListener(network);

  network.SetTick(kClockTicksLater);
  network.ClientSends(kFirstClientPort, kFlagSyn, kFirstClientSequence, 0);
  const std::vector<Segment> answer = network.ClientSends(kFirstClientPort, kFlagAck, kFirstClientSequence + 1, first.sequence + 1);
  Check(!AnyHas(answer, kFlagReset), kName, "the client's ACK of the first SYN/ACK is not answered with a RST");
  Check(!network.HasPeer(0), kName, "and no second connection exists");
}

/// @brief A SYN from another client still reaches the waiting connection.
void TestANewClientStillReachesAWaitingConnection() {
  Network network;
  ArrangeSynReceivedAboveAListener(network);

  const std::vector<Segment> answer = network.ClientSends(kThirdClientPort, kFlagSyn, kOtherClientSequence, 0);
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, "a SYN from another client is answered with a SYN/ACK");
  Check(network.HasPeer(0), kName, "by the waiting connection");
}

/// @brief A client resets its connection and connects again from the same port; the new SYN reaches a listening connection and not the one the reset closed.
void TestASynAfterAResetReachesAListener() {
  Network network;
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

/// @brief Dumps memory, which `CNetBuffer::Dump()` does for debugging and the test never calls; Circle's `debug.cpp` needs the Arm kernel's symbols.
/// @param pStart Unused.
/// @param nBytes Unused.
/// @param pSource Unused.
/// @param nFlags Unused.
void DebugHexDump(const void *pStart, unsigned nBytes, const char *pSource, unsigned nFlags) {
  static_cast<void>(pStart);
  static_cast<void>(nBytes);
  static_cast<void>(pSource);
  static_cast<void>(nFlags);
}

/// @brief Reports a failed `assert()` of Circle's code and stops the program, as Circle's `assert.h` expects.
/// @param pExpr The expression that failed.
/// @param pFile The file it stands in.
/// @param nLine The line it stands on.
extern "C" void assertion_failed(const char *pExpr, const char *pFile, unsigned nLine) {
  static_cast<void>(std::fprintf(stderr, "assertion failed: %s (%s:%u)\n", pExpr, pFile, nLine));
  std::abort();
}

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestARepeatedSynIsAnsweredWithTheSameSynAck();
  TestTheAckOfTheFirstSynAckIsNotReset();
  TestANewClientStillReachesAWaitingConnection();
  TestASynAfterAResetReachesAListener();
  return prvsly::test::Finish();
}
