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

constexpr const char *kName = "TCP handle ownership";
constexpr u16 kPort = 8810;              ///< The port the listening connections wait on.
constexpr u16 kResetClientPort = 40000;  ///< The port of the client that connects and resets.
constexpr u32 kClientSequence = 1000;      ///< The sequence number of the client's first SYN.
constexpr u32 kNextClientSequence = 9000;  ///< The sequence number of the client's SYN after its reset.
constexpr unsigned kClockSeconds = 1000;  ///< The time of the clock during the tests.
constexpr unsigned kClockTicks = 10;      ///< The tick of the clock during the tests.

/// @brief The network and the transport layer under test, with a client's view of the wire.
class Network {
 public:
  /// @brief Makes the network with the Pi's address set and no connection.
  Network() : m_Transport(m_Wire.Config(), m_Wire.Layer()) { CTimer::Get()->SetClock(kClockSeconds, kClockTicks); }

  /// @brief Opens a listening connection, as `CSocket` does for each entry of its table.
  /// @return The connection's handle, the lowest free one.
  int Listen() { return m_Transport.Listen(kPort, IPPROTO_TCP); }

  /// @brief Gives up a handle, as `CSocket` does before it forgets one.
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

  /// @brief A client connects to the waiting connection and then resets the connection.
  /// @param client_port The client's port.
  void ClientConnectsAndResets(u16 client_port) {
    const std::vector<Segment> synack = ClientSends(client_port, kFlagSyn, kClientSequence, 0);
    Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "a client's SYN is answered with a SYN/ACK");
    const u32 acknowledgment = synack.empty() ? 0 : synack.at(0).sequence + 1;
    ClientSends(client_port, kFlagAck, kClientSequence + 1, acknowledgment);
    ClientSends(client_port, kFlagReset | kFlagAck, kClientSequence + 1, acknowledgment);
  }

  /// @brief Whether the connection with a handle has terminated, as `CTransportLayer::IsTerminated()` says.
  /// @param handle The connection's handle.
  /// @return `true` for a terminated connection and for a handle that names none.
  bool Terminated(int handle) const { return m_Transport.IsTerminated(handle) != FALSE; }

  /// @brief Whether the connection with a handle has a peer, as `CTransportLayer::IsConnected()` says.
  /// @param handle The connection's handle.
  /// @return `true` for a connection past SYN-SENT that is not in TIME-WAIT.
  bool HasPeer(int handle) const { return m_Transport.IsConnected(handle) != FALSE; }

 private:
  Wire m_Wire;                  ///< The wire to the clients, with the Pi's network configuration.
  CTransportLayer m_Transport;  ///< The transport layer under test.
};

/// @brief A connection the peer reset keeps its handle until its owner gives it up.
void TestAResetConnectionKeepsItsHandle() {
  Network network;
  Check(network.Listen() == 0, kName, "a connection waits with the handle 0");
  network.ClientConnectsAndResets(kResetClientPort);
  Check(network.Terminated(0), kName, "the reset connection has terminated");
  Check(network.Listen() != 0, kName, "a new connection does not get the handle of the reset one");
  network.Disconnect(0);
  Check(network.Listen() == 0, kName, "once its owner gives the handle up, a new connection gets it");
}

/// @brief A terminated connection whose handle is still held takes no segment, not even one from its own client and port.
void TestATerminatedConnectionTakesNoSegments() {
  Network network;
  Check(network.Listen() == 0, kName, "a connection waits with the handle 0");
  network.ClientConnectsAndResets(kResetClientPort);
  const int waiting = network.Listen();
  const std::vector<Segment> answer = network.ClientSends(kResetClientPort, kFlagSyn, kNextClientSequence, 0);
  Check(!AnyHas(answer, kFlagReset), kName, "the client's new SYN from the same port is not answered with a RST");
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, "but with a SYN/ACK");
  Check(network.HasPeer(waiting), kName, "by the waiting connection");
}

/// @brief A handle that names no connection counts as terminated.
void TestAnUnknownHandleIsTerminated() {
  Network network;
  Check(network.Terminated(0), kName, "a handle that names no connection is terminated");
  Check(network.Listen() == 0 && !network.Terminated(0), kName, "a waiting connection is not");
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
  TestAResetConnectionKeepsItsHandle();
  TestATerminatedConnectionTakesNoSegments();
  TestAnUnknownHandleIsTerminated();
  return prvsly::test::Finish();
}
