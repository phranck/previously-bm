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
// that takes the segments the test delivers and keeps the ones sent
// (tests/circle/tcp_network.hpp). The timer stub (stubs/circle/timer.h) runs
// the TIME-WAIT timers when the test lets them run out.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/timer.h>
#include <circle/types.h>

#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_network.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP TIME-WAIT room";
constexpr u16 kPort = 80;                ///< The Pi's port, the one of its web server.
constexpr u16 kFirstClientPort = 40000;  ///< The port of the first client; each next client takes the next port.
constexpr u32 kClientSequence = 1000;    ///< The sequence number of every client's SYN.
/// The most connections Circle keeps open besides those in TIME-WAIT: `1000`,
/// `TCP_MAX_CONNECTIONS` in Circle's `lib/net/tcpconnection.cpp`.
constexpr unsigned kMaxConnections = 1000;
/// The most connections Circle keeps in TIME-WAIT: `1000`, `TCP_MAX_TIME_WAIT`
/// in Circle's `lib/net/tcpconnection.cpp`.
constexpr unsigned kMaxTimeWait = 1000;

/// @brief A client whose connection the Pi closed first.
struct Client {
  u16 port = 0;     ///< The client's port; default `0`.
  u32 initial = 0;  ///< The Pi's initial sequence number on the client's connection; default `0`.
};

/// @brief The clients of a web server that closes each connection first, on the network under test.
class Clients {
 public:
  /// @brief Makes the network with no connection and no client yet.
  Clients() = default;

  /// @brief Lets every TIME-WAIT timer run out and gives up every handle, so
  /// the transport layer deletes every connection the test made, and the next
  /// test starts with none.
  ~Clients() {
    for (const int handle : m_Waiting) {
      m_Network.Transport().Disconnect(handle);
    }
    TimeWaitRunsOut();
  }

  Clients(const Clients &) = delete;             ///< One network per test.
  Clients &operator=(const Clients &) = delete;  ///< One network per test.
  Clients(Clients &&) = delete;                  ///< One network per test.
  Clients &operator=(Clients &&) = delete;       ///< One network per test.

  /// @brief A client connects, the Pi closes the connection first, as its web
  /// server does after an answer, and gives its handle up, and the client
  /// closes its end. The connection then waits in TIME-WAIT, unless it closes
  /// without waiting.
  /// @return The client.
  Client ClientConnectsAndPiCloses() {
    const u16 client_port = m_NextClientPort++;
    const int handle = m_Network.Listen();
    const std::vector<Segment> synack = m_Network.ClientSends(client_port, kFlagSyn, kClientSequence, 0);
    const u32 initial = synack.size() == 1 ? synack.at(0).sequence : 0;
    m_Synacks += synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck) ? 1 : 0;
    m_Network.ClientSends(client_port, kFlagAck, kClientSequence + 1, initial + 1);
    m_Network.Disconnect(handle);
    m_Network.ClientSends(client_port, kFlagFin | kFlagAck, kClientSequence + 1, initial + 2);
    return {client_port, initial};
  }

  /// @brief A new client sends a SYN to a connection that waits for it.
  /// @return The segments the Pi sent in answer.
  std::vector<Segment> NewClientConnects() {
    const int handle = m_Network.Listen();
    m_Waiting.push_back(handle);
    const u16 client_port = m_NextClientPort++;
    const std::vector<Segment> answer = m_Network.ClientSends(client_port, kFlagSyn, kClientSequence, 0);
    // the client resets, so the waiting connection listens again and runs no timer
    m_Network.ClientSends(client_port, kFlagReset, kClientSequence + 1, 0);
    return answer;
  }

  /// @brief Whether a client's connection waits in TIME-WAIT, which only the client can tell, as the socket gave
  /// its handle up: the client sends its FIN again, which a connection in TIME-WAIT answers with an ACK, and
  /// which, once the connection has closed, nothing takes and the Pi answers with a RST.
  /// @param client The client.
  /// @return `true` in TIME-WAIT.
  bool InTimeWait(const Client &client) {
    const std::vector<Segment> answer =
        m_Network.ClientSends(client.port, kFlagFin | kFlagAck, kClientSequence + 1, client.initial + 2);
    return answer.size() == 1 && answer.at(0).flags == kFlagAck;
  }

  /// @brief Lets every TIME-WAIT timer run out, then gives the transport layer a pass, which deletes the closed connections.
  void TimeWaitRunsOut() {
    CTimer::Get()->ExpireAll();
    m_Network.Process();
  }

  /// @brief Counts the clients `ClientConnectsAndPiCloses()` saw answered with a SYN/ACK.
  /// @return The count.
  unsigned Synacks() const { return m_Synacks; }

 private:
  Network m_Network{kPort};                 ///< The network under test, on the web server's port.
  u16 m_NextClientPort = kFirstClientPort;  ///< The port of the next client; `kFirstClientPort` at the start.
  unsigned m_Synacks = 0;                   ///< The SYN/ACKs `ClientConnectsAndPiCloses()` saw; `0` at the start.
  std::vector<int> m_Waiting;               ///< The handles `NewClientConnects()` left listening; none at the start.
};

/// @brief Connections in TIME-WAIT, as many as the limit of active connections, leave room for a new one.
void TestTimeWaitLeavesRoomForANewConnection() {
  Clients network;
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
  Clients network;
  for (unsigned index = 0; index < kMaxTimeWait; index++) {
    network.ClientConnectsAndPiCloses();
  }
  const Client beyond = network.ClientConnectsAndPiCloses();
  Check(network.Synacks() == kMaxTimeWait + 1, kName, "the client beyond the limit of TIME-WAIT is answered as well");
  Check(!network.InTimeWait(beyond), kName, "its connection closes without waiting in TIME-WAIT");
  Check(CTimer::Get()->LiveTimers() == kMaxTimeWait, kName, "and runs no timer, while the others run theirs");
}

/// @brief A connection whose TIME-WAIT runs out gives its place up.
void TestAnExpiredTimeWaitGivesItsPlaceUp() {
  Clients network;
  for (unsigned index = 0; index < kMaxTimeWait; index++) {
    network.ClientConnectsAndPiCloses();
  }
  network.TimeWaitRunsOut();
  Check(network.InTimeWait(network.ClientConnectsAndPiCloses()), kName,
        "once the others ran out, the next connection waits in TIME-WAIT again");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestTimeWaitLeavesRoomForANewConnection();
  TestTimeWaitIsBounded();
  TestAnExpiredTimeWaitGivesItsPlaceUp();
  return prvsly::test::Finish();
}
