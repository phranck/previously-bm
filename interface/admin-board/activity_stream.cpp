/**
 * @file activity_stream.cpp
 * @brief The stream Activity Monitor listens to: see `activity_stream.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/activity_stream.hpp"

#include "interface/admin-board/activity_readings.hpp"
#include "interface/admin-http/server_events.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <array>

namespace prvsly::admin {

void ActivityStream::Open(const StreamSources &sources, double now) {
  m_Sources = sources;
  m_Sampler = ActivitySampler{};
  m_Rest.Restart(now);
  m_Cores.Restart(now);
  m_bInUse = true;
}

std::size_t ActivityStream::Next(double now, std::span<char> out) {
  if (!m_bInUse) {
    return 0;
  }
  std::array<char, kEventBytesMax> data{};
  json::Writer body(data);
  body.BeginObject();
  std::string_view kind;
  if (m_Rest.IsDue(now)) {
    m_Rest.Sent(now);
    kind = kEventRest;
    WriteRestMembers(body, ReadRest(*m_Sources.platform, *m_Sources.board, *m_Sources.load, m_Sampler, now));
  } else if (m_Cores.IsDue(now)) {
    m_Cores.Sent(now);
    kind = kEventCores;
    WriteCoresMember(body, m_Sampler.Cores(*m_Sources.board, now));
  } else {
    return 0;
  }
  body.EndObject();
  return body.Failed() ? 0 : http::WriteEvent(kind, body.Written(), out);
}

void ActivityStream::Ended() {
  if (!m_bInUse) {
    return;
  }
  m_Sources.count->GiveBack(m_Sources.source);
  m_Sources = StreamSources{};
  m_bInUse = false;
}

}  // namespace prvsly::admin
