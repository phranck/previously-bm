/**
 * @file live_server.hpp
 * @brief The desktop simulator's live mode: the NeXT's screen, keys, mouse
 *        and sound in a web page, served on the loopback.
 *
 * A small HTTP server on `127.0.0.1`, polled from the emulator's thread
 * (`Simulator::Tick()` in `boards/desktop/simulator/simulator.hpp`), so the
 * emulator can be seen and played on the host:
 *
 * @verbatim
 *   GET /                     the page, live_page.html
 *   GET /frame                the screen: its width and height, 16 bits little
 *                             endian each, then its RGB565 pixels, little endian
 *   GET /audio                the 16-bit mono samples made since it was last
 *                             asked, little endian, at the rate X-Sound-Rate names
 *   GET /key?u=U&p=P          the key with USB HID usage U pressed (P not 0) or
 *                             let go (P 0)
 *   GET /mouse?x=DX&y=DY&b=B  the mouse moved DX, DY, with the buttons B held
 * @endverbatim
 *
 * Anything else is answered `404`. Only for the host's own browser: it
 * listens on `127.0.0.1` only. Only the emulator's thread uses it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_LIVE_LIVE_SERVER_HPP_
#define PRVSLY_BOARDS_DESKTOP_LIVE_LIVE_SERVER_HPP_

#include "boards/desktop/input/sim_input.hpp"
#include "boards/desktop/network/host_network.hpp"
#include "boards/desktop/picture/sim_picture.hpp"
#include "core/memory/heap_array.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::desktop {

/// The seconds of sound the server keeps for the page: `2`. Sound the page
/// has not fetched past them is dropped from the oldest on, as when no page
/// is open.
inline constexpr unsigned kLiveSoundSeconds = 2;

/// The field of `/audio`'s answer that names the sound's rate in Hz:
/// `"X-Sound-Rate"`. `live_page.html` builds its sound at that rate, and the
/// browser converts it to its own.
inline constexpr std::string_view kSoundRateField = "X-Sound-Rate";

/// How long a connection's request may take to arrive, in milliseconds:
/// `200`. A request that is not whole by then is answered `404`.
inline constexpr int kRequestMilliseconds = 200;

/// How long a send may make no progress, in milliseconds: `200`, the same
/// deadline the live protocol gives a request's arrival, and the default of
/// `LiveServer`'s `send_wait`. The limit restarts after bytes are sent, so an
/// active large response is not cut off; only a connection that stops
/// accepting bytes is closed.
inline constexpr int kLiveSendMilliseconds = 200;

/// The connections answered at most each `LiveServer::Poll()`: `16`, also
/// the most kept waiting until then. The page has two loops and a few
/// clicks open at a time.
inline constexpr int kLiveConnections = 16;

/**
 * @brief The live page's server, polled on the emulator's thread.
 *
 * The simulator holds one in the live mode (`Simulator`, with
 * `SimulatorOptions::live_port`), which answers one connection at a time and
 * closes it after the answer.
 */
class LiveServer {
public:
  /**
   * @brief A server that does not listen yet, with no sound rate.
   * @param input Takes the page's keys and mouse; it outlives the server.
   * @param picture Gives the page's frames; it outlives the server.
   * @param page_path The page's file, read at each request for `/`; any
   *        path, absolute where the program's folder is not the tree's, as
   *        the simulator's is not. The simulator passes `live_page.html`'s
   *        path in the tree (`kLivePageFile` in `simulator.cpp`); `/` is
   *        answered `404` while the file cannot be opened.
   * @param send_wait How long a connection may take no byte of its answer
   *        before the server closes it: `kLiveSendMilliseconds` by default, as
   *        the simulator has it, or any positive time. A test whose reader
   *        pauses on purpose gives a time no scheduling delay reaches, so the
   *        test does not race this deadline.
   */
  LiveServer(SimInput &input, const SimPicture &picture, std::string_view page_path,
             std::chrono::milliseconds send_wait = std::chrono::milliseconds{kLiveSendMilliseconds})
      : m_pInput(&input), m_pPicture(&picture), m_PagePath(page_path), m_SendWait(send_wait) {}
  LiveServer(const LiveServer &) = delete;
  LiveServer &operator=(const LiveServer &) = delete;
  LiveServer(LiveServer &&) = delete;
  LiveServer &operator=(LiveServer &&) = delete;

  /** @brief Closes the listening socket. */
  ~LiveServer() { CloseSocket(m_nListener); }

  /**
   * @brief Starts listening on `127.0.0.1`.
   * @param port The port; `0` for any port that is free, which `Port()` then
   *        names.
   * @return `false` if the socket cannot be made, bound or put to listen, as
   *         when another socket listens on @p port.
   */
  [[nodiscard]] bool Listen(std::uint16_t port);

  /**
   * @brief The port the server listens on.
   * @return The port after a successful `Listen()`; `0` before.
   */
  [[nodiscard]] std::uint16_t Port() const { return m_nPort; }

  /**
   * @brief Sets the sound's rate, and drops the sound kept.
   *
   * The simulator calls it as the emulator opens its sound output
   * (`Simulator::OpenSound()`), with the output's rate. The server keeps
   * `kLiveSoundSeconds` of sound at it.
   *
   * @param rate The rate in Hz, any, which `/audio` names in
   *        `kSoundRateField`; `0` keeps no sound, as before the first call.
   */
  void SetSoundRate(unsigned rate);

  /**
   * @brief Keeps sound for the page, mixed to mono.
   *
   * Each frame's sample is the average of its channels. Past
   * `kLiveSoundSeconds` at the rate, the oldest samples are dropped.
   *
   * @param samples The frames' samples, interleaved; a frame left incomplete
   *        at the end is not kept.
   * @param channels The samples a frame, `1` or `2`; `0` keeps nothing.
   */
  void AddSound(std::span<const std::int16_t> samples, unsigned channels);

  /**
   * @brief Answers the connections waiting, up to `kLiveConnections`, without
   *        waiting for one.
   *
   * Each request has `kRequestMilliseconds` to arrive. Does nothing before
   * `Listen()`.
   */
  void Poll();

private:
  /**
   * @brief Reads a connection's request and answers it; `Poll()` closes the
   *        connection after.
   * @param connection The connection.
   */
  void Answer(int connection);

  /**
   * @brief Answers with the page, read from `m_PagePath` at each request, or
   *        `404` if the file cannot be opened.
   * @param connection The connection.
   */
  void SendPage(int connection) const;

  /**
   * @brief Answers with the screen: its width and height, then its pixels.
   *
   * The pixels are converted and sent a few kilobytes at a time, so the
   * frame is never held whole.
   *
   * @param connection The connection.
   */
  void SendFrame(int connection) const;

  /**
   * @brief Answers with the sound kept, and its rate; the sound is dropped.
   *
   * The samples are converted and sent a few kilobytes at a time, as the
   * frame's pixels are.
   *
   * @param connection The connection.
   */
  void SendSound(int connection);

  /**
   * @brief Queues the key a query names for the emulator.
   * @param query The request's query: `u`, the usage, of which only the low
   *        byte is kept, and `p`, `0` for let go and any other number for
   *        pressed; each is `0` where it is missing or no number.
   */
  void TakeKey(std::string_view query);

  /**
   * @brief Moves the mouse as a query says.
   * @param query The request's query: `x` and `y`, the movement, and `b`, the
   *        buttons held; each is `0` where it is missing or no number.
   */
  void TakeMouse(std::string_view query);

  SimInput *m_pInput;            ///< Takes the page's keys and mouse; never null.
  const SimPicture *m_pPicture;  ///< Gives the page's frames; never null.
  std::string m_PagePath;        ///< The page's file, as the constructor names it; no default.
  /// How long a connection may take no byte of its answer, as the constructor
  /// names it; `kLiveSendMilliseconds` by default.
  std::chrono::milliseconds m_SendWait{kLiveSendMilliseconds};
  int m_nListener = kNoSocket;   ///< The listening socket; `kNoSocket` before `Listen()`.
  std::uint16_t m_nPort = 0;     ///< The port it listens on; `0` before `Listen()`.
  unsigned m_nSoundRate = 0;     ///< The sound's rate in Hz; `0` before `SetSoundRate()`.
  /// The sound kept, `kLiveSoundSeconds` at `m_nSoundRate` of room; none at
  /// the start.
  HeapArray<std::int16_t> m_Sound;
  /// The samples of `m_Sound` that hold sound, oldest first, from `0` to its
  /// size; `0` at the start and after each `/audio`.
  std::size_t m_nSoundSamples = 0;
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_LIVE_LIVE_SERVER_HPP_
