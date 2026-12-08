//
// tcp_window_scale_test.cpp
//
// Tests of the window scale option (RFC 7323) in Circle's TCP connections
// (lib/net/tcpconnection.cpp in the pinned integration). A receive window
// above 65535 bytes does not fit the 16-bit window field. The connection
// offers the option in its SYN, or answers it in its SYN/ACK, with the
// smallest shift count that fits the window, and advertises the window
// shifted by it once both SYNs carried the option. Where the peer's SYN has no
// option, the connection receives with 65535 bytes. The windows the peer
// advertises after its SYN are scaled by the peer's shift count. Without the
// change the receive window stops at 44 segments of 1460 bytes, and a SYN
// carries no window scale option.
//
// The real transport layer and TCP connections run against a fake network layer
// that takes the segments the test delivers and keeps the ones sent, so every
// check reads what the peer on the other side of the wire would see
// (tests/circle/tcp_network.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/netbuffer.h>
#include <circle/net/tcpconnection.h>
#include <circle/sched/synchronizationevent.h>
#include <circle/types.h>

#include <optional>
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
using prvsly::test::tcp_wire::kPeerWindow;
using prvsly::test::tcp_wire::PeerWindow;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP window scale";

/// The receive window the connections are given, in segments of 1460 bytes: `180`, 262800 bytes, which needs a
/// shift count of 3 to fit 16 bits.
constexpr unsigned kWindowSegments = 180;
constexpr u32 kWindow = kWindowSegments * kPeerMss;  ///< That window in bytes.
constexpr u8 kShift = 3;                             ///< The shift count the connections offer for `kWindow`.
constexpr u32 kUnscaledMost = 0xFFFF;                ///< The largest window the 16-bit field holds, in bytes.
constexpr u8 kPeerShift = 6;                         ///< The shift count of the peer's SYN where it offers scaling.
/// The window field of the peer's segments after its SYN in the test of the peer's scaled window: `64`, which
/// is 4096 bytes scaled by `kPeerShift` and holds two full segments, and less than one unscaled.
constexpr u16 kPeerSmallWindow = 64;
/// The full segments that 4096 bytes hold, less what the initial congestion window of three segments allows.
constexpr unsigned kSegmentsInPeerWindow = 2;

constexpr u16 kPort = 8810;            ///< The port the listening connection waits on.
constexpr u16 kClientPort = 40000;     ///< The port of the client that connects.
constexpr u32 kClientSequence = 1000;  ///< The sequence number of the client's SYN.
/// The port of a connection the Pi opens, the first that Circle's transport layer hands out (`OWN_PORT_MIN` in
/// `lib/net/transportlayer.cpp`).
constexpr u16 kOwnPort = 60000;
constexpr u16 kServerPort = 443;       ///< The port of the server the Pi connects to.
constexpr u32 kServerSequence = 5000;  ///< The sequence number of the server's SYN/ACK.
constexpr int kHandle = 0;             ///< The handle of the only connection.

/// @brief A connection seen from the peer, after the handshake.
struct Connection {
  Segment syn{};            ///< The Pi's SYN or SYN/ACK; default empty.
  u32 acknowledgment = 0;   ///< What the peer acknowledges of the Pi's sequence; default `0`.
  u32 next_sequence = 0;    ///< The sequence number of the peer's next byte of data; default `0`.
};

/// @brief Opens a connection from a client to the Pi.
/// @param network The network, with no connection yet.
/// @param peer_window What the client's segments advertise, and whether its SYN offers scaling.
/// @return The connection, with no data sent yet.
Connection Accept(Network &network, const PeerWindow &peer_window) {
  Check(network.Listen() == kHandle, kName, "the connection waits with the handle 0");
  const std::vector<Segment> synack =
      network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0, {}, peer_window);
  Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName, "the SYN is answered with a SYN/ACK");
  Connection connection;
  connection.syn = synack.empty() ? Segment{} : synack.at(0);
  connection.acknowledgment = connection.syn.sequence + 1;
  connection.next_sequence = kClientSequence + 1;
  network.ClientSends(kClientPort, kFlagAck, connection.next_sequence, connection.acknowledgment, {}, peer_window);
  Check(network.HasPeer(kHandle), kName, "the handshake completes");
  return connection;
}

/// @brief Opens a connection from the Pi to a server, as `CSocket::Connect()` does, while the server answers its SYN.
/// @param network The network, made for `kOwnPort`, with no connection yet.
/// @param peer_window What the server's segments advertise, and whether its SYN/ACK answers scaling.
/// @return The connection, with no data sent yet.
Connection Open(Network &network, const PeerWindow &peer_window) {
  Connection connection;
  bool answered = false;
  CSynchronizationEvent::SetWaitHook([&] {
    if (answered) {
      return;
    }
    answered = true;
    const std::vector<Segment> syn = network.Pass();
    Check(syn.size() == 1 && syn.at(0).flags == kFlagSyn, kName, "the Pi sends a SYN");
    connection.syn = syn.empty() ? Segment{} : syn.at(0);
    connection.acknowledgment = connection.syn.sequence + 1;
    connection.next_sequence = kServerSequence + 1;
    network.ClientSends(kServerPort, kFlagSyn | kFlagAck, kServerSequence, connection.acknowledgment, {},
                        peer_window);
  });
  const int handle = network.Transport().Connect(network.Peer(), kServerPort, 0, IPPROTO_TCP);
  CSynchronizationEvent::SetWaitHook({});
  Check(handle == kHandle && network.HasPeer(kHandle), kName, "the connection is established");
  return connection;
}

/// @brief Sends one full segment of data from the peer.
/// @param network The network.
/// @param connection The connection; its next sequence number moves past the data.
/// @param port The peer's port.
/// @return The segments the Pi sent in answer.
std::vector<Segment> SendSegment(Network &network, Connection &connection, u16 port) {
  const std::vector<u8> data(kPeerMss);
  std::vector<Segment> answer =
      network.ClientSends(port, kFlagAck, connection.next_sequence, connection.acknowledgment, data);
  connection.next_sequence += kPeerMss;
  return answer;
}

/// @brief The window field an ACK carries once `bytes` of data wait, shifted by `shift`.
/// @param window The receive window with no data waiting, in bytes.
/// @param bytes The bytes that wait.
/// @param shift The shift count in use.
/// @return The field, as the Pi has to write it.
constexpr u16 Field(u32 window, u32 bytes, u8 shift) { return static_cast<u16>((window - bytes) >> shift); }

/// @brief A client that offers scaling gets the whole window, scaled.
void TestAClientThatScalesGetsTheWholeWindow() {
  Network network(kPort);
  Connection connection = Accept(network, {kPeerWindow, 0});
  Check(connection.syn.window_shift == std::optional<u8>(kShift), kName,
        "the SYN/ACK answers the offer with the shift count the window needs");
  Check(connection.syn.window == kUnscaledMost, kName, "the SYN/ACK's own window is not scaled");
  bool all_taken = true;
  bool scaled = true;
  for (u32 index = 1; index <= kWindowSegments; ++index) {
    const std::vector<Segment> answer = SendSegment(network, connection, kClientPort);
    all_taken = all_taken && !answer.empty() && answer.back().acknowledgment == connection.next_sequence;
    scaled = scaled && !answer.empty() && answer.back().window == Field(kWindow, index * kPeerMss, kShift) &&
             !answer.back().window_shift.has_value();
  }
  Check(all_taken, kName, "every segment of the whole window is acknowledged, beyond 65535 bytes");
  Check(scaled, kName, "each ACK advertises the window that is left, shifted by the shift count");
  const u32 window_end = connection.next_sequence;
  const std::vector<Segment> answer = SendSegment(network, connection, kClientPort);
  Check(!answer.empty() && answer.back().acknowledgment == window_end, kName,
        "a segment past the whole window is not acknowledged");
}

/// @brief A client that does not offer scaling gets 65535 bytes.
void TestAClientThatDoesNotScaleGetsTheUnscaledMost() {
  Network network(kPort);
  Connection connection = Accept(network, {});
  Check(!connection.syn.window_shift.has_value(), kName, "the SYN/ACK carries no window scale option");
  Check(connection.syn.window == kUnscaledMost, kName, "the SYN/ACK advertises 65535 bytes");
  const std::vector<Segment> answer = SendSegment(network, connection, kClientPort);
  Check(!answer.empty() && answer.back().window == Field(kUnscaledMost, kPeerMss, 0), kName,
        "the ACK of a segment advertises 65535 bytes less the segment, unscaled");
}

/// @brief The windows a client advertises after its SYN are scaled by its shift count.
void TestTheClientsWindowIsScaled() {
  Network network(kPort);
  Accept(network, {kPeerSmallWindow, kPeerShift});
  const std::vector<u8> data(kPeerMss);
  for (unsigned index = 0; index <= kSegmentsInPeerWindow; ++index) {
    network.Transport().Send(new CNetBuffer(CNetBuffer::TCPSend, data.size(), data.data()), 0, kHandle);
  }
  unsigned sent = 0;
  for (const Segment &segment : network.Pass()) {
    sent += segment.data_length == kPeerMss ? 1U : 0U;
  }
  Check(sent == kSegmentsInPeerWindow, kName, "the Pi sends as many segments as the scaled window holds");
}

/// @brief A connection the Pi opens offers scaling, and scales where the server answers it.
void TestAnOpenOffersScaling() {
  Network network(kOwnPort);
  Connection connection = Open(network, {kPeerWindow, 0});
  Check(connection.syn.window_shift == std::optional<u8>(kShift), kName,
        "the SYN offers the shift count the window needs");
  Check(connection.syn.window == kUnscaledMost, kName, "the SYN's own window is not scaled");
  const std::vector<Segment> answer = SendSegment(network, connection, kServerPort);
  Check(!answer.empty() && answer.back().window == Field(kWindow, kPeerMss, kShift), kName,
        "once the SYN/ACK answers the offer, the ACK of a segment advertises the window shifted");
}

/// @brief A connection the Pi opens receives with 65535 bytes where the server does not answer the offer.
void TestAnOpenWithoutAnAnswerDoesNotScale() {
  Network network(kOwnPort);
  Connection connection = Open(network, {});
  const std::vector<Segment> answer = SendSegment(network, connection, kServerPort);
  Check(!answer.empty() && answer.back().window == Field(kUnscaledMost, kPeerMss, 0), kName,
        "without an answer, the ACK of a segment advertises 65535 bytes less the segment, unscaled");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  CTCPConnection::SetReceiveWindow(kWindowSegments);
  TestAClientThatScalesGetsTheWholeWindow();
  TestAClientThatDoesNotScaleGetsTheUnscaledMost();
  TestTheClientsWindowIsScaled();
  TestAnOpenOffersScaling();
  TestAnOpenWithoutAnAnswerDoesNotScale();
  return prvsly::test::Finish();
}
