/**
 * @file answer.cpp
 * @brief The answer's bytes: see `answer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/answer.hpp"

#include "core/text/span_writer.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/server_events.hpp"

#include <algorithm>
#include <array>

namespace prvsly::admin {

namespace {

constexpr std::string_view kCacheControl = "no-store";                        ///< Every answer is about right now.
constexpr std::string_view kNoSniff = "nosniff";                              ///< A browser takes the content type as it is.
constexpr std::string_view kNameContentType = "Content-Type";                 ///< The field that names the body's type.
constexpr std::string_view kNameCacheControl = "Cache-Control";               ///< The field that forbids caching.
constexpr std::string_view kNameNoSniff = "X-Content-Type-Options";           ///< The field that forbids sniffing.
constexpr std::string_view kNameSetCookie = "Set-Cookie";                     ///< The field that sets the session cookie.
constexpr std::string_view kCookieScopeAndAge = "; Path=/; Max-Age=";         ///< After the cookie's value: for the whole site, and for as many seconds as follow.
constexpr std::string_view kCookieFlags = "; HttpOnly; SameSite=Strict";      ///< After its age: no script reads it, and no other site's request carries it.
constexpr std::size_t kCookieBytesMax = 160;                                  ///< Room for the name, a session's identifier and the attributes.
constexpr std::size_t kFieldsMax = 4 + kExtraFieldsMax;                       ///< Content type, cache control, no sniff, cookie, and the fields a route adds.
constexpr std::size_t kReplacementBytes = 64;                                 ///< Room for the body of the internal error.
constexpr std::size_t kRetryBytesMax = 32;                                    ///< Room for a stream's first line, `retry: `, at most ten digits and two line ends.
constexpr std::size_t kWebSocketFields = 4;                                   ///< The fields only a WebSocket's head has: `Upgrade`, `Connection`, `Sec-WebSocket-Accept` and `Sec-WebSocket-Protocol`.
static_assert(kWebSocketFields <= kExtraFieldsMax, "a WebSocket's head goes through the room for a route's fields");

/**
 * @brief Writes the body of a refusal.
 * @param body Where it goes.
 * @param reason One of the names in `reasons.hpp`.
 */
void WriteRefusal(json::Writer &body, std::string_view reason) {
  body.BeginObject();
  body.Key(kAnswerKeyOk);
  body.Bool(false);
  body.Key(kAnswerKeyReason);
  body.String(reason);
  body.EndObject();
}

/** @brief What goes into one answer's bytes. */
struct Parts {
  int status = http::kStatusOk;                    ///< The status; `200` by default.
  std::string_view content_type = kJsonContentType;  ///< The body's content type; JSON by default.
  std::string_view cache_control = kCacheControl;  ///< The value of `Cache-Control`; `no-store` by default.
  std::string_view body;                           ///< The body written after the head; empty by default.
  std::uint64_t length = 0;                        ///< The `Content-Length`, which is the size of `body` unless a source holds the body; `0` by default.
  std::string_view cookie;                         ///< The value of `Set-Cookie`; empty for none and by default.
  std::span<const http::HeaderField> extra;        ///< The fields a route added; none by default.
  bool closing = false;                            ///< Whether the connection ends; `false` by default.
  bool bodyless = false;                           ///< Whether the answer has no body at all, as a `304` and a `101` have, so no content type and no length are written; `false` by default.
  bool unbounded = false;                          ///< Whether the body has no end the head could name, as a stream's has, so no length is written; `false` by default.
};

/** @brief The fields of one head, in the order they are written. */
class FieldList {
public:
  /**
   * @brief Adds a field.
   * @param name The name.
   * @param value The value.
   */
  void Add(std::string_view name, std::string_view value) {
    if (m_nCount < m_Fields.size()) {
      m_Fields.at(m_nCount) = {.name = name, .value = value};
      ++m_nCount;
    }
  }

  /**
   * @brief The fields added.
   * @return Them, in order.
   */
  [[nodiscard]] std::span<const http::HeaderField> Fields() const { return std::span<const http::HeaderField>(m_Fields).first(m_nCount); }

private:
  std::array<http::HeaderField, kFieldsMax> m_Fields{};  ///< The fields; empty at the start.
  std::size_t m_nCount = 0;                              ///< How many there are; `0` at the start.
};

/**
 * @brief Writes the head and the body of an answer.
 * @param parts What goes in.
 * @param out Where it goes.
 * @return The bytes written; `0` if they do not fit @p out.
 */
std::size_t WriteParts(const Parts &parts, std::span<char> out) {
  FieldList fields;
  if (!parts.bodyless) {
    fields.Add(kNameContentType, parts.content_type);
  }
  fields.Add(kNameCacheControl, parts.cache_control);
  fields.Add(kNameNoSniff, kNoSniff);
  for (const http::HeaderField &field : parts.extra) {
    fields.Add(field.name, field.value);
  }
  if (!parts.cookie.empty()) {
    fields.Add(kNameSetCookie, parts.cookie);
  }
  const http::ResponseHead head{.status = parts.status, .fields = fields.Fields(), .content_length = parts.length, .closing = parts.closing, .with_length = !parts.bodyless && !parts.unbounded};
  std::array<char, kAnswerHeadBytesMax> head_bytes{};
  const std::size_t head_size = http::WriteResponseHead(head, head_bytes);
  if (head_size == 0 || head_size + parts.body.size() > out.size()) {
    return 0;
  }
  std::ranges::copy(std::string_view(head_bytes.data(), head_size), out.begin());
  std::ranges::copy(parts.body, out.begin() + static_cast<std::ptrdiff_t>(head_size));
  return head_size + parts.body.size();
}

}  // namespace

void Answer::Refuse(int status, std::string_view reason) {
  m_nStatus = status;
  m_Reason = reason;
  WriteRefusal(m_Body, reason);
}

void Answer::RefuseInstead(int status, std::string_view reason) {
  m_oPower.reset();
  m_Body = json::Writer(m_BodyRoom);
  Refuse(status, reason);
}

void Answer::Succeed() {
  m_Body.BeginObject();
  m_Body.Key(kAnswerKeyOk);
  m_Body.Bool(true);
  m_Body.EndObject();
}

void Answer::OpenSession(const SessionId &session) {
  m_Cookie = CookieAction::kSet;
  m_Session = session;
}

void Answer::EndSession() { m_Cookie = CookieAction::kEnd; }

void Answer::SetSource(const BodySource &source, std::string_view content_type) {
  m_pSource = &source;
  m_ContentType = content_type;
}

void Answer::OpenStream(EventStream &stream) {
  m_pStream = &stream;
  m_nStatus = http::kStatusOk;
  m_Reason = {};
  m_bClosing = true;
}

void Answer::OpenWebSocket(WebSocketChannel &channel, const http::WebSocketAccept &accept, std::string_view protocol) {
  m_pChannel = &channel;
  m_Accept = accept;
  m_Protocol = protocol;
  m_nStatus = http::kStatusSwitchingProtocols;
  m_Reason = {};
}

void Answer::NotModified() {
  m_nStatus = http::kStatusNotModified;
  m_bBodyless = true;
}

bool Answer::AddField(std::string_view name, std::string_view value) {
  if (m_nExtra >= m_Extra.size()) {
    return false;
  }
  m_Extra.at(m_nExtra) = {.name = name, .value = value};
  ++m_nExtra;
  return true;
}

std::size_t Answer::Write(std::span<char> out) const {
  if (m_pChannel != nullptr) {
    // A WebSocket's head says nothing about a body, a cookie or the route's fields: the connection is the channel's after it.
    const std::array<http::HeaderField, kWebSocketFields> fields{{{.name = http::kHeaderUpgrade, .value = http::kWebSocketUpgrade},
                                                                  {.name = http::kHeaderConnection, .value = http::kConnectionUpgrade},
                                                                  {.name = http::kHeaderWebSocketAccept, .value = std::string_view(m_Accept.data(), m_Accept.size())},
                                                                  {.name = http::kHeaderWebSocketProtocol, .value = m_Protocol}}};
    return WriteParts({.status = http::kStatusSwitchingProtocols,
                       .content_type = {},
                       .cache_control = kCacheControl,
                       .body = {},
                       .length = 0,
                       .cookie = {},
                       .extra = fields,
                       .closing = false,
                       .bodyless = true,
                       .unbounded = false},
                      out);
  }
  const bool streaming = m_pStream != nullptr;
  if (!streaming && m_Body.Failed()) {
    std::array<char, kReplacementBytes> replacement{};
    json::Writer body(replacement);
    WriteRefusal(body, kReasonServerError);
    return WriteParts({.status = http::kStatusServerError,
                       .content_type = kJsonContentType,
                       .cache_control = kCacheControl,
                       .body = body.Written(),
                       .length = body.Written().size(),
                       .cookie = {},
                       .extra = {},
                       .closing = true,
                       .bodyless = false,
                       .unbounded = false},
                      out);
  }
  std::array<char, kCookieBytesMax> cookie{};
  SpanWriter cookie_writer(cookie);
  if (m_Cookie != CookieAction::kLeave) {
    cookie_writer.Append(kSessionCookie);
    cookie_writer.Append("=");
    if (m_Cookie == CookieAction::kSet) {
      cookie_writer.Append(std::string_view(m_Session.data(), m_Session.size()));
    }
    cookie_writer.Append(kCookieScopeAndAge);
    cookie_writer.AppendUnsigned(m_Cookie == CookieAction::kSet ? static_cast<std::uint64_t>(kSessionSeconds) : 0);
    cookie_writer.Append(kCookieFlags);
  }
  const std::string_view json_body = m_pSource == nullptr ? m_Body.Written() : std::string_view{};
  Parts parts{.status = m_nStatus,
              .content_type = m_ContentType.empty() ? kJsonContentType : m_ContentType,
              .cache_control = m_CacheControl.empty() ? kCacheControl : m_CacheControl,
              .body = json_body,
              .length = m_pSource == nullptr ? json_body.size() : m_pSource->Size(),
              .cookie = cookie_writer.Written(),
              .extra = std::span<const http::HeaderField>(m_Extra).first(m_nExtra),
              .closing = m_bClosing,
              .bodyless = m_bBodyless,
              .unbounded = false};
  std::array<char, kRetryBytesMax> retry{};
  if (streaming) {
    // A stream's body starts with the browser's wait before it connects again, and has no end the head could name.
    parts.content_type = http::kEventStreamType;
    parts.body = {retry.data(), http::WriteEventRetry(http::kEventRetryMilliseconds, retry)};
    parts.length = 0;
    parts.bodyless = false;
    parts.unbounded = true;
  }
  return WriteParts(parts, out);
}

}  // namespace prvsly::admin
