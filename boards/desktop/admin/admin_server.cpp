/**
 * @file admin_server.cpp
 * @brief The admin's server on the desktop's sockets: see `admin_server.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/admin/admin_server.hpp"

#include <poll.h>

#include <array>
#include <chrono>
#include <cstddef>

namespace prvsly::desktop {

namespace {

/**
 * @brief The time in seconds on a clock that only goes forward.
 * @return Seconds since the clock's start.
 */
double NowSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/**
 * @brief The events a connection waits for.
 * @param waiting What the connection waits for.
 * @return `POLLIN` if it has room to receive, `POLLOUT` if it has an answer to send, both, or neither.
 */
short EventsWanted(const admin::Waiting &waiting) {
  unsigned wanted = 0;
  wanted |= waiting.for_receive ? static_cast<unsigned>(POLLIN) : 0U;
  wanted |= waiting.for_send ? static_cast<unsigned>(POLLOUT) : 0U;
  return static_cast<short>(wanted);
}

}  // namespace

void AdminServer::Run(const std::atomic<bool> &stop) {
  while (!stop.load()) {
    Step(kPollMilliseconds);
  }
  m_Server.CloseAll();
}

void AdminServer::Step(int timeout_milliseconds) {
  std::array<pollfd, admin::kConnectionSlots + 1> sockets{};
  std::size_t count = 0;
  sockets.at(count) = {.fd = m_Listener.Handle(), .events = POLLIN, .revents = 0};
  ++count;
  for (std::size_t slot = 0; slot < admin::kConnectionSlots; ++slot) {
    const admin::Waiting waiting = m_Server.WaitingFor(slot);
    if (waiting.handle != admin::kNoHandle) {
      sockets.at(count) = {.fd = waiting.handle, .events = EventsWanted(waiting), .revents = 0};
      ++count;
    }
  }
  static_cast<void>(poll(sockets.data(), static_cast<nfds_t>(count), timeout_milliseconds));  // a failed or interrupted poll is a step with nothing ready
  const double now = NowSeconds();
  m_Server.Accept(now);
  m_Server.Serve(now);
}

}  // namespace prvsly::desktop
