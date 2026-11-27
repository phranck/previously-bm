/**
 * @file server_test.cpp
 * @brief Tests the admin's server (`server.hpp`) over peers that play the sockets: what it reads, what it sends, the events of a stream, the time it tells the routes, and when it closes a client.
 *
 * Each test scripts what a client sends and how much of the answer its socket
 * takes, steps the server with a time of its own, and reads from the script
 * what reached the client and whether the socket was finished and closed.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/peer.hpp"
#include "interface/admin-frame/server.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::Arrival;
using prvsly::admin::EventText;
using prvsly::admin::IsTheBigBody;
using prvsly::admin::kConnectionSlots;
using prvsly::admin::kConnectionsPerSource;
using prvsly::admin::kCutByDeadline;
using prvsly::admin::kCutBySend;
using prvsly::admin::kCutBySource;
using prvsly::admin::kIdleSeconds;
using prvsly::admin::kNoHandle;
using prvsly::admin::kPowerPeerSeconds;
using prvsly::admin::kReceiveBytesMax;
using prvsly::admin::kWriteSeconds;
using prvsly::admin::Listener;
using prvsly::admin::LogSink;
using prvsly::admin::Peer;
using prvsly::admin::PowerAction;
using prvsly::admin::ReadReply;
using prvsly::admin::Rig;
using prvsly::admin::ScriptedEvent;
using prvsly::admin::Server;
using prvsly::admin::SourceAddress;
using prvsly::admin::Transfer;
using prvsly::admin::Waiting;
using prvsly::http::kStatusOk;
using prvsly::test::Check;

constexpr const char *kName = "server";
constexpr SourceAddress kSource = 0x0a000007;
constexpr SourceAddress kOtherSource = 0x0a000008;
constexpr double kStart = 100.0;
constexpr double kStep = 1.0;
constexpr double kSignedIn = prvsly::admin::kRigNow;  // the time the rig's sessions are opened at
constexpr int kFirstHandle = 40;
constexpr std::size_t kSendAtATime = 10;
constexpr std::size_t kReadAtATime = 100;
constexpr std::size_t kFewBytes = 20;
constexpr char kFiller = 'x';  // a byte a client sends that no request needs
constexpr std::size_t kNoLimit = std::numeric_limits<std::size_t>::max();
constexpr std::string_view kGet = "GET /api/health HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
constexpr std::string_view kGetThenClose = "GET /api/health HTTP/1.1\r\nHost: localhost:8810\r\nConnection: close\r\n\r\n";
constexpr std::string_view kGetStream = "GET /api/test/stream HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
constexpr std::string_view kRetryLine = "retry: 2000\n\n";  // the first bytes of every stream's body
constexpr double kLongAfter = 3600.0;                       // far past every deadline that has an end
constexpr std::size_t kBrowserConnectionsPerHost = 6;       // what Chromium and Firefox open to one host for a page load, all at once
/// The bytes a slow client acknowledges a step (`kStep`, a second): `3276`, so a whole wire takes twice the write deadline. A Pi on Wi-Fi carried 5 KB to 13 KB a second to the wifi check.
constexpr std::size_t kSlowClientBytesPerStep = prvsly::admin::kWireBytesMax / static_cast<std::size_t>(2 * kWriteSeconds);
/// The seconds between two steps of a Pi's admin while it sends: `0.01`, the turn of the other tasks that one yield costs there.
constexpr double kSendingStep = 0.01;
/// The calls the rig's big body may take beyond one a wire, before the pace knows how fast the client takes: `4`.
constexpr std::size_t kRampCallsMax = 4;

/** @brief A line of the log, and how many times the machine had acted on a power request when it was written. */
struct LoggedLine {
  std::string text;          ///< The line.
  std::size_t powered = 0;   ///< The power actions before it; `0` by default.
};

/** @brief The log, which keeps its lines with what the machine had done before each. */
class RecordingLog final : public LogSink {
public:
  /** @brief A log beside a rig. @param rig The rig, whose platform's power actions each line notes; it outlives the log. */
  explicit RecordingLog(const Rig &rig) : m_pRig(&rig) {}

  /** @brief Keeps a line. @param line The line. */
  void Write(std::string_view line) override { m_Lines.push_back({.text = std::string(line), .powered = m_pRig->platform.Powered().size()}); }

  /**
   * @brief The first line that is TEXT.
   * @param text The line looked for.
   * @return It, with the power actions before it; none if no line is.
   */
  [[nodiscard]] std::optional<LoggedLine> Find(std::string_view text) const {
    const auto found = std::find_if(m_Lines.begin(), m_Lines.end(), [text](const LoggedLine &line) { return line.text == text; });
    return found == m_Lines.end() ? std::nullopt : std::optional<LoggedLine>(*found);
  }

  /**
   * @brief How many lines hold TEXT.
   * @param text What is looked for in each line.
   * @return The lines that hold it; `0` if none does.
   */
  [[nodiscard]] std::size_t Holding(std::string_view text) const {
    return static_cast<std::size_t>(std::count_if(m_Lines.begin(), m_Lines.end(), [text](const LoggedLine &line) { return line.text.find(text) != std::string::npos; }));
  }

private:
  const Rig *m_pRig;                ///< The rig; never null.
  std::vector<LoggedLine> m_Lines;  ///< The lines in their order; none at the start.
};

/** @brief What a scripted client does, and what became of its socket. */
struct Script {
  std::string incoming;                 ///< The bytes the client sends; none by default.
  std::size_t read = 0;                 ///< How many of them the server has read; `0` by default.
  std::string outgoing;                 ///< The bytes the server sent.
  std::size_t send_limit = kNoLimit;    ///< The most bytes the socket takes in all, then it takes none; no limit by default.
  bool hangs_up = false;                ///< Whether the client closes its end once everything it sent is read; `false` by default.
  std::size_t queue_limit = kNoLimit;   ///< Whether the socket queues as Circle's does on a Pi: while fewer than this many bytes wait for the client's acknowledgement (`unacknowledged`), it takes a call's bytes whole, and otherwise none. No limit by default, and then the socket takes what `send_limit` and `kSendAtATime` allow.
  std::size_t unacknowledged = 0;       ///< The bytes the socket took that the client has not acknowledged, for a socket with a `queue_limit`; the test lowers it as the client acknowledges. `0` by default.
  std::size_t sends = 0;                ///< The calls the server made to send, each of which costs a Pi's admin a turn of the other tasks; `0` by default.
  bool send_fails = false;              ///< Whether sending fails; `false` by default.
  bool finished = false;                ///< Whether the server ended the connection politely.
  bool destroyed = false;               ///< Whether the socket was closed.
  int handle = kNoHandle;               ///< What the socket offers a poll loop to wait on; none by default.
};

/** @brief A socket that plays a script. */
class ScriptedPeer final : public Peer {
public:
  /** @brief A socket. @param script What it plays; it outlives the socket. */
  explicit ScriptedPeer(Script &script) : m_pScript(&script) {}

  /** @brief Marks the socket closed. */
  ~ScriptedPeer() override { m_pScript->destroyed = true; }

  /** @brief Hands out what the client sent. @param room Where it goes. @return What went, or broken after the last byte if the client hangs up. */
  [[nodiscard]] Transfer Receive(std::span<char> room) override {
    const std::size_t left = m_pScript->incoming.size() - m_pScript->read;
    if (left == 0) {
      return {.bytes = 0, .broken = m_pScript->hangs_up};
    }
    const std::size_t count = std::min({left, room.size(), kReadAtATime});
    std::copy_n(m_pScript->incoming.begin() + static_cast<std::ptrdiff_t>(m_pScript->read), count, room.begin());
    m_pScript->read += count;
    return {.bytes = count, .broken = false};
  }

  /** @brief Takes what the script allows: with a `queue_limit`, the whole call while the client has acknowledged enough, as Circle's socket does. @param data What the server sends. @return What was taken, or broken. */
  [[nodiscard]] Transfer Send(std::span<const char> data) override {
    ++m_pScript->sends;
    if (m_pScript->send_fails) {
      return {.bytes = 0, .broken = true};
    }
    if (m_pScript->queue_limit != kNoLimit) {
      if (m_pScript->unacknowledged >= m_pScript->queue_limit) {
        return {};
      }
      m_pScript->outgoing.append(data.data(), data.size());
      m_pScript->unacknowledged += data.size();
      return {.bytes = data.size(), .broken = false};
    }
    const std::size_t room = m_pScript->send_limit - std::min(m_pScript->send_limit, m_pScript->outgoing.size());
    const std::size_t count = std::min({data.size(), room, kSendAtATime});
    m_pScript->outgoing.append(data.data(), count);
    return {.bytes = count, .broken = false};
  }

  /** @brief Notes the polite end. */
  void Finish() override { m_pScript->finished = true; }

  /** @brief The script's handle. @return It. */
  [[nodiscard]] int Handle() const override { return m_pScript->handle; }

private:
  Script *m_pScript;  ///< What it plays; never null.
};

/** @brief A listener with the clients it was given, one after another. */
class ScriptedListener final : public Listener {
public:
  /** @brief Adds a client that connects. @param script What it plays. @param source Where it connects from. */
  void Connect(Script &script, SourceAddress source = kSource) { m_Waiting.push_back({.peer = std::make_unique<ScriptedPeer>(script), .source = source}); }

  /** @brief Adds a client the stack could not keep. */
  void ConnectUnkept() { m_Waiting.push_back({.peer = nullptr, .source = kSource}); }

  /** @brief Hands out the next client. @return It; none if no one is waiting. */
  [[nodiscard]] std::optional<Arrival> Accept() override {
    if (m_Waiting.empty()) {
      return std::nullopt;
    }
    Arrival arrival = std::move(m_Waiting.front());
    m_Waiting.pop_front();
    return arrival;
  }

private:
  std::deque<Arrival> m_Waiting;  ///< The clients that have not been taken.
};

/** @brief A server with everything behind it. */
struct Bench {
  Rig rig;                 ///< The frame and what is behind it.
  RecordingLog log;        ///< The log.
  ScriptedListener stack;  ///< The clients.
  Server server;           ///< The server under test.

  /** @brief A bench with no client. */
  Bench() : log(rig), server(*rig.frame, log, stack) {}

  /** @brief Serves until nothing moves any more. @param now The time in seconds. */
  void Settle(double now) {
    for (std::size_t round = 0; round < kConnectionSlots; ++round) {
      server.Serve(now);
    }
  }
};

void TestAClientIsAnswered() {
  Script client{.incoming = std::string(kGet)};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  bench.Settle(kStart);
  Check(ReadReply(client.outgoing).status == 200, kName, "a request that arrived is answered over the socket");
  Check(!client.destroyed && !client.finished, kName, "and the connection stays open for the next");
  Check(bench.rig.frame->Handled() == 1, kName, "the frame counted the request");
}

void TestAnAnswerGoesOutInPieces() {
  Script client{.incoming = std::string(kGet), .send_limit = kFewBytes};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  Check(client.outgoing.size() == kFewBytes, kName, "the server sends as long as the socket takes, in as many calls as it needs");
  client.send_limit = kNoLimit;
  bench.Settle(kStart);
  Check(ReadReply(client.outgoing).status == 200, kName, "the rest follows once the socket takes it, and the pieces make up the answer");
}

/** @brief The request for the rig's body of several pieces of the wire. @return Its bytes. */
std::string GetBig() { return "GET " + std::string(prvsly::admin::kRigPathBig) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n"; }

void TestAStepReadsEverythingThatArrived() {
  Script client{.incoming = std::string(kGet) + std::string(kGet) + std::string(kGet)};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  Check(client.incoming.size() > kReadAtATime && client.read == client.incoming.size(), kName, "a step reads everything the socket holds, though the socket hands it over in several calls");
  Check(bench.server.Receiving(), kName, "and says that bytes arrived, so the caller steps again at once");
  bench.Settle(kStart);
  bench.server.Serve(kStart);
  Check(!bench.server.Receiving(), kName, "a step at which nothing arrives says so");
}

void TestAStepReadsAtMostOneBufferFromAClient() {
  Script client{.incoming = std::string(kGetStream) + std::string(2 * kReceiveBytesMax, kFiller)};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  Check(client.read == kReceiveBytesMax, kName, "a step reads at most one buffer's worth from a client, though a stream drops what arrives and so always has room");
}

void TestALargeBodyLeavesTheOtherClientsTheirTurn() {
  Script big{.incoming = GetBig()};
  Script other{.incoming = std::string(kGet)};
  Bench bench;
  bench.stack.Connect(big);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  Check(ReadReply(big.outgoing).status == kStatusOk && !IsTheBigBody(ReadReply(big.outgoing).body), kName, "a step sends one piece of a large body, not the whole of it");
  Check(bench.server.Sending(), kName, "and says that the next piece waits, so the caller steps again at once");
  bench.stack.Connect(other, kOtherSource);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  Check(ReadReply(other.outgoing).status == kStatusOk && !IsTheBigBody(ReadReply(big.outgoing).body), kName, "so a client that comes while the body goes out is answered before the body is through");
  bench.Settle(kStart);
  Check(IsTheBigBody(ReadReply(big.outgoing).body) && !big.destroyed, kName, "and the body follows whole over the next steps");
  Check(!bench.server.Sending(), kName, "once it is out, nothing waits to be sent");
}

void TestASocketThatTakesNothingEndsAtTheWriteDeadline() {
  Script client{.incoming = std::string(kGet), .send_limit = 0};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart);
  bench.server.Serve(kStart + kWriteSeconds - kStep);
  Check(!client.destroyed && client.outgoing.empty(), kName, "an answer that waits is let wait for the socket");
  bench.server.Serve(kStart + kWriteSeconds + kStep);
  Check(client.destroyed && !client.finished, kName, "and the connection is closed at its write deadline, without a polite end");
}

/**
 * @brief The log's line for the rig's big body cut short, up to its count of bytes sent.
 * @return `10.0.0.7 GET /files/big 200 cut short after `.
 */
std::string BigCutStart() { return "10.0.0.7 GET " + std::string(prvsly::admin::kRigPathBig) + " 200 cut short after "; }

void TestAnAnswerCutAtTheWriteDeadlineIsLogged() {
  Script client{.incoming = GetBig(), .send_limit = kFewBytes};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(bench.log.Holding("cut short") == 0, kName, "an answer that waits for its socket is not logged as cut");
  bench.server.Serve(kStart + kWriteSeconds + kStep);
  Check(client.destroyed, kName, "a body the socket stops taking ends at the write deadline");
  Check(bench.log.Holding(BigCutStart() + std::to_string(kFewBytes) + " of ") == 1 && bench.log.Holding(std::string(" bytes: ") + std::string(kCutByDeadline)) == 1, kName,
        "and the log says once how many of its bytes went, and that the client took nothing within the deadline");
}

void TestASlowClientThatKeepsTakingIsNotCut() {
  Script client{.incoming = GetBig(), .queue_limit = prvsly::admin::kWireBytesMax};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  double now = kStart;
  while (!client.destroyed && !IsTheBigBody(ReadReply(client.outgoing).body) && now < kStart + kLongAfter) {
    bench.server.Serve(now);
    client.unacknowledged -= std::min(client.unacknowledged, kSlowClientBytesPerStep);
    now += kStep;
  }
  Check(IsTheBigBody(ReadReply(client.outgoing).body) && !client.destroyed, kName,
        "a client that acknowledges the body more slowly than a wire in the write deadline, but some of it every second, gets it whole from a socket that queues as Circle's does");
  Check(bench.log.Holding("cut short") == 0, kName, "and the answer is not logged as cut");
}

void TestAFastClientGetsABodyInAboutACallAWire() {
  Script client{.incoming = GetBig(), .queue_limit = prvsly::admin::kWireBytesMax};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  double now = kStart;
  while (!client.destroyed && !IsTheBigBody(ReadReply(client.outgoing).body) && now < kStart + kLongAfter) {
    bench.server.Serve(now);
    client.unacknowledged = 0;
    now += kSendingStep;
  }
  const std::size_t wires = (client.outgoing.size() + prvsly::admin::kWireBytesMax - 1) / prvsly::admin::kWireBytesMax;
  Check(IsTheBigBody(ReadReply(client.outgoing).body) && client.sends <= wires + kRampCallsMax, kName,
        "a client that takes everything at once gets the body in about one call a wire, since every call costs a Pi's admin a turn of the other tasks");
}

void TestAnAnswerCutByABrokenSendIsLogged() {
  Script client{.incoming = GetBig(), .send_limit = kFewBytes};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  client.send_fails = true;
  bench.server.Serve(kStart + kStep);
  Check(client.destroyed && bench.log.Holding(BigCutStart() + std::to_string(kFewBytes) + " of ") == 1 && bench.log.Holding(kCutBySend) == 1, kName,
        "a body whose send breaks is logged with how many of its bytes went, and that the send broke");
  Check(bench.log.Holding(kCutByDeadline) == 0, kName, "and not as cut by the deadline");
}

void TestAnAnswerWhoseSourceGivesOutIsLogged() {
  Script client{.incoming = "GET " + std::string(prvsly::admin::kRigPathBroken) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n"};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(client.destroyed && bench.log.Holding(" 200 cut short after ") == 1 && bench.log.Holding(kCutBySource) == 1, kName,
        "a body whose source gives out before its size is logged as cut, with the cause");
}

void TestAWholeAnswerIsNotLoggedAsCut() {
  Script client{.incoming = GetBig()};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(IsTheBigBody(ReadReply(client.outgoing).body), kName, "a body the socket takes goes out whole");
  bench.server.Serve(kStart + kLongAfter);
  Check(client.destroyed && bench.log.Holding("cut short") == 0, kName, "and is not logged as cut, nor when its connection ends at the idle deadline after it");
}

void TestAClosingAnswerFinishesTheClient() {
  Script client{.incoming = std::string(kGetThenClose)};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  const prvsly::admin::Reply reply = ReadReply(client.outgoing);
  Check(reply.status == 200 && reply.closing, kName, "an answer that ends the connection is sent whole");
  Check(client.finished && client.destroyed, kName, "and the socket is finished and then closed");
}

void TestAClientThatHangsUpStillGetsTheAnswer() {
  Script client{.incoming = std::string(kGet), .hangs_up = true};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(ReadReply(client.outgoing).status == 200, kName, "the answer of a request that arrived before the client hung up is sent");
  Check(client.destroyed && !client.finished, kName, "and the socket is closed, with no polite end for a client that is gone");
}

void TestASocketThatFailsIsClosed() {
  Script client{.incoming = std::string(kGet), .send_fails = true};
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(client.destroyed && !client.finished, kName, "a socket whose send fails is closed");
}

void TestASilentClientIsClosedWhenItsTimeIsUp() {
  Script client;
  Bench bench;
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart + kIdleSeconds - kStep);
  Check(!client.destroyed, kName, "a client that stays silent is let be for the idle time");
  bench.server.Serve(kStart + kIdleSeconds + kStep);
  Check(client.destroyed, kName, "and is closed after it");
}

void TestAClientThatCannotBeKeptIsSkipped() {
  Script client{.incoming = std::string(kGet)};
  Bench bench;
  bench.stack.ConnectUnkept();
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(ReadReply(client.outgoing).status == 200, kName, "a client the stack could not keep does not hold back the ones behind it");
}

void TestASourceThatHoldsItsShareLosesItsIdlestClient() {
  std::array<Script, kConnectionsPerSource + 1> clients;
  Script other;
  Bench bench;
  for (std::size_t index = 0; index < kConnectionsPerSource; ++index) {
    bench.stack.Connect(clients.at(index));
    bench.server.Accept(kStart + static_cast<double>(index));
    bench.server.Serve(kStart + static_cast<double>(index));
  }
  bench.stack.Connect(other, kOtherSource);
  bench.server.Accept(kStart + kStep);
  Check(!other.destroyed, kName, "another source gets a slot beside them");
  const double later = kStart + static_cast<double>(kConnectionsPerSource);
  bench.stack.Connect(clients.at(kConnectionsPerSource));
  bench.server.Accept(later);
  Check(clients.at(0).destroyed, kName, "the connection of a source over its share that was idle the longest gives way");
  Check(std::none_of(clients.begin() + 1, clients.end() - 1, [](const Script &script) { return script.destroyed; }), kName, "and no other of its connections does");
  Check(!clients.at(kConnectionsPerSource).destroyed, kName, "the new one is served");
}

void TestEveryConnectionOfAPageLoadIsAnswered() {
  std::array<Script, kBrowserConnectionsPerHost> clients;
  Bench bench;
  for (Script &client : clients) {
    client.incoming = std::string(kGet);
    bench.stack.Connect(client);
  }
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(std::all_of(clients.begin(), clients.end(), [](const Script &script) { return ReadReply(script.outgoing).status == kStatusOk && !script.destroyed; }), kName,
        "every connection a browser opens at once is answered, though they all arrived before the server read any");
}

void TestWhatASlotWaitsFor() {
  Script client{.send_limit = 0, .handle = kFirstHandle};
  client.incoming = std::string(kGet);
  Bench bench;
  bench.stack.Connect(client);
  Check(bench.server.WaitingFor(0).handle == kNoHandle && !bench.server.WaitingFor(0).for_receive, kName, "a free slot waits for nothing");
  bench.server.Accept(kStart);
  const Waiting before = bench.server.WaitingFor(0);
  Check(before.handle == kFirstHandle && before.for_receive && !before.for_send, kName, "a new connection waits to receive on the socket's handle");
  bench.server.Serve(kStart);
  const Waiting after = bench.server.WaitingFor(0);
  Check(after.for_send, kName, "an answer that waits makes it wait to send");
}

/** @brief The request of a signed-in browser to restart the machine. @param rig The rig whose session it uses. @return The request's bytes. */
std::string RebootRequest(Rig &rig) {
  return "POST /api/reboot HTTP/1.1\r\nHost: localhost:8810\r\nOrigin: http://localhost:8810\r\nContent-Length: 0\r\nCookie: " + prvsly::admin::CookieOf(rig.OpenSession()) + "\r\n\r\n";
}

/** @brief Whether the machine was asked to restart once, after the NeXT, and nothing else. @param rig The rig. @return `true` if so. */
bool RestartedOnce(const Rig &rig) { return rig.platform.Powered() == std::vector<PowerAction>{PowerAction::kRestart}; }

void TestARestartWaitsForTheClientToClose() {
  Bench bench;
  Script client{.incoming = RebootRequest(bench.rig)};
  bench.stack.Connect(client);
  bench.server.Accept(kSignedIn);
  bench.Settle(kSignedIn);
  const prvsly::admin::Reply reply = ReadReply(client.outgoing);
  Check(reply.status == 200 && reply.closing, kName, "the answer to a reboot is sent whole and ends the connection");
  Check(client.finished && !client.destroyed && bench.rig.platform.Powered().empty(), kName, "the socket is finished, but the machine does not restart while the client may still be reading");
  Check(!bench.log.Find(prvsly::admin::kPowerAfterCloseLine), kName, "nothing says the client took the answer before it closed its end");
  client.hangs_up = true;
  bench.server.Serve(kSignedIn + kStep);
  Check(client.destroyed && RestartedOnce(bench.rig), kName, "the machine restarts once the client has closed its end");
  const std::optional<LoggedLine> cause = bench.log.Find(prvsly::admin::kPowerAfterCloseLine);
  Check(cause && cause->powered == 0, kName, "and the log says, before the machine acts, that the client took the answer and closed its end");
  bench.Settle(kSignedIn + kStep);
  Check(RestartedOnce(bench.rig), kName, "and only once");
}

void TestARestartDoesNotWaitLongerThanItsLimit() {
  Bench bench;
  Script client{.incoming = RebootRequest(bench.rig)};
  bench.stack.Connect(client);
  bench.server.Accept(kSignedIn);
  bench.Settle(kSignedIn);
  bench.server.Serve(kSignedIn + kPowerPeerSeconds - kStep);
  Check(!client.destroyed && bench.rig.platform.Powered().empty(), kName, "a client that keeps its end open is waited for");
  bench.server.Serve(kSignedIn + kPowerPeerSeconds + kStep);
  Check(client.destroyed && RestartedOnce(bench.rig), kName, "but not longer than the limit, and then the machine restarts");
  const std::optional<LoggedLine> cause = bench.log.Find(prvsly::admin::kPowerAfterWaitLine);
  Check(cause && cause->powered == 0 && !bench.log.Find(prvsly::admin::kPowerAfterCloseLine), kName,
        "the log says the client kept its end open, and never that it closed it");
}

void TestARestartHappensWhenTheClientFailsFirst() {
  Bench bench;
  Script client{.incoming = RebootRequest(bench.rig), .send_fails = true};
  bench.stack.Connect(client);
  bench.server.Accept(kSignedIn);
  bench.Settle(kSignedIn);
  Check(client.destroyed && RestartedOnce(bench.rig), kName, "a request that was allowed restarts the machine though its client never read the answer");
  const std::optional<LoggedLine> cause = bench.log.Find(prvsly::admin::kPowerWithoutAnswerLine);
  Check(cause && cause->powered == 0 && !bench.log.Find(prvsly::admin::kPowerAfterCloseLine), kName,
        "the log says the client failed before it took the answer, and never that it took it");
}

void TestCloseAllClosesEveryClient() {
  std::array<Script, 3> clients;
  Bench bench;
  for (std::size_t index = 0; index < clients.size(); ++index) {
    bench.stack.Connect(clients.at(index), kSource + static_cast<SourceAddress>(index));
  }
  bench.server.Accept(kStart);
  bench.server.CloseAll();
  Check(std::all_of(clients.begin(), clients.end(), [](const Script &script) { return script.destroyed; }), kName, "every socket is closed");
  Check(bench.server.WaitingFor(0).handle == kNoHandle, kName, "and the slots are free");
}

void TestTheServerSaysWhileAClientIsConnected() {
  Script client{.incoming = std::string(kGet)};
  Bench bench;
  Check(!bench.server.HasClients(), kName, "a server with no client says so");
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  Check(bench.server.HasClients(), kName, "a client that was accepted counts from its accept");
  bench.Settle(kStart);
  Check(bench.server.HasClients(), kName, "and after its answer, while the connection waits for the next request");
  bench.server.CloseAll();
  Check(!bench.server.HasClients(), kName, "and no longer once every client is closed");
}

void TestAStreamSendsItsEvents() {
  Script client{.incoming = std::string(kGetStream)};
  Bench bench;
  const ScriptedEvent event{.due = kStart + kStep, .kind = "load", .data = "{}"};
  bench.rig.streams.Stream().Add(event);
  bench.stack.Connect(client);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  const prvsly::admin::Reply reply = ReadReply(client.outgoing);
  Check(reply.status == kStatusOk && reply.body == kRetryLine && !client.destroyed && !client.finished, kName, "a stream's head is sent and its client stays connected");
  bench.server.Serve(kStart + kStep);
  Check(ReadReply(client.outgoing).body == std::string(kRetryLine) + EventText(event), kName, "an event that is due is sent at the next step");
  bench.server.Serve(kStart + kLongAfter);
  Check(!client.destroyed && bench.server.WaitingFor(0).for_receive, kName, "a stream that waits for its next event is not closed, and its socket is still read");
}

void TestClosingAStreamingClientEndsItsStream() {
  Script client{.incoming = std::string(kGetStream)};
  Script other{.incoming = std::string(kGetStream)};
  Bench bench;
  bench.stack.Connect(client);
  bench.stack.Connect(other, kOtherSource);
  bench.server.Accept(kStart);
  bench.Settle(kStart);
  Check(bench.rig.streams.Stream().Endings() == 0, kName, "a stream goes on while its client is connected");
  client.hangs_up = true;
  bench.server.Serve(kStart + kStep);
  Check(client.destroyed && !other.destroyed && bench.rig.streams.Stream().Endings() == 1, kName, "a client that closes its end is closed, and its stream is told once");
  bench.server.CloseAll();
  Check(other.destroyed && bench.rig.streams.Stream().Endings() == 2, kName, "so is a streaming client the server closes");
}

void TestEveryStepTellsTheRoutesTheTime() {
  std::array<Script, 2> clients{Script{.incoming = std::string(kGet)}, Script{.incoming = std::string(kGet)}};
  Bench bench;
  bench.server.Serve(kStart);
  Check(bench.rig.routes.Ticks() == 1 && bench.rig.streams.Ticks() == 1, kName, "a step tells every set of routes the time once, with no client");
  bench.stack.Connect(clients.at(0));
  bench.stack.Connect(clients.at(1), kOtherSource);
  bench.server.Accept(kStart);
  bench.server.Serve(kStart + kStep);
  Check(bench.rig.routes.Ticks() == 2 && bench.rig.streams.Ticks() == 2, kName, "and once with several clients");
}

}  // namespace

int main() {
  TestAClientIsAnswered();
  TestAnAnswerGoesOutInPieces();
  TestAStepReadsEverythingThatArrived();
  TestAStepReadsAtMostOneBufferFromAClient();
  TestALargeBodyLeavesTheOtherClientsTheirTurn();
  TestASocketThatTakesNothingEndsAtTheWriteDeadline();
  TestAnAnswerCutAtTheWriteDeadlineIsLogged();
  TestASlowClientThatKeepsTakingIsNotCut();
  TestAFastClientGetsABodyInAboutACallAWire();
  TestAnAnswerCutByABrokenSendIsLogged();
  TestAnAnswerWhoseSourceGivesOutIsLogged();
  TestAWholeAnswerIsNotLoggedAsCut();
  TestAClosingAnswerFinishesTheClient();
  TestAClientThatHangsUpStillGetsTheAnswer();
  TestASocketThatFailsIsClosed();
  TestASilentClientIsClosedWhenItsTimeIsUp();
  TestAClientThatCannotBeKeptIsSkipped();
  TestASourceThatHoldsItsShareLosesItsIdlestClient();
  TestEveryConnectionOfAPageLoadIsAnswered();
  TestWhatASlotWaitsFor();
  TestARestartWaitsForTheClientToClose();
  TestARestartDoesNotWaitLongerThanItsLimit();
  TestARestartHappensWhenTheClientFailsFirst();
  TestCloseAllClosesEveryClient();
  TestTheServerSaysWhileAClientIsConnected();
  TestAStreamSendsItsEvents();
  TestClosingAStreamingClientEndsItsStream();
  TestEveryStepTellsTheRoutesTheTime();
  return prvsly::test::Finish();
}
