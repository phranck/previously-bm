//
// socket_listen_table_test.cpp
//
// Tests of the listening table of Circle's CSocket (lib/net/socket.cpp in the
// pinned integration). A waiting connection can end on its own, as one that a
// client resets after its handshake does. The transport layer keeps it, and
// its handle, until the socket gives the handle up with Disconnect()
// (tcp_handle_ownership_test.cpp). Accept() therefore replaces the entries of
// the table whose connection has ended, gives up their handles, and gives up
// the handle of a connection it could not accept, so no handle stays held by
// nobody, no two entries name one connection, and every entry names a
// connection that can still be accepted. A connection of the table counts as
// ready to accept, and is accepted, only once its handshake is complete, so a
// server never gets a handshake that a port scanner or a broken client
// abandons. Accept() waits for any entry whose handshake completes, so a
// handshake that is never completed holds up no other client. A connection
// that ends before it is accepted makes the socket ready too, and Accept()
// then replaces its entry and returns at once, so a server that accepts only
// when GetStatus() reports the socket ready keeps its whole table.
//
// The real socket.cpp runs on Circle's real transport layer and TCP
// connections, against a fake network layer that takes the segments the test
// delivers and keeps the ones sent (tests/circle/tcp_network.hpp). How many
// connections wait on a port is counted from the wire: each new client's SYN
// is answered with a SYN/ACK by one waiting connection, and once none is left,
// with a RST. The test calls only what the transport layer had before the
// patch, so it also builds from the Circle commit before it
// (tests/circle/red_run.py).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/logger.h>
#include <circle/net/ipaddress.h>
#include <circle/net/netsocket.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/synchronizationevent.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <functional>
#include <memory>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_network.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "socket listen table";
constexpr u16 kPort = 8810;                ///< The port the socket under test listens on.
constexpr u16 kOtherPort = 80;             ///< The port of another socket, which is none of the first one's.
constexpr unsigned kBackLog = 3;           ///< Entries of the socket's listening table.
constexpr u16 kClientPort = 40000;         ///< The port of the client the socket accepts.
constexpr u16 kResetClientPort = 40001;    ///< The port of the client that resets a waiting connection.
constexpr u16 kHalfOpenClientPort = 40002; ///< The port of a client whose handshake stays in SYN-RECEIVED, and the
                                           ///< first of `kBackLog` such clients' ports where they fill the table.
constexpr u16 kFirstResetClientPort = 41000; ///< The port of the first of `kBackLog` clients that reset right after
                                             ///< their handshakes, one on each entry.
constexpr u16 kFirstProbePort = 50000;     ///< The port of the first client that counts the waiting connections.
constexpr unsigned kProbeLimit = 10;       ///< The most clients that count; more than any table in the test has entries.
constexpr u32 kClientSequence = 1000;      ///< The sequence number of every client's SYN.
/// The rounds after which the next client connects, where each round, a wait of the accepting task or a poll of the
/// server, runs out every timer: `10`, more than the six expiries of the retransmission timer that end a handshake
/// whose SYN/ACK is never acknowledged (`MAX_RETRANSMISSIONS` in `lib/net/tcpconnection.cpp` is `5`).
constexpr unsigned kWaitsBeforeClient = 10;

/// Raw storage for an object of a Circle class whose constructor needs the whole network stack; only its member
/// functions the test defines are called.
/// @tparam Type The class.
template <typename Type>
struct Storage {
  alignas(Type) unsigned char bytes[sizeof(Type)];  ///< The unconstructed object.

  /// @brief The object.
  /// @return A pointer to the storage as the class.
  Type *Get() { return reinterpret_cast<Type *>(bytes); }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the class is only a name for the functions defined below
};

Storage<CNetSubSystem> g_subsystem;
Storage<CScheduler> g_scheduler;
/// The network the sockets of the running test use; set by `ListeningSocket()`, `nullptr` before.
Network *g_network = nullptr;

}  // namespace

CTransportLayer *CNetSubSystem::GetTransportLayer(void) { return &g_network->Transport(); }

CNetConfig *CNetSubSystem::GetConfig(void) { return g_network->Config(); }

CScheduler *CScheduler::Get(void) { return g_scheduler.Get(); }

void CScheduler::Yield(void) {}

CNetSocket::CNetSocket(CNetSubSystem *pNetSubSystem) : m_pNetSubSystem(pNetSubSystem) {}

CNetSocket::~CNetSocket(void) {}

CNetSubSystem *CNetSocket::GetNetSubSystem(void) { return m_pNetSubSystem; }

int CNetSocket::Connect(const char *pHost, const char *pPort) {
  static_cast<void>(pHost);
  static_cast<void>(pPort);
  return -1;
}

namespace {

/// @brief A socket listening on a port with a table of `kBackLog` entries.
/// @param network The network it listens on, which the sockets of the test use from now on.
/// @param port The port.
/// @return The socket.
std::unique_ptr<CSocket> ListeningSocket(Network &network, u16 port) {
  g_network = &network;
  auto socket = std::make_unique<CSocket>(g_subsystem.Get(), IPPROTO_TCP);
  Check(socket->Bind(port) == 0 && socket->Listen(kBackLog) == 0, kName, "the socket listens");
  return socket;
}

/// @brief Accepts a client, as a server does.
/// @param socket The listening socket.
/// @param client_port Where the accepted client's port goes; `0` there if `Accept()` could not accept one. `nullptr`,
/// the default, for none.
/// @return The socket for the client; null if `Accept()` could not accept one.
std::unique_ptr<CSocket> AcceptClient(CSocket &socket, u16 *client_port = nullptr) {
  CIPAddress address;
  u16 port = 0;
  std::unique_ptr<CSocket> client(socket.Accept(&address, &port));
  if (client_port != nullptr) {
    *client_port = port;
  }
  return client;
}

/// @brief Accepts a client as `AcceptClient()` does, while the network task runs each time the accepting task waits.
/// @param socket The listening socket.
/// @param network_task What runs at each wait, as the network task runs on the Pi while the accepting one waits.
/// @param client_port Where the accepted client's port goes, as `AcceptClient()` takes it; `nullptr`, the default, for
/// none.
/// @return The socket for the client; null if `Accept()` could not accept one.
std::unique_ptr<CSocket> AcceptClientWhile(CSocket &socket, const std::function<void()> &network_task,
                                           u16 *client_port = nullptr) {
  CSynchronizationEvent::SetWaitHook(network_task);
  auto client = AcceptClient(socket, client_port);
  CSynchronizationEvent::SetWaitHook(nullptr);
  return client;
}

/// @brief A client sends its SYN and the ACK of the Pi's SYN/ACK, which completes its handshake.
/// @param network The network.
/// @param client_port The client's port.
void ClientConnects(Network &network, u16 client_port) {
  const std::vector<Segment> synack = network.ClientSends(client_port, kFlagSyn, kClientSequence, 0);
  const u32 acknowledgment = synack.size() == 1 ? synack.at(0).sequence + 1 : 0;
  network.ClientSends(client_port, kFlagAck, kClientSequence + 1, acknowledgment);
}

/// @brief A client completes its handshake with a waiting connection and then resets it before any socket accepted
/// it, which ends that connection on its own.
/// @param network The network.
/// @param client_port The client's port.
void ClientConnectsAndResets(Network &network, u16 client_port) {
  const std::vector<Segment> synack = network.ClientSends(client_port, kFlagSyn, kClientSequence, 0);
  const u32 acknowledgment = synack.size() == 1 ? synack.at(0).sequence + 1 : 0;
  network.ClientSends(client_port, kFlagAck, kClientSequence + 1, acknowledgment);
  network.ClientSends(client_port, kFlagReset | kFlagAck, kClientSequence + 1, acknowledgment);
}

/// @brief Counts the connections that wait on a port: new clients send their SYNs until one is not answered with a
/// SYN/ACK, then each answered client resets its handshake, so its connection waits again.
/// @param network The network.
/// @param port The Pi's port.
/// @return How many clients were answered with a SYN/ACK, at most `kProbeLimit`.
unsigned WaitingConnections(Network &network, u16 port) {
  unsigned answered = 0;
  while (answered < kProbeLimit) {
    const u16 client_port = static_cast<u16>(kFirstProbePort + answered);
    const std::vector<Segment> answer = network.ClientSendsTo(port, client_port, kFlagSyn, kClientSequence, 0);
    if (answer.size() != 1 || answer.at(0).flags != (kFlagSyn | kFlagAck)) {
      break;
    }
    ++answered;
  }
  for (unsigned probe = 0; probe < answered; ++probe) {
    network.ClientSendsTo(port, static_cast<u16>(kFirstProbePort + probe), kFlagReset, kClientSequence + 1, 0);
  }
  return answered;
}

/// @brief A waiting connection a client reset is replaced at the next `Accept()`, so the table names as many waiting
/// connections as it has entries.
void TestAnEndedWaitingConnectionIsReplaced() {
  Network network(kPort);
  const unsigned reports = CLogger::Get()->Written();
  {
    auto socket = ListeningSocket(network, kPort);
    ClientConnects(network, kClientPort);
    ClientConnectsAndResets(network, kResetClientPort);
    auto first = AcceptClient(*socket);
    Check(first != nullptr, kName, "the client that connected is accepted");
    network.Process();
    Check(WaitingConnections(network, kPort) == kBackLog, kName, "as many connections wait as the table has entries");
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
  Check(CLogger::Get()->Written() == reports, kName, "no call broke the rule of the handles");
}

/// @brief An accepted connection the client reset keeps its handle until its socket is gone, so the socket closes its
/// own connection and none that another socket opened meanwhile.
void TestAnAcceptedConnectionKeepsItsHandleUntilItsSocketIsGone() {
  Network network(kPort);
  const unsigned reports = CLogger::Get()->Written();
  {
    auto socket = ListeningSocket(network, kPort);
    const std::vector<Segment> synack = network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0);
    const u32 acknowledgment = synack.size() == 1 ? synack.at(0).sequence + 1 : 0;
    network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, acknowledgment);
    auto first = AcceptClient(*socket);
    Check(first != nullptr, kName, "the client that connected is accepted");
    network.ClientSends(kClientPort, kFlagReset | kFlagAck, kClientSequence + 1, acknowledgment);
    network.Process();

    auto other = ListeningSocket(network, kOtherPort);
    first.reset();
    network.Process();
    Check(WaitingConnections(network, kOtherPort) == kBackLog, kName,
          "the accepted socket closes its own connection and none of another socket's");
  }
  network.Process();
  Check(CLogger::Get()->Written() == reports, kName, "no call broke the rule of the handles");
}

/// @brief Handshakes that hold every entry of the table and time out while `Accept()` waits end the wait with no
/// client: `Accept()` replaces their entries, so as many connections wait as the table has entries, and the next
/// `Accept()` takes the next client. Runs last, because a socket that is not told of the timeouts waits for good, which
/// ends the test program.
void TestHandshakesThatTimeOutGiveTheirEntriesUp() {
  Network network(kPort);
  const unsigned reports = CLogger::Get()->Written();
  {
    auto socket = ListeningSocket(network, kPort);
    for (unsigned entry = 0; entry < kBackLog; ++entry) {
      network.ClientSends(static_cast<u16>(kHalfOpenClientPort + entry), kFlagSyn, kClientSequence, 0);
    }
    auto none = AcceptClientWhile(*socket, [&network] {
      CTimer::Get()->ExpireAll();
      network.Process();
    });
    Check(none == nullptr, kName, "Accept() ends with no client once the handshakes that held every entry timed out");
    Check(WaitingConnections(network, kPort) == kBackLog, kName, "and as many connections wait as the table has entries");
    ClientConnects(network, kClientPort);
    u16 port = 0;
    auto client = AcceptClient(*socket, &port);
    Check(client != nullptr && port == kClientPort, kName, "so the next Accept() takes the next client");
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
  Check(CLogger::Get()->Written() == reports, kName, "no call broke the rule of the handles");
}

/// @brief A server that polls, as one does that serves other clients meanwhile: it calls `Accept()` only when
/// `GetStatus()` reports the socket ready, so `Accept()` must return at once then. A wait without a task to wake it
/// ends the test program as a hang.
/// @param socket The listening socket.
/// @param client_port Where an accepted client's port goes; `0` there for none.
/// @return The socket for an accepted client; null if the socket was not ready or `Accept()` accepted none.
std::unique_ptr<CSocket> PollOnce(CSocket &socket, u16 *client_port) {
  *client_port = 0;
  if (socket.GetStatus().bRxReady == FALSE) {
    return nullptr;
  }
  return AcceptClient(socket, client_port);
}

/// @brief A server that polls keeps its table when the connections of every entry end before it accepts them: clients
/// that reset right after their handshake, and handshakes that time out. The next client gets its SYN/ACK and is
/// accepted.
void TestAPollingServerKeepsItsTable() {
  Network network(kPort);
  const unsigned reports = CLogger::Get()->Written();
  {
    auto socket = ListeningSocket(network, kPort);
    u16 port = 0;
    for (unsigned entry = 0; entry < kBackLog; ++entry) {
      ClientConnectsAndResets(network, static_cast<u16>(kFirstResetClientPort + entry));
    }
    network.Process();
    auto none = PollOnce(*socket, &port);
    Check(none == nullptr, kName, "a polling server accepts no client whose connection was reset before it polled");
    Check(WaitingConnections(network, kPort) == kBackLog, kName,
          "and its poll replaces their entries, so as many connections wait as the table has entries");

    for (unsigned entry = 0; entry < kBackLog; ++entry) {
      network.ClientSends(static_cast<u16>(kHalfOpenClientPort + entry), kFlagSyn, kClientSequence, 0);
    }
    for (unsigned round = 0; round < kWaitsBeforeClient; ++round) {
      CTimer::Get()->ExpireAll();
      network.Process();
      none = PollOnce(*socket, &port);
    }
    const std::vector<Segment> synack = network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0);
    Check(synack.size() == 1 && synack.at(0).flags == (kFlagSyn | kFlagAck), kName,
          "the next client gets its SYN/ACK once the handshakes that held every entry timed out");
    network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, synack.size() == 1 ? synack.at(0).sequence + 1 : 0);
    auto client = PollOnce(*socket, &port);
    Check(client != nullptr && port == kClientPort, kName, "and the polling server accepts it");
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
  Check(CLogger::Get()->Written() == reports, kName, "no call broke the rule of the handles");
}

/// @brief The socket is ready to accept only once a handshake is complete, not while one is in SYN-RECEIVED.
void TestTheSocketIsReadyOnlyForACompleteHandshake() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort);
    const std::vector<Segment> synack = network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0);
    Check(socket->GetStatus().bRxReady == FALSE, kName,
          "a handshake in SYN-RECEIVED does not make the socket ready to accept");
    const u32 acknowledgment = synack.size() == 1 ? synack.at(0).sequence + 1 : 0;
    network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, acknowledgment);
    Check(socket->GetStatus().bRxReady != FALSE, kName, "the client's ACK, which completes it, does");
    auto client = AcceptClient(*socket);
    Check(client != nullptr, kName, "and the client is accepted");
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
}

/// @brief `Accept()` takes the client whose handshake is complete, not one whose handshake waits in SYN-RECEIVED on
/// an entry before it.
void TestAcceptTakesTheCompleteHandshake() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort);
    network.ClientSends(kHalfOpenClientPort, kFlagSyn, kClientSequence, 0);
    ClientConnects(network, kClientPort);
    u16 port = 0;
    auto client = AcceptClient(*socket, &port);
    Check(client != nullptr && port == kClientPort, kName,
          "Accept() takes the client whose handshake is complete, not the one in SYN-RECEIVED");
    network.ClientSends(kHalfOpenClientPort, kFlagReset, kClientSequence + 1, 0);
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
}

/// @brief `Accept()` takes a client whose handshake completes while it waits, though an entry before it holds a
/// handshake that its client never completes.
void TestAcceptIsNotHeldUpByAHandshakeNeverCompleted() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort);
    network.ClientSends(kHalfOpenClientPort, kFlagSyn, kClientSequence, 0);
    bool client_connected = false;
    u16 port = 0;
    auto client = AcceptClientWhile(
        *socket,
        [&network, &client_connected] {
          if (!client_connected) {
            ClientConnects(network, kClientPort);
            client_connected = true;
            return;
          }
          CTimer::Get()->ExpireAll();
          network.Process();
        },
        &port);
    Check(client != nullptr && port == kClientPort, kName,
          "Accept() takes a client whose handshake completes while it waits, not one never completed before it");
    network.ClientSends(kHalfOpenClientPort, kFlagReset, kClientSequence + 1, 0);
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAnEndedWaitingConnectionIsReplaced();
  TestAnAcceptedConnectionKeepsItsHandleUntilItsSocketIsGone();
  TestTheSocketIsReadyOnlyForACompleteHandshake();
  TestAcceptTakesTheCompleteHandshake();
  TestAcceptIsNotHeldUpByAHandshakeNeverCompleted();
  TestAPollingServerKeepsItsTable();
  TestHandshakesThatTimeOutGiveTheirEntriesUp();
  return prvsly::test::Finish();
}
