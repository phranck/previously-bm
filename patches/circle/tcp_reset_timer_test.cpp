//
// tcp_reset_timer_test.cpp
//
// Tests that a TCP connection of Circle's (lib/net/tcpconnection.cpp, which
// patches/circle/tcp_reset_timer.diff changes) runs no retransmission timer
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
// (stubs/circle/net/networklayer.h, through patches/circle/tcp_wire.hpp). The
// connection is not deleted when it closes, so the test sees the timers it
// left behind. The timer stub (stubs/circle/timer.h) records every kernel
// timer that is started and not cancelled, and runs none of them.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/netbuffer.h>
#include <circle/net/tcpconnection.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "core/testing/check.hpp"
#include "patches/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;
using prvsly::test::tcp_wire::Wire;

constexpr const char *kName = "TCP reset timer";
constexpr u16 kOwnPort = 80;               ///< The Pi's port, the one of its web server.
constexpr u16 kPeerPort = 40000;           ///< The peer's port.
constexpr u32 kPeerSequence = 5000;        ///< The sequence number of the peer's SYN.
constexpr unsigned kPayloadBytes = 100;    ///< The data the Pi sends in one segment, less than an MSS.
constexpr u8 kPayloadByte = 0x5A;          ///< The value of every byte of that data.
constexpr unsigned kClockSeconds = 1000;   ///< The time of the clock, which the initial sequence numbers come from.
constexpr unsigned kClockTicks = 10;       ///< The tick of the clock.
constexpr u32 kResetSequence = 0;          ///< The sequence number of a RST that SYN-SENT takes; it checks only the ACK.

/// @name The names `CTCPConnection::GetStateName()` gives the states the tests pass
/// @{
constexpr const char *kStateEstablished = "ESTABLISHED";  ///< The connection is open both ways.
constexpr const char *kStateSynReceived = "SYN-RECEIVED";  ///< The Pi answered a SYN and waits for its ACK.
constexpr const char *kStateCloseWait = "CLOSE-WAIT";     ///< The peer sent its FIN; the Pi has not closed yet.
constexpr const char *kStateLastAck = "LAST-ACK";         ///< Both sent their FIN; the Pi waits for the ACK of its own.
/// @}

/// @brief How a connection opens, which decides the constructor of `CTCPConnection` it is made with.
enum class Open {
  kPassive,  ///< It listens on `kOwnPort`, as a socket of the Pi's web server does.
  kActive,   ///< It connects to the peer's `kPeerPort` from `kOwnPort` and sends its SYN at once.
};

/// @brief One TCP connection of the Pi and the wire to its peer.
class Connection {
 public:
  /// @brief Opens the connection.
  /// @param open Whether it listens (`Open::kPassive`) or connects (`Open::kActive`).
  explicit Connection(Open open) {
    CTimer::Get()->SetClock(kClockSeconds, kClockTicks);
    if (open == Open::kPassive) {
      m_Tcp = std::make_unique<CTCPConnection>(m_Wire.Config(), m_Wire.Layer(), kOwnPort);
    } else {
      m_Tcp = std::make_unique<CTCPConnection>(m_Wire.Config(), m_Wire.Layer(), m_Wire.Peer(), kPeerPort, kOwnPort);
    }
  }

  /// @brief Hands the connection a segment from the peer, then gives it a pass of `Process()`, as the transport layer does.
  /// @param flags The segment's flags, `kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when `kFlagAck` is not set.
  /// @return The segments the Pi sent in answer, in the order it sent them.
  std::vector<Segment> PeerSends(u16 flags, u32 sequence, u32 acknowledgment) {
    m_Wire.Deliver(kPeerPort, kOwnPort, flags, sequence, acknowledgment);
    CIPAddress sender;
    CIPAddress receiver;
    int protocol = 0;
    CNetBuffer *packet = m_Wire.Layer()->Receive(&sender, &receiver, &protocol);
    if (m_Tcp->PacketReceived(packet, sender, receiver, protocol) == 0) {
      delete packet;  // a segment the connection does not take stays the caller's, as in CTransportLayer::Process()
    }
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Queues data on the connection, as `CSocket::Send()` does, then gives it a pass of `Process()`.
  /// @param bytes How many bytes, each `kPayloadByte`.
  /// @return The segments the Pi sent, in the order it sent them; `Send()`'s result less than `bytes` sends none.
  std::vector<Segment> PiSends(unsigned bytes) {
    const std::vector<u8> data(bytes, kPayloadByte);
    if (m_Tcp->Send(new CNetBuffer(CNetBuffer::TCPSend, bytes, data.data()), MSG_DONTWAIT) != static_cast<int>(bytes)) {
      return {};
    }
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Closes the connection, as `CSocket`'s destructor does, then gives it a pass of `Process()`.
  /// @return The segments the Pi sent, in the order it sent them.
  std::vector<Segment> PiCloses() {
    m_Tcp->Close();
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Reads the segments the Pi sent without a segment from the peer, such as the SYN of an active open.
  /// @return The segments in the order they were sent.
  std::vector<Segment> TakeSent() { return m_Wire.TakeSent(); }

  /// @brief Whether the connection's state is the one named.
  /// @param name A state's name, one of `kState...`.
  /// @return `true` when `CTCPConnection::GetStateName()` gives that name.
  bool IsIn(const char *name) const { return std::strcmp(m_Tcp->GetStateName(), name) == 0; }

  /// @brief Whether the connection is closed and has no peer, as `CTransportLayer` reads it before it deletes a connection.
  /// @return `true` when `IsConnected()` is `FALSE` and `IsTerminated()` is `TRUE`, which means CLOSED.
  bool IsClosed() const { return m_Tcp->IsConnected() == FALSE && m_Tcp->IsTerminated() != FALSE; }

 private:
  Wire m_Wire;                            ///< The wire to the peer, with the Pi's network configuration.
  std::unique_ptr<CTCPConnection> m_Tcp;  ///< The connection under test; deleted before the wire, and it has to be CLOSED by then.
};

/// @brief Counts the kernel timers that run.
/// @return The count `CTimer::LiveTimers()` gives.
unsigned LiveTimers() { return CTimer::Get()->LiveTimers(); }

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
  Connection connection(Open::kPassive);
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
  Connection connection(Open::kActive);
  const std::vector<Segment> syn = connection.TakeSent();
  Check(syn.size() == 1 && syn.at(0).flags == kFlagSyn, kName, "the active open sends a SYN");
  Check(LiveTimers() > 0, kName, "a retransmission timer runs for the SYN");

  connection.PeerSends(kFlagReset | kFlagAck, kResetSequence, syn.empty() ? 0 : syn.at(0).sequence + 1);
  Check(connection.IsClosed(), kName, "the peer's RST with the ACK of the SYN refuses the connection: it has no peer");
  Check(LiveTimers() == 0, kName, "the connection the RST refused in SYN-SENT runs no timer");
}

/// @brief A reset in SYN-RECEIVED after a simultaneous open stops the timer of the SYN/ACK.
void TestAResetInSynReceivedRunsNoTimer() {
  Connection connection(Open::kActive);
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
  Connection connection(Open::kPassive);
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
  TestAResetEstablishedConnectionRunsNoTimer();
  TestAResetInSynSentRunsNoTimer();
  TestAResetInSynReceivedRunsNoTimer();
  TestTheAckOfTheLastFinRunsNoTimer();
  return prvsly::test::Finish();
}
