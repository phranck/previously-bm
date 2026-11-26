/**
 * @file telnet_filter.cpp
 * @brief Telnet's commands taken out and answered: see `telnet_filter.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-terminal/telnet_filter.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

constexpr std::uint8_t kIac = 255;   ///< "Interpret as command" (RFC 854), and as a doubled byte a data `0xFF`.
constexpr std::uint8_t kDont = 254;  ///< Asks the other end to stop an option, or refuses to start it.
constexpr std::uint8_t kDo = 253;    ///< Asks the other end to start an option, or agrees to it.
constexpr std::uint8_t kWont = 252;  ///< Refuses an option, or stops it.
constexpr std::uint8_t kWill = 251;  ///< Offers an option, or agrees to start it.
constexpr std::uint8_t kSb = 250;    ///< Starts a subnegotiation.
constexpr std::uint8_t kSe = 240;    ///< Ends one.

constexpr std::uint8_t kOptionEcho = 1;               ///< The NeXT echoes what is typed (RFC 857).
constexpr std::uint8_t kOptionSuppressGoAhead = 3;    ///< No go-ahead after each line (RFC 858).
constexpr std::uint8_t kOptionTerminalType = 24;      ///< The terminal's type (RFC 1091).
constexpr std::uint8_t kOptionWindowSize = 31;        ///< The terminal's size, "NAWS" (RFC 1073).

constexpr std::uint8_t kTypeIs = 0;    ///< In the type's subnegotiation: here is the type.
constexpr std::uint8_t kTypeSend = 1;  ///< In it: send the type.

constexpr char kReturn = '\r';  ///< A carriage return, which Telnet's NVT follows with `NUL` or a line feed.
constexpr char kNul = '\0';     ///< What follows a lone carriage return.

constexpr std::size_t kSizeHeadBytes = 3;   ///< The start of a size answer: `IAC SB NAWS`.
constexpr std::size_t kSizeValueBytes = 8;  ///< Its width and height, two bytes each, each `0xFF` doubled at most.
constexpr std::size_t kTypeHeadBytes = 4;   ///< The start of a type answer: `IAC SB TTYPE IS`.
constexpr std::size_t kSubEndBytes = 2;     ///< The end of a subnegotiation: `IAC SE`.
constexpr std::size_t kTypeSendBytes = 2;   ///< The NeXT's request for the type between `IAC SB` and `IAC SE`: `TTYPE SEND`.

/// The bytes of a size answer at most.
constexpr std::size_t kSizeReplyBytesMax = kSizeHeadBytes + kSizeValueBytes + kSubEndBytes;

/// The bytes of a type answer.
constexpr std::size_t kTypeReplyBytesMax = kTypeHeadBytes + kTerminalType.size() + kSubEndBytes;

/**
 * @brief A byte as the `char` it travels as.
 * @param byte The byte.
 * @return It.
 */
constexpr char AsChar(std::uint8_t byte) { return static_cast<char>(byte); }

/**
 * @brief A `char` as the byte it is.
 * @param character The character.
 * @return It.
 */
constexpr std::uint8_t AsByte(char character) { return static_cast<std::uint8_t>(character); }

}  // namespace

void TelnetFilter::Reset(TerminalSize size) {
  *this = TelnetFilter{};
  m_Size = size;
}

std::size_t TelnetFilter::FromNext(std::span<const char> in, std::span<char> out) {
  std::size_t written = 0;
  for (const char character : in) {
    const std::uint8_t byte = AsByte(character);
    switch (m_Reading) {
      case Reading::kAfterReturn:
        m_Reading = Reading::kText;
        if (character == kNul) {
          break;
        }
        [[fallthrough]];
      case Reading::kText:
        if (byte == kIac) {
          m_Reading = Reading::kCommand;
        } else {
          out[written] = character;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): out holds in.size() bytes, and each byte writes at most one
          ++written;
          if (character == kReturn) {
            m_Reading = Reading::kAfterReturn;
          }
        }
        break;
      case Reading::kCommand:
        m_Reading = Reading::kText;
        if (byte == kIac) {
          out[written] = character;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
          ++written;
        } else if (byte >= kWill) {
          m_nVerb = byte;
          m_Reading = Reading::kOption;
        } else if (byte == kSb) {
          m_nSub = 0;
          m_Reading = Reading::kSub;
        }
        // Any other command (NOP, go-ahead, "are you there" and the like) asks nothing of a terminal.
        break;
      case Reading::kOption:
        Negotiate(m_nVerb, byte);
        m_Reading = Reading::kText;
        break;
      case Reading::kSub:
        if (byte == kIac) {
          m_Reading = Reading::kSubCommand;
        } else if (m_nSub < m_Sub.size()) {
          m_Sub.at(m_nSub) = byte;
          ++m_nSub;
        }
        break;
      case Reading::kSubCommand:
        if (byte == kSe) {
          Subnegotiated();
          m_Reading = Reading::kText;
        } else {
          if (byte == kIac && m_nSub < m_Sub.size()) {
            m_Sub.at(m_nSub) = byte;
            ++m_nSub;
          }
          m_Reading = Reading::kSub;
        }
        break;
    }
  }
  return written;
}

void TelnetFilter::Resize(TerminalSize size) {
  m_Size = size;
  if (m_bSize) {
    SendSize();
  }
}

std::size_t TelnetFilter::EscapeKeys(std::span<const char> keys, std::span<char> out) {
  std::size_t written = 0;
  for (const char key : keys) {
    out[written] = key;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): out holds twice keys.size() bytes, and each key writes at most two
    ++written;
    if (AsByte(key) == kIac) {
      out[written] = key;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
      ++written;
    } else if (key == kReturn) {
      out[written] = kNul;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
      ++written;
    }
  }
  return written;
}

void TelnetFilter::Negotiate(std::uint8_t verb, std::uint8_t option) {  // NOLINT(bugprone-easily-swappable-parameters): a verb and its option, in RFC 854's order
  // RFC 1143: answer only where the option's state changes, and refuse what is not known.
  bool *flag = nullptr;
  if (verb == kWill || verb == kWont) {
    flag = option == kOptionEcho ? &m_bEcho : option == kOptionSuppressGoAhead ? &m_bSuppressGoAhead : nullptr;
  } else {
    flag = option == kOptionTerminalType ? &m_bType : option == kOptionWindowSize ? &m_bSize : nullptr;
  }
  const bool asks_on = verb == kWill || verb == kDo;
  const std::uint8_t agree = verb == kWill ? kDo : verb == kDo ? kWill : verb == kWont ? kDont : kWont;
  const std::uint8_t refuse = verb == kWill || verb == kWont ? kDont : kWont;
  if (flag == nullptr) {
    if (asks_on) {
      Reply(std::array{kIac, refuse, option});
    }
    return;
  }
  if (*flag == asks_on) {
    return;
  }
  *flag = asks_on;
  Reply(std::array{kIac, agree, option});
  if (asks_on && option == kOptionWindowSize) {
    SendSize();
  }
}

void TelnetFilter::Subnegotiated() {
  if (!m_bType || m_nSub != kTypeSendBytes || m_Sub.at(0) != kOptionTerminalType || m_Sub.at(1) != kTypeSend) {
    return;
  }
  std::array<std::uint8_t, kTypeReplyBytesMax> reply{kIac, kSb, kOptionTerminalType, kTypeIs};
  std::size_t length = kTypeHeadBytes;
  for (const char character : kTerminalType) {
    reply.at(length) = AsByte(character);
    ++length;
  }
  reply.at(length) = kIac;
  reply.at(length + 1) = kSe;
  Reply(std::span<const std::uint8_t>(reply).first(length + kSubEndBytes));
}

void TelnetFilter::SendSize() {
  std::array<std::uint8_t, kSizeReplyBytesMax> reply{kIac, kSb, kOptionWindowSize};
  std::size_t length = kSizeHeadBytes;
  for (const std::uint8_t value : {m_Size.columns, m_Size.rows}) {
    for (const std::uint8_t byte : {std::uint8_t{0}, value}) {
      reply.at(length) = byte;
      ++length;
      if (byte == kIac) {
        reply.at(length) = kIac;
        ++length;
      }
    }
  }
  reply.at(length) = kIac;
  reply.at(length + 1) = kSe;
  Reply(std::span<const std::uint8_t>(reply).first(length + kSubEndBytes));
}

void TelnetFilter::Reply(std::span<const std::uint8_t> bytes) {
  if (bytes.size() > m_Replies.size() - m_nReplies) {
    return;
  }
  for (const std::uint8_t byte : bytes) {
    m_Replies.at(m_nReplies) = AsChar(byte);
    ++m_nReplies;
  }
}

}  // namespace prvsly::admin
