/**
 * @file terminal_routes_test.cpp
 * @brief Tests the Terminal's route and channel (`terminal_routes.hpp`, `terminal_channel.hpp`) over a real connection and frame, with a link to the NeXT of the test's own, that `Capabilities::Terminal()` follows the route, and that `EmulatorTerminalLink` (`terminal_link_port.hpp`) reaches the emulator's connection over the socket table.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "emulator/previous/network/terminal_link.hpp"
#include "emulator/previous/sockets/socket_calls.h"
#include "interface/admin-access/password_change.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/websocket_rig.hpp"
#include "interface/admin-http/websocket_frame.hpp"
#include "interface/admin-terminal/telnet_filter.hpp"
#include "interface/admin-terminal/terminal_channel.hpp"
#include "interface/admin-terminal/terminal_link_port.hpp"
#include "interface/admin-terminal/terminal_routes.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Capabilities;
using prvsly::admin::ClientFrame;
using prvsly::admin::CodeBytes;
using prvsly::admin::CollectedLog;
using prvsly::admin::Connection;
using prvsly::admin::CookieOf;
using prvsly::admin::EmulatorTerminalLink;
using prvsly::admin::FeedBytes;
using prvsly::admin::kPathTerminal;
using prvsly::admin::kRigFrameBinary;
using prvsly::admin::kRigFrameClose;
using prvsly::admin::kRigFrameText;
using prvsly::admin::kRigNow;
using prvsly::admin::kRigOwnPage;
using prvsly::admin::kRigWebSocketKey;
using prvsly::admin::kLoginPrompt;
using prvsly::admin::kTerminalProtocol;
using prvsly::admin::ReadReply;
using prvsly::admin::Reply;
using prvsly::admin::Rig;
using prvsly::admin::ServerClose;
using prvsly::admin::ServerFrame;
using prvsly::admin::SourceAddress;
using prvsly::admin::TakePieces;
using prvsly::admin::TelnetFilter;
using prvsly::admin::TerminalLink;
using prvsly::admin::TerminalRoutes;
using prvsly::admin::TerminalSize;
using prvsly::admin::TextOf;
using prvsly::terminal::LinkState;
using prvsly::test::Check;

constexpr const char *kName = "terminal_routes";
constexpr std::string_view kThePassword = "the right password";
constexpr SourceAddress kSource = 0x0a000007;                                // 10.0.0.7, where the tests' browser stands
constexpr std::size_t kTerminalSlot = 1;                                     // the place of the rig's route sets the Terminal's set takes: the machine's, which these tests do not use
constexpr std::size_t kRoomWithoutEnd = std::numeric_limits<std::size_t>::max();  // a ring to the NeXT that takes every byte
constexpr std::string_view kLogin = "me";                                    // the name the tests' page types
constexpr TerminalSize kStartSize{.rows = 24, .columns = 80};               // the size of the tests' terminal
constexpr std::string_view kGreeting = R"({"login":"me","size":[24,80]})";   // the tests' first frame, for kLogin and kStartSize
constexpr std::string_view kAskForSize = "\xff\xfd\x1f";                     // IAC DO NAWS: the NeXT asks for the terminal's size (RFC 1073)
constexpr std::string_view kTypedLogin{"me\r\0", 4};                         // kLogin as the channel types it, with a carriage return and its NUL
constexpr TerminalSize kNewSize{.rows = 30, .columns = 100};                 // the size the tests' terminal is resized to
constexpr std::string_view kResize = R"({"resize":[30,100]})";               // the page's resize to kNewSize
constexpr std::string_view kEcho = "me\r\n";                                 // the NeXT's echo of kTypedLogin, which ends its hidden part
constexpr std::string_view kAnotherPassword = "another right password";     // the password the tests change kThePassword to
constexpr double kADay = 86400.0;                                           // a day in seconds, longer than any limit a quiet session could meet
constexpr std::size_t kReadBytes = 64;                                      // room for one read of the emulator's link, more than its tests send at once

/** @brief A link to the NeXT's Telnet that the test drives. */
class TestLink final : public TerminalLink {
public:
  /** @brief Whether SLiRP runs. @return `available`. */
  [[nodiscard]] bool Available() const override { return available; }

  /** @brief Opens, as the emulator would. @return `false` unless `state` is closed; otherwise `state` becomes `opens_to`. */
  [[nodiscard]] bool Open() override {
    if (state != LinkState::kClosed) {
      return false;
    }
    ++opens;
    state = opens_to;
    return true;
  }

  /** @brief Ends the connection; `state` becomes `closes_to`. */
  void Close() override {
    ++closes;
    state = closes_to;
  }

  /** @brief Where the connection stands. @return `state`. */
  [[nodiscard]] LinkState State() const override { return state; }

  /** @brief Takes bytes for the NeXT as far as `room` goes. @param bytes The bytes. @return How many it took. */
  [[nodiscard]] std::size_t Send(std::span<const char> bytes) override {
    const std::size_t taken = std::min(room, bytes.size());
    to_next.append(bytes.data(), taken);
    room -= taken;
    return taken;
  }

  /** @brief Hands out what `from_next` holds. @param out Where it goes. @return Its bytes. */
  [[nodiscard]] std::size_t Receive(std::span<char> out) override {
    const std::size_t count = std::min(out.size(), from_next.size());
    std::copy_n(from_next.begin(), count, out.begin());
    from_next.erase(0, count);
    return count;
  }

  bool available = true;                  ///< Whether SLiRP runs; `true` at the start.
  LinkState state = LinkState::kClosed;   ///< Where the connection stands; closed at the start.
  LinkState opens_to = LinkState::kOpen;  ///< What `Open()` leaves; open at once by default.
  LinkState closes_to = LinkState::kClosed;  ///< What `Close()` leaves; closed at once by default.
  std::size_t room = kRoomWithoutEnd;     ///< The bytes the ring to the NeXT still takes; without end at the start.
  std::string to_next;                    ///< What reached the NeXT; nothing at the start.
  std::string from_next;                  ///< What the NeXT sent and the channel has not read; nothing at the start.
  unsigned opens = 0;                     ///< The calls to `Open()` that opened; `0` at the start.
  unsigned closes = 0;                    ///< The calls to `Close()`; `0` at the start.
};

/** @brief A frame with the Terminal's route, and connections to it. */
struct Bench {
  Rig rig;                                       ///< The frame and what is behind it.
  TestLink link;                                 ///< The link to the NeXT.
  CollectedLog log;                              ///< The log of the route and the connections.
  TerminalRoutes terminal{link, rig.sessions, log};  ///< The route under test.
  std::string session;                           ///< A session the page holds.
  std::unique_ptr<Connection> line;              ///< The first connection, last so it ends before the route.

  /** @brief A bench whose frame has the route, a password, a session and a connection. */
  Bench() {
    rig.route_sets.at(kTerminalSlot) = &terminal;
    rig.Claim(kThePassword);
    session = rig.OpenSession();
    line = Accept();
  }

  /** @brief Another connection to the frame. @return It. */
  [[nodiscard]] std::unique_ptr<Connection> Accept() { return std::make_unique<Connection>(*rig.frame, log, kSource, kRigNow); }

  /**
   * @brief Sends a handshake for the Terminal on a connection and takes its answer.
   * @param on The connection.
   * @param origin The `Origin` header; none if empty.
   * @param cookie The `Cookie` header; none if empty.
   * @return The answer.
   */
  Reply OpenOn(Connection &on, std::string_view origin, std::string_view cookie) {
    (void)FeedBytes(on, prvsly::admin::WebSocketHandshake(kPathTerminal, kTerminalProtocol, origin, kRigWebSocketKey, cookie), kRigNow);
    return ReadReply(TakePieces(on, kRigNow, 0));
  }

  /** @brief Opens the Terminal on the first connection, from the page, with the session. @return The answer. */
  Reply Open() { return OpenOn(*line, kRigOwnPage, CookieOf(session)); }

  /** @brief Opens the Terminal and greets it with `kGreeting`. */
  void OpenAndGreet() {
    (void)Open();
    Send(kRigFrameText, kGreeting);
  }

  /** @brief Opens the Terminal, greets it, and plays the NeXT's prompt and its echo of the name, so the page is shown the NeXT's text from then on; what reached the NeXT is cleared. */
  void OpenAndSignIn() {
    OpenAndGreet();
    link.from_next = kLoginPrompt;
    (void)Step();
    link.from_next = kEcho;
    (void)Step();
    link.to_next.clear();
  }

  /**
   * @brief Sends a frame of the browser on the first connection.
   * @param first The frame's first byte.
   * @param payload Its payload.
   * @param now The time in seconds; `kRigNow` by default.
   */
  void Send(unsigned first, std::string_view payload, double now = kRigNow) { (void)FeedBytes(*line, ClientFrame(first, payload), now); }

  /**
   * @brief Plays a step of the server on the first connection and takes what it sends.
   * @param now The time in seconds; `kRigNow` by default.
   * @return The bytes.
   */
  std::string Step(double now = kRigNow) {
    line->Pump(now);
    return TakePieces(*line, now, 0);
  }
};

/**
 * @brief What a filter answers to bytes of the NeXT, as the channel sends it on.
 * @param from_next The bytes.
 * @return The answers.
 */
std::string AnswersTo(std::string_view from_next) {
  TelnetFilter filter;
  filter.Reset(kStartSize);
  std::string text(from_next.size(), '\0');
  (void)filter.FromNext(from_next, text);
  return {filter.Replies().data(), filter.Replies().size()};
}

/**
 * @brief Whether any line of a log holds a text.
 * @param log The log.
 * @param text The text.
 * @return Whether one does.
 */
bool AnyLineHas(const CollectedLog &log, std::string_view text) {
  return std::ranges::any_of(log.lines, [text](const std::string &line) { return line.find(text) != std::string::npos; });
}

void TestNoRouteWithoutSlirp() {
  Bench bench;
  Check(Capabilities(bench.rig.route_sets).Terminal(), kName, "while SLiRP runs the admin says it has a terminal");
  bench.link.available = false;
  Check(!Capabilities(bench.rig.route_sets).Terminal(), kName, "while it does not the admin says it has none");
  Check(bench.Open().status == 404 && bench.link.opens == 0, kName, "and the Terminal has no route, 404");
}

void TestTheTerminalOpens() {
  Bench bench;
  const Reply reply = bench.Open();
  Check(reply.status == prvsly::http::kStatusSwitchingProtocols && reply.HeadHas("\r\nSec-WebSocket-Protocol: " + std::string(kTerminalProtocol)), kName,
        "a handshake from the page with a session opens the Terminal, speaking its protocol");
  Check(bench.link.opens == 1 && bench.log.lines.size() == 1 && bench.log.lines.at(0) == "10.0.0.7 GET /api/terminal 101", kName,
        "it opens the link to the NeXT, and the connection logs the handshake");
}

void TestAHandshakeNeedsTheSessionAndThePage() {
  Bench without_session;
  const Reply refused = without_session.OpenOn(*without_session.line, kRigOwnPage, {});
  Check(refused.status == 403 && TextOf(refused.body, "reason") == prvsly::admin::kReasonPasswordRequired && without_session.link.opens == 0, kName,
        "a handshake without a session is refused 403, and nothing opens");
  Bench without_origin;
  const Reply elsewhere = without_origin.OpenOn(*without_origin.line, {}, CookieOf(without_origin.session));
  Check(elsewhere.status == 403 && TextOf(elsewhere.body, "reason") == prvsly::admin::kReasonAnotherOrigin && without_origin.link.opens == 0, kName,
        "so is one without Origin");
}

void TestOneSessionAtATime() {
  Bench bench;
  (void)bench.Open();
  const std::unique_ptr<Connection> second = bench.Accept();
  const Reply busy = bench.OpenOn(*second, kRigOwnPage, CookieOf(bench.session));
  Check(busy.status == 503 && TextOf(busy.body, "reason") == prvsly::admin::kReasonTooManyStreams && bench.link.opens == 1, kName,
        "a second Terminal is refused 503 while one runs");
  bench.link.closes_to = LinkState::kEnded;
  bench.line.reset();
  const std::unique_ptr<Connection> third = bench.Accept();
  Check(bench.link.closes == 1 && bench.OpenOn(*third, kRigOwnPage, CookieOf(bench.session)).status == 503, kName,
        "the end of the first closes its link, and while that close is still pending a new one is refused too");
  bench.link.state = LinkState::kClosed;
  const std::unique_ptr<Connection> fourth = bench.Accept();
  Check(bench.OpenOn(*fourth, kRigOwnPage, CookieOf(bench.session)).status == prvsly::http::kStatusSwitchingProtocols, kName, "once the link is closed a new one opens");
}

void TestABrokenGreetingCloses() {
  const std::vector<std::string_view> broken{
      R"({"login":"me"})",                                     // no size
      R"({"size":[24,80]})",                                   // no name
      R"({"login":"","size":[24,80]})",                        // an empty name
      R"({"login":"me you","size":[24,80]})",                  // a name with a space
      R"({"login":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","size":[24,80]})",  // a name of 33 characters
      R"({"login":"me","size":[0,80]})",                       // no rows
      R"({"login":"me","size":[24,256]})",                     // too many columns
      R"({"login":"me","size":[24]})",                         // one number
      R"({"login":"me","size":[24,80],"shell":"sh"})",         // a member more
      "login me",                                              // no JSON
  };
  for (const std::string_view greeting : broken) {
    Bench bench;
    (void)bench.Open();
    bench.Send(kRigFrameText, greeting);
    Check(bench.Step() == ServerClose(prvsly::http::kCloseProtocolError), kName, "a first frame that is not a greeting closes the Terminal with 1002");
  }
  Bench keys_first;
  (void)keys_first.Open();
  keys_first.Send(kRigFrameBinary, "ls");
  Check(keys_first.Step() == ServerClose(prvsly::http::kCloseProtocolError) && keys_first.link.to_next.empty(), kName, "so do keystrokes before the greeting, which reach nothing");
  Bench longest;
  (void)longest.Open();
  longest.Send(kRigFrameText, R"({"login":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","size":[255,1]})");
  Check(longest.Step().empty(), kName, "a name of 32 characters and the largest and smallest sizes are a greeting");
}

void TestTheLoginIsTyped() {
  Bench bench;
  bench.OpenAndGreet();
  const std::string from_next = std::string(kAskForSize) + "\r\nNeXT\r\n\r\nlog";
  bench.link.from_next = from_next;
  (void)bench.Step();
  Check(bench.link.to_next == AnswersTo(kAskForSize), kName, "the NeXT's commands are answered, the size the greeting gave included");
  bench.link.from_next = "in: ";
  (void)bench.Step();
  Check(bench.link.to_next == AnswersTo(kAskForSize) + std::string(kTypedLogin), kName, "at the prompt, which may come in two reads, the name is typed with a carriage return");
  bench.link.from_next = std::string(kEcho) + "Password:\r\nlogin: ";
  (void)bench.Step();
  Check(bench.link.to_next == AnswersTo(kAskForSize) + std::string(kTypedLogin), kName, "and only once");
  Check(!AnyLineHas(bench.log, kLogin), kName, "the name never reaches the log");
}

void TestTheGreetingAndTheEchoAreHidden() {
  Bench bench;
  bench.OpenAndGreet();
  bench.link.from_next = std::string(kAskForSize) + "\r\n\r\nNeXT Mach (next) (ttyp0)\r\n\r\nlogin: ";
  Check(bench.Step().empty(), kName, "the NeXT's greeting and its prompt are not shown, because the page asked for the name itself");
  bench.link.from_next = "m";
  Check(bench.Step().empty(), kName, "nor is the echoed name");
  bench.link.from_next = "e\r";
  Check(bench.Step().empty(), kName, "until its line has ended");
  bench.link.from_next = "\nPass";
  Check(bench.Step() == ServerFrame(kRigFrameBinary, "Pass"), kName, "what follows the line goes to the page");
  bench.link.from_next = "word:";
  Check(bench.Step() == ServerFrame(kRigFrameBinary, "word:"), kName, "and so does everything after it");
}

void TestAPromptInTheTextIsNoPrompt() {
  Bench bench;
  bench.OpenAndGreet();
  bench.link.from_next = "Last login: Mon\r\n";
  (void)bench.Step();
  Check(bench.link.to_next.empty(), kName, "a line that holds the prompt's words without ending in them types nothing");
}

void TestKeystrokesReachTheNext() {
  Bench bench;
  bench.OpenAndGreet();
  bench.Send(kRigFrameBinary, "ls\r\xff");
  Check(bench.link.to_next == std::string("ls\r\0\xff\xff", 6), kName, "keystrokes reach the NeXT, a carriage return with its NUL and 0xFF doubled");
}

void TestKeystrokesWaitForRoom() {
  Bench bench;
  bench.OpenAndGreet();
  bench.link.room = 0;
  bench.Send(kRigFrameBinary, "abc");
  bench.Send(kRigFrameBinary, "def");
  (void)bench.Step();
  Check(bench.link.to_next.empty(), kName, "while the ring to the NeXT is full nothing is lost and nothing reaches it");
  bench.link.room = kRoomWithoutEnd;
  (void)bench.Step();
  (void)bench.Step();
  Check(bench.link.to_next == "abcdef", kName, "once there is room both messages reach it, in order");
}

void TestAResizeTellsTheNext() {
  Bench bench;
  bench.OpenAndGreet();
  bench.link.from_next = std::string(kAskForSize);
  (void)bench.Step();
  bench.link.to_next.clear();
  bench.Send(kRigFrameText, kResize);
  TelnetFilter filter;
  filter.Reset(kStartSize);
  std::string text(kAskForSize.size(), '\0');
  (void)filter.FromNext(kAskForSize, text);
  filter.ClearReplies();
  filter.Resize(kNewSize);
  Check(bench.link.to_next == std::string(filter.Replies().data(), filter.Replies().size()) && !bench.link.to_next.empty(), kName, "a resize sends the new size to the NeXT");
  bench.Send(kRigFrameText, R"({"resize":[0,100]})");
  Check(bench.Step() == ServerClose(prvsly::http::kCloseProtocolError), kName, "a resize out of range closes the Terminal with 1002");
}

void TestTheEndOfTheNextCloses() {
  Bench bench;
  bench.OpenAndSignIn();
  bench.link.state = LinkState::kEnded;
  bench.link.from_next = "logout\r\n";
  Check(bench.Step() == ServerFrame(kRigFrameBinary, "logout\r\n"), kName, "what the NeXT sent before its end still reaches the page");
  Check(bench.Step() == ServerClose(prvsly::http::kCloseGoingAway) && bench.line->Done(), kName, "then the Terminal closes with 1001");
  bench.line.reset();
  Check(bench.log.lines.back() == "10.0.0.7 terminal ended 1001" && bench.link.closes == 1, kName, "and its end is logged with the code, the link closed");
}

void TestTheNextIsWaitedFor() {
  Bench bench;
  bench.link.opens_to = LinkState::kOpening;
  bench.OpenAndGreet();
  bench.link.from_next = kLoginPrompt;
  (void)bench.Step();
  Check(bench.link.to_next.empty() && bench.link.from_next == kLoginPrompt, kName, "while the link is opening the Terminal waits and reads nothing");
  bench.link.state = LinkState::kOpen;
  (void)bench.Step();
  Check(bench.link.to_next == kTypedLogin, kName, "and reads once it is open");
}

void TestAQuietTerminalStaysOpen() {
  Bench bench;
  bench.OpenAndSignIn();
  Check(bench.Step(kRigNow + kADay).empty() && !bench.line->Done(), kName, "a Terminal with no frame and no text for a day stays open");
  bench.link.from_next = "x";
  Check(bench.Step(kRigNow + kADay) == ServerFrame(kRigFrameBinary, "x"), kName, "and still shows what the NeXT sends");
}

void TestSigningOutEnds() {
  Bench bench;
  bench.OpenAndGreet();
  bench.rig.frame->Tick(kRigNow);
  Check(bench.Step().empty(), kName, "a step of the server while the session holds ends nothing");
  bench.rig.sessions.Forget(bench.session);
  bench.rig.frame->Tick(kRigNow);
  Check(bench.Step() == ServerClose(prvsly::http::kClosePolicy), kName, "once the session is gone the next step closes the Terminal with 1008");
}

void TestANewPasswordEnds() {
  Bench bench;
  bench.OpenAndSignIn();
  Check(prvsly::admin::ChangePassword(bench.rig.password, bench.rig.sessions, bench.rig.platform, kAnotherPassword), kName, "the password changes");
  bench.rig.frame->Tick(kRigNow);
  Check(bench.Step() == ServerClose(prvsly::http::kClosePolicy), kName, "and the next step closes the Terminal with 1008, as a sign-out does");
}

void TestTheBrowserCloses() {
  Bench bench;
  bench.OpenAndGreet();
  bench.Send(kRigFrameClose, CodeBytes(prvsly::http::kCloseNormal));
  (void)TakePieces(*bench.line, kRigNow, 0);
  bench.line.reset();
  Check(bench.log.lines.back() == "10.0.0.7 terminal ended by the browser" && bench.link.closes == 1, kName, "a close of the browser is logged as such, and closes the link");
}

/**
 * @brief Opens the stand-in for SLiRP's forward to the NeXT's Telnet: a socket of the socket table listening on `prvsly::terminal::kTelnetForwardPort`.
 * @return Its descriptor.
 */
int ListenAsTheNext() {
  const int listener = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<std::uint16_t>(prvsly::terminal::kTelnetForwardPort));
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  prvsly_socket_bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof address);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): BSD's calls take it so
  prvsly_socket_listen(listener, 1);
  return listener;
}

void TestTheEmulatorsLinkIsTheEmulators() {
  const int listener = ListenAsTheNext();
  EmulatorTerminalLink link;
  Check(!link.Available(), kName, "before the network's first poll the emulator's link says no connection could be had");
  prvsly::terminal::PollTerminalLink(true);
  Check(link.Available() && link.State() == LinkState::kClosed, kName, "once SLiRP runs it says one could, and stands closed");
  Check(link.Open() && link.State() == LinkState::kOpening && !link.Open(), kName, "it asks for a connection, opening until the poll answers, and refuses a second");
  prvsly::terminal::PollTerminalLink(true);
  const int next = prvsly_socket_accept(listener, nullptr, nullptr);
  Check(link.State() == LinkState::kOpen && next >= 0, kName, "the poll connects it to the forward's port");
  static_cast<void>(prvsly_socket_send(next, kLoginPrompt.data(), kLoginPrompt.size(), 0));
  prvsly::terminal::PollTerminalLink(true);
  std::array<char, kReadBytes> received{};
  const std::size_t count = link.Receive(received);
  Check(std::string_view(received.data(), count) == kLoginPrompt, kName, "what the NeXT sends reaches the admin through it");
  Check(link.Send(kTypedLogin) == kTypedLogin.size(), kName, "it takes the admin's bytes");
  prvsly::terminal::PollTerminalLink(true);
  std::array<char, kReadBytes> sent{};
  const ssize_t arrived = prvsly_socket_recv(next, sent.data(), sent.size(), 0);
  Check(arrived >= 0 && std::string_view(sent.data(), static_cast<std::size_t>(arrived)) == kTypedLogin, kName, "and they reach the NeXT");
  link.Close();
  prvsly::terminal::PollTerminalLink(true);
  Check(link.State() == LinkState::kClosed, kName, "its close is answered at the next poll");
  prvsly_socket_close(next);
  prvsly_socket_close(listener);
}

}  // namespace

int main() {
  TestNoRouteWithoutSlirp();
  TestTheTerminalOpens();
  TestAHandshakeNeedsTheSessionAndThePage();
  TestOneSessionAtATime();
  TestABrokenGreetingCloses();
  TestTheLoginIsTyped();
  TestTheGreetingAndTheEchoAreHidden();
  TestAPromptInTheTextIsNoPrompt();
  TestKeystrokesReachTheNext();
  TestKeystrokesWaitForRoom();
  TestAResizeTellsTheNext();
  TestTheEndOfTheNextCloses();
  TestTheNextIsWaitedFor();
  TestAQuietTerminalStaysOpen();
  TestSigningOutEnds();
  TestANewPasswordEnds();
  TestTheBrowserCloses();
  TestTheEmulatorsLinkIsTheEmulators();
  return prvsly::test::Finish();
}
