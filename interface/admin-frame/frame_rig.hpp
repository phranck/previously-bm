/**
 * @file frame_rig.hpp
 * @brief What the tests of the frame, the connection, the server and the routes set up: a frame with everything behind it, a few routes of its own, a stream of events from a script, a request as it goes over the wire and sent through the frame, and a reader for the bytes of an answer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_FRAME_RIG_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_FRAME_RIG_HPP_

#include "core/numbers/whole_number.hpp"
#include "interface/admin-access/memory_password_file.hpp"
#include "interface/admin-access/source_address.hpp"
#include "interface/admin-frame/body_sink.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/event_stream.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/machine_routes.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/server_events.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// The time the rig's sessions are opened at, in seconds: `1000`.
inline constexpr double kRigNow = 1000.0;

/// The bytes a body of the rig's JSON helpers may take: `512`.
inline constexpr std::size_t kRigBodyBytes = 512;

/// The `Set-Cookie` field up to the session's value.
inline constexpr std::string_view kRigCookieField = "Set-Cookie: previously_session=";

/// The blank line that ends the head of an answer.
inline constexpr std::string_view kRigHeadEnd = "\r\n\r\n";

/// Where the status stands in an answer: after `HTTP/1.1 `.
inline constexpr std::size_t kRigStatusOffset = 9;

/// The digits of a status.
inline constexpr std::size_t kRigStatusDigits = 3;

/**
 * The cost the rig's password hashes at: `crypto::kScryptLeastCost`, the
 * cheapest scrypt takes. The tests over the rig test the frame and its
 * routes, which hash a password only on their way to something else; at the
 * shipped cost (`crypto::ScryptCost{}`, 16 MiB) the hashes are about 90% of
 * the time `frame_test` and `connection_test` run. `password_test.cpp`,
 * `stored_hash_test.cpp` and `scrypt_test.cpp` test the hash at the shipped
 * cost.
 */
inline constexpr crypto::ScryptCost kRigScryptCost = crypto::kScryptLeastCost;

/** @brief The working memory the rig's hash needs at `kRigScryptCost`, made once. @return The memory. */
inline std::vector<std::uint8_t> &Workspace() {
  static std::vector<std::uint8_t> workspace(prvsly::crypto::ScryptWorkspaceBytes(kRigScryptCost));
  return workspace;
}

/// The route of a body larger than the connection's wire, which goes out in pieces.
inline constexpr std::string_view kRigPathBig = "/files/big";

/// The route of a body of no bytes.
inline constexpr std::string_view kRigPathEmpty = "/files/empty";

/// The route of a file the browser already holds.
inline constexpr std::string_view kRigPathSame = "/files/same";

/// The route of a body whose source stops reading before its size.
inline constexpr std::string_view kRigPathBroken = "/files/broken";

/// The route that needs a session, for `GET` and for `POST`.
inline constexpr std::string_view kRigPathSecret = "/api/test/secret";

/// The route that opens the rig's stream of events, for `GET` and without a session.
inline constexpr std::string_view kRigPathStream = "/api/test/stream";

/// The route whose body the rig's sink takes as it arrives (`RecordingSink`), for `POST` and without a session, whatever the body's size.
inline constexpr std::string_view kRigPathSink = "/api/test/sink";

/// The pieces of the wire (`kWireBytesMax`) the big body fills whole: `3`. With its head in the first piece and its last bytes in a piece of their own, it goes out in four, which the tests of an answer in pieces count on.
inline constexpr std::size_t kRigBigWholePieces = 3;

/// The bytes of the big body after its whole pieces: `16384`, a quarter of the wire.
inline constexpr std::size_t kRigBigRestBytes = 16384;

/// The bytes of the big body: `212992`, `kRigBigWholePieces` pieces of the wire and `kRigBigRestBytes`.
inline constexpr std::size_t kRigBigBytes = (kRigBigWholePieces * kWireBytesMax) + kRigBigRestBytes;

/// The bytes the broken source gives before it stops: `100`.
inline constexpr std::size_t kRigBrokenReadable = 100;

/// The bytes the broken source says it has: `5000`.
inline constexpr std::size_t kRigBrokenBytes = 5000;

/// The value of the `ETag` the rig's files carry.
inline constexpr std::string_view kRigEtag = "\"v1\"";

/// The byte at a place of the big body: the place modulo this prime, so a piece that is cut or repeated shows.
inline constexpr std::size_t kRigPattern = 251;

/**
 * @brief Whether a body is the rig's big body, cut nowhere and repeated nowhere.
 * @param body The body of a reply.
 * @return `true` if it has `kRigBigBytes` bytes and each is its place modulo `kRigPattern`; `false` otherwise.
 */
inline bool IsTheBigBody(std::string_view body) {
  if (body.size() != kRigBigBytes) {
    return false;
  }
  for (std::size_t place = 0; place < body.size(); ++place) {
    if (static_cast<std::uint8_t>(body.at(place)) != place % kRigPattern) {
      return false;
    }
  }
  return true;
}

/// A source that says it has more bytes than it gives.
class BrokenBody final : public BodySource {
public:
  /** @brief The size it claims. @return `kRigBrokenBytes`. */
  [[nodiscard]] std::size_t Size() const override { return kRigBrokenBytes; }

  /**
   * @brief Gives the first `kRigBrokenReadable` bytes and nothing after them.
   * @param offset Where the piece starts.
   * @param out Where it goes.
   * @return The bytes written; `0` from `kRigBrokenReadable` on.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override {
    if (offset >= kRigBrokenReadable) {
      return 0;
    }
    const std::size_t count = std::min(out.size(), kRigBrokenReadable - offset);
    std::ranges::fill_n(out.begin(), static_cast<std::ptrdiff_t>(count), 'b');
    return count;
  }
};

/** @brief A sink that keeps the body it takes and counts how it was called. */
struct RecordingSink final : public BodySink {
  std::string taken;      ///< The bytes taken, in order; empty at the start.
  unsigned pieces = 0;    ///< The calls to `Take()`; `0` at the start.
  unsigned finishes = 0;  ///< The calls to `Finish()`; `0` at the start.
  unsigned abandons = 0;  ///< The calls to `Abandon()`; `0` at the start.

  /** @brief Keeps bytes of the body. @param bytes The bytes. */
  void Take(std::span<const char> bytes) override {
    taken.append(bytes.data(), bytes.size());
    ++pieces;
  }

  /** @brief Answers `{"ok":true}`. @param answer Where the answer goes. */
  void Finish(Answer &answer) override {
    ++finishes;
    answer.Succeed();
  }

  /** @brief Counts the end of a connection before the body was whole. */
  void Abandon() override { ++abandons; }
};

/** @brief The routes the tests of the frame and the connection add to the frame. */
class RigRoutes final : public Routes {
public:
  /** @brief A set of routes whose big body is made. */
  RigRoutes() : m_Big(kRigBigBytes), m_BigSource(m_Big), m_EmptySource(std::span<const std::uint8_t>{}) {
    for (std::size_t place = 0; place < m_Big.size(); ++place) {
      m_Big.at(place) = static_cast<std::uint8_t>(place % kRigPattern);
    }
  }

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for the files and for `POST` of the sink's route, `kSession` for the secret route with `GET` or `POST`, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override {
    if (method == http::Method::kGet && (path == kRigPathBig || path == kRigPathEmpty || path == kRigPathSame || path == kRigPathBroken)) {
      return RouteAccess::kPublic;
    }
    if (method == http::Method::kPost && path == kRigPathSink) {
      return RouteAccess::kPublic;
    }
    return path == kRigPathSecret ? RouteAccess::kSession : RouteAccess::kNone;
  }

  /**
   * @brief Whether a route takes a body that follows its head unread.
   * @param method The method.
   * @param path The path.
   * @return `true` for `POST` of the sink's route; `false` otherwise.
   */
  [[nodiscard]] bool TakesBody(http::Method method, std::string_view path) const override { return method == http::Method::kPost && path == kRigPathSink; }

  /**
   * @brief The sink the sink's route leaves its answers to.
   * @return It, to read what it took.
   */
  [[nodiscard]] RecordingSink &Sink() { return m_Sink; }

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override {
    const std::string_view path = request.head->path;
    ++m_nHandled;
    if (path == kRigPathBig) {
      answer.SetSource(m_BigSource, "application/octet-stream");
      answer.SetCacheControl("no-cache");
      (void)answer.AddField("ETag", kRigEtag);
    } else if (path == kRigPathEmpty) {
      answer.SetSource(m_EmptySource, "text/plain");
    } else if (path == kRigPathSame) {
      answer.NotModified();
      (void)answer.AddField("ETag", kRigEtag);
    } else if (path == kRigPathBroken) {
      answer.SetSource(m_Broken, "application/octet-stream");
    } else if (path == kRigPathSink) {
      answer.TakeBody(m_Sink);
    } else {
      answer.Succeed();
    }
  }

  /** @brief Counts a step of the server. @param now The time in seconds, which the set does not keep. */
  void Tick(double now) override {
    static_cast<void>(now);
    ++m_nTicks;
  }

  /**
   * @brief How many requests the set answered.
   * @return The count; `0` at the start.
   */
  [[nodiscard]] unsigned Handled() const { return m_nHandled; }

  /**
   * @brief How many times the set was told the time.
   * @return The calls to `Tick()`; `0` at the start.
   */
  [[nodiscard]] unsigned Ticks() const { return m_nTicks; }

private:
  std::vector<std::uint8_t> m_Big;  ///< The big body's bytes.
  BytesBody m_BigSource;            ///< The big body, as a source.
  BytesBody m_EmptySource;          ///< A body of no bytes.
  BrokenBody m_Broken;              ///< A source that stops early.
  RecordingSink m_Sink;             ///< The sink the sink's route leaves its answers to.
  unsigned m_nHandled = 0;          ///< The requests answered; `0` at the start.
  unsigned m_nTicks = 0;            ///< The calls to `Tick()`; `0` at the start.
};

/** @brief One event of a scripted stream. */
struct ScriptedEvent {
  double due = 0.0;  ///< The time in seconds from which it is sent; `0` by default.
  std::string kind;  ///< Its kind, a name without a line end; empty by default.
  std::string data;  ///< Its data, one line; empty by default.
};

/**
 * @brief The bytes of a scripted event, as a stream sends it.
 * @param event The event.
 * @return `event: <kind>`, `data: <data>` and a blank line; empty if they do not fit `kEventBytesMax`.
 */
inline std::string EventText(const ScriptedEvent &event) {
  std::array<char, kEventBytesMax> bytes{};
  return {bytes.data(), http::WriteEvent(event.kind, event.data, bytes)};
}

/** @brief A stream that sends the events of a script, in order, each once its time has come. */
class ScriptedStream final : public EventStream {
public:
  /** @brief Adds an event after the ones the script has. @param event The event. */
  void Add(const ScriptedEvent &event) { m_Script.push_back(event); }

  /**
   * @brief Writes the next event of the script if it is due.
   * @param now The time in seconds.
   * @param out Where it goes.
   * @return Its bytes; `0` if the script is through or its next event is not due yet.
   */
  [[nodiscard]] std::size_t Next(double now, std::span<char> out) override {
    ++m_nAsked;
    if (m_nNext >= m_Script.size() || now < m_Script.at(m_nNext).due) {
      return 0;
    }
    const ScriptedEvent &event = m_Script.at(m_nNext);
    ++m_nNext;
    return http::WriteEvent(event.kind, event.data, out);
  }

  /** @brief Counts the end of the stream's connection. */
  void Ended() override { ++m_nEndings; }

  /**
   * @brief How many times the stream was asked for an event.
   * @return The calls to `Next()`, due or not; `0` at the start.
   */
  [[nodiscard]] unsigned Asked() const { return m_nAsked; }

  /**
   * @brief How many times the stream's connection ended.
   * @return The calls to `Ended()`; `0` at the start.
   */
  [[nodiscard]] unsigned Endings() const { return m_nEndings; }

private:
  std::vector<ScriptedEvent> m_Script;  ///< The events, in the order they are sent; none by default.
  std::size_t m_nNext = 0;              ///< Where the next event to send stands in the script; `0` at the start.
  unsigned m_nAsked = 0;                ///< The calls to `Next()`; `0` at the start.
  unsigned m_nEndings = 0;              ///< The calls to `Ended()`; `0` at the start.
};

/** @brief The route that opens the rig's stream, as a set of its own. */
class StreamRoutes final : public Routes {
public:
  /**
   * @brief Which route the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET` of the stream's route, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override {
    return method == http::Method::kGet && path == kRigPathStream ? RouteAccess::kPublic : RouteAccess::kNone;
  }

  /** @brief Opens the stream. @param answer Where the answer goes. */
  void Handle(const Request & /*request*/, Answer &answer) override { answer.OpenStream(m_Stream); }

  /** @brief Counts a step of the server. @param now The time in seconds, which the set does not keep. */
  void Tick(double now) override {
    static_cast<void>(now);
    ++m_nTicks;
  }

  /**
   * @brief The stream the route opens.
   * @return It, to add events to and to read its counts from.
   */
  [[nodiscard]] ScriptedStream &Stream() { return m_Stream; }

  /**
   * @brief How many times the set was told the time.
   * @return The calls to `Tick()`; `0` at the start.
   */
  [[nodiscard]] unsigned Ticks() const { return m_nTicks; }

private:
  ScriptedStream m_Stream;  ///< The stream every request for the route opens; an empty script at the start.
  unsigned m_nTicks = 0;    ///< The calls to `Tick()`; `0` at the start.
};

/** @brief How a rig is set up. */
struct RigOptions {
  RandomMode random = RandomMode::kWorking;  ///< How the source of randomness behaves; working by default.
  bool has_password = true;                  ///< Whether the machine has anything to keep a password with; `true` by default.
  unsigned allowed = kWrongAttempts;         ///< The wrong answers a source gets; the default of the admin.
};

/** @brief A frame with everything behind it. */
struct Rig {
  FixedPlatform platform;      ///< The machine.
  MemoryPasswordFile file;     ///< The password file; absent at the start.
  Password password;           ///< The password over the file.
  Sessions sessions;           ///< The signed-in browsers.
  Attempts attempts;           ///< The wrong answers by source.
  RigRoutes routes;            ///< The routes the frame is given besides its own.
  MachineRoutes machine{platform};  ///< The routes about the machine.
  StreamRoutes streams;        ///< The route that opens a stream.
  std::array<Routes *, 3> route_sets{&routes, &machine, &streams};  ///< The sets the frame asks after its own routes.
  std::optional<Frame> frame;  ///< The frame, made once the platform is set up.

  /** @brief A rig. @param options How it is set up. */
  explicit Rig(const RigOptions &options = {}) : password(file, Workspace(), nullptr, kRigScryptCost), attempts(options.allowed, kWrongWindowSeconds) {
    platform.SetRandom(options.random);
    frame.emplace(platform, options.has_password ? &password : nullptr, sessions, attempts, route_sets);
  }

  /** @brief Gives the machine a password without going through a request. @param text The password. */
  void Claim(std::string_view text) {
    const std::array<std::uint8_t, kSaltBytes> salt{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    (void)password.Set(text, salt);
  }

  /** @brief Opens a session without going through a request. @return Its identifier as the cookie carries it. */
  std::string OpenSession() {
    std::array<std::uint8_t, kSessionBytes> random{};
    (void)platform.FillRandom(random);
    const SessionId session = sessions.Open(random, kRigNow);
    return {session.data(), session.size()};
  }
};

/** @brief What an answer's bytes say. */
struct Reply {
  int status = 0;        ///< The status.
  std::string head;      ///< The head without the blank line.
  std::string body;      ///< The body.
  bool closing = false;  ///< Whether the connection ends after it.

  /** @brief The session the answer set. @return Its identifier; empty if the answer set none or took it away. */
  [[nodiscard]] std::string Session() const {
    const std::size_t at = head.find(kRigCookieField);
    if (at == std::string::npos) {
      return {};
    }
    return head.substr(at + kRigCookieField.size(), head.find(';', at) - at - kRigCookieField.size());
  }

  /** @brief Whether the head holds a text. @param text What to look for. @return `true` if it does. */
  [[nodiscard]] bool HeadHas(std::string_view text) const { return head.find(text) != std::string::npos; }
};

/**
 * @brief Reads the bytes of one answer.
 * @param bytes The head and the body, nothing after them.
 * @return The status, the head, the body, and whether the head says `Connection: close`; status `0` and nothing else if @p bytes holds no whole head.
 */
inline Reply ReadReply(std::string_view bytes) {
  Reply reply;
  const std::size_t head_end = bytes.find(kRigHeadEnd);
  if (head_end == std::string_view::npos) {
    return reply;
  }
  reply.status = prvsly::WholeNumber<int>(bytes.substr(kRigStatusOffset, kRigStatusDigits)).value_or(0);
  reply.head = std::string(bytes.substr(0, head_end));
  reply.body = std::string(bytes.substr(head_end + kRigHeadEnd.size()));
  reply.closing = reply.HeadHas("Connection: close");
  return reply;
}

/// The `Host` header of a request to this machine's own page: `localhost:8810`, a name a `FixedPlatform` answers to.
inline constexpr std::string_view kRigHost = "localhost:8810";

/// The `Origin` header of a request from this machine's own page: `http://localhost:8810`.
inline constexpr std::string_view kRigOwnPage = "http://localhost:8810";

/// Where a rig's request comes from unless it says otherwise: `1`, a source no test has stopped yet.
inline constexpr SourceAddress kRigSource = 1;

/// The method of a request that reads: `GET`, the method a `RigRequest` has by default.
inline constexpr std::string_view kRigMethodGet = "GET";

/// The method of a request that changes something: `POST`, which always declares the length of its body.
inline constexpr std::string_view kRigMethodPost = "POST";

/// The route a `RigRequest` asks for by default: `/api/health`, which every frame answers without a session.
inline constexpr std::string_view kRigPathHealth = "/api/health";

/** @brief A request as it goes over the wire, before the parser reads it. */
struct RigRequest {
  std::string method{kRigMethodGet};    ///< The method: `kRigMethodGet` by default, or `kRigMethodPost`, which declares the body's length, or any other the parser reads.
  std::string target{kRigPathHealth};   ///< The path and a query; `kRigPathHealth` by default.
  std::string host{kRigHost};           ///< The `Host` header; `kRigHost`, this machine's own page, by default.
  std::string origin;                   ///< The `Origin` header; none if empty, which is the default.
  std::string cookie;                   ///< The `Cookie` header, as `CookieOf()` makes it; none if empty, which is the default.
  std::string extra_headers;            ///< Additional complete header lines, each ended by CRLF; none by default.
  std::string body;                     ///< The body handed over with the head; empty by default.
  std::string declared_length;          ///< The `Content-Length` to declare, any text; if empty, the default, the body's size for a `POST` and none for any other method.
  SourceAddress source = kRigSource;    ///< Where it comes from; `kRigSource` by default.
  double now = kRigNow;                 ///< The clock in seconds; `kRigNow` by default.
};

/**
 * @brief A `GET` from a browser without a session.
 * @param target The path and a query.
 * @param host The `Host` header; `kRigHost`, this machine's own page, by default.
 * @param origin The `Origin` header; none if empty, which is the default.
 * @return The request, the rest of it as `RigRequest` has it by default.
 */
inline RigRequest RigGet(std::string_view target, std::string_view host = kRigHost, std::string_view origin = {}) {
  RigRequest request;
  request.target = std::string(target);
  request.host = std::string(host);
  request.origin = std::string(origin);
  return request;
}

/**
 * @brief A `POST` from this machine's own page.
 * @param target The path and a query.
 * @param body The body; empty, which declares a length of `0`, by default.
 * @param cookie The `Cookie` header, as `CookieOf()` makes it; none if empty, which is the default.
 * @return The request, its origin `kRigOwnPage` and the rest of it as `RigRequest` has it by default.
 */
inline RigRequest RigPost(std::string_view target, std::string_view body = {}, std::string_view cookie = {}) {
  RigRequest request;
  request.method = std::string(kRigMethodPost);
  request.target = std::string(target);
  request.origin = std::string(kRigOwnPage);
  request.cookie = std::string(cookie);
  request.body = std::string(body);
  return request;
}

/**
 * @brief The head of a request as it goes over the wire.
 * @param request The request.
 * @return The request line, `Host`, `extra_headers`, then `Origin`, `Cookie` and `Content-Length` where the request has them, and the blank line; the body is not part of it.
 */
inline std::string RequestText(const RigRequest &request) {
  std::string raw = request.method + " " + request.target + " HTTP/1.1\r\nHost: " + request.host + "\r\n";
  raw += request.extra_headers;
  if (!request.origin.empty()) {
    raw += "Origin: " + request.origin + "\r\n";
  }
  if (!request.cookie.empty()) {
    raw += "Cookie: " + request.cookie + "\r\n";
  }
  if (request.method == kRigMethodPost || !request.declared_length.empty()) {
    raw += "Content-Length: " + (request.declared_length.empty() ? std::to_string(request.body.size()) : request.declared_length) + "\r\n";
  }
  return raw + "\r\n";
}

/** @brief What a request sent through the frame was answered with. */
struct RigSent {
  bool parsed = false;            ///< Whether the parser read the request's head whole; `false` by default. The frame answers either way.
  Reply reply;                    ///< The answer's bytes, read back; `closing` is whether the answer ends the connection (`Answer::Closing()`).
  std::string source_body;        ///< The bytes of a body read piece by piece, as far as its source gives them; empty for any other answer, which is the default.
  EventStream *stream = nullptr;  ///< The stream the answer opened; `nullptr` for any other answer, which is the default.
  std::optional<PowerAction> power{};  ///< What the answer asks the machine to do once it is out (`Answer::PowerRequested()`); none for an answer that asks nothing, which is the default.
};

/**
 * @brief Sends a request through the rig's frame, as the connection hands one over: gives a sink the answer is left to the body and takes its answer, and gives a body read piece by piece back once it is read, as the connection does.
 * @param rig The rig.
 * @param request The request.
 * @return Whether its head was read, the answer's bytes, the body of a source, the stream it opened, and what it asks the machine to do.
 */
inline RigSent SendThrough(Rig &rig, const RigRequest &request) {
  const std::string raw = RequestText(request);
  http::RequestHead head;
  RigSent sent;
  sent.parsed = http::ParseRequestHead(raw, head).state == http::HeadState::kComplete;
  std::array<char, kAnswerBodyBytesMax> body_buffer{};
  Answer handled(body_buffer);
  // A body that follows its head is not handed over with it, as the connection does not wait for it.
  const std::string_view handed = sent.parsed && BodyFollows(head) ? std::string_view{} : std::string_view(request.body);
  rig.frame->Handle(Request{.head = &head, .body = handed, .source = request.source, .now = request.now}, handled);
  std::array<char, kAnswerBodyBytesMax> sink_buffer{};
  Answer from_sink(sink_buffer);
  if (BodySink *sink = handled.Sink()) {
    // As the connection gives the sink the body and has it write the answer once the body is whole.
    sink->Take(std::span<const char>(request.body.data(), request.body.size()));
    if (handled.Closing()) {
      from_sink.CloseConnection();
    }
    sink->Finish(from_sink);
  }
  const Answer &answer = handled.Sink() != nullptr ? from_sink : handled;
  std::array<char, kWireBytesMax> out{};
  sent.reply = ReadReply({out.data(), answer.Write(out)});
  sent.reply.closing = answer.Closing();
  sent.stream = answer.Stream();
  sent.power = answer.PowerRequested();
  if (const BodySource *source = answer.Source()) {
    sent.source_body.resize(source->Size());
    std::size_t read = 0;
    while (read < sent.source_body.size()) {
      const std::size_t piece = source->Read(read, std::span<char>(sent.source_body).subspan(read));
      if (piece == 0) {
        break;
      }
      read += piece;
    }
    sent.source_body.resize(read);
    source->Release();  // as the connection gives a body back once it is read
  }
  return sent;
}

/** @brief Where the lines of the log of `TwoDownloadsAtOnce()`'s connections go: nowhere. */
class DroppedLog final : public LogSink {
public:
  /** @brief Drops a line. @param line The line. */
  void Write(std::string_view line) override { static_cast<void>(line); }
};

/** @brief The lines of a log, kept. */
class CollectedLog final : public LogSink {
public:
  /** @brief Keeps a line. @param line The line. */
  void Write(std::string_view line) override { lines.emplace_back(line); }

  std::vector<std::string> lines;  ///< The lines written, in order; none by default.
};

/**
 * @brief Puts bytes into a connection as far as there is room, as the socket's reading would.
 * @param link The connection.
 * @param bytes The bytes.
 * @param now The time in seconds.
 * @return How many bytes the connection took; fewer than @p bytes holds where its room ends.
 */
inline std::size_t FeedBytes(Connection &link, std::string_view bytes, double now) {
  const std::span<char> room = link.Space();
  const std::size_t count = std::min(room.size(), bytes.size());
  std::copy_n(bytes.begin(), count, room.begin());
  link.Received(count, now);
  return count;
}

/**
 * @brief Hands a request to a connection, as the socket's reading would.
 * @param link The connection, idle.
 * @param request The request, its body sent with its head.
 */
inline void FeedRequest(Connection &link, const RigRequest &request) { static_cast<void>(FeedBytes(link, RequestText(request) + request.body, request.now)); }

/**
 * @brief Takes what a connection has to send, as the socket's writing would.
 * @param link The connection.
 * @param now The time in seconds.
 * @param pieces How many pieces to take at most; `0` takes every piece until nothing waits.
 * @return The bytes taken.
 */
inline std::string TakePieces(Connection &link, double now, std::size_t pieces) {
  std::string bytes;
  for (std::size_t taken = 0; !link.Pending().empty() && (pieces == 0 || taken < pieces); ++taken) {
    const std::span<const char> waiting = link.Pending();
    bytes.append(waiting.data(), waiting.size());
    link.Sent(waiting.size(), now);
  }
  return bytes;
}

/**
 * @brief Two answers on two connections of one frame, interleaved: the first request is answered and the first piece of its answer sent, then the second is answered and sent whole, then the rest of the first.
 *
 * A body larger than two pieces of the wire (`kWireBytesMax`) is still being
 * read from its source while the second request is answered, so the first
 * answer shows whether its body held while another was made.
 *
 * @param frame The frame both connections hand their requests to.
 * @param first The request whose answer is sent around the other.
 * @param second The request answered and sent in between.
 * @return The answers to @p first and to @p second, as their bytes read back.
 */
inline std::array<Reply, 2> TwoAnswersAtOnce(Frame &frame, const RigRequest &first, const RigRequest &second) {
  DroppedLog log;
  const auto first_link = std::make_unique<Connection>(frame, log, first.source, first.now);
  const auto second_link = std::make_unique<Connection>(frame, log, second.source, second.now);
  FeedRequest(*first_link, first);
  std::string first_bytes = TakePieces(*first_link, first.now, 1);
  FeedRequest(*second_link, second);
  const std::string second_bytes = TakePieces(*second_link, second.now, 0);
  first_bytes += TakePieces(*first_link, first.now, 0);
  return {ReadReply(first_bytes), ReadReply(second_bytes)};
}

/** @brief The cookie header of a session. @param session The identifier. @return The header's value. */
inline std::string CookieOf(std::string_view session) { return "previously_session=" + std::string(session); }

/** @brief A body that carries a password. @param password The text. @return The JSON. */
inline std::string PasswordBody(std::string_view password) { return R"({"password":")" + std::string(password) + R"("})"; }

/**
 * @brief A body that claims a machine: a password and the code its screen shows.
 * @param password The text.
 * @param code The claim code, such as `Frame::ClaimCode()` gives it.
 * @return The JSON.
 */
inline std::string ClaimBody(std::string_view password, std::string_view code) {
  return R"({"password":")" + std::string(password) + R"(","code":")" + std::string(code) + R"("})";
}

/**
 * @brief The code a rig's machine shows while it is unclaimed.
 * @param rig The rig.
 * @return The code; empty if it shows none.
 */
inline std::string ShownCode(Rig &rig) { return std::string(rig.frame->ClaimCode().value_or(std::string_view{})); }

/** @brief A text member of a JSON body. @param body The JSON. @param key The member. @return Its text; empty if it is none. */
inline std::string TextOf(const std::string &body, std::string_view key) {
  json::Document document;
  std::array<char, kRigBodyBytes> buffer{};
  if (!document.Parse(body)) {
    return {};
  }
  const std::optional<json::Value> member = document.Root().Member(key);
  const std::optional<std::size_t> length = member ? member->Text(buffer) : std::nullopt;
  return length ? std::string(buffer.data(), *length) : std::string{};
}

/** @brief A boolean member of a JSON body. @param body The JSON. @param key The member. @return `true` only if it is `true`. */
inline bool TrueIn(const std::string &body, std::string_view key) {
  json::Document document;
  if (!document.Parse(body)) {
    return false;
  }
  const std::optional<json::Value> member = document.Root().Member(key);
  return member && member->GetKind() == json::Kind::kTrue;
}

/** @brief A whole-number member of a JSON body. @param body The JSON. @param key The member. @return Its value; `-1` if it is none. */
inline std::int64_t NumberIn(const std::string &body, std::string_view key) {
  json::Document document;
  if (!document.Parse(body)) {
    return -1;
  }
  const std::optional<json::Value> member = document.Root().Member(key);
  return member ? member->Integer().value_or(-1) : -1;
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_FRAME_RIG_HPP_
