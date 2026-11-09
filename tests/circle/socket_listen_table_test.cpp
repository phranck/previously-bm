//
// socket_listen_table_test.cpp
//
// Tests of the listening table of Circle's CSocket (lib/net/socket.cpp in the
// pinned integration). A waiting connection can end on its own, as one that a
// client resets does. The transport layer keeps it, and its handle, until the
// socket gives the handle up with Disconnect() (tcp_handle_ownership_test.cpp).
// Accept() therefore replaces the entries of the table whose connection has
// terminated, gives up their handles, and gives up the handle of a connection
// it could not accept, so no handle stays held by nobody and every entry names
// a connection that can still be accepted.
//
// The real socket.cpp runs against a transport layer of slots that gives out
// the first free one, as Circle's does (lib/net/transportlayer.cpp, Listen()),
// and deletes a connection only once it has ended and its handle was given up.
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
  bool exists = false;              ///< Whether the slot holds a connection; default `false`.
  u16 port = 0;                     ///< Its own port; default `0`.
  bool connected = false;           ///< Whether a client has connected; default `false`.
  bool released = false;            ///< Whether its handle was given up with `Disconnect()`; default `false`.
  bool ended = false;               ///< Whether the connection has terminated; default `false`.
  bool ends_during_accept = false;  ///< Whether the client resets while `Accept()` waits for it; default `false`.
  unsigned serial = 0;              ///< Which connection the slot holds now; every new one gets the next number; default `0`.
  unsigned closes = 0;              ///< How often it was closed; default `0`.
};

/// @brief The slots of the fake transport layer, in Circle's order of use.
struct FakeNetwork {
  std::vector<FakeConnection> slots;  ///< The slots; a freed one is reused first; default none.
  unsigned next_serial = 1;           ///< The serial the next connection gets; default `1`.
  unsigned double_closes = 0;         ///< How often a connection was closed that had been closed already; default `0`.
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

/// @brief The connection in a slot.
/// @param handle The slot's handle.
/// @return The connection.
FakeConnection &Slot(int handle) { return g_network.slots.at(static_cast<std::size_t>(handle)); }

/// @brief A client connects to the waiting connection with a handle.
/// @param handle The handle.
void ClientConnects(int handle) { Slot(handle).connected = true; }

/// @brief The connection with a handle ends on its own, as a reset one does.
/// @param handle The handle.
void ConnectionEnds(int handle) { Slot(handle).ended = true; }

/// @brief The transport layer deletes the connections that have ended and whose handle was given up (`CTransportLayer::Process()`).
void ProcessTransportLayer() {
  for (FakeConnection &connection : g_network.slots) {
    if (connection.exists && connection.ended && connection.released) {
      connection = FakeConnection{};
    }
  }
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
  FakeConnection &connection = Slot(hConnection);
  connection.ended = connection.ended || connection.ends_during_accept;
  return connection.exists && !connection.ended ? 0 : -1;
}

int CTransportLayer::Disconnect(int hConnection) {
  FakeConnection &connection = Slot(hConnection);
  if (!connection.exists) {
    return -1;
  }
  g_network.double_closes += connection.closes > 0 ? 1U : 0U;
  ++connection.closes;
  connection.released = true;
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
  const FakeConnection &connection = Slot(hConnection);
  return connection.exists && connection.connected && !connection.ended;
}

boolean CTransportLayer::IsTerminated(int hConnection) const {
  const FakeConnection &connection = Slot(hConnection);
  return !connection.exists || connection.ended;
}

u16 CTransportLayer::GetOwnPort(int hConnection) const {
  const FakeConnection &connection = Slot(hConnection);
  return connection.exists ? connection.port : static_cast<u16>(0);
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

/// @brief Counts the connections of the socket's port that can still be accepted or are accepted.
/// @return How many exist, have neither ended nor been given up.
unsigned LiveConnections() {
  unsigned live = 0;
  for (const FakeConnection &connection : g_network.slots) {
    live += connection.exists && connection.port == kPort && !connection.ended && !connection.released ? 1U : 0U;
  }
  return live;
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

void TestAnEndedWaitingConnectionIsReplaced() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  ConnectionEnds(1);  // the waiting connection of entry 1 is reset
  auto first = AcceptClient(*socket);
  Check(first != nullptr, kName, "the client that connected is accepted");
  Check(LiveConnections() == kBackLog + 1, kName, "the accepted connection and as many waiting ones as the table has entries live");
  Check(Slot(1).released, kName, "the handle of the ended connection is given up");
  ProcessTransportLayer();
  Check(!Slot(1).exists, kName, "and the ended connection is deleted");
  first.reset();
  Check(g_network.double_closes == 0, kName, "no connection is closed twice");
}

void TestAnAcceptedConnectionKeepsItsHandleUntilItsSocketIsGone() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  auto first = AcceptClient(*socket);
  Check(first != nullptr, kName, "the client that connected is accepted");
  const unsigned serial = Slot(0).serial;
  ConnectionEnds(0);  // the client resets; the socket made for it is still alive
  ProcessTransportLayer();
  Check(Slot(0).exists && Slot(0).serial == serial, kName, "the ended connection stays in its slot while its socket lives");
  Check(OtherConnection() != 0, kName, "no new connection takes the slot of an accepted one");
  first.reset();
  Check(ClosedOtherThan(serial) == 0, kName, "the socket closes its own connection and none that took its handle");
  Check(g_network.double_closes == 0, kName, "no connection is closed twice");
  ProcessTransportLayer();
  Check(!Slot(0).exists, kName, "the connection is deleted once its socket has given the handle up");
}

void TestAnAcceptThatFailsGivesTheHandleUp() {
  auto socket = ListeningSocket();
  ClientConnects(0);
  Slot(0).ends_during_accept = true;  // reset while Accept() waits for the connection
  auto none = AcceptClient(*socket);
  Check(none == nullptr, kName, "an ended connection is not accepted");
  ProcessTransportLayer();
  Check(!Slot(0).exists, kName, "the connection Accept() could not accept is deleted");
  Check(LiveConnections() == kBackLog, kName, "and the table has as many waiting connections as entries");
}

}  // namespace

int main() {
  TestAnEndedWaitingConnectionIsReplaced();
  TestAnAcceptedConnectionKeepsItsHandleUntilItsSocketIsGone();
  TestAnAcceptThatFailsGivesTheHandleUp();
  return prvsly::test::Finish();
}
