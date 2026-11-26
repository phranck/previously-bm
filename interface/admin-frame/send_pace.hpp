/**
 * @file send_pace.hpp
 * @brief How many bytes the server hands a client's socket in one call, so that the write deadline measures the client and not the socket's queue.
 *
 * Circle's socket on a Pi takes a call's bytes whole while fewer than
 * `kSocketQueueBytes` of what it took wait for the client's acknowledgement,
 * and none otherwise. The server learns that the client took something only
 * when the socket takes the next call, and the connection's write deadline
 * (`Connection::Sent()`) restarts only then. After a call of N bytes, the
 * client has to acknowledge up to N bytes before the socket takes another, so a
 * call must be no larger than what the client takes well within the deadline.
 * Every call also costs the admin a turn of the Pi's other tasks, because
 * Circle's `CSocket::Send()` yields once a call, so a call must be no smaller
 * than it needs to be either.
 *
 * `SendPace` sizes each call by what the client has taken for certain, per
 * second the connection had something to send: the bytes the socket took,
 * less the most it can still hold. A call is what the client takes in
 * `kSendPaceSeconds` at that rate, at least `kSendPieceBytes`, and as much as
 * still fits the socket's queue for certain. On Ethernet that is a whole wire
 * after a few calls; over a Pi's Wi-Fi, a few kilobytes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_SEND_PACE_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_SEND_PACE_HPP_

#include "interface/admin-frame/connection.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly::admin {

/**
 * @brief The bytes Circle's socket on a Pi holds for the client's acknowledgement before it takes no more: `65536`.
 *
 * While fewer wait, the socket takes a call's bytes whole
 * (`CTCPConnection::GetStatus()` and `CTCPConnection::Send()` in Circle's
 * `lib/net/tcpconnection.cpp`). It is Circle's `TCP_CONFIG_TX_THRESHOLD`, a
 * `#define` inside that `.cpp` file, so no build step can compare the two, and
 * this copy changes with it.
 */
inline constexpr std::size_t kSocketQueueBytes = 0x10000;

static_assert(kWireBytesMax == kSocketQueueBytes, "a step of the server gives a Pi's socket a wire, which is as much as the socket takes (kWireBytesMax)");

/// The fewest bytes the server hands a socket in one call while more wait: `1460`, the payload of one TCP segment on Ethernet and on Wi-Fi, so each segment the client acknowledges can let the next call in.
inline constexpr std::size_t kSendPieceBytes = 1460;

/// The seconds of the client's taking that one call hands over at most: a tenth of `kWriteSeconds`, `1`, so a client that slows to a tenth of its rate, or stops for nine seconds, still takes a call within the write deadline.
inline constexpr double kSendPaceSeconds = kWriteSeconds / 10.0;

/** @brief Sizes the calls that hand one client's answers to its socket, from what the client has taken so far. */
class SendPace {
public:
  /**
   * @brief The bytes the next call hands the socket.
   * @param left The bytes that wait to be sent, at most `kWireBytesMax`.
   * @return The most of `left` the call hands over: what the client takes in `kSendPaceSeconds` at the rate it has taken bytes for certain, or what still fits the socket's queue for certain where that is more, and at least `kSendPieceBytes`.
   */
  [[nodiscard]] std::size_t Piece(std::size_t left) const {
    const std::size_t room = kSocketQueueBytes - std::min(m_nHeldMost, kSocketQueueBytes);
    const std::size_t acknowledged = m_nTaken - std::min(m_nTaken, m_nHeldMost);
    const double paced = m_dSendingSeconds > 0.0 ? static_cast<double>(acknowledged) / m_dSendingSeconds * kSendPaceSeconds : 0.0;
    const std::size_t paced_bytes = paced >= static_cast<double>(kWireBytesMax) ? kWireBytesMax : static_cast<std::size_t>(paced);
    return std::min(left, std::max({room, paced_bytes, kSendPieceBytes}));
  }

  /**
   * @brief Notes a step at which bytes wait to be sent, before its calls: the time since the step before counts as time the client had bytes to take, if that step had some too.
   * @param now The time in seconds.
   */
  void Step(double now) {
    if (m_bSending) {
      m_dSendingSeconds += now - m_dLastStep;
    }
    m_bSending = true;
    m_dLastStep = now;
  }

  /** @brief Notes a step at which nothing waits to be sent, so the time until bytes wait again does not count toward the client's rate. */
  void Rest() { m_bSending = false; }

  /**
   * @brief Notes the bytes a call handed the socket.
   * @param bytes The bytes the socket took.
   *
   * A call the socket takes at all was made while fewer than
   * `kSocketQueueBytes` waited, so the most it can hold afterwards is one byte
   * less than that, and the call's bytes.
   */
  void Taken(std::size_t bytes) {
    m_nHeldMost = std::min(m_nHeldMost, kSocketQueueBytes - 1) + bytes;
    m_nTaken += bytes;
  }

private:
  std::size_t m_nHeldMost = 0;     ///< The most bytes the socket can still hold for the client's acknowledgement; `0` by default, for a new connection's empty socket.
  std::size_t m_nTaken = 0;        ///< The bytes the socket took on this connection; `0` by default.
  double m_dSendingSeconds = 0.0;  ///< The seconds the connection had bytes waiting, from the first such step on; `0` by default, and then the rate is unknown.
  double m_dLastStep = 0.0;        ///< The time in seconds of the last `Step()`; `0` by default, and read only while `m_bSending` holds.
  bool m_bSending = false;         ///< Whether the last step had bytes waiting; `false` by default and after `Rest()`.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_SEND_PACE_HPP_
