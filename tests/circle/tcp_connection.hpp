/**
 * @file tcp_connection.hpp
 * @brief One TCP connection of Circle's, driven as its transport layer drives it.
 *
 * The TCP tests that look at a single connection, `tests/circle/tcp_*_test.cpp`,
 * make one real `CTCPConnection` (Circle's `lib/net/tcpconnection.cpp`) and hand
 * it the peer's segments the way `CTransportLayer::Process()` does: a segment,
 * then a pass of `Process()`. The fake network layer of
 * `stubs/circle/net/networklayer.h` carries them, through
 * `tests/circle/tcp_wire.hpp`, and the timer stub (`stubs/circle/timer.h`) runs
 * the connection's timers only when a test says so.
 *
 * Only calls that Circle's `develop` branch has are made here, so a test built
 * on this header also builds from the Circle commit before the change it checks
 * (`tests/circle/red_run.py`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_TCP_CONNECTION_HPP_
#define PRVSLY_TESTS_CIRCLE_TCP_CONNECTION_HPP_

#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/netbuffer.h>
#include <circle/net/tcpconnection.h>
#include <circle/sched/synchronizationevent.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <cstring>
#include <functional>
#include <memory>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace prvsly::test::tcp_connection {

constexpr u8 kPayloadByte = 0x5A;  ///< The value of every byte the Pi sends.

/// @name The names `CTCPConnection::GetStateName()` gives the states the tests look for
/// @{
constexpr const char *kStateListen = "LISTEN";             ///< The connection waits for a SYN.
constexpr const char *kStateSynReceived = "SYN-RECEIVED";  ///< The Pi answered a SYN and waits for its ACK.
constexpr const char *kStateEstablished = "ESTABLISHED";   ///< The connection is open both ways.
constexpr const char *kStateFinWait2 = "FIN-WAIT-2";       ///< The peer acknowledged the Pi's FIN and has not sent its own.
constexpr const char *kStateTimeWait = "TIME-WAIT";        ///< Both FINs are acknowledged; the Pi waits out old segments.
constexpr const char *kStateCloseWait = "CLOSE-WAIT";      ///< The peer sent its FIN; the Pi has not closed yet.
constexpr const char *kStateLastAck = "LAST-ACK";          ///< Both sent their FIN; the Pi waits for the ACK of its own.
/// @}

/// @brief How a connection opens, which decides the constructor of `CTCPConnection` it is made with.
enum class Open {
  kPassive,  ///< It listens on its own port, as each connection of a listening socket does.
  kActive,   ///< It connects to the peer's port from its own and sends its SYN at once.
};

/// @brief Counts the kernel timers that run.
/// @return The count `CTimer::LiveTimers()` gives.
inline unsigned LiveTimers() { return CTimer::Get()->LiveTimers(); }

/// @brief One TCP connection of the Pi and the wire to its peer.
class Connection {
 public:
  /// @brief Opens the connection, with the clock at `tcp_wire::kClockSeconds` and `tcp_wire::kClockTicks`.
  /// @param name The name of the test, which a check of this class reports under.
  /// @param open Whether it listens (`Open::kPassive`) or connects (`Open::kActive`).
  /// @param own_port The Pi's port.
  /// @param peer_port The peer's port, which the peer's segments come from unless a call names another.
  Connection(const char *name, Open open, u16 own_port, u16 peer_port)
      : m_Name(name), m_OwnPort(own_port), m_PeerPort(peer_port) {
    CTimer::Get()->SetClock(tcp_wire::kClockSeconds, tcp_wire::kClockTicks);
    if (open == Open::kPassive) {
      m_Tcp = std::make_unique<CTCPConnection>(m_Wire.Config(), m_Wire.Layer(), own_port);
    } else {
      m_Tcp = std::make_unique<CTCPConnection>(m_Wire.Config(), m_Wire.Layer(), m_Wire.Peer(), peer_port, own_port);
    }
  }

  /// @brief Closes a connection that still waits, as a socket's `Disconnect()` does, and checks that every
  /// connection ends in CLOSED, which Circle's destructor asserts. One that does not is left undeleted, so the
  /// test's other checks still run.
  ~Connection() {
    if (IsIn(kStateListen)) {
      m_Tcp->Close();
    }
    Check(IsClosed(), m_Name, "the connection ends in CLOSED");
    if (!IsClosed()) {
      static_cast<void>(m_Tcp.release());  // NOLINT(bugprone-unused-return-value): Circle's destructor would stop the test
    }
  }

  Connection(const Connection &) = delete;
  Connection &operator=(const Connection &) = delete;
  Connection(Connection &&) = delete;
  Connection &operator=(Connection &&) = delete;

  /// @brief Hands the connection a segment from the peer's port, then gives it a pass of `Process()`.
  /// @param flags The segment's flags, `tcp_wire::kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when `tcp_wire::kFlagAck` is not set.
  /// @return The segments the Pi sent in answer, in the order it sent them.
  std::vector<tcp_wire::Segment> PeerSends(u16 flags, u32 sequence, u32 acknowledgment) {
    return PeerSendsFrom(m_PeerPort, flags, sequence, acknowledgment);
  }

  /// @brief Hands the connection a segment from any port of the peer's address, then gives it a pass of
  /// `Process()`. A terminated connection is not offered the segment, as `CTransportLayer::Process()` skips it.
  /// @param peer_port The port the segment comes from.
  /// @param flags The segment's flags, `tcp_wire::kFlag...` ored.
  /// @param sequence The segment's sequence number.
  /// @param acknowledgment The segment's acknowledgment number; `0` when `tcp_wire::kFlagAck` is not set.
  /// @return The segments the Pi sent in answer, in the order it sent them.
  /// @param extras The MSS option of a SYN and the data after the header; by default `tcp_wire::kPeerMss` and no data.
  std::vector<tcp_wire::Segment> PeerSendsFrom(u16 peer_port, u16 flags, u32 sequence, u32 acknowledgment,
                                               const tcp_wire::Extras &extras = {}) {
    m_Wire.Deliver(peer_port, m_OwnPort, flags, sequence, acknowledgment, extras);
    CIPAddress sender;
    CIPAddress receiver;
    int protocol = 0;
    CNetBuffer *packet = m_Wire.Layer()->Receive(&sender, &receiver, &protocol);
    if (m_Tcp->IsTerminated() != FALSE || m_Tcp->PacketReceived(packet, sender, receiver, protocol) == 0) {
      delete packet;  // a segment the connection does not take stays the caller's, as in CTransportLayer::Process()
    }
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Queues data on the connection, as `CSocket::Send()` does, then gives it a pass of `Process()`.
  /// @param bytes How many bytes, each `kPayloadByte`.
  /// @return The segments the Pi sent, in the order it sent them; none when `Send()` took less than `bytes`.
  std::vector<tcp_wire::Segment> PiSends(unsigned bytes) {
    const std::vector<u8> data(bytes, kPayloadByte);
    if (m_Tcp->Send(new CNetBuffer(CNetBuffer::TCPSend, bytes, data.data()), MSG_DONTWAIT) != static_cast<int>(bytes)) {
      return {};
    }
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Closes the connection, as a socket's `Disconnect()` does, then gives it a pass of `Process()`.
  /// @return The segments the Pi sent, in the order it sent them.
  std::vector<tcp_wire::Segment> PiCloses() {
    m_Tcp->Close();
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Takes the connection over from the listening socket, as `CSocket::Accept()` does through its
  /// transport layer. The event stub (`stubs/circle/sched/synchronizationevent.h`) never blocks, and with no other
  /// task set (`PiAcceptsWhile()`) nothing changes while the call waits.
  /// @return What `CTCPConnection::Accept()` returns: `0` or more when the connection is handed out, a negative
  /// `NET_ERROR_...` when it is not.
  int PiAccepts() {
    CIPAddress peer;
    u16 port = 0;
    return m_Tcp->Accept(&peer, &port);
  }

  /// @brief What `PiAcceptsWhile()` saw.
  struct Accepted {
    int result = 0;      ///< What `CTCPConnection::Accept()` returned; `0` by default.
    unsigned waits = 0;  ///< How often the accepting task waited, which ran the other tasks each time; `0` by default.
  };

  /// @brief Takes the connection over as `PiAccepts()` does, while the other tasks run each time the accepting task
  /// waits, as the network task runs on the Pi while the accepting one waits for its event.
  /// @param other_tasks What runs at each wait, given the number of the wait from `0`; it may hand the connection
  /// the peer's segments (`PeerSends()`) or let its timers run out (`TimersRunOut()`).
  /// @return What `Accept()` returned and how often it waited.
  Accepted PiAcceptsWhile(const std::function<void(unsigned wait)> &other_tasks) {
    Accepted accepted;
    CSynchronizationEvent::SetWaitHook([&accepted, &other_tasks] { other_tasks(accepted.waits++); });
    accepted.result = PiAccepts();
    CSynchronizationEvent::SetWaitHook(nullptr);
    return accepted;
  }

  /// @brief Reads from the connection without waiting, as a socket's `Receive()` with `MSG_DONTWAIT` does.
  /// @return What `CTCPConnection::Receive()` returns: the bytes of a segment, `0` when none waits, or a negative
  /// `NET_ERROR_...` that tells why the connection is gone.
  int PiReceives() {
    CNetBuffer *buffer = nullptr;
    const int result = m_Tcp->Receive(&buffer, MSG_DONTWAIT);
    delete buffer;
    return result;
  }

  /// @brief The MSS the Pi sends with on the connection, as `CTransportLayer::GetMSS()` reads it.
  /// @return The MSS in bytes: the peer's from the MSS option of its SYN, or RFC 1122's `536` without one.
  u16 PiMss() const { return m_Tcp->GetMSS(); }

  /// @brief Runs every timer that runs now, as each one running out would, then gives the connection a pass of
  /// `Process()`, which sends what the timers asked for.
  /// @return The segments the Pi sent, in the order it sent them.
  std::vector<tcp_wire::Segment> TimersRunOut() {
    TimersRunOutAlone();
    m_Tcp->Process();
    return m_Wire.TakeSent();
  }

  /// @brief Runs every timer that runs now, as the timer interrupt does between two passes of the transport layer,
  /// and gives the connection no pass of `Process()`.
  void TimersRunOutAlone() { CTimer::Get()->ExpireAll(); }

  /// @brief Reads the segments the Pi sent without a segment from the peer, such as the SYN of an active open.
  /// @return The segments in the order they were sent.
  std::vector<tcp_wire::Segment> TakeSent() { return m_Wire.TakeSent(); }

  /// @brief Whether the connection's state is the one named.
  /// @param name A state's name, one of `kState...`.
  /// @return `true` when `CTCPConnection::GetStateName()` gives that name.
  bool IsIn(const char *name) const { return std::strcmp(m_Tcp->GetStateName(), name) == 0; }

  /// @brief Whether the connection is closed and has no peer, as `CTransportLayer` reads it before it deletes a
  /// connection.
  /// @return `true` when `IsConnected()` is `FALSE` and `IsTerminated()` is `TRUE`, which means CLOSED.
  bool IsClosed() const { return m_Tcp->IsConnected() == FALSE && m_Tcp->IsTerminated() != FALSE; }

 private:
  const char *m_Name = nullptr;           ///< The test's name, for the check of the destructor; set by the constructor.
  u16 m_OwnPort = 0;                      ///< The Pi's port; set by the constructor.
  u16 m_PeerPort = 0;                     ///< The peer's usual port; set by the constructor.
  tcp_wire::Wire m_Wire;                  ///< The wire to the peer, with the Pi's network configuration.
  std::unique_ptr<CTCPConnection> m_Tcp;  ///< The connection under test; deleted before the wire, and CLOSED by then.
};

}  // namespace prvsly::test::tcp_connection

#endif  // PRVSLY_TESTS_CIRCLE_TCP_CONNECTION_HPP_
