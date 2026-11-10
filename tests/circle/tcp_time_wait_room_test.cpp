//
// tcp_time_wait_room_test.cpp
//
// Tests that connections in TIME-WAIT do not keep new connections out of
// Circle's TCP (lib/net/tcpconnection.cpp in the pinned integration). A server
// that closes each connection first, as the Pi's web server does, leaves it in
// TIME-WAIT for 60 s. Circle counted those connections against its limit of
// active connections, so about 1000 requests within a minute made it answer
// every new SYN with a RST until the oldest of them ran out. With the patch a
// connection in TIME-WAIT counts against a limit of its own, and a connection
// that would exceed that one closes without waiting.
//
// The real transport layer and TCP connections run against a fake network layer
// (stubs/circle/net/networklayer.h) that takes the segments the test delivers
// and keeps the ones sent (tests/circle/tcp_wire.hpp). The timer stub
// (stubs/circle/timer.h) runs the TIME-WAIT timers when the test lets them
// run out.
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
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;
using prvsly::test::tcp_wire::Wire;

constexpr const char *kName = "TCP TIME-WAIT room";
constexpr u16 kPort = 80;                 ///< The Pi's port, the one of its web server.
constexpr u16 kFirstClientPort = 40000;   ///< The port of the first client; each next client takes the next port.
constexpr u32 kClientSequence = 1000;     ///< The sequence number of every client's SYN.
constexpr unsigned kClockSeconds = 1000;  ///< The time of the clock during the tests.
constexpr unsigned kClockTicks = 10;      ///< The tick of the clock during the tests.
/// The most connections Circle keeps open besides those in TIME-WAIT: `1000`,
/// `TCP_MAX_CONNECTIONS` in Circle's `lib/net/tcpconnection.cpp`.
constexpr unsigned kMaxConnections = 1000;
/// The most connections Circle keeps in TIME-WAIT: `1000`, `TCP_MAX_TIME_WAIT`
/// in Circle's `lib/net/tcpconnection.cpp`.
constexpr unsigned kMaxTimeWait = 1000;

/// @brief The network and the transport layer under test, with the clients' view of the wire.
class Network {
 public:
  /// @brief Makes the network with the Pi's address set and no connection.
  Network() : m_Transport(m_Wire.Config(), m_Wire.Layer()) { CTimer::Get()->SetClock(kClockSeconds, kClockTicks); }

  /// @brief Lets every TIME-WAIT timer run out and gives up every handle, so
  /// the transport layer deletes every connection the test made, and the next
  /// test starts with none.
  ~Network() {
    for (const int handle : m_Waiting) {
      m_Transport.Disconnect(handle);
    }
    CTimer::Get()->ExpireAll();
    m_Transport.Process();
  }

  Network(const Network &) = delete;             ///< One network per test.
  Network &operator=(const Network &) = delete;  ///< One network per test.

  /// @brief A client connects, the Pi closes the connection first, as its web
  /// server does after an answer, and the client closes its end. The
  /// connection then waits in TIME-WAIT, unless it closes without waiting.
  /// @return The connection's handle, which its socket has given up.
  int ClientConnectsAndPiCloses() {
    const u16 client_port = m_NextClientPort++;
    const int handle = m_Transport.Listen(kPort, IPPROTO_TCP);
    const std::vector<Segment> synack = ClientSends(client_port, kFlagSyn, kClientSequence, 0);
    const u32 initial = synack.size() == 1 ? synack.at(0).sequence : 0;
    m_Synacks += synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck) ? 1 : 0;
    ClientSends(client_port, kFlagAck, kClientSequence + 1, initial + 1);
    m_Transport.Disconnect(handle);
    m_Transport.Process();
    m_Wire.TakeSent();
    ClientSends(client_port, kFlagFin | kFlagAck, kClientSequence + 1, initial + 2);
    return handle;
  }

  /// @brief A new client sends a SYN to a connection that waits for it.
  /// @return The segments the Pi sent in answer.
  std::vector<Segment> NewClientConnects() {
    const int handle = m_Transport.Listen(kPort, IPPROTO_TCP);
    m_Waiting.push_back(handle);
    const u16 client_port = m_NextClientPort++;
    const std::vector<Segment> answer = ClientSends(client_port, kFlagSyn, kClientSequence, 0);
    // the client resets, so the waiting connection listens again and runs no timer
    ClientSends(client_port, kFlagReset, kClientSequence + 1, 0);
    return answer;
  }

  /// @brief Whether a connection waits in TIME-WAIT: it has not terminated and has no peer.
  /// @param handle The connection's handle.
  /// @return `true` in TIME-WAIT.
  bool InTimeWait(int handle) const {
    return m_Transport.IsTerminated(handle) == FALSE && m_Transport.IsConnected(handle) == FALSE;
  }

  /// @brief Whether a connection has terminated, as `CTransportLayer::IsTerminated()` says.
  /// @param handle The connection's handle.
  /// @return `true` once it is CLOSED.
  bool Terminated(int handle) const { return m_Transport.IsTerminated(handle) != FALSE; }

  /// @brief Lets every TIME-WAIT timer run out, then gives the transport layer a pass, which deletes the closed connections.
  void TimeWaitRunsOut() {
    CTimer::Get()->ExpireAll();
    m_Transport.Process();
  }

  /// @brief Counts the clients `ClientConnectsAndPiCloses()` saw answered with a SYN/ACK.
  /// @return The count.
  unsigned Synacks() const { return m_Synacks; }

 private:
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

  Wire m_Wire;                              ///< The wire to the clients, with the Pi's network configuration.
  CTransportLayer m_Transport;              ///< The transport layer under test.
  u16 m_NextClientPort = kFirstClientPort;  ///< The port of the next client; `kFirstClientPort` at the start.
  unsigned m_Synacks = 0;                   ///< The SYN/ACKs `ClientConnectsAndPiCloses()` saw; `0` at the start.
  std::vector<int> m_Waiting;               ///< The handles `NewClientConnects()` left listening; none at the start.
};

/// @brief Connections in TIME-WAIT, as many as the limit of active connections, leave room for a new one.
void TestTimeWaitLeavesRoomForANewConnection() {
  Network network;
  unsigned waiting = 0;
  for (unsigned index = 0; index < kMaxConnections; index++) {
    waiting += network.InTimeWait(network.ClientConnectsAndPiCloses()) ? 1 : 0;
  }
  Check(network.Synacks() == kMaxConnections, kName, "every client's SYN is answered with a SYN/ACK");
  Check(waiting == kMaxConnections, kName, "every connection the Pi closed first waits in TIME-WAIT");
  const std::vector<Segment> answer = network.NewClientConnects();
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName,
        "a new client's SYN is answered with a SYN/ACK, not with a RST");
}

/// @brief A connection that would exceed the limit of TIME-WAIT closes without waiting.
void TestTimeWaitIsBounded() {
  Network network;
  for (unsigned index = 0; index < kMaxTimeWait; index++) {
    network.ClientConnectsAndPiCloses();
  }
  const int beyond = network.ClientConnectsAndPiCloses();
  Check(network.Synacks() == kMaxTimeWait + 1, kName, "the client beyond the limit of TIME-WAIT is answered as well");
  Check(network.Terminated(beyond), kName, "its connection closes without waiting in TIME-WAIT");
  Check(CTimer::Get()->LiveTimers() == kMaxTimeWait, kName, "and runs no timer, while the others run theirs");
}

/// @brief A connection whose TIME-WAIT runs out gives its place up.
void TestAnExpiredTimeWaitGivesItsPlaceUp() {
  Network network;
  for (unsigned index = 0; index < kMaxTimeWait; index++) {
    network.ClientConnectsAndPiCloses();
  }
  network.TimeWaitRunsOut();
  Check(network.InTimeWait(network.ClientConnectsAndPiCloses()), kName,
        "once the others ran out, the next connection waits in TIME-WAIT again");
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
  TestTimeWaitLeavesRoomForANewConnection();
  TestTimeWaitIsBounded();
  TestAnExpiredTimeWaitGivesItsPlaceUp();
  return prvsly::test::Finish();
}
