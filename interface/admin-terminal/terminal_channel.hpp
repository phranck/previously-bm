/**
 * @file terminal_channel.hpp
 * @brief What the page's Terminal and the NeXT's Telnet say to each other over the WebSocket of `GET /api/terminal`.
 *
 * The page's first message is a text frame `{"login": name, "size": [rows,
 * columns]}`; later text frames are `{"resize": [rows, columns]}`, and
 * binary frames are keystrokes (`admin/interface/app/shell.js`). A frame
 * outside that, or a binary one before the first, ends the session with
 * `http::kCloseProtocolError`. Once the first frame is in, the channel reads
 * what the NeXT sends and takes Telnet's commands out (`TelnetFilter`). The
 * first time the NeXT's text ends in `kLoginPrompt` it types the name with a
 * carriage return, and the password is the browser's to type. The browser
 * gets the NeXT's text from the end of the line that echoes the name on,
 * because the page asked for the name itself, so the NeXT's greeting, its
 * prompt and the echoed name would show the login twice. The session ends
 * with `http::kCloseGoingAway` once the NeXT ends the connection or SLiRP
 * stops, however long it has been quiet. Nothing the
 * session carries reaches the log: one line when it ends, with the source's
 * address and how it ended.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_CHANNEL_HPP_
#define PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_CHANNEL_HPP_

#include "interface/admin-access/source_address.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/websocket_channel.hpp"
#include "interface/admin-http/websocket_frame.hpp"
#include "interface/admin-terminal/telnet_filter.hpp"
#include "interface/admin-terminal/terminal_link_port.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The subprotocol the page asks for and the route answers: `previously`.
inline constexpr std::string_view kTerminalProtocol = "previously";

/// The longest login name the first frame may carry: `32` characters, which every NeXTSTEP account name fits.
inline constexpr std::size_t kTerminalLoginBytesMax = 32;

/// The prompt after which the channel types the name: `login: `, as NeXTSTEP's `login` writes it.
inline constexpr std::string_view kLoginPrompt = "login: ";

/** @brief The one Terminal session's channel; the route hands it to one browser at a time. */
class TerminalChannel final : public WebSocketChannel {
public:
  /**
   * @brief A channel no browser holds.
   * @param link The connection to the NeXT's Telnet; it outlives the channel.
   * @param log Where the line at the session's end goes; it outlives the channel.
   */
  TerminalChannel(TerminalLink &link, LogSink &log) : m_pLink(&link), m_pLog(&log) {}

  /**
   * @brief Whether a browser holds the channel.
   * @return `true` from `Begin()` until `Ended()`.
   */
  [[nodiscard]] bool InUse() const { return m_bInUse; }

  /**
   * @brief Starts a session for a browser whose handshake the route admitted, once the link has been asked to open.
   * @param source The browser's address, for the line at the end.
   */
  void Begin(SourceAddress source);

  /**
   * @brief Ends the session from the admin's side, as when its sign-in has ended; the connection closes after what it is sending.
   * @param code The close code, such as `http::kClosePolicy`.
   */
  void Close(std::uint16_t code);

  /**
   * @brief Takes one of the browser's messages.
   * @param kind Text for the first frame and the resizes, binary for keystrokes.
   * @param payload The message's bytes.
   * @return `true` once taken; `false` while keystrokes from before still wait for room on the way to the NeXT.
   *
   * The channel's third parameter, the time, is not read, because a session has no time limit.
   */
  [[nodiscard]] bool Take(http::WebSocketOpcode kind, std::span<const char> payload, double /*now*/) override;

  /**
   * @brief Writes what the NeXT has sent since, as text, and closes once the session is over.
   * @param out Room for one message, `http::kWebSocketBinaryBytesMax` bytes.
   * @return The text, nothing until the line that echoes the name has ended, and the close code once the session ends: `http::kCloseGoingAway` after the NeXT's end or SLiRP's stop, `http::kCloseProtocolError` after a frame outside the protocol, or the code `Close()` was given.
   *
   * The channel's first parameter, the time, is not read, because a session has no time limit.
   */
  [[nodiscard]] ChannelOutput Next(double /*now*/, std::span<char> out) override;

  /** @brief Ends the session: asks the link to close, writes the line at the end, and frees the channel. */
  void Ended() override;

private:
  /// The bytes that wait for the NeXT at most: a binary frame's keystrokes, each doubled at worst, Telnet's answers, and the typed name with its carriage return and `NUL`.
  static constexpr std::size_t kPendingBytesMax = (2 * http::kWebSocketBinaryBytesMax) + kTelnetRepliesBytesMax + kTerminalLoginBytesMax + 2;

  /**
   * @brief Reads the first frame: the name and the size.
   * @param text The frame's bytes.
   * @return Whether it holds exactly `login` and `size`, each as `terminal_channel.hpp` says.
   */
  [[nodiscard]] bool Greet(std::string_view text);

  /**
   * @brief Reads a later text frame: a new size.
   * @param text The frame's bytes.
   * @return Whether it holds exactly `resize`, as `terminal_channel.hpp` says.
   */
  [[nodiscard]] bool Resize(std::string_view text);

  /**
   * @brief Adds bytes to what waits for the NeXT, all of them or none.
   * @param bytes The bytes.
   * @return Whether they fit.
   */
  bool Queue(std::span<const char> bytes);

  /** @brief Moves Telnet's answers to what waits for the NeXT, if they fit. */
  void QueueReplies();

  /** @brief Hands what waits for the NeXT to the link, as much as it takes. */
  void Flush();

  /**
   * @brief Types the name the first time the NeXT's text ends in `kLoginPrompt`.
   * @param text The text just read.
   */
  void WatchForPrompt(std::string_view text);

  /**
   * @brief Keeps of the NeXT's text what the browser is shown: nothing up to and including the line that echoes the typed name, and everything after it.
   * @param text The text just read; what is shown is moved to its start.
   * @return How many of its bytes are shown.
   */
  [[nodiscard]] std::size_t Reveal(std::span<char> text);

  /**
   * @brief Ends the session from the channel's side.
   * @param code The close code.
   * @return The output that closes with it.
   */
  ChannelOutput CloseNow(std::uint16_t code);

  TerminalLink *m_pLink;                                     ///< The connection to the NeXT's Telnet; never null.
  LogSink *m_pLog;                                           ///< Where the line at the end goes; never null.
  TelnetFilter m_Filter;                                     ///< Telnet's commands taken out and answered; reset at each `Greet()`.
  bool m_bInUse = false;                                     ///< Whether a browser holds the channel; `false` at the start.
  bool m_bGreeted = false;                                   ///< Whether the first frame is in; `false` at the start and at each `Begin()`.
  bool m_bLoginTyped = false;                                ///< Whether the name has been typed; `false` at the start and at each `Begin()`.
  bool m_bShowing = false;                                   ///< Whether the line that echoes the name has ended, so the browser is shown what follows; `false` at the start and at each `Begin()`.
  std::uint16_t m_nCloseCode = 0;                            ///< The code the session ends with; `0` while it goes on, which is the start.
  SourceAddress m_Source = 0;                                ///< The browser's address; `0` at the start.
  std::array<char, kTerminalLoginBytesMax> m_Login{};        ///< The name to type; empty at the start.
  std::size_t m_nLogin = 0;                                  ///< Its bytes, `1` to `kTerminalLoginBytesMax` once greeted; `0` at the start.
  std::array<char, kLoginPrompt.size()> m_Tail{};            ///< The last bytes of the NeXT's text, to find `kLoginPrompt` across reads; empty at the start.
  std::size_t m_nTail = 0;                                   ///< How many of them there are; `0` at the start.
  std::array<char, kPendingBytesMax> m_Pending{};            ///< What waits for the NeXT; empty at the start.
  std::size_t m_nPending = 0;                                ///< Its bytes; `0` at the start.
  std::array<char, http::kWebSocketBinaryBytesMax> m_Raw{};  ///< What `Next()` took from the link before the filter; empty at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_CHANNEL_HPP_
