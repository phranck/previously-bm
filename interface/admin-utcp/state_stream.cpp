/**
 * @file state_stream.cpp
 * @brief The stream of the NeXT's run state: see `state_stream.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-utcp/state_stream.hpp"

#include "interface/admin-http/server_events.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-utcp/system_state.hpp"

#include <algorithm>

namespace prvsly::admin {

void StateStream::Open(const StateSources &sources, double now) {
  m_Sources = sources;
  m_Check.Restart(now);
  m_nSent = 0;
  m_bInUse = true;
}

std::size_t StateStream::Next(double now, std::span<char> out) {
  if (!m_bInUse || !m_Check.IsDue(now)) {
    return 0;
  }
  m_Check.Done(now);
  std::array<char, kEventBytesMax> data{};
  json::Writer body(data);
  WriteRunStateWithoutClocks(body, ReadRunState(*m_Sources.platform, *m_Sources.emulator));
  const std::string_view state = body.Written();
  if (body.Failed() || state == std::string_view(m_Sent.data(), m_nSent)) {
    return 0;
  }
  const std::size_t size = http::WriteEvent(kEventState, state, out);
  if (size != 0) {
    std::ranges::copy(state, m_Sent.begin());
    m_nSent = state.size();
  }
  return size;
}

void StateStream::Ended() {
  if (!m_bInUse) {
    return;
  }
  m_Sources.count->GiveBack(m_Sources.source);
  m_Sources = StateSources{};
  m_bInUse = false;
}

}  // namespace prvsly::admin
