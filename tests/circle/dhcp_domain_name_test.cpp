//
// dhcp_domain_name_test.cpp
//
// Tests of the domain name a DHCP server gives in its option 15, as Circle's
// DHCP client takes it into the network configuration (lib/net/dhcpclient.cpp
// and lib/net/netconfig.cpp in the pinned integration). The real client runs
// against a fake socket that answers each DISCOVER with an OFFER and each
// REQUEST with an ACK, so every check goes through the client's own packet
// path. A name of labels joined by dots is kept; NUL bytes at its end and one
// dot after its last label are dropped; a value that is empty, too long, has
// an empty or too long label, a label that begins or ends with a hyphen, or
// any character but letters, digits, hyphens and dots leaves no name, and the
// client logs each of these but an empty one. A renewal takes the name the
// server gives then, and clears it when the server gives none.
// `CNetConfig::SetDomainName()` takes the same names, also the one it keeps,
// and refuses, clears and logs any other.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/logger.h>
#include <circle/macaddress.h>
#include <circle/net/dhcpclient.h>
#include <circle/net/in.h>
#include <circle/net/netconfig.h>
#include <circle/net/netdevlayer.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>
#include <circle/timer.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "DHCP domain name";

/// @name The layout of a DHCP message (RFC 2131 section 2), as `TDHCPMessage` in Circle's `dhcpclient.cpp` lays it out
/// @{
constexpr std::size_t kOffsetOp = 0;          ///< The message's operation, `kOpReply` in a server's.
constexpr std::size_t kOffsetHType = 1;       ///< The hardware type, `kHTypeEther`.
constexpr std::size_t kOffsetHLen = 2;        ///< The hardware address's length, `kMacSize`.
constexpr std::size_t kOffsetXid = 4;         ///< The transaction ID, which a reply repeats.
constexpr std::size_t kOffsetYiaddr = 16;     ///< The address the server gives the client.
constexpr std::size_t kOffsetChaddr = 28;     ///< The client's hardware address.
constexpr std::size_t kOffsetCookie = 236;    ///< The magic cookie before the options.
constexpr std::size_t kOffsetOptions = 240;   ///< The first option.
constexpr std::size_t kMessageSize = 548;     ///< The size of a message Circle sends, with all its options.
constexpr u8 kOpReply = 2;                    ///< BOOTREPLY.
constexpr u8 kHTypeEther = 1;                 ///< Ethernet.
constexpr std::size_t kMacSize = 6;           ///< Bytes of an Ethernet address.
constexpr std::array<u8, 4> kCookie{99, 130, 83, 99};  ///< The magic cookie, in the order of the wire.
/// @}

/// @name DHCP options (RFC 2132)
/// @{
constexpr u8 kOptionSubnetMask = 1;     ///< The subnet mask.
constexpr u8 kOptionRouter = 3;         ///< The router.
constexpr u8 kOptionDnsServer = 6;      ///< The DNS server.
constexpr u8 kOptionDomainName = 15;    ///< The domain name, what the test is about.
constexpr u8 kOptionLeaseTime = 51;     ///< The lease time in seconds.
constexpr u8 kOptionMessageType = 53;   ///< The message type.
constexpr u8 kOptionServerId = 54;      ///< The server's address.
constexpr u8 kOptionEnd = 255;          ///< The end of the options.
constexpr u8 kTypeDiscover = 1;         ///< DISCOVER, from the client.
constexpr u8 kTypeOffer = 2;            ///< OFFER, from the server.
constexpr u8 kTypeRequest = 3;          ///< REQUEST, from the client.
constexpr u8 kTypeAck = 5;              ///< ACK, from the server.
/// @}

constexpr std::array<u8, kMacSize> kMac{0xB8, 0x27, 0xEB, 0x01, 0x02, 0x03};  ///< The client's hardware address.
constexpr std::array<u8, 4> kClientAddress{10, 0, 0, 159};   ///< The address the server gives.
constexpr std::array<u8, 4> kServerAddress{10, 0, 0, 1};     ///< The server's, the router's and the DNS server's address.
constexpr std::array<u8, 4> kSubnetMask{255, 255, 255, 0};   ///< The subnet mask the server gives.
constexpr std::array<u8, 4> kLeaseSeconds{0, 0, 0x0E, 0x10}; ///< The lease time the server gives: 3600 seconds, big endian.
constexpr unsigned kRenewAfterSeconds = 1800;                ///< When the client renews: half the lease.
constexpr std::size_t kDomainNameMax = 253;                  ///< The longest name, as the DNS limits one.
constexpr std::size_t kLabelMax = 63;                        ///< The longest label, as the DNS limits one.

/// @brief Ends `CDHCPClient::Run()`, which never returns on its own, once the test has seen what it waits for.
struct StopRun {};

/// @brief The DHCP server on the other end of the fake socket, and what the client sent it.
struct FakeServer {
  std::optional<std::string> name;          ///< The value of option 15 in the first OFFER and ACK; none by default.
  std::optional<std::string> renewal_name;  ///< The value of option 15 in the ACK of a renewal; none by default.
  bool renew = false;                       ///< Whether the client renews once after it is bound; `false` by default.
  unsigned requests = 0;                    ///< How many REQUESTs the client sent; `0` by default.
  bool requested_domain_name = false;       ///< Whether every DISCOVER and REQUEST asked for option 15; `false` until one does.
  bool asked_without_domain_name = false;   ///< Whether a DISCOVER or REQUEST did not ask for option 15; `false` by default.
  std::deque<std::vector<u8>> replies;      ///< The replies the client has not read yet; none by default.
};

FakeServer g_server;
CNetConfig *g_config = nullptr;  ///< The configuration the client writes, made by each run; `nullptr` between runs.

/// @brief Raw storage for an object of a Circle class whose constructor needs the whole network stack; only its member functions the test defines are called.
/// @tparam Type The class.
template <typename Type>
struct Storage {
  alignas(Type) unsigned char bytes[sizeof(Type)];  ///< The unconstructed object.

  /// @brief The object.
  /// @return A pointer to the storage as the class.
  Type *Get() { return reinterpret_cast<Type *>(bytes); }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the class is only a name for the functions defined below
};

Storage<CNetSubSystem> g_subsystem;
Storage<CNetDeviceLayer> g_device;
Storage<CScheduler> g_scheduler;

/// @brief Appends an option to a message.
/// @param message The message.
/// @param code The option's code.
/// @param value The option's value.
void AddOption(std::vector<u8> &message, u8 code, std::string_view value) {
  message.push_back(code);
  message.push_back(static_cast<u8>(value.size()));
  message.insert(message.end(), value.begin(), value.end());
}

/// @brief The bytes of a four byte value as text, for `AddOption()`.
/// @param bytes The bytes.
/// @return The same bytes.
std::string Bytes(const std::array<u8, 4> &bytes) { return {bytes.begin(), bytes.end()}; }

/// @brief Builds the server's reply to a message of the client.
/// @param request The client's message.
/// @param type The reply's type, `kTypeOffer` or `kTypeAck`.
/// @param name The value of option 15, or none to leave the option out.
/// @return The reply.
std::vector<u8> Reply(const u8 *request, u8 type, const std::optional<std::string> &name) {
  std::vector<u8> reply(kOffsetOptions, 0);
  reply[kOffsetOp] = kOpReply;
  reply[kOffsetHType] = kHTypeEther;
  reply[kOffsetHLen] = static_cast<u8>(kMacSize);
  std::memcpy(&reply[kOffsetXid], request + kOffsetXid, 4);
  std::memcpy(&reply[kOffsetYiaddr], kClientAddress.data(), kClientAddress.size());
  std::memcpy(&reply[kOffsetChaddr], kMac.data(), kMac.size());
  std::memcpy(&reply[kOffsetCookie], kCookie.data(), kCookie.size());
  AddOption(reply, kOptionMessageType, std::string(1, static_cast<char>(type)));
  AddOption(reply, kOptionServerId, Bytes(kServerAddress));
  AddOption(reply, kOptionSubnetMask, Bytes(kSubnetMask));
  AddOption(reply, kOptionRouter, Bytes(kServerAddress));
  AddOption(reply, kOptionDnsServer, Bytes(kServerAddress));
  AddOption(reply, kOptionLeaseTime, Bytes(kLeaseSeconds));
  if (name) {
    AddOption(reply, kOptionDomainName, *name);
  }
  reply.push_back(kOptionEnd);
  return reply;
}

/// @brief Reads the type and the parameter request list of a message of the client.
/// @param message The message, `kMessageSize` bytes.
/// @param asks_domain_name Set to whether its parameter request list holds option 15.
/// @return The message's type.
u8 ReadRequest(const u8 *message, bool &asks_domain_name) {
  constexpr u8 kOptionParameterList = 55;
  u8 type = 0;
  asks_domain_name = false;
  std::size_t at = kOffsetOptions;
  while (at + 1 < kMessageSize && message[at] != kOptionEnd) {
    const u8 code = message[at];
    const u8 length = message[at + 1];
    if (code == kOptionMessageType) {
      type = message[at + 2];
    }
    if (code == kOptionParameterList) {
      for (u8 index = 0; index < length; index++) {
        asks_domain_name = asks_domain_name || message[at + 2 + index] == kOptionDomainName;
      }
    }
    at += 2U + length;
  }
  return type;
}

}  // namespace

// Circle's task, scheduler and network subsystem, as far as the DHCP client uses them.

CTask::CTask(unsigned nStackSize, boolean bCreateSuspended) {
  static_cast<void>(nStackSize);
  static_cast<void>(bCreateSuspended);
}

CTask::~CTask(void) {}

void CTask::Run(void) {}

void CTask::SetName(const char *pName) { static_cast<void>(pName); }

CScheduler *CScheduler::Get(void) { return g_scheduler.Get(); }

/// @brief Lets time pass in the client's loops that wait for a reply.
void CScheduler::Yield(void) {
  CTimer *timer = CTimer::Get();
  timer->SetClock(timer->GetTime(), timer->GetTicks() + 1);
}

void CScheduler::MsSleep(unsigned nMilliSeconds) { static_cast<void>(nMilliSeconds); }

/// @brief The client sleeps while it is bound: once to the renewal if the test wants one, otherwise the test has what it waits for.
/// @param nSeconds How long the client would sleep; unused.
void CScheduler::Sleep(unsigned nSeconds) {
  static_cast<void>(nSeconds);
  if (g_server.renew) {
    g_server.renew = false;
    CTimer *timer = CTimer::Get();
    timer->SetClock(timer->GetTime() + kRenewAfterSeconds, timer->GetTicks());
    return;
  }
  throw StopRun{};
}

CNetConfig *CNetSubSystem::GetConfig(void) { return g_config; }

CNetDeviceLayer *CNetSubSystem::GetNetDeviceLayer(void) { return g_device.Get(); }

const CMACAddress *CNetDeviceLayer::GetMACAddress(void) const {
  static const CMACAddress address(kMac.data());
  return &address;
}

// The socket, as the DHCP client uses it: a wire to the fake server.

CNetSocket::CNetSocket(CNetSubSystem *pNetSubSystem) : m_pNetSubSystem(pNetSubSystem) {}

CNetSocket::~CNetSocket(void) {}

int CNetSocket::Connect(const char *pHost, const char *pPort) {
  static_cast<void>(pHost);
  static_cast<void>(pPort);
  return -1;
}

CSocket::CSocket(CNetSubSystem *pNetSubSystem, int nProtocol) : CNetSocket(pNetSubSystem), m_nProtocol(nProtocol) {}

CSocket::~CSocket(void) {}

int CSocket::Bind(u16 nOwnPort) {
  static_cast<void>(nOwnPort);
  return 0;
}

int CSocket::Connect(const CIPAddress &rForeignIP, u16 nForeignPort) {
  static_cast<void>(rForeignIP);
  static_cast<void>(nForeignPort);
  return 0;
}

int CSocket::SetOptionBroadcast(boolean bAllowed) {
  static_cast<void>(bAllowed);
  return 0;
}

/// @brief The client sends a DISCOVER or a REQUEST; the server queues its OFFER or ACK.
int CSocket::Send(const void *pBuffer, unsigned nLength, int nFlags) {
  static_cast<void>(nFlags);
  const auto *message = static_cast<const u8 *>(pBuffer);
  bool asks_domain_name = false;
  const u8 type = ReadRequest(message, asks_domain_name);
  g_server.requested_domain_name = g_server.requested_domain_name || asks_domain_name;
  g_server.asked_without_domain_name = g_server.asked_without_domain_name || !asks_domain_name;
  if (type == kTypeDiscover) {
    g_server.replies.push_back(Reply(message, kTypeOffer, g_server.name));
  } else if (type == kTypeRequest) {
    g_server.replies.push_back(Reply(message, kTypeAck, ++g_server.requests == 1 ? g_server.name : g_server.renewal_name));
  }
  return static_cast<int>(nLength);
}

/// @brief The client reads the server's next reply, if there is one.
int CSocket::Receive(void *pBuffer, unsigned nLength, int nFlags) {
  static_cast<void>(nFlags);
  if (g_server.replies.empty()) {
    return 0;
  }
  const std::vector<u8> reply = g_server.replies.front();
  g_server.replies.pop_front();
  const std::size_t length = reply.size() < nLength ? reply.size() : nLength;
  std::memcpy(pBuffer, reply.data(), length);
  return static_cast<int>(length);
}

// What CSocket declares besides; the DHCP client never calls these.

int CSocket::Listen(unsigned) { return -1; }

CSocket *CSocket::Accept(CIPAddress *, u16 *) { return nullptr; }

int CSocket::SendTo(const void *, unsigned, int, const CIPAddress &, u16) { return -1; }

int CSocket::ReceiveFrom(void *, unsigned, int, CIPAddress *, u16 *) { return -1; }

int CSocket::SetOptionReceiveTimeout(unsigned) { return -1; }

int CSocket::SetOptionSendTimeout(unsigned) { return -1; }

int CSocket::SetOptionAddMembership(const CIPAddress &) { return -1; }

int CSocket::SetOptionDropMembership(const CIPAddress &) { return -1; }

const u8 *CSocket::GetForeignIP(void) const { return nullptr; }

namespace {

/// @brief What the client made of a server.
struct Outcome {
  bool bound = false;  ///< Whether the client took the lease; `false` by default.
  std::string name;    ///< The domain name in the network configuration afterwards; empty by default.
};

/// @brief Runs the DHCP client against a server until it is bound, and renewed once if @p renewal_name is given.
/// @param name The value of option 15 in the first OFFER and ACK, or none.
/// @param renew Whether the client renews once.
/// @param renewal_name The value of option 15 in the ACK of the renewal, or none.
/// @return Whether the client was bound, and the domain name it set.
Outcome RunClient(std::optional<std::string> name, bool renew = false, std::optional<std::string> renewal_name = {}) {
  g_server = FakeServer{.name = std::move(name), .renewal_name = std::move(renewal_name), .renew = renew};
  CNetConfig config;
  g_config = &config;
  CTimer::Get()->SetClock(0, 0);
  CDHCPClient client(g_subsystem.Get(), nullptr);
  try {
    client.Run();
  } catch (const StopRun &) {
  }
  Outcome outcome{.bound = client.IsBound() != FALSE, .name = config.GetDomainName()};
  g_config = nullptr;
  return outcome;
}

/// @brief Whether the client takes a value of option 15 as a domain name.
/// @param value The value.
/// @return The name it set, or an empty text.
std::string Taken(std::string_view value) { return RunClient(std::string(value)).name; }

/// @brief A name of labels.
/// @param labels How many labels.
/// @param label_length Each label's characters.
/// @return The labels joined by dots.
std::string Labels(std::size_t labels, std::size_t label_length) {
  std::string name;
  for (std::size_t label = 0; label < labels; label++) {
    name += (label == 0 ? "" : ".") + std::string(label_length, 'a');
  }
  return name;
}

void TestRequestsTheOption() {
  const Outcome outcome = RunClient(std::nullopt);
  Check(outcome.bound, kName, "the client is bound by a server that gives no domain name");
  Check(outcome.name.empty(), kName, "and has no domain name");
  Check(g_server.requested_domain_name && !g_server.asked_without_domain_name, kName, "every DISCOVER and REQUEST asks for option 15");
}

void TestNames() {
  Check(Taken("fritz.box") == "fritz.box", kName, "a name of two labels is kept");
  Check(Taken("lan") == "lan", kName, "a name of one label is kept");
  Check(Taken("Home-1.Example.COM") == "Home-1.Example.COM", kName, "letters in either case, digits and inner hyphens are kept as they are");
}

void TestEnds() {
  Check(Taken(std::string_view("fritz.box\0\0", 11)) == "fritz.box", kName, "NUL bytes at the end are not part of the name");
  Check(Taken("fritz.box.") == "fritz.box", kName, "the dot after the last label is not part of the name");
  Check(Taken(std::string_view("fritz.box.\0", 11)) == "fritz.box", kName, "a NUL after the dot, both dropped");
}

void TestLimits() {
  Check(!Taken(Labels(1, kLabelMax)).empty() && Taken(Labels(1, kLabelMax + 1)).empty(), kName, "a label of 63 characters is the longest");
  const std::string longest = Labels(3, kLabelMax) + "." + std::string(kDomainNameMax - (3 * (kLabelMax + 1)), 'b');
  Check(longest.size() == kDomainNameMax && Taken(longest) == longest, kName, "a name of 253 characters is the longest");
  Check(Taken(longest + "b").empty(), kName, "a name of 254 characters is too long");
}

void TestRefused() {
  const std::array<std::string_view, 14> refused{"", ".", "..", "a..", "fritz.box..", "a..b", ".fritz.box", "-fritz.box", "fritz-.box", "fritz.-box", "fritz.box-", "fritz box", "fr\xC3\xBCtz.box", "fritz_box.example"};
  for (const std::string_view value : refused) {
    Check(Taken(value).empty(), kName, ("refused: " + std::string(value)).c_str());
  }
  Check(Taken(std::string_view("fritz\0box", 9)).empty(), kName, "a NUL inside the name is refused");
  Check(Taken(std::string_view("\0\0", 2)).empty(), kName, "NUL bytes alone are no name");
}

void TestRenewal() {
  const Outcome changed = RunClient(std::string("fritz.box"), true, std::string("home.arpa"));
  Check(g_server.requests == 2 && changed.name == "home.arpa", kName, "a renewal takes the name the server gives then");
  const Outcome dropped = RunClient(std::string("fritz.box"), true, std::nullopt);
  Check(g_server.requests == 2 && dropped.name.empty(), kName, "a renewal without option 15 clears the name");
}

/// The fixed part of the message with which the DHCP client ignores an option 15 that is no domain name (`lib/net/dhcpclient.cpp`).
constexpr std::string_view kRefusedOption = "Ignoring domain name option of length";

/// The fixed part of the message with which `CNetConfig::SetDomainName()` refuses a value, up to the caller's address (`lib/net/netconfig.cpp`).
constexpr std::string_view kRefusedValue = "Domain name refused: not a valid name (caller 0x";

/// @brief The messages written since the program started that contain a text, among those the client logs besides, such as its address.
/// @param text The text.
/// @return Their count.
unsigned Logged(std::string_view text) { return CLogger::Get()->Containing(text); }

/// @brief A refused option 15 is logged once for each reply that holds it, an OFFER and an ACK, and a valid or a missing one is not.
void TestRefusedIsLogged() {
  unsigned before = Logged(kRefusedOption);
  Check(Taken("fritz box").empty() && Logged(kRefusedOption) == before + 2, kName, "a refused option 15 is logged for the OFFER and the ACK");
  before = Logged(kRefusedOption);
  static_cast<void>(Taken("fritz.box"));
  static_cast<void>(RunClient(std::nullopt));
  Check(Logged(kRefusedOption) == before, kName, "a valid option 15 and a missing one log nothing");
  static_cast<void>(Taken(""));
  static_cast<void>(Taken("."));
  static_cast<void>(Taken(std::string_view("\0", 1)));
  Check(Logged(kRefusedOption) == before, kName, "an option 15 that holds nothing but a dot or NUL bytes is no name and logs nothing");
}

/// @brief `CNetConfig::SetDomainName()` keeps a domain name, and refuses, clears and logs any other value with its caller; an empty one clears the name without a message.
void TestSetter() {
  CNetConfig config;
  Check(config.SetDomainName("example.com") != FALSE && std::string(config.GetDomainName()) == "example.com", kName, "SetDomainName() keeps a domain name");
  unsigned before = Logged(kRefusedValue);
  Check(config.SetDomainName("bad name") == FALSE && std::string(config.GetDomainName()).empty() && Logged(kRefusedValue) == before + 1, kName,
        "SetDomainName() refuses, clears and logs a value that is no domain name, with its caller");
  static_cast<void>(config.SetDomainName("example.com"));
  before = Logged(kRefusedValue);
  Check(config.SetDomainName(Labels(4, kLabelMax).c_str()) == FALSE && std::string(config.GetDomainName()).empty() && Logged(kRefusedValue) == before + 1, kName,
        "SetDomainName() refuses a name of more than 253 characters instead of cutting it");
  static_cast<void>(config.SetDomainName("example.com"));
  Check(config.SetDomainName(config.GetDomainName()) != FALSE && std::string(config.GetDomainName()) == "example.com", kName,
        "SetDomainName() keeps the name GetDomainName() hands back to it");
  static_cast<void>(config.SetDomainName("a.example.com"));
  Check(config.SetDomainName(config.GetDomainName() + std::string_view("a.").size()) != FALSE && std::string(config.GetDomainName()) == "example.com", kName,
        "SetDomainName() takes a part of the name it keeps, which overlaps where the name goes");
  const unsigned written = CLogger::Get()->Written();
  Check(config.SetDomainName("") != FALSE && std::string(config.GetDomainName()).empty() && CLogger::Get()->Written() == written, kName,
        "an empty value clears the name without a message");
}

}  // namespace

int main() {
  TestRequestsTheOption();
  TestNames();
  TestEnds();
  TestLimits();
  TestRefused();
  TestRenewal();
  TestRefusedIsLogged();
  TestSetter();
  return prvsly::test::Finish();
}
