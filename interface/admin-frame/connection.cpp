/**
 * @file connection.cpp
 * @brief The connection state machine: see `connection.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/connection.hpp"

#include "host/profiler.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/request.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace prvsly::admin {

Connection::Connection(Frame &frame, LogSink &log, SourceAddress source, double now, std::uint8_t lane,  // NOLINT(bugprone-easily-swappable-parameters): an address, a time and a lane
                       RequestDeadlines deadlines)
    : m_pFrame(&frame), m_pLog(&log), m_Source(source), m_nLane(lane), m_Deadlines(deadlines) {
  Enter(ConnectionState::kIdle, m_Deadlines.idle, now);
}

Connection::~Connection() {
  EndRequest();
  if (m_pStream != nullptr) {
    m_pStream->Ended();
  }
  if (m_pChannel != nullptr) {
    m_pChannel->Ended();
  }
  if (m_pLate != nullptr) {
    m_pLate->Dropped();
  }
  if (m_pSink != nullptr) {
    m_pSink->Abandon();
  }
  DropSource();
}

void Connection::BeginRequest() {
  m_bAnswering = true;
  profiler::MarkBegin(profiler::Mark::AdminRequest, m_nLane);
}

void Connection::EndRequest() {
  if (std::exchange(m_bAnswering, false)) {
    profiler::MarkEnd(profiler::Mark::AdminRequest, m_nLane);
  }
}

void Connection::DropSource() {
  if (m_pSource != nullptr) {
    m_pSource->Release();
    m_pSource = nullptr;
  }
}

std::span<char> Connection::Space() {
  if (m_bEnding) {
    return {};
  }
  return std::span<char>(m_Received).subspan(m_nReceived);
}

void Connection::Received(std::size_t count, double now) {  // NOLINT(bugprone-easily-swappable-parameters): a count and a time
  if (m_pStream != nullptr) {
    // A stream is the connection's last answer, so what the browser sends after it is dropped, and the buffer stays empty to take more.
    return;
  }
  m_nReceived += std::min(count, Space().size());
  if (m_pChannel != nullptr) {
    // Frames that come while the 101 or a frame of the server is still on its way wait until it is out (`Sent()`).
    if (m_State == ConnectionState::kWebSocket) {
      Decode(now);
    }
    return;
  }
  if (m_pSink != nullptr) {
    FeedSink(now);
    return;
  }
  Advance(now);
}

void Connection::Pump(double now) {
  if (m_State == ConnectionState::kAwaiting) {
    AnswerLate(now);
    return;
  }
  if (m_State == ConnectionState::kWebSocket) {
    Decode(now);
    if (m_State != ConnectionState::kWebSocket) {
      return;
    }
    const ChannelOutput output = m_pChannel->Next(now, m_Payload);
    const std::size_t bytes = std::min(output.bytes, m_Payload.size());
    std::size_t size = 0;
    if (bytes > 0) {
      size = http::WriteServerFrame(http::WebSocketOpcode::kBinary, std::span<const char>(m_Payload).first(bytes), m_Wire);
    }
    if (output.close_code != 0) {
      size += http::WriteCloseFrame(output.close_code, std::span(m_Wire).subspan(size));
      m_bEnding = true;
    }
    if (size > 0 || m_bEnding) {
      SendFrame(size, now);
    }
    return;
  }
  if (m_State != ConnectionState::kStreaming) {
    return;
  }
  const std::size_t written = m_pStream->Next(now, std::span(m_Wire).first(kEventBytesMax));
  if (written == 0) {
    return;
  }
  m_nWire = std::min(written, kEventBytesMax);
  m_nSent = 0;
  Enter(ConnectionState::kWriting, kWriteSeconds, now);
}

std::span<const char> Connection::Pending() const { return std::span<const char>(m_Wire).subspan(m_nSent, m_nWire - m_nSent); }

void Connection::Sent(std::size_t count, double now) {  // NOLINT(bugprone-easily-swappable-parameters): a count and a time
  m_nSent += count;
  m_nAnswerSent += count;
  if (m_nSent < m_nWire) {
    m_dDeadline = now + kWriteSeconds;
    return;
  }
  m_nWire = 0;
  m_nSent = 0;
  TopUp();
  if (m_nWire > 0) {
    m_dDeadline = now + kWriteSeconds;
    return;
  }
  EndRequest();
  if (m_bEnding) {
    return;
  }
  if (m_pStream != nullptr) {
    Enter(ConnectionState::kStreaming, kNoDeadline, now);
    return;
  }
  if (m_pChannel != nullptr) {
    Enter(ConnectionState::kWebSocket, kNoDeadline, now);
    Decode(now);
    return;
  }
  Enter(ConnectionState::kIdle, m_Deadlines.idle, now);
  Advance(now);
}

bool Connection::Done() const { return m_bEnding && m_nWire == 0; }

bool Connection::Expired(double now) const { return !Done() && now > m_dDeadline; }

void Connection::ReportCut(std::string_view cause) const {
  if (m_pStream != nullptr || m_nAnswerSent >= m_nAnswerBytes) {
    return;
  }
  std::array<char, kCutLineBytesMax> line{};
  const LogEntry answer{.source = m_Source, .method = m_AnswerMethod, .path = {m_AnswerRoute.data(), m_nAnswerRoute}, .status = m_nAnswerStatus, .reason = {}};
  const std::size_t size = WriteCutLine({.answer = answer, .sent = m_nAnswerSent, .total = m_nAnswerBytes, .cause = cause}, line);
  if (size > 0) {
    m_pLog->Write({line.data(), size});
  }
}

void Connection::Enter(ConnectionState state, double seconds, double now) {
  m_State = state;
  m_dDeadline = now + seconds;
}

void Connection::Consume(std::size_t count) {
  const std::span<char> held = std::span(m_Received).first(m_nReceived);
  std::shift_left(held.begin(), held.end(), static_cast<std::ptrdiff_t>(count));
  m_nReceived -= count;
}

void Connection::TopUp() {
  if (m_pSource == nullptr) {
    return;
  }
  const std::size_t size = m_pSource->Size();
  const std::span<char> room = std::span(m_Wire).subspan(m_nWire);
  const std::size_t wanted = std::min(room.size(), size - m_nSourceRead);
  const std::size_t read = wanted == 0 ? 0 : std::min(m_pSource->Read(m_nSourceRead, room.first(wanted)), wanted);
  m_nWire += read;
  m_nSourceRead += read;
  if (m_nSourceRead >= size) {
    DropSource();
  } else if (read == 0) {
    // The source cannot read on, so the length the head promised is never met: the client is told by the connection ending.
    ReportCut(kCutBySource);
    DropSource();
    m_bEnding = true;
  }
}

void Connection::Deliver(const Answer &answer, const http::RequestHead &head, bool readable, double now) {
  // The wire holds the largest head and the largest JSON body an answer has, so Write() always fits it.
  m_nWire = answer.Write(m_Wire);
  m_nSent = 0;
  m_pSource = answer.Source();
  m_nSourceRead = 0;
  if (m_nWire == 0) {
    // No head went out, so nothing of the body will: it goes back at once.
    DropSource();
  }
  const std::string_view path = readable ? head.path : kLogNoRoute;
  m_nAnswerBytes = m_nWire + (m_pSource != nullptr ? m_pSource->Size() : 0);
  m_nAnswerSent = 0;
  m_nAnswerRoute = std::min(path.size(), m_AnswerRoute.size());
  std::copy_n(path.begin(), m_nAnswerRoute, m_AnswerRoute.begin());
  m_AnswerMethod = head.method;
  m_nAnswerStatus = answer.Status();
  if (ShouldLog(path, answer.Status())) {
    std::array<char, kLogLineBytesMax> line{};
    const std::size_t size = WriteLogLine({.source = m_Source, .method = head.method, .path = path, .status = answer.Status(), .reason = answer.Reason()}, line);
    if (size > 0) {
      m_pLog->Write({line.data(), size});
    }
  }
  // After the request's line, so a source that gives out at once is logged as cut after it.
  TopUp();
  ++m_nRequests;
  m_pStream = answer.Stream();
  m_pChannel = answer.Channel();
  // A stream's head says the connection closes, which it does when the stream ends and not after the head.
  m_bEnding = m_bEnding || (answer.Closing() && m_pStream == nullptr);
  if (const std::optional<PowerAction> power = answer.PowerRequested()) {
    m_oPower = power;
  }
  Enter(ConnectionState::kWriting, kWriteSeconds, now);
}

void Connection::AnswerLate(double now) {
  if (!m_pLate->Ready()) {
    return;
  }
  // The request stays at the start of the buffer until it is answered, so its head is read again for the log rather than kept as views into bytes that move.
  http::RequestHead head;
  static_cast<void>(http::ParseRequestHead({m_Received.data(), m_nReceived}, head));
  std::array<char, kAnswerBodyBytesMax> storage{};
  Answer answer(storage);
  if (m_bLateCloses) {
    answer.CloseConnection();
  }
  std::exchange(m_pLate, nullptr)->Write(answer);
  Deliver(answer, head, true, now);
  if (!m_bEnding) {
    Consume(std::exchange(m_nLateBytes, 0));
  }
}

void Connection::FeedSink(double now) {
  const std::size_t arrived = m_nReceived - m_nSinkHead;
  const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(arrived, m_nSinkLeft));
  if (count > 0) {
    m_pSink->Take(std::span<const char>(m_Received).subspan(m_nSinkHead, count));
    m_nSinkLeft -= count;
    m_dDeadline = now + kBodySeconds;
    // The bytes after the body, the start of a next request, move up behind the kept head.
    const std::span<char> behind_head = std::span(m_Received).subspan(m_nSinkHead, arrived);
    std::shift_left(behind_head.begin(), behind_head.end(), static_cast<std::ptrdiff_t>(count));
    m_nReceived -= count;
  }
  if (m_nSinkLeft == 0) {
    AnswerSink(now);
  }
}

void Connection::AnswerSink(double now) {
  // The head stays at the start of the buffer until the body is whole, so it is read again for the log rather than kept as views into bytes that move.
  http::RequestHead head;
  static_cast<void>(http::ParseRequestHead({m_Received.data(), m_nSinkHead}, head));
  std::array<char, kAnswerBodyBytesMax> storage{};
  Answer answer(storage);
  if (m_bSinkCloses) {
    answer.CloseConnection();
  }
  std::exchange(m_pSink, nullptr)->Finish(answer);
  Deliver(answer, head, true, now);
  if (!m_bEnding) {
    Consume(std::exchange(m_nSinkHead, 0));
  }
}

void Connection::Advance(double now) {
  if (m_bEnding || m_pSink != nullptr || m_pChannel != nullptr || m_State == ConnectionState::kWriting || m_State == ConnectionState::kAwaiting) {
    return;
  }
  if (m_nReceived == 0) {
    return;
  }
  if (m_State == ConnectionState::kIdle) {
    Enter(ConnectionState::kHead, m_Deadlines.head, now);
  }
  http::RequestHead head;
  const http::HeadResult parsed = http::ParseRequestHead({m_Received.data(), m_nReceived}, head);
  if (parsed.state == http::HeadState::kIncomplete) {
    return;
  }
  std::array<char, kAnswerBodyBytesMax> storage{};
  Answer answer(storage);
  if (parsed.state == http::HeadState::kRefused) {
    BeginRequest();
    RefuseHead(parsed.status, answer);
    Deliver(answer, head, false, now);
    return;
  }
  const std::size_t body_bytes = BodyFollows(head) ? 0 : static_cast<std::size_t>(head.content_length.value_or(0));
  const std::size_t request_bytes = parsed.length + body_bytes;
  if (m_nReceived < request_bytes) {
    if (m_State != ConnectionState::kBody) {
      Enter(ConnectionState::kBody, kBodySeconds, now);
    }
    return;
  }
  BeginRequest();
  if (!head.keeps_alive || m_nRequests + 1 >= kRequestsMax) {
    answer.CloseConnection();
  }
  m_pFrame->Handle(Request{.head = &head, .body = std::string_view(m_Received.data(), m_nReceived).substr(parsed.length, body_bytes), .source = m_Source, .now = now}, answer);
  if (LateAnswer *late = answer.Late()) {
    m_pLate = late;
    m_nLateBytes = request_bytes;
    m_bLateCloses = answer.Closing();
    Enter(ConnectionState::kAwaiting, kNoDeadline, now);
    return;
  }
  if (BodySink *sink = answer.Sink()) {
    m_pSink = sink;
    m_nSinkLeft = head.content_length.value_or(0);
    m_nSinkHead = parsed.length;
    m_bSinkCloses = answer.Closing();
    Enter(ConnectionState::kBody, kBodySeconds, now);
    FeedSink(now);
    return;
  }
  Deliver(answer, head, true, now);
  if (m_pStream != nullptr) {
    // Nothing after the request that opened a stream is answered, so it is dropped with the request.
    m_nReceived = 0;
  } else if (!m_bEnding) {
    // After a WebSocket's 101 the bytes behind the request are its first frames, so they stay.
    Consume(request_bytes);
  }
}

void Connection::Decode(double now) {
  while (m_State == ConnectionState::kWebSocket && !m_bEnding) {
    const http::FrameResult frame = http::ReadClientFrame({m_Received.data(), m_nReceived}, m_Payload);
    if (frame.state == http::FrameState::kIncomplete) {
      return;
    }
    if (frame.state == http::FrameState::kRefused) {
      CloseWith(frame.close_code, now);
      return;
    }
    const std::span<const char> payload = std::span<const char>(m_Payload).first(frame.payload_bytes);
    switch (frame.opcode) {
      case http::WebSocketOpcode::kText:
      case http::WebSocketOpcode::kBinary:
        if (!m_pChannel->Take(frame.opcode, payload, now)) {
          return;
        }
        Consume(frame.length);
        break;
      case http::WebSocketOpcode::kPing:
        Consume(frame.length);
        SendFrame(http::WriteServerFrame(http::WebSocketOpcode::kPong, payload, m_Wire), now);
        return;
      case http::WebSocketOpcode::kPong:
        Consume(frame.length);
        break;
      case http::WebSocketOpcode::kClose:
        Consume(frame.length);
        CloseWith(frame.close_code, now);
        return;
      case http::WebSocketOpcode::kContinuation:
        // `ReadClientFrame()` refuses a continuation, so none arrives here whole.
        CloseWith(http::kCloseProtocolError, now);
        return;
    }
  }
}

void Connection::SendFrame(std::size_t size, double now) {  // NOLINT(bugprone-easily-swappable-parameters): a count and a time
  m_nWire = size;
  m_nSent = 0;
  if (size == 0) {
    m_bEnding = true;
    return;
  }
  Enter(ConnectionState::kWriting, kWriteSeconds, now);
}

void Connection::CloseWith(std::uint16_t code, double now) {
  m_bEnding = true;
  SendFrame(http::WriteCloseFrame(code, m_Wire), now);
}

}  // namespace prvsly::admin
