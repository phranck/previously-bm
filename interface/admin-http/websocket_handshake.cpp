/**
 * @file websocket_handshake.cpp
 * @brief The opening handshake of a WebSocket: see `websocket_handshake.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/websocket_handshake.hpp"

#include "core/text/any_case.hpp"
#include "core/text/base64.hpp"
#include "core/text/text_bytes.hpp"
#include "core/text/trim.hpp"
#include "interface/admin-crypto/sha1.hpp"

#include <algorithm>
#include <string>

namespace prvsly::http {

namespace {

constexpr char kListSeparator = ',';            ///< Between the names of a header that holds a list.
constexpr std::string_view kListBlanks = " \t";  ///< Around each name of a list.
constexpr std::string_view kKeyPadding = "==";  ///< How a key of sixteen bytes ends in base64.

/// The characters of the standard base64 alphabet, RFC 4648 section 4.
constexpr std::string_view kBase64Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/**
 * @brief Whether a header that holds a list of names holds one.
 * @param list The header's value: names between commas, with blanks around them.
 * @param name The name looked for.
 * @param any_case Whether the names compare in any case, as `Upgrade` and `Connection` do; `Sec-WebSocket-Protocol`'s compare in their case.
 * @return `true` if one of the names is @p name, `false` if none is.
 */
bool ListNames(std::string_view list, std::string_view name, bool any_case) {  // NOLINT(bugprone-easily-swappable-parameters): the header's value, then the name looked for in it, as every call reads
  while (true) {
    const std::size_t comma = list.find(kListSeparator);
    const std::string_view item = TrimmedText(list.substr(0, comma), kListBlanks);
    if (any_case ? EqualAnyCase(item, name) : item == name) {
      return true;
    }
    if (comma == std::string_view::npos) {
      return false;
    }
    list.remove_prefix(comma + 1);
  }
}

/**
 * @brief Whether a key is sixteen bytes in base64.
 * @param key The value of `Sec-WebSocket-Key`.
 * @return `true` for `kWebSocketKeyCharacters` characters of `kBase64Alphabet` ending in `kKeyPadding`, `false` for anything else.
 */
bool IsWebSocketKey(std::string_view key) {
  if (key.size() != kWebSocketKeyCharacters || !key.ends_with(kKeyPadding)) {
    return false;
  }
  const std::string_view digits = key.substr(0, kWebSocketKeyCharacters - kKeyPadding.size());
  return std::ranges::all_of(digits, [](char character) { return kBase64Alphabet.find(character) != std::string_view::npos; });
}

}  // namespace

WebSocketAccept WebSocketAcceptFor(std::string_view key) {
  crypto::Sha1 hash;
  hash.Update(BytesOfText(key));
  hash.Update(BytesOfText(kWebSocketKeySuffix));
  const crypto::Sha1Digest digest = hash.Finish();
  const std::string text = Base64Encoded(digest);
  WebSocketAccept accept{};
  std::ranges::copy(std::string_view(text).substr(0, accept.size()), accept.begin());
  return accept;
}

std::optional<WebSocketAccept> CheckWebSocketHandshake(const RequestHead &head, std::string_view protocol) {
  if (head.method != Method::kGet || head.version != Version::kHttp11) {
    return std::nullopt;
  }
  const std::optional<std::string_view> upgrade = head.Header(kHeaderUpgrade);
  const std::optional<std::string_view> connection = head.Header(kHeaderConnection);
  const std::optional<std::string_view> version = head.Header(kHeaderWebSocketVersion);
  const std::optional<std::string_view> key = head.Header(kHeaderWebSocketKey);
  const std::optional<std::string_view> protocols = head.Header(kHeaderWebSocketProtocol);
  if (!upgrade || !connection || !version || !key || !protocols) {
    return std::nullopt;
  }
  if (!ListNames(*upgrade, kWebSocketUpgrade, true) || !ListNames(*connection, kConnectionUpgrade, true) || *version != kWebSocketVersion ||
      !IsWebSocketKey(*key) || !ListNames(*protocols, protocol, false)) {
    return std::nullopt;
  }
  return WebSocketAcceptFor(*key);
}

}  // namespace prvsly::http
