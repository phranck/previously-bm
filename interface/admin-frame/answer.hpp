/**
 * @file answer.hpp
 * @brief One answer of the admin: its status, its body, its cookie, and its bytes.
 *
 * An answer is JSON unless a route gives it a `BodySource` and a content type,
 * or opens an `EventStream`, whose head has no length and whose events follow
 * for as long as the connection lasts, or leaves it to a `LateAnswer`, which
 * writes a fresh answer once a long job is done, or to a `BodySink`, which
 * takes the request's body as it arrives and writes a fresh answer once the
 * body is whole, or opens a WebSocket, whose `101` turns the connection over to
 * a `WebSocketChannel`. It says it must not be cached or sniffed unless a route
 * says otherwise, and names the reason when it refuses.
 * A route fills an answer; the connection asks it for the bytes. An answer
 * whose JSON body did not fit its buffer is replaced by a short internal error
 * that ends the connection, so no half-written JSON goes out. Pure, so
 * `answer_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_ANSWER_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_ANSWER_HPP_

#include "interface/admin-access/sessions.hpp"
#include "interface/admin-frame/body_sink.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/event_stream.hpp"
#include "interface/admin-frame/late_answer.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/websocket_channel.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-http/websocket_handshake.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The bytes the head of an answer takes at most: `1024`, the status line, the four fields every answer has and `kExtraFieldsMax` more.
inline constexpr std::size_t kAnswerHeadBytesMax = 1024;

/// The fields a route may add to an answer besides the ones every answer has: `4`.
inline constexpr std::size_t kExtraFieldsMax = 4;

/// The content type of a JSON body: `application/json; charset=utf-8`, every answer's unless a route gives it a `BodySource` of another type.
inline constexpr std::string_view kJsonContentType = "application/json; charset=utf-8";

/// The member of an answer's object that says whether the request worked: `"ok"`, `true` or `false`.
inline constexpr std::string_view kAnswerKeyOk = "ok";

/// The member that names what happened, one of the names in `reasons.hpp`: `"reason"`.
inline constexpr std::string_view kAnswerKeyReason = "reason";

/// What a session cookie does to the cookies the browser holds.
enum class CookieAction : std::uint8_t {
  kLeave,  ///< The browser's cookies stay as they are; the default.
  kSet,    ///< The browser keeps the session in `Answer::OpenSession()` for `kSessionSeconds`.
  kEnd,    ///< The browser drops its session cookie.
};

/** @brief The answer to one request. */
class Answer {
public:
  /**
   * @brief An empty answer: status `200` and no body yet.
   * @param body The buffer the body is written into, which the caller sizes for
   *        the largest body of its routes; it outlives the answer.
   */
  explicit Answer(std::span<char> body) : m_Body(body), m_BodyRoom(body) {}

  /**
   * @brief Refuses the request: the status, and a body that says why.
   *
   * Call it before anything is written to `Body()`; the body is
   * `{"ok":false,"reason":"<reason>"}`.
   *
   * @param status The status of the refusal, such as `403`.
   * @param reason One of the names in `reasons.hpp`.
   */
  void Refuse(int status, std::string_view reason);

  /** @brief Answers `200` with the body `{"ok":true}`; call it before anything is written to `Body()`. */
  void Succeed();

  /**
   * @brief Hands the browser a session.
   * @param session The identifier `Sessions::Open()` made.
   */
  void OpenSession(const SessionId &session);

  /** @brief Takes the session cookie away from the browser. */
  void EndSession();

  /** @brief Ends the connection after this answer, written as `Connection: close`. */
  void CloseConnection() { m_bClosing = true; }

  /**
   * @brief Asks for the machine to restart or switch off once this answer is out, and ends the connection after it.
   *
   * The server acts only after the answer is sent and the client has closed its end, or `kPowerPeerSeconds` have passed, so the client reads the answer before the machine goes down (`Server::Linger()`). Every route that restarts the machine or switches it off asks through this.
   *
   * @param action What the machine does then (`Platform::Power()`).
   */
  void RequestPower(PowerAction action) {
    m_oPower = action;
    m_bClosing = true;
  }

  /**
   * @brief Takes back a restart or power-off a route asked for, and refuses the request instead, whatever the route wrote.
   * @param status The status of the refusal, such as `409`.
   * @param reason One of the names in `reasons.hpp`.
   */
  void RefuseInstead(int status, std::string_view reason);

  /**
   * @brief What the machine is to do once this answer is out.
   * @return The action given to `RequestPower()`; none by default.
   */
  [[nodiscard]] std::optional<PowerAction> PowerRequested() const { return m_oPower; }

  /**
   * @brief Answers with a body that is read piece by piece instead of the JSON body.
   * @param source The body; it outlives the sending of the answer, which is why it is a thing of the program or the machine and not of the request.
   * @param content_type The body's content type, such as `text/html; charset=utf-8`; the view outlives `Write()`.
   */
  void SetSource(const BodySource &source, std::string_view content_type);

  /**
   * @brief Answers with a stream of events that stays open, in place of any other body.
   *
   * The answer is `200` with the content type `http::kEventStreamType`, no
   * `Content-Length` and `Connection: close`, since its body has no end the
   * head could name. Its bytes end with the line that sets the browser's wait
   * before it connects again (`http::kEventRetryMilliseconds`). A stream
   * takes the place of every other body: nothing written to `Body()`, no
   * source and no `304` is sent, before or after the call. The connection
   * sends the stream's events after the head, and ends only when the
   * stream's connection does.
   *
   * @param stream The events; the answer does not own it, and it outlives the connection, which calls `EventStream::Ended()` when it ends.
   */
  void OpenStream(EventStream &stream);

  /**
   * @brief Answers `101` and turns the connection into a WebSocket, in place of any other answer.
   *
   * The head names the upgrade (`Upgrade: websocket`, `Connection: Upgrade`),
   * proves the key was read (`Sec-WebSocket-Accept`) and names the protocol
   * picked (`Sec-WebSocket-Protocol`); it has no body, no length and none of
   * the fields a route adds with `AddField()`. Nothing written to `Body()`, no
   * source, no stream and no `304` is sent, before or after the call. After
   * the head the connection carries the channel's messages both ways, and ends
   * only when the WebSocket closes. Only a request `AdmitWebSocket()` let
   * through opens one.
   *
   * @param channel The messages; the answer does not own it, and it outlives the connection, which calls `WebSocketChannel::Ended()` when it ends.
   * @param accept The value `AdmitWebSocket()` gave.
   * @param protocol The protocol the route speaks, the one `AdmitWebSocket()` was asked for; the view outlives `Write()`.
   */
  void OpenWebSocket(WebSocketChannel &channel, const http::WebSocketAccept &accept, std::string_view protocol);

  /**
   * @brief The channel of the WebSocket the answer opens.
   * @return The channel given to `OpenWebSocket()`; `nullptr` for any answer that opens none, which is the default.
   */
  [[nodiscard]] WebSocketChannel *Channel() const { return m_pChannel; }

  /**
   * @brief Leaves the answer to a long job, which writes it once it is done, in place of this one.
   *
   * Nothing this answer holds goes out. The connection keeps the request,
   * answers no other request of its own meanwhile, has no deadline while it
   * waits, and asks the late answer at every step of the server whether it is
   * ready (`Connection::Pump()`); the server answers the other connections all
   * the while. Only whether the connection ends after it carries over to the
   * fresh answer the job writes.
   *
   * @param late The late answer; the answer does not own it, and it outlives the connection, which calls `LateAnswer::Dropped()` when it ends without having taken it.
   */
  void Await(LateAnswer &late) { m_pLate = &late; }

  /**
   * @brief The late answer this one is left to.
   * @return The one given to `Await()`; `nullptr` for an answer that is written now, which is the default.
   */
  [[nodiscard]] LateAnswer *Late() const { return m_pLate; }

  /**
   * @brief Leaves the answer to a sink that takes the request's body as it arrives, which writes it once the body is whole, in place of this one.
   *
   * The connection gives the sink every byte of the body: the ones it has
   * read already, and for a body that follows its head unread
   * (`BodyFollows()`), which only a route whose set takes such a body
   * (`Routes::TakesBody()`) is handed, each as it arrives, with the body
   * deadline running from the last byte that arrived. Then it has the sink
   * write the answer (`BodySink::Finish()`). Nothing this answer holds goes
   * out; only whether the connection ends after it carries over to the fresh
   * answer the sink writes.
   *
   * @param sink The sink; the answer does not own it, and it outlives the connection, which calls `BodySink::Abandon()` when it ends before the body is whole.
   */
  void TakeBody(BodySink &sink) { m_pSink = &sink; }

  /**
   * @brief The sink this answer is left to.
   * @return The one given to `TakeBody()`; `nullptr` for an answer that is written now, which is the default.
   */
  [[nodiscard]] BodySink *Sink() const { return m_pSink; }

  /**
   * @brief Answers `304`: the browser's copy is current, so there is no body and no content type.
   *
   * The fields that belong to the file, such as `ETag`, are added with `AddField()`.
   */
  void NotModified();

  /**
   * @brief Replaces the `Cache-Control` field, which is `no-store` by default.
   * @param value The field's value, such as `no-cache`; the view outlives `Write()`.
   */
  void SetCacheControl(std::string_view value) { m_CacheControl = value; }

  /**
   * @brief Adds a field after the ones every answer has.
   * @param name The field's name; the view outlives `Write()`.
   * @param value The field's value; the view outlives `Write()`.
   * @return `false` if `kExtraFieldsMax` fields are already added, and then nothing is added.
   */
  [[nodiscard]] bool AddField(std::string_view name, std::string_view value);

  /**
   * @brief The body that is read piece by piece.
   * @return The source set by `SetSource()`; `nullptr` for an answer with a JSON body, with none, with a stream, or with a WebSocket.
   */
  [[nodiscard]] const BodySource *Source() const { return m_pStream == nullptr && m_pChannel == nullptr ? m_pSource : nullptr; }

  /**
   * @brief The stream of events the answer opens.
   * @return The stream given to `OpenStream()`; `nullptr` for any answer that is no stream, which is the default.
   */
  [[nodiscard]] EventStream *Stream() const { return m_pStream; }

  /**
   * @brief The body, for a route that answers with more than `ok`.
   * @return The writer; the status is `200` unless the route set another one.
   */
  [[nodiscard]] json::Writer &Body() { return m_Body; }

  /**
   * @brief Sets the status of an answer a route writes the body of.
   * @param status The status, such as `200`.
   */
  void SetStatus(int status) { m_nStatus = status; }

  /**
   * @brief The status.
   * @return What it was set to; `kStatusOk` by default.
   */
  [[nodiscard]] int Status() const { return m_nStatus; }

  /**
   * @brief Names why the request did not go through, for an answer whose body the route writes itself, so the log carries the reason as it does for `Refuse()`.
   * @param reason One of the names the body carries as its `reason`; the view outlives the answer.
   */
  void NameReason(std::string_view reason) { m_Reason = reason; }

  /**
   * @brief Why the request was refused.
   * @return The reason given to `Refuse()` or `NameReason()`; empty for an answer that was not refused.
   */
  [[nodiscard]] std::string_view Reason() const { return m_Reason; }

  /**
   * @brief Whether the head says the connection ends after this answer (`Connection: close`).
   * @return `true` after `CloseConnection()`, `RequestPower()` or `OpenStream()`; `false` by default, and always for a WebSocket (`OpenWebSocket()`), whose connection stays open after the `101`. A stream's connection ends when the stream does, not after the head.
   */
  [[nodiscard]] bool Closing() const { return m_bClosing && m_pChannel == nullptr; }

  /**
   * @brief Writes the answer: its head and its JSON body.
   * @param out Where the bytes go.
   * @return The bytes written; `0` if they do not fit @p out. For an answer with
   *         a `BodySource` only the head is written, with the source's size as
   *         its length, and the connection reads the body from the source. For
   *         a stream the head without a length is written, and the line that
   *         sets the browser's wait before it connects again. For a WebSocket
   *         only the head of the `101` is written. A JSON body that
   *         did not fit its own buffer is written as the status `500` with
   *         `kReasonServerError`, and the connection ends.
   */
  [[nodiscard]] std::size_t Write(std::span<char> out) const;

private:
  json::Writer m_Body;                                ///< The body so far.
  std::span<char> m_BodyRoom;                         ///< The buffer the body is written into, from the constructor, for `RefuseInstead()`.
  int m_nStatus = http::kStatusOk;                    ///< The status; `200` by default.
  std::string_view m_Reason;                          ///< The reason of a refusal; empty by default.
  CookieAction m_Cookie = CookieAction::kLeave;       ///< What the cookie does; `kLeave` by default.
  SessionId m_Session{};                              ///< The session for `kSet`; zeros by default.
  bool m_bClosing = false;                            ///< Whether the connection ends after the answer; `false` by default.
  std::optional<PowerAction> m_oPower{};              ///< What the machine does once the answer is out; none by default.
  const BodySource *m_pSource = nullptr;              ///< The body that is read piece by piece; `nullptr` by default.
  EventStream *m_pStream = nullptr;                   ///< The stream of events the answer opens; `nullptr` for an answer that is no stream, which is the default.
  WebSocketChannel *m_pChannel = nullptr;             ///< The channel of the WebSocket the answer opens; `nullptr` for an answer that opens none, which is the default.
  http::WebSocketAccept m_Accept{};                   ///< The value of `Sec-WebSocket-Accept` for `m_pChannel`; zeros by default.
  std::string_view m_Protocol;                        ///< The value of `Sec-WebSocket-Protocol` for `m_pChannel`; empty by default.
  LateAnswer *m_pLate = nullptr;                      ///< The late answer this one is left to; `nullptr` for an answer written now, which is the default.
  BodySink *m_pSink = nullptr;                        ///< The sink this answer is left to; `nullptr` for an answer written now, which is the default.
  bool m_bBodyless = false;                           ///< Whether the answer is a `304`, which has no body and no content type; `false` by default.
  std::string_view m_ContentType;                     ///< The content type of a source's body; empty for the JSON body, which is the default.
  std::string_view m_CacheControl;                    ///< The value of `Cache-Control` set by `SetCacheControl()`; empty for `no-store`, which is the default.
  std::array<http::HeaderField, kExtraFieldsMax> m_Extra{};  ///< The fields added with `AddField()`; none by default.
  std::size_t m_nExtra = 0;                           ///< How many of them there are; `0` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_ANSWER_HPP_
