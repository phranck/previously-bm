/**
 * @file terminal_channel.cpp
 * @brief The Terminal session's channel: see `terminal_channel.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-terminal/terminal_channel.hpp"

#include "core/network/ip_text.hpp"
#include "core/text/span_writer.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <algorithm>
#include <optional>

namespace prvsly::admin {

namespace {

/// The values a frame of the page holds at most: `8`, the greeting's object, two keys, the name, the size's array and its two numbers, and one to spare.
constexpr std::size_t kFrameNodesMax = 8;

constexpr std::string_view kMemberLogin = "login";    ///< The greeting's name to type.
constexpr std::string_view kMemberSize = "size";      ///< The greeting's size.
constexpr std::string_view kMemberResize = "resize";  ///< A resize's new size.

/// The greeting's members, which it must hold both of and nothing else.
constexpr std::array<std::string_view, 2> kGreetingMembers{kMemberLogin, kMemberSize};

/// A resize's one member.
constexpr std::array<std::string_view, 1> kResizeMembers{kMemberResize};

constexpr std::size_t kSizeRows = 0;     ///< Where a size's array holds the rows.
constexpr std::size_t kSizeColumns = 1;  ///< Where it holds the columns.
constexpr std::size_t kSizeValues = 2;   ///< The numbers it holds.

/// What follows the typed name: a carriage return and the `NUL` Telnet's NVT wants after it.
constexpr std::string_view kLoginEnd{"\r\0", 2};

/// The byte that ends the NeXT's echo of the typed name: the line feed of its `\r\n`.
constexpr char kLineEnd = '\n';

/// The longest line the session writes to the log: `64` bytes, an address and the words around a close code with room to spare.
constexpr std::size_t kEndLineBytesMax = 64;

constexpr std::string_view kLogEnded = " terminal ended ";       ///< Between the address and how the session ended.
constexpr std::string_view kLogByBrowser = "by the browser";     ///< How it ended when the browser closed it.

/**
 * @brief Reads a size: an array of exactly two whole numbers, each from `kTerminalSizeMin` to `kTerminalSizeMax`.
 * @param value The value, if there is one.
 * @return The size, or `std::nullopt` for anything else.
 */
std::optional<TerminalSize> ReadSize(const std::optional<json::Value> &value) {
  if (!value || value->GetKind() != json::Kind::kArray || value->Size() != kSizeValues) {
    return std::nullopt;
  }
  std::array<std::uint8_t, kSizeValues> numbers{};
  for (std::size_t position = 0; position < kSizeValues; ++position) {
    const std::optional<json::Value> element = value->At(position);
    const std::optional<std::int64_t> number = element ? element->Integer() : std::nullopt;
    if (!number || *number < kTerminalSizeMin || *number > kTerminalSizeMax) {
      return std::nullopt;
    }
    numbers.at(position) = static_cast<std::uint8_t>(*number);
  }
  return TerminalSize{.rows = numbers.at(kSizeRows), .columns = numbers.at(kSizeColumns)};
}

/**
 * @brief Whether a character may stand in a login name: a letter or digit of ASCII, `.`, `_` or `-`.
 * @param character The character.
 * @return Whether it may.
 */
bool IsNameCharacter(char character) {
  return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') || character == '.' || character == '_' || character == '-';
}

}  // namespace

void TerminalChannel::Begin(SourceAddress source) {
  m_bInUse = true;
  m_bGreeted = false;
  m_bLoginTyped = false;
  m_bShowing = false;
  m_nCloseCode = 0;
  m_Source = source;
  m_nLogin = 0;
  m_nTail = 0;
  m_nPending = 0;
}

void TerminalChannel::Close(std::uint16_t code) {
  if (m_nCloseCode == 0) {
    m_nCloseCode = code;
  }
}

bool TerminalChannel::Take(http::WebSocketOpcode kind, std::span<const char> payload, double /*now*/) {
  if (m_nCloseCode != 0) {
    return true;
  }
  const std::string_view text(payload.data(), payload.size());
  if (kind == http::WebSocketOpcode::kText) {
    if (!(m_bGreeted ? Resize(text) : Greet(text))) {
      Close(http::kCloseProtocolError);
    }
    return true;
  }
  if (kind != http::WebSocketOpcode::kBinary || !m_bGreeted) {
    Close(http::kCloseProtocolError);
    return true;
  }
  Flush();
  if (m_nPending != 0) {
    return false;
  }
  // A binary message holds `http::kWebSocketBinaryBytesMax` bytes at most, and `m_Pending` twice that.
  m_nPending = TelnetFilter::EscapeKeys(payload, m_Pending);
  Flush();
  return true;
}

ChannelOutput TerminalChannel::Next(double /*now*/, std::span<char> out) {
  if (m_nCloseCode != 0) {
    return ChannelOutput{.bytes = 0, .close_code = m_nCloseCode};
  }
  if (!m_bGreeted) {
    return {};
  }
  Flush();
  // The state is read before the bytes, so an end seen here comes after every byte the NeXT sent.
  const terminal::LinkState state = m_pLink->State();
  if (state == terminal::LinkState::kOpening) {
    return {};
  }
  const std::size_t received = m_pLink->Receive(std::span<char>(m_Raw).first(std::min(out.size(), m_Raw.size())));
  if (received == 0 && state != terminal::LinkState::kOpen) {
    return CloseNow(http::kCloseGoingAway);
  }
  const std::size_t written = m_Filter.FromNext(std::span<const char>(m_Raw).first(received), out);
  QueueReplies();
  const std::size_t shown = Reveal(out.first(written));
  Flush();
  return ChannelOutput{.bytes = shown, .close_code = 0};
}

void TerminalChannel::Ended() {
  m_pLink->Close();
  std::array<char, kEndLineBytesMax> buffer{};
  SpanWriter line(buffer);
  AppendIpv4(line, m_Source);
  line.Append(kLogEnded);
  if (m_nCloseCode == 0) {
    line.Append(kLogByBrowser);
  } else {
    line.AppendUnsigned(m_nCloseCode);
  }
  if (!line.Failed()) {
    m_pLog->Write(line.Written());
  }
  m_bInUse = false;
}

bool TerminalChannel::Greet(std::string_view text) {
  json::DocumentOf<kFrameNodesMax> document;
  if (!document.Parse(text)) {
    return false;
  }
  const json::Value root = document.Root();
  if (!root.OnlyMembers(kGreetingMembers)) {
    return false;
  }
  const std::optional<json::Value> login = root.Member(kMemberLogin);
  const std::optional<std::size_t> length = login ? login->Text(m_Login) : std::nullopt;
  if (!length || *length == 0 || !std::ranges::all_of(std::span<const char>(m_Login).first(*length), IsNameCharacter)) {
    return false;
  }
  const std::optional<TerminalSize> size = ReadSize(root.Member(kMemberSize));
  if (!size) {
    return false;
  }
  m_nLogin = *length;
  m_Filter.Reset(*size);
  m_bGreeted = true;
  return true;
}

bool TerminalChannel::Resize(std::string_view text) {
  json::DocumentOf<kFrameNodesMax> document;
  if (!document.Parse(text) || !document.Root().OnlyMembers(kResizeMembers)) {
    return false;
  }
  const std::optional<TerminalSize> size = ReadSize(document.Root().Member(kMemberResize));
  if (!size) {
    return false;
  }
  m_Filter.Resize(*size);
  QueueReplies();
  Flush();
  return true;
}

bool TerminalChannel::Queue(std::span<const char> bytes) {
  if (bytes.size() > m_Pending.size() - m_nPending) {
    return false;
  }
  std::ranges::copy(bytes, std::span<char>(m_Pending).subspan(m_nPending).begin());
  m_nPending += bytes.size();
  return true;
}

void TerminalChannel::QueueReplies() {
  if (Queue(m_Filter.Replies())) {
    m_Filter.ClearReplies();
  }
}

void TerminalChannel::Flush() {
  if (m_nPending == 0) {
    return;
  }
  const std::span<char> pending = std::span<char>(m_Pending).first(m_nPending);
  const std::size_t taken = m_pLink->Send(pending);
  std::ranges::copy(pending.subspan(taken), pending.begin());
  m_nPending -= taken;
}

void TerminalChannel::WatchForPrompt(std::string_view text) {
  if (m_bLoginTyped || text.empty()) {
    return;
  }
  if (text.size() >= m_Tail.size()) {
    std::ranges::copy(text.substr(text.size() - m_Tail.size()), m_Tail.begin());
    m_nTail = m_Tail.size();
  } else {
    const std::size_t kept = std::min(m_nTail, m_Tail.size() - text.size());
    const std::span<char> tail(m_Tail);
    std::ranges::copy(tail.subspan(m_nTail - kept, kept), tail.begin());
    std::ranges::copy(text, tail.subspan(kept).begin());
    m_nTail = kept + text.size();
  }
  // Only a prompt at the end of what the NeXT sent asks for the name; "Last login: " in the middle of its text does not.
  if (std::string_view(m_Tail.data(), m_nTail) != kLoginPrompt) {
    return;
  }
  if (m_Pending.size() - m_nPending < m_nLogin + kLoginEnd.size()) {
    return;
  }
  static_cast<void>(Queue(std::span<const char>(m_Login).first(m_nLogin)));
  static_cast<void>(Queue(kLoginEnd));
  m_bLoginTyped = true;
}

std::size_t TerminalChannel::Reveal(std::span<char> text) {
  if (m_bShowing) {
    return text.size();
  }
  if (!m_bLoginTyped) {
    WatchForPrompt(std::string_view(text.data(), text.size()));
    // The name is typed in this read at the earliest, and only after a prompt at its end, so nothing of it is shown.
    return 0;
  }
  const auto line_end = std::ranges::find(text, kLineEnd);
  if (line_end == text.end()) {
    return 0;
  }
  const std::span<char> after = text.subspan(static_cast<std::size_t>(line_end - text.begin()) + 1);
  std::ranges::copy(after, text.begin());
  m_bShowing = true;
  return after.size();
}

ChannelOutput TerminalChannel::CloseNow(std::uint16_t code) {
  Close(code);
  return ChannelOutput{.bytes = 0, .close_code = m_nCloseCode};
}

}  // namespace prvsly::admin
