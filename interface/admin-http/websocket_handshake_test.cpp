/**
 * @file websocket_handshake_test.cpp
 * @brief Tests the opening handshake of a WebSocket (`websocket_handshake.hpp`): the accept value of RFC 6455's own example, a request that asks the right way, and each way of asking wrongly.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/websocket_handshake.hpp"
#include "core/testing/check.hpp"

#include <string>
#include <string_view>

namespace {

using prvsly::http::CheckWebSocketHandshake;
using prvsly::http::HeadState;
using prvsly::http::ParseRequestHead;
using prvsly::http::RequestHead;
using prvsly::http::WebSocketAcceptFor;
using prvsly::test::Check;

constexpr const char *kName = "websocket handshake";

/// The protocol the tests' route speaks: `previously`.
constexpr std::string_view kProtocol = "previously";

/// RFC 6455 section 1.3's key: `dGhlIHNhbXBsZSBub25jZQ==`.
constexpr std::string_view kExampleKey = "dGhlIHNhbXBsZSBub25jZQ==";

/// What section 1.3 gives as its accept value: `s3pPLMBiTxaQ9kYGzzhZRbK+xOo=`.
constexpr std::string_view kExampleAccept = "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=";

/** @brief The headers of a request that asks for a WebSocket the right way, each of which a test may replace. */
struct Fields {
  std::string request_line = "GET /api/terminal HTTP/1.1";                 ///< The request line; a `GET` over HTTP/1.1 by default.
  std::string upgrade = "Upgrade: websocket";                             ///< The `Upgrade` line; `websocket` by default.
  std::string connection = "Connection: keep-alive, Upgrade";             ///< The `Connection` line; a list with `Upgrade`, as Firefox sends it, by default.
  std::string version = "Sec-WebSocket-Version: 13";                      ///< The version line; `13` by default.
  std::string key = std::string("Sec-WebSocket-Key: ") + std::string(kExampleKey);  ///< The key line; RFC 6455's key by default.
  std::string protocol = "Sec-WebSocket-Protocol: chat, previously";      ///< The protocol line; a list with `previously` by default.
};

/**
 * @brief Whether a request with these headers is let through.
 * @param fields The headers; an empty one is left out.
 * @return `true` if `CheckWebSocketHandshake()` gives an accept value, `false` if it refuses, and for a head that does not parse.
 */
bool Accepted(const Fields &fields) {
  std::string text = fields.request_line + "\r\nHost: next.local\r\n";
  for (const std::string *line : {&fields.upgrade, &fields.connection, &fields.version, &fields.key, &fields.protocol}) {
    if (!line->empty()) {
      text += *line + "\r\n";
    }
  }
  text += "\r\n";
  RequestHead head;
  if (ParseRequestHead(text, head).state != HeadState::kComplete) {
    return false;
  }
  return CheckWebSocketHandshake(head, kProtocol).has_value();
}

void TestAccept() {
  const auto accept = WebSocketAcceptFor(kExampleKey);
  Check(std::string_view(accept.data(), accept.size()) == kExampleAccept, kName, "RFC 6455's example key gives its accept value");
}

void TestAccepted() {
  Check(Accepted({}), kName, "a request that asks the right way is let through");
  Fields any_case;
  any_case.upgrade = "Upgrade: WebSocket";
  any_case.connection = "Connection: upgrade";
  Check(Accepted(any_case), kName, "Upgrade and Connection are read in any case");
  Fields only;
  only.protocol = "Sec-WebSocket-Protocol: previously";
  Check(Accepted(only), kName, "the protocol alone is let through");
}

void TestRefused() {
  Fields post;
  post.request_line = "POST /api/terminal HTTP/1.1";
  Check(!Accepted(post), kName, "a POST is refused");
  Fields old;
  old.request_line = "GET /api/terminal HTTP/1.0";
  Check(!Accepted(old), kName, "HTTP/1.0 is refused");
  Fields no_upgrade;
  no_upgrade.upgrade = {};
  Check(!Accepted(no_upgrade), kName, "a request without Upgrade is refused");
  Fields other_upgrade;
  other_upgrade.upgrade = "Upgrade: h2c";
  Check(!Accepted(other_upgrade), kName, "an Upgrade to something else is refused");
  Fields no_connection;
  no_connection.connection = "Connection: keep-alive";
  Check(!Accepted(no_connection), kName, "a Connection without Upgrade is refused");
  Fields part;
  part.connection = "Connection: Upgrades";
  Check(!Accepted(part), kName, "a name that only begins with Upgrade is refused");
  Fields version;
  version.version = "Sec-WebSocket-Version: 8";
  Check(!Accepted(version), kName, "another version is refused");
  Fields no_version;
  no_version.version = {};
  Check(!Accepted(no_version), kName, "a request without a version is refused");
  Fields no_key;
  no_key.key = {};
  Check(!Accepted(no_key), kName, "a request without a key is refused");
  Fields short_key;
  short_key.key = "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ=";
  Check(!Accepted(short_key), kName, "a key one character short is refused");
  Fields unpadded;
  unpadded.key = "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQAA";
  Check(!Accepted(unpadded), kName, "a key of 24 characters that is no sixteen bytes is refused");
  Fields not_base64;
  not_base64.key = "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZ*==";
  Check(!Accepted(not_base64), kName, "a key with a character base64 does not have is refused");
  Fields no_protocol;
  no_protocol.protocol = {};
  Check(!Accepted(no_protocol), kName, "a request without a protocol is refused");
  Fields other_protocol;
  other_protocol.protocol = "Sec-WebSocket-Protocol: chat";
  Check(!Accepted(other_protocol), kName, "a request offering another protocol is refused");
  Fields protocol_case;
  protocol_case.protocol = "Sec-WebSocket-Protocol: Previously";
  Check(!Accepted(protocol_case), kName, "the protocol is compared in its case, as RFC 6455 has it");
}

}  // namespace

int main() {
  TestAccept();
  TestAccepted();
  TestRefused();
  return prvsly::test::Finish();
}
