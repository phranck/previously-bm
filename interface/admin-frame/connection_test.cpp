/**
 * @file connection_test.cpp
 * @brief Tests the connection state machine (`connection.hpp`): keep-alive, pipelining, bodies read, left unread and given to a sink as they arrive, answers whose body comes from a source in pieces, streams of events, the deadlines, the request limit, and the log.
 *
 * Each test plays the part of the socket: it writes bytes into `Space()`,
 * reads the answer from `Pending()`, and passes the time.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/websocket_admission.hpp"
#include "interface/admin-frame/websocket_channel.hpp"
#include "interface/admin-http/websocket_frame.hpp"
#include "interface/admin-http/websocket_handshake.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::AdmitWebSocket;
using prvsly::admin::Answer;
using prvsly::admin::ChannelOutput;
using prvsly::admin::Connection;
using prvsly::admin::ConnectionState;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::Routes;
using prvsly::admin::WebSocketChannel;
using prvsly::http::Method;
using prvsly::http::WebSocketAccept;
using prvsly::http::WebSocketOpcode;
using prvsly::admin::CookieOf;
using prvsly::admin::EventText;
using prvsly::admin::IsTheBigBody;
using prvsly::admin::kBodyBytesMax;
using prvsly::admin::kBodySeconds;
using prvsly::admin::kHeaderSeconds;
using prvsly::admin::kIdleSeconds;
using prvsly::admin::kReceiveBytesMax;
using prvsly::admin::kRequestsMax;
using prvsly::admin::kRigPathSink;
using prvsly::admin::kRigPathStream;
using prvsly::admin::kWriteSeconds;
using prvsly::admin::LogSink;
using prvsly::admin::PasswordBody;
using prvsly::admin::ReadReply;
using prvsly::admin::Reply;
using prvsly::admin::RequestDeadlines;
using prvsly::admin::Rig;
using prvsly::admin::ScriptedEvent;
using prvsly::admin::ScriptedStream;
using prvsly::admin::SourceAddress;
using prvsly::admin::TextOf;
using prvsly::http::kStatusOk;
using prvsly::test::Check;

constexpr const char *kName = "connection";
constexpr std::string_view kThePassword = "the right password";
constexpr std::string_view kQuerySecret = "hunter2";
constexpr SourceAddress kSource = 0x0a000007;
constexpr double kStart = 100.0;
constexpr double kJustBefore = 0.5;
constexpr double kJustAfter = 0.5;
constexpr std::size_t kFewBytes = 7;
constexpr double kDue = 3.0;                                          // the seconds after kStart the first scripted event is due
constexpr double kForever = std::numeric_limits<double>::max();      // a time later than any deadline that has an end
constexpr std::string_view kRetryLine = "retry: 2000\n\n";           // the first bytes of every stream's body
constexpr std::size_t kSinkBodyBytes = 3 * kBodyBytesMax + 7;        // a body for the sink, larger than the buffer and ending off a block
constexpr std::size_t kSegmentBytes = 1460;                          // the bytes a socket hands over at a time: one TCP segment over Ethernet
constexpr std::string_view kSmallSinkBody = "a small body";          // a body for the sink that the connection reads with its head

/** @brief The first event of the tests' scripts. @return It, due `kDue` after `kStart`. */
ScriptedEvent FirstEvent() { return {.due = kStart + kDue, .kind = "load", .data = R"({"n":1})"}; }

/** @brief The second event of the tests' scripts. @return It, due `kDue` after the first. */
ScriptedEvent SecondEvent() { return {.due = kStart + 2 * kDue, .kind = "load", .data = R"({"n":2})"}; }

/** @brief The lines of the log, kept. */
class CollectedLog final : public LogSink {
public:
  /** @brief Keeps a line. @param line The line. */
  void Write(std::string_view line) override { lines.emplace_back(line); }

  std::vector<std::string> lines;  ///< The lines written, in order; none by default.
};

/** @brief A GET. @param path The route. @param extra More header lines, each ending in CR LF. @return The request. */
std::string Get(std::string_view path, std::string_view extra = {}) {
  return "GET " + std::string(path) + " HTTP/1.1\r\nHost: localhost:8810\r\n" + std::string(extra) + "\r\n";
}

/** @brief A POST from the page itself. @param path The route. @param body The body. @param cookie The cookie. @return The request. */
std::string Post(std::string_view path, std::string_view body = {}, std::string_view cookie = {}) {
  std::string request = "POST " + std::string(path) + " HTTP/1.1\r\nHost: localhost:8810\r\nOrigin: http://localhost:8810\r\n";
  if (!cookie.empty()) {
    request += "Cookie: " + std::string(cookie) + "\r\n";
  }
  return request + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}

/** @brief A connection with everything behind it. */
struct Line {
  Rig rig;                           ///< The frame and what is behind it.
  CollectedLog log;                  ///< The log.
  std::unique_ptr<Connection> link;  ///< The connection, which is large and therefore on the heap.

  /** @brief A connection accepted at `kStart`, with the admin's deadlines. */
  Line() : Line(RequestDeadlines{}) {}

  /** @brief A connection accepted at `kStart`. @param deadlines Its idle and head deadlines. */
  explicit Line(RequestDeadlines deadlines) : link(std::make_unique<Connection>(*rig.frame, log, kSource, kStart, 0, deadlines)) { rig.Claim(kThePassword); }

  /**
   * @brief Plays the socket's reading: puts bytes into the connection as far as there is room.
   * @param bytes The bytes.
   * @param now The time in seconds.
   * @return How many bytes the connection took.
   */
  std::size_t Feed(std::string_view bytes, double now) {
    const std::span<char> room = link->Space();
    const std::size_t count = std::min(room.size(), bytes.size());
    std::copy_n(bytes.begin(), count, room.begin());
    link->Received(count, now);
    return count;
  }

  /**
   * @brief Plays the socket's writing: sends everything that waits.
   * @param now The time in seconds.
   * @return The bytes that waited.
   */
  std::string Take(double now) {
    const std::span<const char> waiting = link->Pending();
    std::string bytes(waiting.data(), waiting.size());
    link->Sent(waiting.size(), now);
    return bytes;
  }

  /** @brief Sends a request and takes its answer. @param request The request. @return The answer. */
  Reply Ask(std::string_view request) {
    (void)Feed(request, kStart);
    return ReadReply(Take(kStart));
  }

  /** @brief Opens the rig's stream and takes its head. @return The head and the retry line. */
  Reply OpenStream() { return Ask(Get(kRigPathStream)); }

  /** @brief The rig's stream. @return It. */
  ScriptedStream &Stream() { return rig.streams.Stream(); }

  /** @brief The bytes that wait to be sent, kept. @return A copy of `Pending()`. */
  [[nodiscard]] std::string Waiting() const { return {link->Pending().data(), link->Pending().size()}; }

  /**
   * @brief Plays the socket's writing until nothing waits: takes every piece of an answer whose body comes from a source.
   * @param now The time in seconds.
   * @param pieces Counts the pieces taken; it is not reset.
   * @return All the bytes taken.
   */
  std::string TakeAll(double now, std::size_t &pieces) {
    std::string bytes;
    while (!link->Pending().empty()) {
      bytes += Take(now);
      ++pieces;
    }
    return bytes;
  }
};

void TestAnAnswerAfterAWholeRequest() {
  Line line;
  Check(line.link->State() == ConnectionState::kIdle && line.link->Pending().empty(), kName, "a new connection waits for a request");
  const Reply reply = line.Ask(Get("/api/health"));
  Check(reply.status == 200 && !reply.closing && !line.link->Done(), kName, "a whole request is answered and the connection stays open");
  Check(line.link->State() == ConnectionState::kIdle, kName, "and waits for the next one");
}

void TestKeepAlive() {
  Line line;
  for (int round = 0; round < 3; ++round) {
    Check(line.Ask(Get("/api/health")).status == 200, kName, "the same connection answers one request after another");
  }
  Check(line.Ask(Get("/api/nowhere")).status == 404 && !line.link->Done(), kName, "also a request that is refused");
}

void TestARequestInPieces() {
  Line line;
  const std::string request = Get("/api/health");
  for (std::size_t at = 0; at + 1 < request.size(); ++at) {
    (void)line.Feed(request.substr(at, 1), kStart);
    Check(line.link->Pending().empty(), kName, "nothing is answered while the head is not whole");
  }
  Check(line.link->State() == ConnectionState::kHead, kName, "the connection waits for the rest of the head");
  (void)line.Feed(request.substr(request.size() - 1), kStart);
  Check(ReadReply(line.Take(kStart)).status == 200, kName, "the last byte completes the request");
}

void TestTwoRequestsAtOnce() {
  Line line;
  (void)line.Feed(Get("/api/health") + Get("/api/session"), kStart);
  const Reply first = ReadReply(line.Take(kStart));
  Check(first.status == 200 && TextOf(first.body, "version") == "1.2.3-test", kName, "the first of two requests is answered first");
  const Reply second = ReadReply(line.Take(kStart));
  Check(second.status == 200 && prvsly::admin::TrueIn(second.body, "claimed"), kName, "and the second follows");
  Check(line.link->Pending().empty() && line.link->State() == ConnectionState::kIdle, kName, "then the connection is idle");
}

void TestTheAnswerWaitsToBeSent() {
  Line line;
  (void)line.Feed(Get("/api/health") + Get("/api/session"), kStart);
  const std::span<const char> waiting = line.link->Pending();
  const std::size_t whole = waiting.size();
  line.link->Sent(kFewBytes, kStart);
  Check(line.link->Pending().size() == whole - kFewBytes && line.link->State() == ConnectionState::kWriting, kName, "a part sent leaves the rest waiting");
  const std::string rest = line.Take(kStart);
  Check(rest.size() == whole - kFewBytes, kName, "and the rest is what was left");
  Check(ReadReply(line.Take(kStart)).status == 200, kName, "the next request is answered only after the answer is out");
}

void TestABodyThatComesLater() {
  Line line;
  const std::string request = Post("/api/session", PasswordBody(kThePassword));
  const std::size_t head = request.find("\r\n\r\n") + 4;
  (void)line.Feed(request.substr(0, head), kStart);
  Check(line.link->State() == ConnectionState::kBody && line.link->Pending().empty(), kName, "a head whose body is not here waits for it");
  (void)line.Feed(request.substr(head, 5), kStart);
  Check(line.link->Pending().empty(), kName, "also while only part of the body is here");
  (void)line.Feed(request.substr(head + 5), kStart);
  const Reply reply = ReadReply(line.Take(kStart));
  Check(reply.status == 200 && !reply.Session().empty(), kName, "the rest of the body completes the request");
}

void TestNoBodyIsLeftBehind() {
  Line line;
  (void)line.Feed(Post("/api/anything", "{\"a\":1}") + Get("/api/health"), kStart);
  const Reply refused = ReadReply(line.Take(kStart));
  Check(refused.status == 403 && !refused.closing, kName, "a refused POST whose body is within the limit keeps the connection");
  Check(ReadReply(line.Take(kStart)).status == 200, kName, "and the body did not turn into the start of the next request");
}

void TestABodyAboveTheLimitIsNotRead() {
  Line line;
  const std::string head = "POST /api/session HTTP/1.1\r\nHost: localhost:8810\r\nOrigin: http://localhost:8810\r\nContent-Length: " + std::to_string(kBodyBytesMax + 1) + "\r\n\r\n";
  (void)line.Feed(head, kStart);
  const Reply reply = ReadReply(line.Take(kStart));
  Check(reply.status == 413 && reply.closing && line.link->Done(), kName, "a body above the limit is answered 413 before it is read, and the connection ends");
  Check(line.link->Space().empty(), kName, "and takes nothing more");
  Check(line.Feed("more", kStart) == 0, kName, "bytes that come after are ignored");
}

void TestABodyAtTheLimitIsRead() {
  Line line;
  const std::string body(kBodyBytesMax, 'x');
  const std::string request = Post("/api/session", body);
  std::size_t fed = 0;
  while (fed < request.size()) {
    fed += line.Feed(std::string_view(request).substr(fed), kStart);
  }
  const Reply reply = ReadReply(line.Take(kStart));
  Check(reply.status == 400 && TextOf(reply.body, "reason") == prvsly::admin::kReasonUnreadable && !line.link->Done(), kName,
        "a body of exactly the limit is read and answered like any other");
}

/** @brief A body for the rig's sink, larger than any body the connection reads first. @return Its bytes, each its place modulo `kRigPattern`. */
std::string SinkBody() {
  std::string body(kSinkBodyBytes, '\0');
  for (std::size_t place = 0; place < body.size(); ++place) {
    body.at(place) = static_cast<char>(place % prvsly::admin::kRigPattern);
  }
  return body;
}

/**
 * @brief Plays a socket that hands bytes over one segment at a time, until the connection has an answer or the bytes are through.
 * @param line The connection.
 * @param bytes The bytes.
 * @param now The time in seconds.
 * @return How many bytes the connection took.
 */
std::size_t FeedInSegments(Line &line, std::string_view bytes, double now) {
  std::size_t fed = 0;
  while (fed < bytes.size() && line.link->Pending().empty()) {
    const std::size_t taken = line.Feed(bytes.substr(fed, kSegmentBytes), now);
    if (taken == 0) {
      break;
    }
    fed += taken;
  }
  return fed;
}

void TestABodyAboveTheLimitGoesToASink() {
  Line line;
  const std::string body = SinkBody();
  const std::string request = Post(kRigPathSink, body);
  Check(FeedInSegments(line, request, kStart) == request.size(), kName, "a body above the limit that a route takes goes in, though it is larger than the buffer");
  const prvsly::admin::RecordingSink &sink = line.rig.routes.Sink();
  Check(sink.taken == body && sink.pieces > 1 && sink.finishes == 1 && sink.abandons == 0, kName, "the sink takes it whole and in order, piece by piece as it arrives, and answers once");
  const Reply reply = ReadReply(line.Take(kStart));
  Check(reply.status == kStatusOk && reply.closing && line.link->Done(), kName, "the sink's answer goes out, and the connection ends after it");
  Check(line.log.lines.size() == 1 && line.log.lines.at(0) == "10.0.0.7 POST /api/test/sink 200", kName, "the request is logged once, with its route");
}

void TestASmallBodyGoesToASinkAndTheNextRequestFollows() {
  Line line;
  (void)line.Feed(Post(kRigPathSink, kSmallSinkBody) + Get("/api/health"), kStart);
  const Reply reply = ReadReply(line.Take(kStart));
  Check(reply.status == kStatusOk && !reply.closing && line.rig.routes.Sink().taken == kSmallSinkBody, kName, "a body the connection read with its head goes to the sink as well, and the connection stays");
  Check(ReadReply(line.Take(kStart)).status == kStatusOk && line.rig.frame->Handled() == 2, kName, "and the request after it is answered, with none of the body taken for it");
}

void TestTheBodyDeadlineOfASinkRunsFromTheLastByte() {
  Line line;
  const std::string request = Post(kRigPathSink, SinkBody());
  const std::size_t head = request.find("\r\n\r\n") + 4;
  const double later = kStart + kBodySeconds - 1.0;
  (void)line.Feed(request.substr(0, head + kSegmentBytes), kStart);
  (void)line.Feed(request.substr(head + kSegmentBytes, kSegmentBytes), later);
  Check(line.link->State() == ConnectionState::kBody && !line.link->Expired(kStart + kBodySeconds + kJustAfter), kName,
        "a body a sink takes is let come for longer than the body time while its bytes keep arriving");
  Check(line.link->Expired(later + kBodySeconds + kJustAfter), kName, "and is ended when none has come for the body time");
}

void TestAConnectionThatEndsBeforeTheBodyTellsTheSink() {
  Line line;
  const std::string request = Post(kRigPathSink, SinkBody());
  (void)line.Feed(request.substr(0, request.size() / 2), kStart);
  line.link.reset();
  const prvsly::admin::RecordingSink &sink = line.rig.routes.Sink();
  Check(sink.abandons == 1 && sink.finishes == 0, kName, "a connection that ends before the body is whole tells the sink once, and the sink never answers");
}

void TestAHeadThatIsRefused() {
  Line line;
  const Reply reply = line.Ask("not a request\r\n\r\n");
  Check(reply.status == 400 && reply.closing && line.link->Done(), kName, "a head that cannot be read is answered and the connection ends");
  Line unknown;
  const Reply method = unknown.Ask("DELETE /x HTTP/1.1\r\nHost: localhost:8810\r\n\r\n");
  Check(method.status == 501 && unknown.link->Done(), kName, "a method nobody serves is 501 and ends the connection");
  Line huge;
  const Reply long_head = huge.Ask("GET /" + std::string(prvsly::http::kRequestLineBytesMax, 'a') + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n");
  Check(long_head.status == 414 && huge.link->Done(), kName, "a request line that is too long is 414");
}

void TestTheConnectionEndsWhenTheClientSaysSo() {
  Line closing;
  const Reply by_header = closing.Ask(Get("/api/health", "Connection: close\r\n"));
  Check(by_header.status == 200 && by_header.closing && closing.link->Done(), kName, "Connection: close ends it after the answer");
  Line old;
  (void)old.Feed("GET /api/health HTTP/1.0\r\nHost: localhost:8810\r\n\r\n", kStart);
  const Reply by_version = ReadReply(old.Take(kStart));
  Check(by_version.status == 200 && by_version.closing && old.link->Done(), kName, "so does HTTP/1.0");
}

void TestAnAnswerThatClosesStopsTheReading() {
  Line line;
  (void)line.Feed(Get("/api/health", "Connection: close\r\n") + Get("/api/session"), kStart);
  const Reply reply = ReadReply(line.Take(kStart));
  Check(reply.closing && line.link->Done() && line.link->Pending().empty(), kName, "what follows the closing request is not answered");
}

void TestTheHundredthRequestEnds() {
  Line line;
  for (unsigned request = 1; request < kRequestsMax; ++request) {
    const Reply reply = line.Ask(Get("/api/health"));
    Check(reply.status == 200 && !reply.closing, kName, "a request before the last is answered and the connection stays");
    if (reply.closing) {
      return;
    }
  }
  const Reply last = line.Ask(Get("/api/health"));
  Check(last.status == 200 && last.closing && line.link->Done(), kName, "the last request the connection answers says it ends");
}

void TestTheIdleDeadline() {
  Line line;
  Check(!line.link->Expired(kStart + kIdleSeconds - kJustBefore), kName, "a connection that stays silent is let be for the idle time");
  Check(line.link->Expired(kStart + kIdleSeconds + kJustAfter), kName, "and is ended after it");
  Line used;
  (void)used.Ask(Get("/api/health"));
  Check(!used.link->Expired(kStart + kIdleSeconds - kJustBefore) && used.link->Expired(kStart + kIdleSeconds + kJustAfter), kName,
        "the idle time runs from the end of the answer");
}

void TestTheHeaderDeadline() {
  Line line;
  const std::string request = Get("/api/health");
  double now = kStart;
  for (std::size_t at = 0; at + 1 < request.size(); ++at) {
    (void)line.Feed(request.substr(at, 1), now);
    now += 1.0;
    if (now < kStart + kHeaderSeconds) {
      Check(!line.link->Expired(now), kName, "a head that is coming is let be");
    }
  }
  Check(line.link->State() == ConnectionState::kHead && line.link->Expired(kStart + kHeaderSeconds + kJustAfter), kName,
        "one byte a second does not hold a head past its deadline");
}

/// The deadlines `TestOtherDeadlines()` gives its connections: idle `2` s and head `3` s, both shorter than the admin's.
constexpr RequestDeadlines kOtherDeadlines{.idle = 2.0, .head = 3.0};

void TestOtherDeadlines() {
  Line silent(kOtherDeadlines);
  Check(!silent.link->Expired(kStart + kOtherDeadlines.idle - kJustBefore) && silent.link->Expired(kStart + kOtherDeadlines.idle + kJustAfter), kName,
        "a connection given another idle time is ended after it, before the admin's");
  Line slow(kOtherDeadlines);
  (void)slow.Feed(Get("/api/health").substr(0, kFewBytes), kStart);
  Check(slow.link->State() == ConnectionState::kHead && !slow.link->Expired(kStart + kOtherDeadlines.head - kJustBefore) &&
            slow.link->Expired(kStart + kOtherDeadlines.head + kJustAfter),
        kName, "and one given another head time is ended after that");
}

void TestTheBodyDeadline() {
  Line line;
  const std::string request = Post("/api/session", PasswordBody(kThePassword));
  (void)line.Feed(request.substr(0, request.size() - 1), kStart);
  Check(line.link->State() == ConnectionState::kBody && !line.link->Expired(kStart + kBodySeconds - kJustBefore), kName, "a body that is coming is let be");
  Check(line.link->Expired(kStart + kBodySeconds + kJustAfter), kName, "and is ended at its deadline");
  Line trickle;
  (void)trickle.Feed(request.substr(0, request.size() - 2), kStart);
  (void)trickle.Feed(request.substr(request.size() - 2, 1), kStart + kBodySeconds - 1.0);
  Check(trickle.link->Expired(kStart + kBodySeconds + kJustAfter), kName, "a byte of the body that arrives late does not move it");
}

void TestACountAboveTheRoomIsCut() {
  Line line;
  const std::string request = Get("/api/health");
  const std::span<char> room = line.link->Space();
  for (std::size_t at = 0; at < room.size(); ++at) {
    room[at] = request[at % request.size()];
  }
  line.link->Received(room.size() + kFewBytes, kStart);
  Check(line.link->Space().size() == request.size(), kName, "a count above the room is cut to the room, so the first request leaves exactly its own size free");
}

void TestTheWriteDeadline() {
  Line line;
  (void)line.Feed(Get("/api/health"), kStart);
  Check(line.link->State() == ConnectionState::kWriting && !line.link->Expired(kStart + kWriteSeconds - kJustBefore), kName, "an answer is let wait for the peer");
  line.link->Sent(1, kStart + kWriteSeconds - kJustBefore);
  Check(!line.link->Expired(kStart + kWriteSeconds + kJustAfter), kName, "also past the first time when the peer took a part");
  Check(line.link->Expired(kStart + 2 * kWriteSeconds), kName, "and ended when the peer takes nothing for the write time");
  Line done;
  (void)done.Ask(Get("/api/health", "Connection: close\r\n"));
  Check(!done.link->Expired(kStart + 2 * kWriteSeconds), kName, "a connection that is done has no deadline");
}

void TestTheLog() {
  Line line;
  (void)line.Ask(Get("/api/health"));
  (void)line.Ask(Post("/api/session", PasswordBody("not the password")));
  (void)line.Ask(Get("/index.html"));
  Check(line.log.lines.size() == 3, kName, "a route under /api/ and an answer from 400 up are logged");
  Check(line.log.lines.at(0) == "10.0.0.7 GET /api/health 200", kName, "a served route is logged with its address, method, route and status");
  Check(line.log.lines.at(1) == "10.0.0.7 POST /api/session 403 password.refused", kName, "a refusal says why");
  Check(line.log.lines.at(2) == "10.0.0.7 GET /index.html 404 request.not-found", kName, "so does a route nobody has");
}

void TestTheLogHoldsNoSecret() {
  Line line;
  const std::string session = line.Ask(Post("/api/session", PasswordBody(kThePassword))).Session();
  (void)line.Ask(Get("/api/session?token=" + session + "&secret=" + std::string(kQuerySecret), "Cookie: " + CookieOf(session) + "\r\n"));
  (void)line.Ask(Get("/api/x%0d%0a10.9.9.9%20POST%20/api/password%20200"));
  (void)line.Ask("GET /api/x\r\n10.9.9.9 POST /api/password 200 HTTP/1.1\r\nHost: localhost:8810\r\n\r\n");
  Check(!session.empty() && line.log.lines.size() == 4, kName, "the four requests were logged");
  std::size_t forged = 0;
  for (const std::string &entry : line.log.lines) {
    Check(entry.find(session) == std::string::npos && entry.find(kThePassword) == std::string::npos && entry.find(kQuerySecret) == std::string::npos && entry.find('?') == std::string::npos, kName,
          "a line holds no session, no password and no query");
    Check(entry.find('\n') == std::string::npos && entry.find('\r') == std::string::npos, kName, "and no line end");
    forged += entry.starts_with("10.9.9.9") ? 1 : 0;
  }
  Check(forged == 0, kName, "no request writes a line of its own");
  Check(line.log.lines.back() == "10.0.0.7 GET - 400 request.unreadable", kName, "a head that could not be read is logged without a route");
}

void TestABodyFromASourceGoesOutInPieces() {
  Line line;
  (void)line.Feed(Get(prvsly::admin::kRigPathBig), kStart);
  Check(line.link->Pending().size() <= prvsly::admin::kWireBytesMax && line.link->State() == ConnectionState::kWriting, kName,
        "the first piece is no larger than the wire");
  std::size_t pieces = 0;
  const Reply reply = ReadReply(line.TakeAll(kStart, pieces));
  Check(reply.status == 200 && reply.HeadHas("Content-Length: " + std::to_string(prvsly::admin::kRigBigBytes)) && IsTheBigBody(reply.body), kName, "the pieces together are the head and the body, whole and in order");
  Check(pieces >= 4, kName, "and it took several pieces to send");
  Check(line.link->State() == ConnectionState::kIdle && !line.link->Done() && line.link->Pending().empty(), kName, "the connection then waits for the next request");
  Check(line.Ask(Get("/api/health")).status == 200, kName, "which it answers");
}

void TestAPieceSentInPartsIsNotRepeated() {
  Line line;
  (void)line.Feed(Get(prvsly::admin::kRigPathBig), kStart);
  std::string bytes;
  while (!line.link->Pending().empty()) {
    const std::span<const char> waiting = line.link->Pending();
    const std::size_t part = std::min(waiting.size(), kFewBytes);
    bytes.append(waiting.data(), part);
    line.link->Sent(part, kStart);
  }
  const Reply reply = ReadReply(bytes);
  Check(reply.status == 200 && IsTheBigBody(reply.body), kName, "a socket that takes a few bytes at a time gets the same bytes");
}

void TestAnAnswerAfterABigBodyWaitsForIt() {
  Line line;
  (void)line.Feed(Get(prvsly::admin::kRigPathBig) + Get("/api/health"), kStart);
  std::string bytes;
  while (ReadReply(bytes).body.size() < prvsly::admin::kRigBigBytes && !line.link->Pending().empty()) {
    bytes += line.Take(kStart);
  }
  const Reply big = ReadReply(bytes);
  Check(big.status == 200 && IsTheBigBody(big.body), kName, "the second of two requests waits until the body of the first is out");
  Check(ReadReply(line.Take(kStart)).status == 200, kName, "and is answered after it");
}

void TestTheWriteDeadlineRunsFromTheLastPiece() {
  Line line;
  (void)line.Feed(Get(prvsly::admin::kRigPathBig), kStart);
  double now = kStart;
  std::size_t pieces = 0;
  while (!line.link->Pending().empty()) {
    now += kWriteSeconds - kJustBefore;
    Check(!line.link->Expired(now), kName, "a peer that takes a piece before the write time is over is let be, however long the body takes");
    (void)line.Take(now);
    ++pieces;
  }
  Check(pieces >= 4 && now > kStart + kWriteSeconds, kName, "the body took longer than the write time as a whole");
}

void TestABodyOfNoBytes() {
  Line line;
  const Reply reply = line.Ask(Get(prvsly::admin::kRigPathEmpty));
  Check(reply.status == 200 && reply.HeadHas("Content-Length: 0") && reply.body.empty() && !line.link->Done(), kName, "a source of no bytes is an answer with a length of 0");
}

void TestNotModifiedKeepsTheConnection() {
  Line line;
  const Reply reply = line.Ask(Get(prvsly::admin::kRigPathSame));
  Check(reply.status == 304 && reply.body.empty() && !reply.closing && !line.link->Done(), kName, "a 304 has no body and the connection stays");
  Check(line.Ask(Get("/api/health")).status == 200, kName, "and answers the next request");
}

void TestASourceThatStopsEndsTheConnection() {
  Line line;
  (void)line.Feed(Get(prvsly::admin::kRigPathBroken) + Get("/api/health"), kStart);
  std::size_t pieces = 0;
  const std::string bytes = line.TakeAll(kStart, pieces);
  const Reply reply = ReadReply(bytes);
  Check(reply.status == 200 && reply.HeadHas("Content-Length: 5000") && reply.body.size() == prvsly::admin::kRigBrokenReadable, kName,
        "a source that gives less than its size gives what it has");
  Check(line.link->Done() && line.link->Pending().empty(), kName, "and the connection ends, which tells the client the body is short");
  Check(line.Feed(Get("/api/health"), kStart) == 0, kName, "without answering what came after");
}

void TestAClosingAnswerWithASourceEndsAfterTheLastPiece() {
  Line line;
  (void)line.Feed(Get(prvsly::admin::kRigPathBig, "Connection: close\r\n"), kStart);
  std::size_t pieces = 0;
  while (!line.link->Pending().empty()) {
    Check(!line.link->Done(), kName, "a closing answer is not done while a piece is still out");
    (void)line.Take(kStart);
    ++pieces;
  }
  Check(pieces >= 4 && line.link->Done(), kName, "it is done after the last piece");
}

void TestAStreamStaysOpenAfterItsHead() {
  Line line;
  const Reply reply = line.OpenStream();
  Check(reply.status == kStatusOk && reply.closing && !reply.HeadHas("Content-Length") && reply.body == kRetryLine, kName, "a stream's head goes out with the retry line and without a length");
  Check(!line.link->Done() && line.link->Pending().empty() && line.link->State() == ConnectionState::kStreaming, kName,
        "and the connection stays open and streams, though the head says it closes");
  Check(line.link->State() != ConnectionState::kIdle, kName, "a streaming connection is not idle, so the table does not give its slot away");
  Check(line.log.lines.size() == 1 && line.log.lines.at(0) == "10.0.0.7 GET /api/test/stream 200", kName, "the request that opened the stream is logged");
}

void TestAnEventGoesOutWhenItIsDue() {
  Line line;
  line.Stream().Add(FirstEvent());
  (void)line.OpenStream();
  line.link->Pump(FirstEvent().due - kJustBefore);
  Check(line.link->Pending().empty() && line.link->State() == ConnectionState::kStreaming, kName, "an event that is not due is not sent");
  line.link->Pump(FirstEvent().due);
  Check(line.Waiting() == EventText(FirstEvent()) && line.link->State() == ConnectionState::kWriting, kName, "an event that is due waits to be sent, under the write deadline");
  (void)line.Take(FirstEvent().due);
  Check(line.link->Pending().empty() && line.link->State() == ConnectionState::kStreaming && !line.link->Done(), kName, "once it is out the connection streams on");
}

void TestEventsGoOutInOrder() {
  Line line;
  line.Stream().Add(FirstEvent());
  line.Stream().Add(SecondEvent());
  (void)line.OpenStream();
  const double later = SecondEvent().due;
  line.link->Pump(later);
  const std::string first = line.Take(later);
  line.link->Pump(later);
  const std::string second = line.Take(later);
  line.link->Pump(later);
  Check(first == EventText(FirstEvent()) && second == EventText(SecondEvent()), kName, "two events that are due go out one after the other, in order");
  Check(line.link->Pending().empty() && line.log.lines.size() == 1, kName, "then nothing waits, and the stream's request is still logged once");
}

void TestAPumpWhileBytesWaitTakesNoEvent() {
  Line line;
  line.Stream().Add(FirstEvent());
  line.Stream().Add(SecondEvent());
  (void)line.Feed(Get(kRigPathStream), kStart);
  const double later = SecondEvent().due;
  line.link->Pump(later);
  Check(line.Stream().Asked() == 0 && ReadReply(line.Take(later)).body == kRetryLine, kName, "no event is taken while the head waits to be sent");
  line.link->Pump(later);
  const std::string first = line.Waiting();
  line.link->Pump(later);
  Check(first == EventText(FirstEvent()) && line.Waiting() == first && line.Stream().Asked() == 1, kName, "nor while an event waits");
}

void TestAnEventSentInPartsKeepsItsRest() {
  Line line;
  line.Stream().Add(FirstEvent());
  line.Stream().Add(SecondEvent());
  (void)line.OpenStream();
  const double later = SecondEvent().due;
  line.link->Pump(later);
  line.link->Sent(kFewBytes, later);
  Check(line.Waiting() == EventText(FirstEvent()).substr(kFewBytes) && line.link->State() == ConnectionState::kWriting, kName, "a part of an event sent leaves the rest waiting");
  line.link->Pump(later);
  Check(line.Take(later) == EventText(FirstEvent()).substr(kFewBytes) && line.link->State() == ConnectionState::kStreaming, kName, "and the rest goes out whole before the next event");
}

void TestTheWriteDeadlineEndsAStalledStream() {
  Line line;
  line.Stream().Add(FirstEvent());
  (void)line.OpenStream();
  const double due = FirstEvent().due;
  line.link->Pump(due);
  Check(!line.link->Expired(due + kWriteSeconds - kJustBefore), kName, "an event is let wait for the peer for the write time");
  Check(line.link->Expired(due + kWriteSeconds + kJustAfter), kName, "and the stream ends when the peer takes nothing of it for longer");
}

void TestAStreamWaitsForItsNextEventWithoutEnd() {
  Line line;
  line.Stream().Add(FirstEvent());
  (void)line.OpenStream();
  Check(!line.link->Expired(kForever), kName, "a stream that waits for its first event is let wait however long");
  line.link->Pump(FirstEvent().due);
  (void)line.Take(FirstEvent().due);
  Check(!line.link->Expired(kForever), kName, "and so is one that waits for its next");
}

void TestBytesWhileStreamingAreDropped() {
  Line line;
  (void)line.Feed(Get(kRigPathStream) + Get("/api/health"), kStart);
  (void)line.Take(kStart);
  Check(line.link->Pending().empty() && line.rig.frame.has_value() && line.rig.frame->Handled() == 1, kName, "a request sent after the one that opened a stream is not answered");
  const std::string flood = Get("/api/health") + std::string(kReceiveBytesMax, 'x');
  for (int round = 0; round < 3; ++round) {
    Check(line.Feed(flood, kStart) == kReceiveBytesMax && line.link->Space().size() == kReceiveBytesMax, kName, "what the browser sends is taken and dropped, so the room never fills");
  }
  Check(line.link->Pending().empty() && line.rig.frame.has_value() && line.rig.frame->Handled() == 1 && line.link->State() == ConnectionState::kStreaming, kName, "and none of it is answered");
}

void TestTheLastRequestMayOpenAStream() {
  Line line;
  for (unsigned request = 1; request < kRequestsMax; ++request) {
    (void)line.Ask(Get("/api/health"));
  }
  const Reply reply = line.OpenStream();
  Check(reply.status == kStatusOk && reply.closing && !line.link->Done() && line.link->State() == ConnectionState::kStreaming, kName,
        "a stream opened by the last request the connection answers streams like any other");
}

void TestTheEndOfAConnectionEndsItsStream() {
  Line line;
  (void)line.OpenStream();
  Check(line.Stream().Endings() == 0, kName, "a stream goes on while its connection does");
  line.link.reset();
  Check(line.Stream().Endings() == 1, kName, "the end of the connection is told to its stream once");
  Line unsent;
  (void)unsent.Feed(Get(kRigPathStream), kStart);
  Check(!unsent.link->Pending().empty(), kName, "a stream's head may still wait");
  unsent.link.reset();
  Check(unsent.Stream().Endings() == 1, kName, "and the end is told all the same");
  Line plain;
  (void)plain.Ask(Get("/api/health"));
  plain.link.reset();
  Check(plain.Stream().Endings() == 0, kName, "a connection that opened no stream tells none");
}

void TestAConnectionWithoutAStreamTakesNoEvent() {
  Line line;
  line.Stream().Add(FirstEvent());
  (void)line.Ask(Get("/api/health"));
  line.link->Pump(FirstEvent().due);
  Check(line.link->Pending().empty() && line.link->State() == ConnectionState::kIdle && line.Stream().Asked() == 0, kName, "an idle connection takes no event");
  (void)line.Feed(Get("/api/health"), kStart);
  const std::string answer = line.Waiting();
  line.link->Pump(FirstEvent().due);
  Check(line.Waiting() == answer && line.Stream().Asked() == 0, kName, "nor does one whose answer waits");
}

constexpr std::string_view kSocketPath = "/api/test/socket";                  // the route the tests' WebSockets open
constexpr std::string_view kSocketProtocol = "previously-test";              // the protocol that route speaks
constexpr std::string_view kRfcKey = "dGhlIHNhbXBsZSBub25jZQ==";             // the key of RFC 6455 section 1.3
constexpr std::string_view kRfcAccept = "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=";      // the accept value RFC 6455 section 1.3 gives for it
constexpr std::string_view kAnotherPage = "http://elsewhere.example";        // the origin of a page that is not this machine's
constexpr std::string_view kNoOrigin;                                         // a handshake without `Origin`
constexpr std::size_t kSocketSlot = 1;                                        // the place of the rig's route sets the WebSocket's set takes: the machine's, which no connection test uses
constexpr unsigned kFrameText = 0x81U;                                        // the first byte of a whole text message
constexpr unsigned kFrameBinary = 0x82U;                                      // the first byte of a whole binary message
constexpr unsigned kFrameClose = 0x88U;                                       // the first byte of a close
constexpr unsigned kFramePing = 0x89U;                                        // the first byte of a ping
constexpr unsigned kFramePong = 0x8AU;                                        // the first byte of a pong
constexpr unsigned kMaskedBit = 0x80U;                                        // the bit of the second byte that says a browser's frame is masked
constexpr unsigned kLength16 = 126U;                                          // the length bits that say two bytes of length follow
constexpr std::size_t kShortLengthMax = 125;                                  // the longest length the second byte holds itself
constexpr unsigned kByteShift = 8U;                                           // the bits of a byte
constexpr unsigned kLowByte = 0xFFU;                                          // the bits of the lower byte
constexpr std::array<unsigned char, 4> kMask{0x11U, 0x22U, 0x33U, 0x44U};      // the mask of the tests' browser frames
constexpr std::size_t kLongMessageBytes = 300;                                // a message whose length takes two bytes, and a text above `http::kWebSocketTextBytesMax`

/**
 * @brief The head of a frame up to its payload, without a mask.
 * @param first The first byte: FIN and the opcode.
 * @param size The payload's bytes, at most `0xFFFF`.
 * @param masked Whether the mask bit is set.
 * @return The bytes.
 */
std::string FrameHead(unsigned first, std::size_t size, bool masked) {
  const unsigned mask_bit = masked ? kMaskedBit : 0U;
  std::string head(1, static_cast<char>(first));
  if (size <= kShortLengthMax) {
    head += static_cast<char>(mask_bit | static_cast<unsigned>(size));
    return head;
  }
  head += static_cast<char>(mask_bit | kLength16);
  head += static_cast<char>((size >> kByteShift) & kLowByte);
  head += static_cast<char>(size & kLowByte);
  return head;
}

/** @brief A frame as a browser sends it, masked with `kMask`. @param first The first byte. @param payload The payload. @return The bytes. */
std::string ClientFrame(unsigned first, std::string_view payload) {
  std::string frame = FrameHead(first, payload.size(), true);
  for (const unsigned char byte : kMask) {
    frame += static_cast<char>(byte);
  }
  for (std::size_t place = 0; place < payload.size(); ++place) {
    frame += static_cast<char>(static_cast<unsigned char>(payload.at(place)) ^ kMask.at(place % kMask.size()));
  }
  return frame;
}

/** @brief A frame as the server sends it, not masked. @param first The first byte. @param payload The payload. @return The bytes. */
std::string ServerFrame(unsigned first, std::string_view payload) { return FrameHead(first, payload.size(), false) + std::string(payload); }

/** @brief The two bytes of a close code. @param code The code. @return Them, the higher first. */
std::string CodeBytes(std::uint16_t code) { return {static_cast<char>(code >> kByteShift), static_cast<char>(code & kLowByte)}; }

/** @brief A close frame of the server. @param code The code. @return Its bytes. */
std::string ServerClose(std::uint16_t code) { return ServerFrame(kFrameClose, CodeBytes(code)); }

/**
 * @brief A WebSocket's opening handshake for the tests' route.
 * @param origin The `Origin` header; none if empty.
 * @param key The `Sec-WebSocket-Key`.
 * @return The request.
 */
std::string Handshake(std::string_view origin = prvsly::admin::kRigOwnPage, std::string_view key = kRfcKey) {
  std::string extra = "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + std::string(key) +
                      "\r\nSec-WebSocket-Protocol: " + std::string(kSocketProtocol) + "\r\n";
  if (!origin.empty()) {
    extra += "Origin: " + std::string(origin) + "\r\n";
  }
  return Get(kSocketPath, extra);
}

/** @brief One message a channel took. */
struct TakenMessage {
  WebSocketOpcode kind = WebSocketOpcode::kBinary;  ///< Text or binary; binary by default.
  std::string payload;                              ///< Its bytes; empty by default.
};

/** @brief A channel that keeps what it takes and sends what the test queues. */
class ScriptedChannel final : public WebSocketChannel {
public:
  /**
   * @brief Keeps a message, unless the test says the channel is full.
   * @param kind Text or binary.
   * @param payload The bytes.
   * @param now The time, which the channel does not keep.
   * @return `false` while `full`, `true` otherwise.
   */
  [[nodiscard]] bool Take(WebSocketOpcode kind, std::span<const char> payload, double now) override {
    static_cast<void>(now);
    ++offers;
    if (full) {
      return false;
    }
    taken.push_back({.kind = kind, .payload = std::string(payload.data(), payload.size())});
    return true;
  }

  /**
   * @brief Hands out the first queued message, and the close once the queue is through.
   * @param now The time, which the channel does not keep.
   * @param out Where the message goes.
   * @return Its bytes and, after the last one, `close_code`.
   */
  [[nodiscard]] ChannelOutput Next(double now, std::span<char> out) override {
    static_cast<void>(now);
    ChannelOutput output{};
    if (!queued.empty()) {
      const std::string message = queued.front();
      queued.erase(queued.begin());
      std::ranges::copy(message, out.begin());
      output.bytes = message.size();
    }
    if (queued.empty()) {
      output.close_code = std::exchange(close_code, 0);
    }
    return output;
  }

  /** @brief Counts the end of the channel's connection. */
  void Ended() override { ++endings; }

  std::vector<TakenMessage> taken;  ///< The messages taken, in order; none at the start.
  std::vector<std::string> queued;  ///< The messages `Next()` hands out, in order; none at the start.
  bool full = false;                ///< Whether `Take()` refuses for want of room; `false` at the start.
  std::uint16_t close_code = 0;     ///< The code `Next()` closes with once `queued` is through; `0`, staying open, at the start.
  unsigned offers = 0;              ///< The calls to `Take()`; `0` at the start.
  unsigned endings = 0;             ///< The calls to `Ended()`; `0` at the start.
};

/** @brief The route that opens the tests' WebSocket, as a set of its own. */
class SocketRoutes final : public Routes {
public:
  /**
   * @brief Which route the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET` of `kSocketPath`, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(Method method, std::string_view path) const override {
    return method == Method::kGet && path == kSocketPath ? RouteAccess::kPublic : RouteAccess::kNone;
  }

  /** @brief Opens the WebSocket, or refuses it as `AdmitWebSocket()` does. @param request The request. @param answer Where the answer goes. */
  void Handle(const Request &request, Answer &answer) override {
    if (const std::optional<WebSocketAccept> accept = AdmitWebSocket(request, answer, kSocketProtocol)) {
      answer.OpenWebSocket(channel, *accept, kSocketProtocol);
    }
  }

  ScriptedChannel channel;  ///< The channel every WebSocket of the route opens.
};

/** @brief A connection whose frame has the WebSocket's route. */
struct SocketLine {
  SocketRoutes sockets;  ///< The route, before the connection so it outlives it.
  Line line;             ///< The connection.

  /** @brief A connection accepted at `kStart`, its frame given the route. */
  SocketLine() { line.rig.route_sets.at(kSocketSlot) = &sockets; }

  /** @brief Sends a handshake and takes its answer. @param request The handshake. @return The answer. */
  Reply Open(std::string_view request = Handshake()) { return line.Ask(request); }

  /** @brief The channel. @return It. */
  ScriptedChannel &Channel() { return sockets.channel; }
};

void TestAWebSocketOpensWithA101() {
  SocketLine socket;
  const Reply reply = socket.Open();
  Check(reply.status == prvsly::http::kStatusSwitchingProtocols && reply.HeadHas("\r\nUpgrade: websocket") && reply.HeadHas("\r\nConnection: Upgrade") &&
            reply.HeadHas("\r\nSec-WebSocket-Accept: " + std::string(kRfcAccept)) && reply.HeadHas("\r\nSec-WebSocket-Protocol: " + std::string(kSocketProtocol)),
        kName, "a handshake from the page itself is answered 101 with the accept value of its key and the protocol");
  Check(!reply.HeadHas("\r\nContent-Length:") && !reply.HeadHas("\r\nContent-Type:") && !reply.closing && reply.body.empty(), kName, "with no body, no length and no Connection: close");
  Check(socket.line.link->State() == ConnectionState::kWebSocket && !socket.line.link->Done() && !socket.line.link->Expired(kForever), kName,
        "and the connection stays open without a deadline");
  Check(socket.line.log.lines.size() == 1 && socket.line.log.lines.at(0) == "10.0.0.7 GET /api/test/socket 101", kName, "the handshake is logged");
}

void TestAWebSocketIsRefusedToAnotherPage() {
  SocketLine without;
  const Reply missing = without.Open(Handshake(kNoOrigin));
  Check(missing.status == 403 && TextOf(missing.body, "reason") == prvsly::admin::kReasonAnotherOrigin, kName, "a handshake without Origin is refused 403");
  SocketLine other;
  const Reply elsewhere = other.Open(Handshake(kAnotherPage));
  Check(elsewhere.status == 403 && TextOf(elsewhere.body, "reason") == prvsly::admin::kReasonAnotherOrigin, kName, "so is one from another page");
  SocketLine broken;
  const Reply bad_key = broken.Open(Handshake(prvsly::admin::kRigOwnPage, "short"));
  Check(bad_key.status == 400 && TextOf(bad_key.body, "reason") == prvsly::admin::kReasonUnreadable, kName, "a handshake with a key that is no key is refused 400");
  Check(broken.line.link->State() == ConnectionState::kIdle && broken.line.Ask(Get("/api/health")).status == kStatusOk, kName, "and a refused handshake leaves an ordinary connection");
  broken.line.link.reset();
  Check(broken.Channel().endings == 0 && broken.Channel().offers == 0, kName, "whose end tells no channel");
}

void TestMessagesReachTheChannel() {
  SocketLine socket;
  (void)socket.Open();
  (void)socket.line.Feed(ClientFrame(kFrameText, "hello") + ClientFrame(kFrameBinary, std::string_view("\x01\x00\x02", 3)), kStart);
  const std::vector<TakenMessage> &taken = socket.Channel().taken;
  Check(taken.size() == 2 && taken.at(0).kind == WebSocketOpcode::kText && taken.at(0).payload == "hello" && taken.at(1).kind == WebSocketOpcode::kBinary &&
            taken.at(1).payload == std::string_view("\x01\x00\x02", 3),
        kName, "a text and a binary message reach the channel in order, unmasked");
  const std::string long_frame = ClientFrame(kFrameBinary, std::string(kLongMessageBytes, 'z'));
  for (std::size_t at = 0; at + 1 < long_frame.size(); ++at) {
    (void)socket.line.Feed(long_frame.substr(at, 1), kStart);
  }
  Check(taken.size() == 2 && socket.line.link->Pending().empty(), kName, "a message that arrives byte by byte waits until it is whole");
  (void)socket.line.Feed(long_frame.substr(long_frame.size() - 1), kStart);
  Check(taken.size() == 3 && taken.at(2).payload == std::string(kLongMessageBytes, 'z') && socket.line.link->State() == ConnectionState::kWebSocket, kName,
        "and then reaches the channel whole");
}

void TestAMessageWaitsForRoom() {
  SocketLine socket;
  (void)socket.Open();
  socket.Channel().full = true;
  (void)socket.line.Feed(ClientFrame(kFrameText, "one") + ClientFrame(kFramePing, "p") + ClientFrame(kFrameText, "two"), kStart);
  Check(socket.Channel().taken.empty() && socket.Channel().offers == 1 && socket.line.link->Pending().empty(), kName,
        "a message the channel has no room for waits, and nothing after it is read, not even a ping");
  socket.line.link->Pump(kStart);
  Check(socket.Channel().taken.empty() && socket.Channel().offers == 2, kName, "it is offered again at the next step");
  socket.Channel().full = false;
  socket.line.link->Pump(kStart);
  Check(socket.Channel().taken.size() == 1 && socket.Channel().taken.at(0).payload == "one" && socket.line.Waiting() == ServerFrame(kFramePong, "p"), kName,
        "once there is room it is taken, and the ping behind it is answered");
  (void)socket.line.Take(kStart);
  Check(socket.Channel().taken.size() == 2 && socket.Channel().taken.at(1).payload == "two", kName, "and once the pong is out the next message follows");
}

void TestTheChannelsBytesGoOutAsBinaryFrames() {
  SocketLine socket;
  (void)socket.Open();
  socket.line.link->Pump(kStart);
  Check(socket.line.link->Pending().empty() && socket.line.link->State() == ConnectionState::kWebSocket, kName, "a channel with nothing sends nothing");
  socket.Channel().queued = {"hello", std::string(kLongMessageBytes, 'y')};
  socket.line.link->Pump(kStart);
  Check(socket.line.Waiting() == ServerFrame(kFrameBinary, "hello") && socket.line.link->State() == ConnectionState::kWriting, kName,
        "what the channel has goes out as one binary frame");
  Check(!socket.line.link->Expired(kStart + kWriteSeconds - kJustBefore) && socket.line.link->Expired(kStart + kWriteSeconds + kJustAfter), kName,
        "under the write deadline");
  socket.line.link->Pump(kStart);
  Check(socket.line.Waiting() == ServerFrame(kFrameBinary, "hello"), kName, "and no message is taken from the channel while one waits");
  (void)socket.line.Take(kStart);
  socket.line.link->Pump(kStart);
  Check(socket.line.Take(kStart) == ServerFrame(kFrameBinary, std::string(kLongMessageBytes, 'y')) && socket.line.link->State() == ConnectionState::kWebSocket &&
            !socket.line.link->Expired(kForever),
        kName, "a longer message names its length in two bytes, and then the connection waits without a deadline");
}

void TestAPingGetsAPong() {
  SocketLine socket;
  (void)socket.Open();
  (void)socket.line.Feed(ClientFrame(kFramePing, "are you there"), kStart);
  Check(socket.line.Waiting() == ServerFrame(kFramePong, "are you there") && socket.Channel().taken.empty(), kName, "a ping is answered with a pong of the same bytes, past the channel");
  (void)socket.line.Take(kStart);
  (void)socket.line.Feed(ClientFrame(kFramePong, "here"), kStart);
  Check(socket.line.link->Pending().empty() && socket.Channel().taken.empty() && socket.line.link->State() == ConnectionState::kWebSocket, kName,
        "a pong of the browser is taken and answers nothing");
}

void TestACloseIsAnswered() {
  SocketLine socket;
  (void)socket.Open();
  (void)socket.line.Feed(ClientFrame(kFrameClose, CodeBytes(prvsly::http::kCloseNormal)), kStart);
  Check(socket.line.Waiting() == ServerClose(prvsly::http::kCloseNormal) && !socket.line.link->Done(), kName, "a close is answered with a close of its code");
  (void)socket.line.Take(kStart);
  Check(socket.line.link->Done() && socket.line.Feed("more", kStart) == 0, kName, "and the connection ends once it is out");
  SocketLine bare;
  (void)bare.Open();
  (void)bare.line.Feed(ClientFrame(kFrameClose, {}), kStart);
  Check(bare.line.Take(kStart) == ServerFrame(kFrameClose, {}) && bare.line.link->Done(), kName, "a close without a code is answered without one");
}

void TestABrokenFrameCloses() {
  SocketLine unmasked;
  (void)unmasked.Open();
  (void)unmasked.line.Feed(ServerFrame(kFrameText, "a"), kStart);
  Check(unmasked.line.Take(kStart) == ServerClose(prvsly::http::kCloseProtocolError) && unmasked.line.link->Done() && unmasked.Channel().taken.empty(), kName,
        "a frame that is not masked closes the connection with 1002");
  SocketLine large;
  (void)large.Open();
  (void)large.line.Feed(ClientFrame(kFrameText, std::string(kLongMessageBytes, 'a')).substr(0, 4), kStart);
  Check(large.line.Take(kStart) == ServerClose(prvsly::http::kCloseTooBig) && large.line.link->Done(), kName,
        "a text above its limit closes it with 1009 as soon as its head names the length");
}

void TestTheChannelCloses() {
  SocketLine socket;
  (void)socket.Open();
  socket.Channel().queued = {"bye"};
  socket.Channel().close_code = prvsly::http::kCloseGoingAway;
  socket.line.link->Pump(kStart);
  Check(socket.line.Waiting() == ServerFrame(kFrameBinary, "bye") + ServerClose(prvsly::http::kCloseGoingAway) && !socket.line.link->Done(), kName,
        "a channel that closes has its last message sent, then a close of its code");
  (void)socket.line.Take(kStart);
  Check(socket.line.link->Done() && socket.line.Feed(ClientFrame(kFrameText, "late"), kStart) == 0 && socket.Channel().taken.empty(), kName,
        "and the connection ends, reading nothing more");
}

void TestTheEndOfAConnectionEndsItsChannel() {
  SocketLine socket;
  (void)socket.Open();
  Check(socket.Channel().endings == 0, kName, "a channel goes on while its connection does");
  socket.line.link.reset();
  Check(socket.Channel().endings == 1, kName, "the end of the connection is told to its channel once");
  SocketLine unsent;
  (void)unsent.line.Feed(Handshake(), kStart);
  Check(!unsent.line.link->Pending().empty(), kName, "the 101 may still wait");
  unsent.line.link.reset();
  Check(unsent.Channel().endings == 1, kName, "and the end is told all the same");
  SocketLine plain;
  (void)plain.line.Ask(Get("/api/health"));
  plain.line.link.reset();
  Check(plain.Channel().endings == 0, kName, "a connection that opened no WebSocket tells no channel");
}

void TestFramesWithTheHandshakeWaitForThe101() {
  SocketLine socket;
  (void)socket.line.Feed(Handshake() + ClientFrame(kFrameText, "early"), kStart);
  Check(socket.Channel().taken.empty() && ReadReply(socket.line.Waiting()).status == prvsly::http::kStatusSwitchingProtocols, kName,
        "a frame that came with the handshake is not read while the 101 waits");
  socket.line.link->Sent(kFewBytes, kStart);
  Check(socket.Channel().taken.empty(), kName, "nor while part of it waits");
  (void)socket.line.Take(kStart);
  Check(socket.Channel().taken.size() == 1 && socket.Channel().taken.at(0).payload == "early", kName, "and reaches the channel once the 101 is out");
}

void TestTheLastRequestMayOpenAWebSocket() {
  SocketLine socket;
  for (unsigned request = 1; request < kRequestsMax; ++request) {
    (void)socket.line.Ask(Get("/api/health"));
  }
  const Reply reply = socket.Open();
  Check(reply.status == prvsly::http::kStatusSwitchingProtocols && !reply.closing && !socket.line.link->Done() && socket.line.link->State() == ConnectionState::kWebSocket, kName,
        "a WebSocket opened by the last request the connection answers stays open like any other");
}

}  // namespace

int main() {
  TestAnAnswerAfterAWholeRequest();
  TestKeepAlive();
  TestARequestInPieces();
  TestTwoRequestsAtOnce();
  TestTheAnswerWaitsToBeSent();
  TestABodyThatComesLater();
  TestNoBodyIsLeftBehind();
  TestABodyAboveTheLimitIsNotRead();
  TestABodyAtTheLimitIsRead();
  TestABodyAboveTheLimitGoesToASink();
  TestASmallBodyGoesToASinkAndTheNextRequestFollows();
  TestTheBodyDeadlineOfASinkRunsFromTheLastByte();
  TestAConnectionThatEndsBeforeTheBodyTellsTheSink();
  TestAHeadThatIsRefused();
  TestTheConnectionEndsWhenTheClientSaysSo();
  TestAnAnswerThatClosesStopsTheReading();
  TestTheHundredthRequestEnds();
  TestTheIdleDeadline();
  TestTheHeaderDeadline();
  TestOtherDeadlines();
  TestTheBodyDeadline();
  TestACountAboveTheRoomIsCut();
  TestTheWriteDeadline();
  TestTheLog();
  TestTheLogHoldsNoSecret();
  TestABodyFromASourceGoesOutInPieces();
  TestAPieceSentInPartsIsNotRepeated();
  TestAnAnswerAfterABigBodyWaitsForIt();
  TestTheWriteDeadlineRunsFromTheLastPiece();
  TestABodyOfNoBytes();
  TestNotModifiedKeepsTheConnection();
  TestASourceThatStopsEndsTheConnection();
  TestAClosingAnswerWithASourceEndsAfterTheLastPiece();
  TestAStreamStaysOpenAfterItsHead();
  TestAnEventGoesOutWhenItIsDue();
  TestEventsGoOutInOrder();
  TestAPumpWhileBytesWaitTakesNoEvent();
  TestAnEventSentInPartsKeepsItsRest();
  TestTheWriteDeadlineEndsAStalledStream();
  TestAStreamWaitsForItsNextEventWithoutEnd();
  TestBytesWhileStreamingAreDropped();
  TestTheLastRequestMayOpenAStream();
  TestTheEndOfAConnectionEndsItsStream();
  TestAConnectionWithoutAStreamTakesNoEvent();
  TestAWebSocketOpensWithA101();
  TestAWebSocketIsRefusedToAnotherPage();
  TestMessagesReachTheChannel();
  TestAMessageWaitsForRoom();
  TestTheChannelsBytesGoOutAsBinaryFrames();
  TestAPingGetsAPong();
  TestACloseIsAnswered();
  TestABrokenFrameCloses();
  TestTheChannelCloses();
  TestTheEndOfAConnectionEndsItsChannel();
  TestFramesWithTheHandshakeWaitForThe101();
  TestTheLastRequestMayOpenAWebSocket();
  return prvsly::test::Finish();
}
