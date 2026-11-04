//
// socket_listen_table_test.cpp
//
// Tests of the listening table of Circle's CSocket (lib/net/socket.cpp, which
// patches/circle/socket_listen_table.diff changes): a waiting connection that
// ends on its own leaves its handle in the table, the transport layer gives
// the handle to a new connection, and the table then names one connection
// twice. Accept() hands the connection out twice, two sockets close it, and
// Circle's TCP asserts. With the patch an entry that is no waiting connection
// of the socket gets a new one, and a connection the socket handed out never
// counts as waiting again.
//
// A connection that ended while the socket Accept() made for it is still alive
// is kept by the transport layer until the socket gives its handle up. Otherwise
// the handle names a new connection, and the socket closes that one.
//
// The real socket.cpp runs against a transport layer of slots that gives out
// the first free one, as Circle's does (lib/net/transportlayer.cpp, Listen()).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/sched/scheduler.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "socket listen table";
constexpr u16 kPort = 8810;                  ///< The port the socket under test listens on.
constexpr u16 kOtherPort = 80;               ///< The port of a connection that is none of its own.
constexpr unsigned kBackLog = 3;             ///< Entries of the socket's listening table.
constexpr unsigned kForeignPortBase = 40000; ///< The first client port.

/// @brief A connection of the fake transport layer.
struct FakeConnection {
  bool exists = false;       ///< Whether the slot holds a connection.
  u16 port = 0;              ///< Its own port.
  bool connected = false;    ///< Whether a client has connected.
  bool handed_out = false;   ///< Whether the socket marked it as taken out of its table.
  bool released = false;     ///< Whether the socket that holds its handle has given it up.
  bool ended = false;        ///< Whether the connection has ended and awaits deletion.
  unsigned serial = 0;       ///< Which connection the slot holds now; every new one gets the next number.
  unsigned closes = 0;       ///< How often it was closed.
};

/// @brief The slots of the fake transport layer, in Circle's order of use.
struct FakeNetwork {
  std::vector<FakeConnection> slots;  ///< The slots; a freed one is reused first.
  unsigned next_serial = 1;           ///< The serial the next connection gets.
  unsigned double_closes = 0;         ///< How often a connection was closed that had been closed already.
};

FakeNetwork g_network;

/// @brief Raw storage for an object of a Circle class whose constructor needs the whole network stack; only its member functions the test defines are called.
/// @tparam Type The class.
template <typename Type>
struct Storage {
  alignas(Type) unsigned char bytes[sizeof(Type)];  ///< The unconstructed object.

  /// @brief The object.
  /// @return A pointer to the storage as the class.
  Type *Get() { return reinterpret_cast<Type *>(bytes); }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the class is only a name for the functions defined below
};

Storage<CTransportLayer> g_transport;
Storage<CNetSubSystem> g_subsystem;
Storage<CNetConfig> g_config;
Storage<CScheduler> g_scheduler;

/// @brief A client connects to the waiting connection with a handle.
/// @param handle The handle.
void ClientConnects(int handle) { g_network.slots.at(static_cast<std::size_t>(handle)).connected = true; }

/// @brief The connection with a handle ends on its own, as a reset one does; the transport layer has not deleted it yet.
/// @param handle The handle.
void ConnectionEndsLater(int handle) { g_network.slots.at(static_cast<std::size_t>(handle)).ended = true; }

/// @brief The transport layer deletes the connections that have ended, except a handed out one whose socket still holds its handle (`CTransportLayer::Process()`).
void ProcessTransportLayer() {
  for (FakeConnection &connection : g_network.slots) {
    if (connection.exists && connection.ended && (!connection.handed_out || connection.released)) {
      connection = FakeConnection{};
    }
  }
}

/// @brief The connection with a handle ends on its own and the transport layer deletes it.
/// @param handle The handle.
void ConnectionEnds(int handle) {
  ConnectionEndsLater(handle);
  ProcessTransportLayer();
}

/// @brief A connection of another socket on another port takes the first free slot.
/// @return Its handle.
int OtherConnection() { return g_transport.Get()->Listen(kOtherPort, IPPROTO_TCP); }

}  // namespace

CTransportLayer *CNetSubSystem::GetTransportLayer(void) { return g_transport.Get(); }

CNetConfig *CNetSubSystem::GetConfig(void) { return g_config.Get(); }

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

int CTransportLayer::Listen(u16 nOwnPort, int nProtocol) {
  static_cast<void>(nProtocol);
  std::size_t slot = 0;
  while (slot < g_network.slots.size() && g_network.slots.at(slot).exists) {
    ++slot;
  }
  if (slot == g_network.slots.size()) {
    g_network.slots.emplace_back();
  }
  g_network.slots.at(slot) = FakeConnection{.exists = true, .port = nOwnPort, .serial = g_network.next_serial++};
  return static_cast<int>(slot);
}

int CTransportLayer::Accept(CIPAddress *pForeignIP, u16 *pForeignPort, int hConnection) {
  static_cast<void>(pForeignIP);
  *pForeignPort = static_cast<u16>(kForeignPortBase + static_cast<unsigned>(hConnection));
  const FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  return connection.exists && !connection.ended ? 0 : -1;
}

int CTransportLayer::Disconnect(int hConnection) {
  FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  if (!connection.exists) {
    return -1;
  }
  g_network.double_closes += connection.closes > 0 ? 1U : 0U;
  ++connection.closes;
  return 0;
}

// What CSocket calls besides the listening table. The test never reaches these.

int CTransportLayer::Bind(u16, int) { return -1; }

int CTransportLayer::Connect(const CIPAddress &, u16, u16, int) { return -1; }

int CTransportLayer::Send(CNetBuffer *, int, int) { return -1; }

int CTransportLayer::Receive(CNetBuffer **, int, int) { return -1; }

int CTransportLayer::SendTo(CNetBuffer *, int, const CIPAddress &, u16, int) { return -1; }

int CTransportLayer::ReceiveFrom(CNetBuffer **, int, CIPAddress *, u16 *, int) { return -1; }

int CTransportLayer::SetOptionReceiveTimeout(unsigned, int) { return -1; }

int CTransportLayer::SetOptionSendTimeout(unsigned, int) { return -1; }

int CTransportLayer::SetOptionBroadcast(boolean, int) { return -1; }

int CTransportLayer::SetOptionAddMembership(const CIPAddress &, int) { return -1; }

int CTransportLayer::SetOptionDropMembership(const CIPAddress &, int) { return -1; }

u16 CTransportLayer::GetMSS(int) const { return 0; }

const u8 *CTransportLayer::GetForeignIP(int) const { return nullptr; }

CNetConnection::TStatus CTransportLayer::GetStatus(int) const { return {}; }

CNetBuffer::CNetBuffer(TPurpose, size_t, const void *) {}

CNetBuffer::~CNetBuffer() {}

size_t CNetBuffer::GetLength() const { return 0; }

void *CNetBuffer::GetPtr() const { return nullptr; }

boolean CIPAddress::IsNull() const { return FALSE; }

boolean CIPAddress::IsBroadcast() const { return FALSE; }

const CIPAddress *CNetConfig::GetIPAddress() const { return nullptr; }

extern "C" void assertion_failed(const char *pExpr, const char *pFile, unsigned nLine) {
  static_cast<void>(std::fprintf(stderr, "assertion failed: %s (%s:%u)\n", pExpr, pFile, nLine));
  std::abort();
}

boolean CTransportLayer::IsConnected(int hConnection) const {
  const FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  return connection.exists && connection.connected && !connection.ended;
}

u16 CTransportLayer::GetOwnPort(int hConnection) const {
  const FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  return connection.exists ? connection.port : static_cast<u16>(0);
}

boolean CTransportLayer::IsHandedOut(int hConnection) const {
  const FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  return connection.exists && connection.handed_out;
}

void CTransportLayer::SetHandedOut(int hConnection) {
  FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  connection.handed_out = connection.exists;
}

void CTransportLayer::Release(int hConnection) {
  FakeConnection &connection = g_network.slots.at(static_cast<std::size_t>(hConnection));
  connection.released = connection.exists;
}

namespace {

/// @brief A socket listening on `kPort` with a table of `kBackLog` entries, over a network that has no connection yet.
/// @return The socket.
std::unique_ptr<CSocket> ListeningSocket() {
  g_network = FakeNetwork{};
  auto socket = std::make_unique<CSocket>(g_subsystem.Get(), IPPROTO_TCP);
  Check(socket->Bind(kPort) == 0 && socket->Listen(kBackLog) == 0, kName, "the socket listens");
  return socket;
}

/// @brief Accepts the client that is waiting.
/// @param socket The listening socket.
/// @return The socket for the client; null if none.
std::unique_ptr<CSocket> AcceptClient(CSocket &socket) {
  Storage<CIPAddress> address;
  u16 port = 0;
  return std::unique_ptr<CSocket>(socket.Accept(address.Get(), &port));
}

void TestAnEndedWaitingConnectionDoesNotMakeTheTableNameOneTwice() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  ConnectionEnds(1);  // the waiting connection of entry 1 is reset and deleted; its slot is free
  auto first = AcceptClient(*socket);
  Check(first != nullptr, kName, "the client that connected is accepted");
  ClientConnects(1);  // a client connects to whatever waits in the slot of the ended connection
  Check(socket->GetStatus().bRxReady, kName, "the next client is ready to be accepted");
  auto second = AcceptClient(*socket);
  Check(second != nullptr, kName, "and is accepted");
  Check(!socket->GetStatus().bRxReady, kName, "one client is accepted once: nobody else waits");
  second.reset();
  first.reset();
  Check(g_network.double_closes == 0, kName, "no connection is closed twice");
}

void TestAConnectionHandedOutNeverWaitsAgain() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  auto first = AcceptClient(*socket);
  Check(first != nullptr, kName, "the client that connected is accepted");
  ConnectionEnds(1);
  ConnectionEnds(2);
  const int other = OtherConnection();  // takes slot 1 or 2, which entries of the table still name
  Check(other == 1, kName, "the other socket gets a freed slot");
  g_network.slots.at(static_cast<std::size_t>(other)).connected = true;
  Check(!socket->GetStatus().bRxReady, kName, "a connection of another port that took a freed slot does not wait for this socket");
  first.reset();
  Check(g_network.double_closes == 0, kName, "no connection is closed twice");
}

void TestTheTableKeepsEveryEntryWaiting() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  ConnectionEnds(2);
  auto first = AcceptClient(*socket);
  Check(first != nullptr, kName, "the client that connected is accepted");
  unsigned existing = 0;
  for (const FakeConnection &connection : g_network.slots) {
    existing += connection.exists && connection.port == kPort ? 1U : 0U;
  }
  Check(existing == kBackLog + 1, kName, "the accepted connection and as many waiting ones as the table has entries exist");
  first.reset();
  Check(g_network.double_closes == 0, kName, "no connection is closed twice");
}

/// @brief Counts the connections that were closed and are not the one a socket owned.
/// @param except_serial The serial of the connection the socket owned.
/// @return How many other connections were closed.
unsigned ClosedOtherThan(unsigned except_serial) {
  unsigned closed = 0;
  for (const FakeConnection &connection : g_network.slots) {
    closed += connection.exists && connection.closes > 0 && connection.serial != except_serial ? 1U : 0U;
  }
  return closed;
}

void TestAnAcceptedConnectionKeepsItsHandleUntilItsSocketIsGone() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  auto first = AcceptClient(*socket);
  Check(first != nullptr, kName, "the client that connected is accepted");
  const unsigned serial = g_network.slots.at(0).serial;
  ConnectionEnds(0);  // the client resets; the socket made for it is still alive
  ConnectionEnds(1);  // a waiting connection ends as well, and its slot is free
  Check(g_network.slots.at(0).exists && g_network.slots.at(0).serial == serial, kName, "the ended connection stays in its slot while its socket lives");
  const int renewed = OtherConnection();
  Check(renewed != 0, kName, "no new connection takes the slot of an accepted one");
  first.reset();
  Check(ClosedOtherThan(serial) == 0, kName, "the socket closes its own connection and none that took its handle");
  Check(g_network.double_closes == 0, kName, "no connection is closed twice");
  ProcessTransportLayer();
  Check(!g_network.slots.at(0).exists, kName, "the connection is deleted once its socket has given the handle up");
}

void TestAnAcceptThatFailsLeavesNoConnectionBehind() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  ConnectionEndsLater(0);  // reset between the readiness check and Accept()
  auto none = AcceptClient(*socket);
  Check(none == nullptr, kName, "an ended connection is not accepted");
  ProcessTransportLayer();
  unsigned handed_out = 0;
  for (const FakeConnection &connection : g_network.slots) {
    handed_out += connection.exists && connection.handed_out ? 1U : 0U;
  }
  Check(handed_out == 0, kName, "the connection Accept() took out of the table is deleted");
}

}  // namespace

int main() {
  TestAnEndedWaitingConnectionDoesNotMakeTheTableNameOneTwice();
  TestAConnectionHandedOutNeverWaitsAgain();
  TestTheTableKeepsEveryEntryWaiting();
  TestAnAcceptedConnectionKeepsItsHandleUntilItsSocketIsGone();
  TestAnAcceptThatFailsLeavesNoConnectionBehind();
  return prvsly::test::Finish();
}
