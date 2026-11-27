/**
 * @file connection.hpp
 * @brief One client connection of the admin, as a state machine over the bytes that go in and out.
 *
 * The machine takes the bytes received, cuts requests out of them, has the
 * `Frame` answer each one, and holds the answer's bytes until they are sent.
 * It reads no socket and has no clock: the caller reads into `Space()`, hands
 * the count to `Received()`, sends `Pending()`, reports what it sent, and
 * passes the time with every call. That keeps keep-alive, pipelining, the
 * body that is read or left unread, and the deadlines testable on the host,
 * and lets the same tests run against a server built on it.
 *
 * A connection answers its requests one at a time: while an answer is waiting
 * to be sent, or waits for a long job (`Answer::Await()`), the next request
 * waits in the receive buffer. A request whose answer waits for a job is kept
 * until the job is done; `Pump()` asks at every step of the server, with no
 * deadline meanwhile, since the job bounds its own time. The server answers
 * the other connections all the while. A body that comes from a
 * `BodySource` is read into the same buffer in pieces, each when the one
 * before it is sent, and given back (`BodySource::Release()`) once it is read
 * whole, cannot be read on, or the connection ends.
 *
 * A request's body larger than `kBodyBytesMax` is not waited for: the request
 * is handed over once its head is whole (`BodyFollows()`). If its route leaves
 * the answer to a sink (`Answer::TakeBody()`), the connection gives the sink
 * the body's bytes as they arrive, keeping only the head in the buffer, and
 * has it write the answer once the body is whole. The body deadline then runs
 * from the last byte that arrived, since such a body may take longer than
 * `kBodySeconds` as a whole. A connection that ends first tells the sink
 * (`BodySink::Abandon()`).
 *
 * A connection ends after an answer that says so (`Connection: close`, a
 * refused head, a body that follows its head), after `kRequestsMax` requests,
 * or when a deadline passes. An answer that ends before all of it is out,
 * because the peer took none of it for `kWriteSeconds`, the send broke, or
 * its body's source gave out, gets a line in the log that says how many of
 * its bytes went (`ReportCut()`).
 *
 * An answer that opens an `EventStream` is the last one: after its head the
 * connection streams. It drops what the browser sends, has no deadline while
 * it waits for an event, and sends each event `Pump()` takes from the stream
 * like an answer, with the write deadline. It ends only when the server closes
 * it, and then tells the stream when it is destroyed.
 *
 * An answer that opens a WebSocket (`Answer::OpenWebSocket()`) is the last
 * one too: after its `101` the bytes the browser sends are frames, not
 * requests. The connection reads them one at a time from the receive buffer,
 * which holds the largest frame whole, hands each text or binary message to
 * the channel, answers a ping with a pong and a close with a close, and closes
 * with the code of a frame that breaks the protocol or a limit. A message the
 * channel has no room for yet stays in the buffer with everything after it, so
 * the browser's sending waits as the socket fills. `Pump()` sends what the
 * channel has as one binary frame each, with the write deadline. While the
 * connection waits for either side no deadline runs. It ends when either side
 * closes, and then tells the channel when it is destroyed.
 *
 * A test build's profiler records each request as a step
 * (`host/profiler.hpp`): from the request being whole to its answer being
 * out, which for a stream is its head, and at the latest to the connection's
 * end.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_CONNECTION_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_CONNECTION_HPP_

#include "interface/admin-access/source_address.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/event_stream.hpp"
#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/request_log.hpp"
#include "interface/admin-frame/websocket_channel.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/websocket_frame.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The bytes a connection receives into: `73728`, a head of at most `kHeadBytesMax` and a body of at most `kBodyBytesMax`.
inline constexpr std::size_t kReceiveBytesMax = http::kHeadBytesMax + kBodyBytesMax;

/// The bytes of one answer's body: `2048`. A route that writes more answers `500`.
inline constexpr std::size_t kAnswerBodyBytesMax = 2048;

/**
 * @brief The bytes of the answer being sent: `65536`.
 *
 * `Answer::Write()` writes an answer into it, an event of a stream is written
 * into it, and a `BodySource` is read into it piece by piece. A step of the
 * server hands the socket what waits here, in calls a `SendPace` sizes
 * (`send_pace.hpp`), so a large body takes one step per piece. The size is what
 * a Pi's TCP socket queues before it reports no room to send
 * (`kSocketQueueBytes` in `send_pace.hpp`), so one step gives the socket as much
 * as it takes.
 */
inline constexpr std::size_t kWireBytesMax = std::size_t{64} * 1024;

static_assert(kAnswerHeadBytesMax + kAnswerBodyBytesMax <= kWireBytesMax, "an answer Answer::Write() writes goes out through the wire whole");
static_assert(kEventBytesMax <= kWireBytesMax, "an event of a stream goes out through the wire whole");
static_assert(http::kWebSocketFrameBytesMax <= kReceiveBytesMax, "the largest frame a browser may send fits the receive buffer whole");
static_assert(2 * http::kWebSocketFrameBytesMax <= kWireBytesMax, "a channel's message and the close after it go out through the wire whole");

/// The seconds a request's head may take from its first byte: `10`.
inline constexpr double kHeaderSeconds = 10.0;

/// The seconds a request's body may take from the end of its head: `30`. For a body a sink takes as it arrives (`Answer::TakeBody()`), the seconds between two of its bytes.
inline constexpr double kBodySeconds = 30.0;

/// The seconds a connection may stay silent between two requests: `5`.
inline constexpr double kIdleSeconds = 5.0;

/**
 * @brief The seconds a client has for its next request: to begin it, and to send its head whole.
 *
 * The defaults are the admin's on every machine. `admin_server_test` gives its
 * admin shorter ones, so it sees both close a connection on real sockets
 * without waiting the fifteen seconds of the defaults.
 */
struct RequestDeadlines {
  double idle = kIdleSeconds;    ///< The seconds a connection may stay silent between two requests; `kIdleSeconds` by default.
  double head = kHeaderSeconds;  ///< The seconds a request's head may take from its first byte; `kHeaderSeconds` by default.
};

/// The seconds the peer may leave an answer unreceived without taking any of it: `10`.
inline constexpr double kWriteSeconds = 10.0;

/// The cause in the line for an answer cut short (`Connection::ReportCut()`) when the peer took none of it for `kWriteSeconds`: `the client took nothing within the write deadline`.
inline constexpr std::string_view kCutByDeadline = "the client took nothing within the write deadline";

/// The cause in the line for an answer cut short when the socket reported the send as broken: `the send broke`.
inline constexpr std::string_view kCutBySend = "the send broke";

/// The cause in the line for an answer cut short when its body's source gave no more bytes before its size (`BodySource::Read()`): `the body could not be read on`.
inline constexpr std::string_view kCutBySource = "the body could not be read on";

static_assert(kCutByDeadline.size() <= kCutCauseBytesMax && kCutBySend.size() <= kCutCauseBytesMax && kCutBySource.size() <= kCutCauseBytesMax, "every cause is written whole");

/// The seconds a stream may wait for its next event: without end (`infinity`), since an event comes when it is due and not when the browser asks.
inline constexpr double kNoDeadline = std::numeric_limits<double>::infinity();

/// The requests one connection answers before it ends: `100`.
inline constexpr unsigned kRequestsMax = 100;

/** @brief Where the lines of the log go. */
class LogSink {
public:
  LogSink() = default;
  LogSink(const LogSink &) = delete;
  LogSink &operator=(const LogSink &) = delete;
  LogSink(LogSink &&) = delete;
  LogSink &operator=(LogSink &&) = delete;
  virtual ~LogSink() = default;

  /**
   * @brief Writes one line to the log.
   * @param line The text without its line end; it is only valid during the call.
   */
  virtual void Write(std::string_view line) = 0;
};

/** @brief What a connection is waiting for. */
enum class ConnectionState : std::uint8_t {
  kIdle,       ///< No byte of a request yet, so the idle deadline runs; the state of a connection when it starts.
  kHead,       ///< Part of a head is received, so the header deadline runs.
  kBody,       ///< A head is whole and its body is not, so the body deadline runs: from the end of the head, or from the last byte for a body a sink takes as it arrives.
  kWriting,    ///< An answer or an event of a stream waits to be sent, so the write deadline runs.
  kStreaming,  ///< The head of a stream is sent and no event waits, so no deadline runs; the connection is busy, not idle, for as long as it streams.
  kAwaiting,   ///< A request's answer waits for a long job (`LateAnswer`), so no deadline runs; the connection is busy, not idle, until the job is done.
  kWebSocket,  ///< The `101` of a WebSocket is sent and no frame waits to be sent, so no deadline runs; the connection is busy, not idle, until the WebSocket closes.
};

/** @brief One connection: the bytes in, the requests cut out of them, the answers, and the deadlines. */
class Connection {
public:
  /**
   * @brief A connection that was just accepted.
   * @param frame The frame that answers its requests; it outlives the connection.
   * @param log Where its log lines go; it outlives the connection.
   * @param source The address the client connected from.
   * @param now The time in seconds, from any steady clock the caller keeps.
   * @param lane The lane a test build's profiler records the connection's requests in (`prvsly::profiler::Mark::AdminRequest`): the connection's slot in the server, so the requests of two connections that overlap stay apart. `0` by default, for a connection on its own.
   * @param deadlines The idle and head deadlines; the admin's, `RequestDeadlines{}`, by default.
   */
  Connection(Frame &frame, LogSink &log, SourceAddress source, double now, std::uint8_t lane = 0, RequestDeadlines deadlines = {});
  Connection(const Connection &) = delete;
  Connection &operator=(const Connection &) = delete;
  Connection(Connection &&) = delete;
  Connection &operator=(Connection &&) = delete;

  /** @brief Tells the stream or the WebSocket channel of the connection, if an answer opened one, that the connection has ended (`EventStream::Ended()`, `WebSocketChannel::Ended()`), once, tells a late answer it still waited for that nobody takes it (`LateAnswer::Dropped()`), once, tells a sink whose body was not whole yet that it ends here (`BodySink::Abandon()`), once, and gives back a body it was still sending (`BodySource::Release()`). */
  ~Connection();

  /**
   * @brief Where the next bytes received go.
   * @return The free part of the receive buffer; empty if it is full or the connection ends. While the connection streams it is the whole buffer, since what arrives is dropped.
   */
  [[nodiscard]] std::span<char> Space();

  /**
   * @brief Takes the bytes just received into `Space()`, and answers the requests they complete.
   * @param count How many bytes were written into `Space()`, at most its size.
   * @param now The time in seconds.
   *
   * Once an answer has opened a stream, the bytes are dropped: they are never
   * answered, and they never fill the buffer. While a sink takes a body, the
   * bytes of the body go to it. Once an answer has opened a WebSocket, the
   * bytes are frames, read once the `101` and every frame before them are
   * sent.
   */
  void Received(std::size_t count, double now);

  /**
   * @brief Takes the next event that is due from the stream into `Pending()`, the late answer once its job is done, or what a WebSocket channel has, and starts the write deadline for it.
   * @param now The time in seconds, which the stream or the channel decides by.
   *
   * Does nothing unless the connection is `kStreaming`, `kAwaiting` or
   * `kWebSocket`: before a stream or a WebSocket is opened, while its head, an
   * event or a frame still waits to be sent, while no answer waits for a job,
   * and once the connection is done. For a WebSocket it first hands the
   * channel again a message it had no room for. The server calls it at every
   * step.
   */
  void Pump(double now);

  /**
   * @brief The bytes of the answer not yet sent.
   * @return The rest of the answer; empty if none waits.
   */
  [[nodiscard]] std::span<const char> Pending() const;

  /**
   * @brief Takes note of bytes sent, and goes on with the next request if the answer is out.
   * @param count How many bytes of `Pending()` were sent, at most its size; more ends the answer all the same.
   * @param now The time in seconds.
   *
   * When the answer's body comes from a source, the next piece of it is read
   * into `Pending()` as soon as the one before is out. A source that cannot
   * read on ends the connection after what was sent. Once the head of a
   * stream or one of its events is out, the connection goes back to
   * `kStreaming` and waits for `Pump()`. Once the `101` of a WebSocket or one
   * of its frames is out, the connection goes back to `kWebSocket` and reads
   * the frames the browser sent meanwhile.
   */
  void Sent(std::size_t count, double now);

  /**
   * @brief Whether the connection ends and everything is sent.
   * @return `true` once the closing answer is out, or the connection was refused; the caller closes the socket.
   */
  [[nodiscard]] bool Done() const;

  /**
   * @brief What the answer being sent asks of the machine.
   * @return The action an answer delivered asked for (`Answer::RequestPower()`), which is the connection's last answer; none by default. The server has the machine act once the connection is done.
   */
  [[nodiscard]] std::optional<PowerAction> PowerRequested() const { return m_oPower; }

  /**
   * @brief Whether the deadline of the state the connection is in has passed.
   * @param now The time in seconds.
   * @return `true` if the caller closes the socket; never while the connection is `kStreaming`, `kAwaiting` or `kWebSocket`, which have no deadline (`kNoDeadline`).
   */
  [[nodiscard]] bool Expired(double now) const;

  /**
   * @brief What the connection waits for.
   * @return The state; `kIdle` by default.
   */
  [[nodiscard]] ConnectionState State() const { return m_State; }

  /**
   * @brief Logs that the answer being sent ends before all of it is out, with how much of it went (`WriteCutLine()`).
   * @param cause Why it ends: `kCutByDeadline`, `kCutBySend` or `kCutBySource`.
   *
   * Writes nothing while no answer is being sent, once all of it is out, and
   * for a stream, whose events carry no length. The server calls it before it
   * closes a connection whose deadline passed or whose send broke; the
   * connection calls it when the body's source gives out.
   */
  void ReportCut(std::string_view cause) const;

private:
  /**
   * @brief Answers the requests the buffer holds, one at a time, until one is incomplete, an answer waits to be sent, or an answer waits for a job.
   * @param now The time in seconds.
   */
  void Advance(double now);

  /**
   * @brief Writes the late answer into the output once its job is done, as `Deliver()` writes any other, and lets go of the request it answers; does nothing while the job runs.
   * @param now The time in seconds.
   */
  void AnswerLate(double now);

  /**
   * @brief Gives the sink the bytes of the body that have arrived behind the kept head, up to the body's end, and has it write the answer once the body is whole.
   * @param now The time in seconds, from which the body deadline runs again when a byte arrived.
   */
  void FeedSink(double now);

  /**
   * @brief Writes the sink's answer into the output, as `Deliver()` writes any other, and lets go of the head it kept.
   * @param now The time in seconds.
   */
  void AnswerSink(double now);

  /**
   * @brief Moves to a state and starts its deadline.
   * @param state The state.
   * @param seconds The seconds its deadline allows.
   * @param now The time in seconds.
   */
  void Enter(ConnectionState state, double seconds, double now);

  /**
   * @brief Writes an answer into the output, logs it, takes the stream it opens if it opens one, and starts the write deadline.
   * @param answer The answer.
   * @param head The head of the request it answers; a default head for one that could not be read.
   * @param readable Whether the head was read, so its route may be logged.
   * @param now The time in seconds.
   */
  void Deliver(const Answer &answer, const http::RequestHead &head, bool readable, double now);

  /**
   * @brief Reads the frames of a WebSocket the receive buffer holds, one at a time, until one is incomplete, the channel has no room for a message, a frame waits to be sent, or the connection ends.
   * @param now The time in seconds.
   */
  void Decode(double now);

  /**
   * @brief Writes a frame of the WebSocket the wire already holds out, and starts the write deadline.
   * @param size The frame's bytes at the start of the wire; `0` sends nothing and ends the connection, since a frame that does not fit leaves the browser nothing to read on.
   * @param now The time in seconds.
   */
  void SendFrame(std::size_t size, double now);

  /**
   * @brief Closes the WebSocket: writes the server's close frame and ends the connection once it is out.
   * @param code The code, such as `http::kCloseProtocolError`; `0` for a close without one.
   * @param now The time in seconds.
   */
  void CloseWith(std::uint16_t code, double now);

  /**
   * @brief Drops the first bytes of the receive buffer.
   * @param count How many.
   */
  void Consume(std::size_t count);

  /** @brief Reads the next piece of the answer's source into the free room of the wire; drops the source when it is read whole or cannot read on, and then ends the connection if it could not. */
  void TopUp();

  /** @brief Gives the answer's source back (`BodySource::Release()`) and holds none; does nothing while none is held. */
  void DropSource();

  /** @brief A request is whole and gets its answer now, so the step a test build's profiler records begins (`prvsly::profiler::Mark::AdminRequest`, in the connection's lane). */
  void BeginRequest();

  /** @brief The answer is out, a stream's head is out, or the connection goes, so the step ends. Does nothing while no request is being answered, as after an event of a stream. */
  void EndRequest();

  Frame *m_pFrame;                                 ///< Answers the requests; never null.
  LogSink *m_pLog;                                 ///< Takes the log lines; never null.
  SourceAddress m_Source = 0;                      ///< Where the connection came from.
  std::array<char, kReceiveBytesMax> m_Received{}; ///< The bytes received and not yet consumed.
  std::size_t m_nReceived = 0;                     ///< How many of them there are; `0` by default.
  std::array<char, kWireBytesMax> m_Wire{};        ///< The answer being sent.
  std::size_t m_nWire = 0;                         ///< How many bytes the answer has; `0` when none waits.
  std::size_t m_nSent = 0;                         ///< How many of them are sent; `0` when none waits.
  const BodySource *m_pSource = nullptr;           ///< The body still to be read into the wire; `nullptr` when the answer has none or it is read whole.
  EventStream *m_pStream = nullptr;                ///< The stream an answer opened, which the connection streams from to its end; `nullptr` until one does, which is the default.
  WebSocketChannel *m_pChannel = nullptr;          ///< The channel of the WebSocket an answer opened, which the connection carries to its end; `nullptr` until one does, which is the default.
  std::array<char, http::kWebSocketBinaryBytesMax> m_Payload{};  ///< A frame's payload: the browser's, unmasked, or the channel's, before it is framed into the wire; empty at the start.
  std::size_t m_nSourceRead = 0;                   ///< How many bytes of the source are read into the wire so far; `0` by default.
  std::uint64_t m_nAnswerBytes = 0;                ///< The bytes of the answer last delivered, head and body, as its head promised them; `0` before the first, which is the default. `ReportCut()` reads it.
  std::uint64_t m_nAnswerSent = 0;                 ///< How many of them are sent; `0` by default. Once it reaches `m_nAnswerBytes` the answer is out and `ReportCut()` writes nothing.
  std::array<char, kLogRouteBytesMax + 1> m_AnswerRoute{};  ///< The start of the route of the request that answer answers, one byte longer than a line keeps, so a longer route is still written cut; zeros by default.
  std::size_t m_nAnswerRoute = 0;                  ///< How many bytes of it are kept; `0` by default.
  http::Method m_AnswerMethod = http::Method::kGet;  ///< The method of that request; `kGet` by default.
  int m_nAnswerStatus = 0;                         ///< The status of that answer; `0` by default.
  LateAnswer *m_pLate = nullptr;                   ///< The late answer the kept request waits for; `nullptr` while none waits, which is the default.
  std::size_t m_nLateBytes = 0;                    ///< The bytes of the kept request, head and body, at the start of the receive buffer; `0` while none is kept, which is the default.
  bool m_bLateCloses = false;                      ///< Whether the connection ends after the late answer, as the request or the frame asked before the answer was left to the job; `false` by default.
  BodySink *m_pSink = nullptr;                     ///< The sink that takes the body of the request being read; `nullptr` while none does, which is the default.
  std::uint64_t m_nSinkLeft = 0;                   ///< The bytes of that body still to come; `0` while no sink takes one, which is the default.
  std::size_t m_nSinkHead = 0;                     ///< The bytes of that request's head, kept at the start of the receive buffer for the log; `0` while no sink takes a body, which is the default.
  bool m_bSinkCloses = false;                      ///< Whether the connection ends after the sink's answer, as the request or the frame asked before the answer was left to the sink; `false` by default.
  ConnectionState m_State = ConnectionState::kIdle;  ///< What the connection waits for; `kIdle` by default.
  double m_dDeadline = 0.0;                        ///< The time the state's deadline ends, in seconds.
  unsigned m_nRequests = 0;                        ///< The requests answered so far; `0` by default.
  bool m_bEnding = false;                          ///< Whether the connection ends after the answer being sent; `false` by default.
  std::uint8_t m_nLane = 0;                        ///< The lane its requests are recorded in, from the constructor; `0` by default.
  RequestDeadlines m_Deadlines{};                  ///< The idle and head deadlines, from the constructor; the admin's by default.
  bool m_bAnswering = false;                       ///< Whether a request is whole and its answer is not out yet, which is the step `BeginRequest()` begins and `EndRequest()` ends; `false` by default.
  std::optional<PowerAction> m_oPower{};           ///< What the answer being sent asks of the machine; none by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_CONNECTION_HPP_
