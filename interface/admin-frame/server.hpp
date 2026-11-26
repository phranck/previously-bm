/**
 * @file server.hpp
 * @brief The admin's server: a table of clients, and the loop step that moves bytes between their sockets and their connections.
 *
 * The server owns a `Connection` and a `Peer` for each slot of the
 * `ConnectionTable`. A step accepts the clients that are waiting, tells the
 * frame's sets of routes the time, then serves every slot once: it reads
 * everything that has arrived into the connection, as far as the connection has
 * room, takes the event that is due from a stream, sends the piece of an answer
 * that waits, and closes a connection that is done, gone or late. A large body
 * goes out one piece a step, so every other slot is served between two of its
 * pieces. The server decides nothing about a request (the `Frame` behind the
 * connections does) and waits for nothing, so the caller decides how a step is
 * paced: the desktop waits in `poll()` for the sockets, the Pi sleeps between
 * steps, and yields only while `Sending()` or `Receiving()`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_SERVER_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_SERVER_HPP_

#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/connection_table.hpp"
#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/peer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace prvsly::admin {

/// The seconds the server waits for the client to close its end after an answer that restarts the machine or switches it off, before the machine acts anyway: `2`.
inline constexpr double kPowerPeerSeconds = 2.0;

/**
 * @brief The most bytes the server hands a socket in one `Peer::Send()`: `1460`, the payload of one TCP segment on an Ethernet or a Wi-Fi link.
 *
 * Circle's socket on a Pi takes a call's bytes whole while fewer than 64 KiB
 * of what it took wait for the client's acknowledgement, and none otherwise
 * (`TCP_CONFIG_TX_THRESHOLD` and `CTCPConnection::GetStatus()` in Circle's
 * `lib/net/tcpconnection.cpp`). A call of the whole wire (`kWireBytesMax`)
 * would then go in only once the client had acknowledged up to 64 KiB, which a
 * Pi's Wi-Fi carries in more than `kWriteSeconds`, and the connection's write
 * deadline (`Connection::Sent()`) would end an answer the client is still
 * taking. With pieces of one segment, the socket takes the next piece as soon
 * as the client acknowledges one, so the deadline passes only when the client
 * takes nothing.
 */
inline constexpr std::size_t kSendPieceBytes = 1460;

/// The bytes the server reads and drops at a time from a client it waits on to close: `64`.
inline constexpr std::size_t kLingerReadBytes = 64;

/// The log's line as the machine acts on an answer that restarts it or switches it off, once the whole answer was out and its client closed its end: the client had read the answer before the machine went down. `tests/pi/reboot_response.py` reads the three lines from this file by their names, and looks for this one in the Pi's log before the kernel's `"Rebooting"`.
inline constexpr std::string_view kPowerAfterCloseLine = "the client took the answer and closed its end, so the machine acts on it now";
/// The log's line as the machine acts on such an answer after its client kept its end open for `kPowerPeerSeconds`: whether the client read the answer is not known.
inline constexpr std::string_view kPowerAfterWaitLine = "the client kept its end open after the answer, so the machine acts on it now";
/// The log's line as the machine acts on such a request though its client failed or was late before the whole answer was out.
inline constexpr std::string_view kPowerWithoutAnswerLine = "the client failed before it took the answer, so the machine acts on it now";

/** @brief What a slot's connection waits for, so a poll loop can wait for the same. */
struct Waiting {
  int handle = kNoHandle;        ///< The peer's `Peer::Handle()`; `kNoHandle` for a free slot and for a peer without one. `kNoHandle` by default.
  bool for_receive = false;      ///< Whether the connection has room for more bytes. `false` by default.
  bool for_send = false;         ///< Whether an answer waits to be sent. `false` by default.
};

/** @brief Moves the bytes between the clients' sockets and their connections. */
class Server {
public:
  /**
   * @brief A server with no clients.
   * @param frame Answers the requests; it outlives the server.
   * @param log Takes the log lines; it outlives the server.
   * @param listener Where the clients come from; it outlives the server.
   * @param deadlines The idle and head deadlines of every connection; the admin's, `RequestDeadlines{}`, by default.
   */
  Server(Frame &frame, LogSink &log, Listener &listener, RequestDeadlines deadlines = {})
      : m_pFrame(&frame), m_pLog(&log), m_pListener(&listener), m_Deadlines(deadlines) {}
  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;
  Server(Server &&) = delete;
  Server &operator=(Server &&) = delete;
  ~Server() = default;

  /**
   * @brief Takes every client that is waiting, and gives each a slot where the table allows.
   * @param now The time in seconds, from any steady clock the caller keeps.
   */
  void Accept(double now);

  /**
   * @brief Tells the frame's sets of routes the time (`Frame::Tick()`), so they move their work on, then serves every slot once: reads, answers, takes a stream's event, sends one piece of what waits, and closes what is done, gone or late.
   * @param now The time in seconds.
   */
  void Serve(double now);

  /** @brief Closes every client. */
  void CloseAll();

  /**
   * @brief What the connection in a slot waits for.
   * @param slot A slot from `0` to `kConnectionSlots - 1`.
   * @return What it waits for; the default for a free slot.
   */
  [[nodiscard]] Waiting WaitingFor(std::size_t slot) const;

  /**
   * @brief Whether the last `Serve()` stopped a slot at the end of a piece of its answer while the socket still took bytes and the next piece already waits.
   * @return `true` if so, and the caller steps again at once instead of pausing; `false` when every answer is out or every socket that has one waiting took all it could, which is the default.
   */
  [[nodiscard]] bool Sending() const { return m_bSending; }

  /**
   * @brief Whether the last `Serve()` took bytes from a client.
   * @return `true` if so, and the caller steps again at once, since the rest of a request's body follows on the client's heels; `false` when no client sent anything, which is the default.
   */
  [[nodiscard]] bool Receiving() const { return m_bReceiving; }

private:
  /** @brief How sending a slot's answer ended for one step. */
  enum class SendResult : std::uint8_t {
    kBroken,     ///< The socket failed; the caller closes the slot.
    kHeld,       ///< Nothing waits any more, or the socket takes no more for now.
    kNextPiece,  ///< A whole piece went out and the next one waits for the next step.
  };

  /** @brief One slot: the client's socket and the connection over it. */
  struct Client {
    std::unique_ptr<Peer> peer;                ///< The client's socket; null for a free slot.
    std::unique_ptr<Connection> connection;    ///< What speaks HTTP over it; null for a free slot.
    bool peer_gone = false;                    ///< Whether the peer closed its end; the answers waiting are still sent. `false` by default.
    bool lingering = false;                    ///< Whether the answer that restarts the machine or switches it off is out and the slot waits for the client to close; `false` by default.
    double linger_until = 0.0;                 ///< The time in seconds the wait ends; `0` by default.
  };

  /**
   * @brief Waits for the client of a slot to close its end after the answer that restarts the machine or switches it off, and has the machine act when it has or the time is up (`Abandon()`).
   * @param slot The slot, which holds a lingering client.
   * @param now The time in seconds.
   */
  void Linger(std::size_t slot, double now);

  /**
   * @brief Moves the bytes of one slot, and ends its connection if it is done, gone or late.
   * @param slot The slot.
   * @param now The time in seconds.
   *
   * A streaming connection whose peer is still there takes its next event that
   * is due (`Connection::Pump()`) before the server sends. A connection that
   * ends because its send broke or its deadline passed first logs how much of
   * the answer it was sending went out (`Connection::ReportCut()`).
   */
  void ServeSlot(std::size_t slot, double now);

  /**
   * @brief Reads everything that has arrived from a slot's client into its connection, as long as the connection has room, and at most `kReceiveBytesMax` bytes.
   * @param client The slot's client, which holds a peer and a connection.
   * @param now The time in seconds.
   * @return `true` if any byte arrived; `false` otherwise. A peer that closed its end is marked `peer_gone`.
   *
   * Circle's socket hands over one TCP segment a call (`CirclePeer::Receive()`),
   * so the reading goes on until the socket has nothing more. The bound holds a
   * client that keeps sending to a stream, whose connection drops what arrives
   * and so never runs out of room, to one buffer's worth a step.
   */
  [[nodiscard]] static bool ReceiveArrived(Client &client, double now);

  /**
   * @brief Sends the piece of the answer that waits, as far as the socket takes it, and stops at its end.
   * @param client The slot's client, which holds a peer and a connection.
   * @param now The time in seconds.
   * @return `SendResult::kBroken` if the socket is broken, and the caller closes the slot then; `SendResult::kNextPiece` if the piece went out whole and a body from a source has its next piece waiting; `SendResult::kHeld` otherwise.
   */
  [[nodiscard]] static SendResult SendPending(Client &client, double now);

  /**
   * @brief Closes the slot of a client that failed, is late or was waited for, and then has the machine restart or switch off if its last request asked for that (`Frame::Power()`): the request was allowed, whether or not the client read the answer.
   * @param slot The slot, which holds a client.
   * @param cause The log's line that says why the machine acts, written before it does where the request asked for it: `kPowerAfterCloseLine`, `kPowerAfterWaitLine` or `kPowerWithoutAnswerLine`. No default.
   */
  void Abandon(std::size_t slot, std::string_view cause);

  /**
   * @brief Lets the peer read the last answer, then closes the slot.
   * @param slot The slot, which holds a client.
   */
  void Finish(std::size_t slot);

  /**
   * @brief Closes a slot's socket, drops its connection, and frees the slot in the table.
   * @param slot The slot.
   */
  void Close(std::size_t slot);

  Frame *m_pFrame;                                      ///< Answers the requests; never null.
  LogSink *m_pLog;                                      ///< Takes the log lines; never null.
  Listener *m_pListener;                                ///< Where the clients come from; never null.
  RequestDeadlines m_Deadlines;                         ///< The idle and head deadlines each connection is made with, from the constructor.
  ConnectionTable m_Table;                              ///< Which slots are taken, and by whom.
  std::array<Client, kConnectionSlots> m_Clients{};     ///< The slots' sockets and connections.
  bool m_bSending = false;                              ///< What `Sending()` answers: set by `Serve()` for the step it ran; `false` by default.
  bool m_bReceiving = false;                            ///< What `Receiving()` answers: set by `Serve()` for the step it ran; `false` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_SERVER_HPP_
