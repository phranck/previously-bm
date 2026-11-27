/**
 * @file telnet_filter.hpp
 * @brief Telnet's commands taken out of what the NeXT sends and answered, and the browser's keystrokes made safe for Telnet.
 *
 * NeXTSTEP's `telnetd` mixes commands into its bytes (RFC 854): `IAC`
 * (`0xFF`) and what follows it asks for an option, sets one, or opens a
 * subnegotiation. The filter takes them out, so the page's terminal only sees
 * the NeXT's text, and answers each as RFC 1143 asks, replying only where the
 * option's state changes, so no two ends ever loop. It agrees to the NeXT's
 * echo and to its suppressing go-ahead, and offers the terminal's type
 * (RFC 1091, `kTerminalType`) and its size (RFC 1073); it refuses every other
 * option. Each keystroke's `0xFF` is doubled and each carriage return gets
 * the `NUL` Telnet's NVT wants after it, so nothing the browser sends ever
 * reads as a command. Pure, so `telnet_filter_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TERMINAL_TELNET_FILTER_HPP_
#define PRVSLY_INTERFACE_ADMIN_TERMINAL_TELNET_FILTER_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The terminal type the filter names when the NeXT asks: `vt100`, which
/// NeXTSTEP's `termcap` knows and the page's xterm.js understands.
inline constexpr std::string_view kTerminalType = "vt100";

/// The bytes of answers the filter keeps until they are taken: `256`, far
/// more than one round of negotiation needs. An answer that does not fit is
/// dropped, so a NeXT that asks without end cannot grow it.
inline constexpr std::size_t kTelnetRepliesBytesMax = 256;

/// The bytes of one subnegotiation the filter reads: `16`, more than the
/// terminal type's request needs. A longer one is skipped to its end unread.
inline constexpr std::size_t kTelnetSubnegotiationBytesMax = 16;

/// The fewest rows or columns a terminal has: `1`.
inline constexpr std::uint8_t kTerminalSizeMin = 1;

/// The most rows or columns a terminal has: `255`, which Telnet's size option carries in one byte with room to spare.
inline constexpr std::uint8_t kTerminalSizeMax = 255;

/** @brief A terminal's size, which Telnet's size option sends columns first (RFC 1073). */
struct TerminalSize {
  std::uint8_t rows = kTerminalSizeMin;     ///< `kTerminalSizeMin` to `kTerminalSizeMax`; `kTerminalSizeMin` by default.
  std::uint8_t columns = kTerminalSizeMin;  ///< As `rows`.
};

/** @brief Takes Telnet's commands out of the NeXT's bytes and answers them. */
class TelnetFilter {
public:
  /**
   * @brief Starts over for a new connection: no option on, nothing read, no answer waiting.
   * @param size The terminal's size, sent when the NeXT asks for it.
   */
  void Reset(TerminalSize size);

  /**
   * @brief Takes bytes from the NeXT and keeps their text.
   * @param in The bytes, in the order they came; any number. A command may end in the next call's bytes.
   * @param out Where the text goes, at least `in.size()` bytes.
   * @return The bytes of text written to @p out: what @p in holds without its commands and without the `NUL` after a carriage return.
   */
  [[nodiscard]] std::size_t FromNext(std::span<const char> in, std::span<char> out);

  /**
   * @brief Takes note that the terminal has a new size, and tells the NeXT if it asked to know (RFC 1073).
   * @param size The new size.
   */
  void Resize(TerminalSize size);

  /**
   * @brief The answers that wait for the NeXT, oldest first.
   * @return Them; valid until the next call that changes the filter.
   */
  [[nodiscard]] std::span<const char> Replies() const { return std::span<const char>(m_Replies).first(m_nReplies); }

  /** @brief Takes note that the answers have gone to the NeXT. */
  void ClearReplies() { m_nReplies = 0; }

  /**
   * @brief Makes keystrokes safe for Telnet: `0xFF` doubled, and `NUL` after each carriage return.
   * @param keys The keystrokes' bytes, as the browser sent them.
   * @param out Where they go, at least twice `keys.size()` bytes.
   * @return The bytes written to @p out.
   */
  [[nodiscard]] static std::size_t EscapeKeys(std::span<const char> keys, std::span<char> out);

private:
  /** @brief Where the filter stands in the NeXT's bytes. */
  enum class Reading : std::uint8_t {
    kText,         ///< In text; the state at the start.
    kAfterReturn,  ///< Just after a carriage return, whose `NUL` is dropped.
    kCommand,      ///< Just after `IAC`.
    kOption,       ///< After `IAC` and `WILL`, `WONT`, `DO` or `DONT`, waiting for the option.
    kSub,          ///< Inside a subnegotiation.
    kSubCommand,   ///< Inside one, just after `IAC`.
  };

  /**
   * @brief Answers a request for an option.
   * @param verb `WILL`, `WONT`, `DO` or `DONT`, as a byte.
   * @param option The option.
   */
  void Negotiate(std::uint8_t verb, std::uint8_t option);

  /** @brief Answers the subnegotiation just read, if it asks for the terminal's type. */
  void Subnegotiated();

  /** @brief Tells the NeXT the terminal's size. */
  void SendSize();

  /**
   * @brief Adds bytes to the answers, all of them or none.
   * @param bytes The bytes.
   */
  void Reply(std::span<const std::uint8_t> bytes);

  Reading m_Reading = Reading::kText;                                  ///< Where the filter stands; `Reading::kText` at the start.
  std::uint8_t m_nVerb = 0;                                            ///< The verb of the option being read; `0` while none is.
  bool m_bEcho = false;                                                ///< Whether the NeXT echoes; `false` at the start.
  bool m_bSuppressGoAhead = false;                                     ///< Whether the NeXT suppresses go-ahead; `false` at the start.
  bool m_bType = false;                                                ///< Whether the filter offers the terminal's type; `false` at the start.
  bool m_bSize = false;                                                ///< Whether the filter tells the terminal's size; `false` at the start.
  TerminalSize m_Size;                                                 ///< The terminal's size; `TerminalSize`'s default until `Reset()`.
  std::array<std::uint8_t, kTelnetSubnegotiationBytesMax> m_Sub{};     ///< The subnegotiation being read; empty at the start.
  std::size_t m_nSub = 0;                                              ///< Its bytes kept, at most what `m_Sub` holds; a longer one is read to its end and keeps only its start, which is no request the filter answers; `0` at the start.
  std::array<char, kTelnetRepliesBytesMax> m_Replies{};                ///< The answers that wait; empty at the start.
  std::size_t m_nReplies = 0;                                          ///< Their bytes; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TERMINAL_TELNET_FILTER_HPP_
