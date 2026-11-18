/**
 * @file admin_server.hpp
 * @brief The admin's HTTP server on the desktop's sockets: one thread, `poll()` to wait, and the shared `Server` to move the bytes.
 *
 * The server listens on the loopback and, in each turn of its loop, waits in
 * `poll()` for the sockets its connections wait on, then lets the shared
 * `admin::Server` accept, read, answer, send and close. It decides nothing
 * about a request: the `Frame` behind the connections does.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_ADMIN_ADMIN_SERVER_HPP_
#define PRVSLY_BOARDS_DESKTOP_ADMIN_ADMIN_SERVER_HPP_

#include "boards/desktop/admin/host_peer.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/server.hpp"

#include <atomic>
#include <cstdint>

namespace prvsly::desktop {

/// The longest `poll()` waits in `AdminServer::Run()`, in milliseconds: `50`. It is how soon a deadline is noticed, an event of a stream that is due is sent, and a stop is seen.
inline constexpr int kPollMilliseconds = 50;

/** @brief Serves the admin over TCP on the loopback. */
class AdminServer {
public:
  /**
   * @brief A server that is not listening yet.
   * @param frame Answers the requests; it outlives the server.
   * @param log Takes the log lines; it outlives the server.
   * @param deadlines The idle and head deadlines of every connection; the admin's, `admin::RequestDeadlines{}`, by default.
   */
  AdminServer(admin::Frame &frame, admin::LogSink &log, admin::RequestDeadlines deadlines = {}) : m_Server(frame, log, m_Listener, deadlines) {}
  AdminServer(const AdminServer &) = delete;
  AdminServer &operator=(const AdminServer &) = delete;
  AdminServer(AdminServer &&) = delete;
  AdminServer &operator=(AdminServer &&) = delete;

  /** @brief Closes every connection and the listening socket. */
  ~AdminServer() { m_Server.CloseAll(); }

  /**
   * @brief Starts listening on the loopback.
   * @param port The port; `0` for any port that is free, which `Port()` then names.
   * @return `false` if the socket cannot be made, bound or put to listen.
   */
  [[nodiscard]] bool Listen(std::uint16_t port) { return m_Listener.Listen(port); }

  /**
   * @brief The port the server listens on.
   * @return The port after a successful `Listen()`; `0` before.
   */
  [[nodiscard]] std::uint16_t Port() const { return m_Listener.Port(); }

  /**
   * @brief Serves until told to stop.
   * @param stop Set by another thread to end the loop within `kPollMilliseconds`; the connections are closed when it does.
   */
  void Run(const std::atomic<bool> &stop);

private:
  /**
   * @brief Waits for the sockets to become ready, once, and serves them.
   * @param timeout_milliseconds The longest to wait.
   */
  void Step(int timeout_milliseconds);

  HostListener m_Listener;  ///< The listening socket; it outlives the server below, which holds a reference to it.
  admin::Server m_Server;   ///< Moves the bytes between the sockets and the connections.
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_ADMIN_ADMIN_SERVER_HPP_
