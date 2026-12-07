/**
 * @file live_server.cpp
 * @brief The live page's server: see `live_server.hpp`.
 *
 * A request's head is read by the admin's parser and its query by the
 * admin's reader (`interface/admin-http/`), so the live page's requests are
 * read as every other request of ours is. The page's path is the
 * constructor's.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/live/live_server.hpp"

#include "core/input/held_keys.hpp"
#include "core/input/mouse_motion.hpp"
#include "core/memory/span_at.hpp"
#include "interface/admin-http/query_number.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/response_head.hpp"

#include <poll.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <string>

namespace prvsly::desktop {

namespace {

constexpr std::string_view kPagePath = "/";        ///< The path of the page.
constexpr std::string_view kFramePath = "/frame";  ///< The path of the screen.
constexpr std::string_view kSoundPath = "/audio";  ///< The path of the sound.
constexpr std::string_view kKeyPath = "/key";      ///< The path of a key pressed or let go.
constexpr std::string_view kMousePath = "/mouse";  ///< The path of the mouse moved.

constexpr std::string_view kUsageKey = "u";    ///< `/key`'s parameter for the key's USB HID usage.
constexpr std::string_view kPressedKey = "p";  ///< `/key`'s parameter for pressed, not `0`, or let go, `0`.
constexpr std::string_view kRightKey = "x";    ///< `/mouse`'s parameter for the movement rightwards.
constexpr std::string_view kDownKey = "y";     ///< `/mouse`'s parameter for the movement downwards.
constexpr std::string_view kButtonsKey = "b";  ///< `/mouse`'s parameter for the buttons held.

/// What a parameter may be: any `int`. Outside it, as for no number at all,
/// the parameter counts as `0`.
constexpr http::NumberRange kAnyInt{.minimum = std::numeric_limits<int>::min(), .maximum = std::numeric_limits<int>::max()};

constexpr std::string_view kContentTypeField = "Content-Type";    ///< The field that names an answer's type.
constexpr std::string_view kCacheControlField = "Cache-Control";  ///< The field that says how an answer is kept.
constexpr std::string_view kNoStore = "no-store";                  ///< Keeps no answer: each frame and sound is new.
constexpr std::string_view kPageType = "text/html; charset=utf-8";  ///< The page's type.
constexpr std::string_view kBytesType = "application/octet-stream";  ///< The frame's and the sound's type.
constexpr std::string_view kTextType = "text/plain";                 ///< The type of `/key`'s and `/mouse`'s empty answer.

/// The bits of a key's usage that are kept: `0xFF`, a byte, so every usage
/// queued is below `256`.
constexpr unsigned kUsageMask = 0xFFU;
/// The bits in a byte: `8`.
constexpr unsigned kByteBits = 8;
/// A byte's bits: `0xFF`.
constexpr unsigned kByteMask = 0xFFU;
/// The bytes of a 16-bit word, a side of the frame, a pixel or a sample: `2`.
constexpr std::size_t kWordBytes = 2;
/// The bytes before the frame's pixels: its width and its height, `4`.
constexpr std::size_t kFrameSizeBytes = 2 * kWordBytes;
/// The room for an answer's head: `512` bytes, more than any of these has.
constexpr std::size_t kHeadBytes = 512;
/// The bytes of a frame's or a sound's body converted at a time, and sent
/// before the next are: `4096`, more than a row of the NeXT's `1120` pixels.
/// A frame of the NeXT's screen is about 1.9 MB, so it is never held whole.
constexpr std::size_t kChunkBytes = 4096;
static_assert(kChunkBytes % kWordBytes == 0, "a chunk holds whole words");
/// The fields an answer that worked has at most: its type, how it is kept,
/// and the sound's rate, `3`.
constexpr std::size_t kFieldsMax = 3;
/**
 * @brief Sends every byte, with a bounded wait while the connection takes none.
 *
 * The inactivity deadline starts after the last byte sent. `EINTR` and unrelated
 * poll wakeups recompute its remaining time instead of extending it. A partial
 * send still advances exactly that many bytes.
 *
 * @param connection The connection.
 * @param data The bytes, any.
 * @param send_wait How long the connection may take no byte, the server's
 *        (`LiveServer::m_SendWait`).
 * @return `true` once all are sent; `false` if the connection broke or made no
 *         progress for @p send_wait.
 */
bool SendAll(int connection, std::span<const char> data, std::chrono::milliseconds send_wait) {
  auto deadline = std::chrono::steady_clock::now() + send_wait;
  while (!data.empty()) {
    const int sent = TcpSend(connection, std::as_bytes(data));
    if (sent == kBroken) {
      return false;
    }
    if (sent > 0) {
      data = data.subspan(static_cast<std::size_t>(sent));
      deadline = std::chrono::steady_clock::now() + send_wait;
      continue;
    }
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    if (left <= 0) {
      return false;
    }
    pollfd waiting{.fd = connection, .events = POLLOUT, .revents = 0};
    const int ready = poll(&waiting, 1, static_cast<int>(left));
    if (ready == 0) {
      return false;
    }
    if (ready < 0 && errno != EINTR) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Sends an answer's head.
 * @param connection The connection.
 * @param send_wait As `SendAll()`.
 * @param head The head, whose length is the body's and which ends the
 *        connection after the answer.
 * @return `true` once it is sent; `false` if it does not fit `kHeadBytes` or
 *         the connection broke, and then no body is to follow.
 */
bool SendHead(int connection, std::chrono::milliseconds send_wait, const http::ResponseHead &head) {
  std::array<char, kHeadBytes> written{};
  const std::size_t length = http::WriteResponseHead(head, written);
  return length != 0 && SendAll(connection, std::span<const char>{written}.first(length), send_wait);
}

/**
 * @brief Sends the head of an answer that worked, which no browser keeps.
 * @param connection The connection.
 * @param send_wait As `SendAll()`.
 * @param type Its type, such as `kBytesType`.
 * @param length The bytes of the body that follows, any number.
 * @param extra A field after the others, or `std::nullopt` for none, the
 *        default.
 * @return As `SendHead()`.
 */
bool SendOkHead(int connection, std::chrono::milliseconds send_wait, std::string_view type, std::size_t length,
                const std::optional<http::HeaderField> &extra = std::nullopt) {
  const std::array<http::HeaderField, kFieldsMax> fields{{{.name = kContentTypeField, .value = type},
                                                           {.name = kCacheControlField, .value = kNoStore},
                                                           extra.value_or(http::HeaderField{})}};
  return SendHead(connection, send_wait,
                  {.status = http::kStatusOk,
                   .fields = std::span<const http::HeaderField>{fields}.first(extra ? kFieldsMax : kFieldsMax - 1),
                   .content_length = length,
                   .closing = true,
                   .with_length = true});
}

/**
 * @brief Sends an answer that worked, its head and its body.
 * @param connection The connection.
 * @param send_wait As `SendAll()`.
 * @param type Its type, such as `kPageType`.
 * @param body Its body, any bytes.
 */
void SendOk(int connection, std::chrono::milliseconds send_wait, std::string_view type, std::span<const char> body) {
  if (SendOkHead(connection, send_wait, type, body.size())) {
    static_cast<void>(SendAll(connection, body, send_wait));  // a page that went away needs nothing more
  }
}

/**
 * @brief Sends `404` without a body.
 * @param connection The connection.
 * @param send_wait As `SendAll()`.
 */
void SendNotFound(int connection, std::chrono::milliseconds send_wait) {
  static_cast<void>(SendHead(connection, send_wait, {.status = http::kStatusNotFound, .fields = {}, .content_length = 0, .closing = true, .with_length = true}));  // a page that went away needs nothing more
}

/**
 * @brief Writes a 16-bit word little endian.
 * @param out Where.
 * @param at Its first byte's place; it and the next are in @p out.
 * @param word The word.
 */
void PutWord(std::span<char> out, std::size_t at, std::uint16_t word) {
  At(out, at) = static_cast<char>(word & kByteMask);
  At(out, at + 1) = static_cast<char>(word >> kByteBits);
}

/**
 * @brief Sends a body of 16-bit words, little endian, `kChunkBytes` at a
 *        time, so a body of any size needs no more memory than that.
 *
 * `SendFrame()` and `SendSound()` send theirs so, after the head that names
 * the body's length. Once a send fails, the words after it are dropped.
 */
class WordSender {
public:
  /**
   * @brief A sender with no words yet.
   * @param connection The connection.
   * @param send_wait As `SendAll()`.
   * @param sending `true` if the head went out; `false` if it did not, and
   *        then no word is sent.
   */
  WordSender(int connection, std::chrono::milliseconds send_wait, bool sending)
      : m_nConnection(connection), m_SendWait(send_wait), m_bSending(sending) {}

  /**
   * @brief Adds a word, sending the words before it first where they fill a
   *        chunk.
   * @param word The word, any.
   */
  void Put(std::uint16_t word) {
    if (m_nUsed == m_Chunk.size()) {
      Flush();
    }
    PutWord(m_Chunk, m_nUsed, word);
    m_nUsed += kWordBytes;
  }

  /** @brief Sends the words added since the last send; none once a send failed. */
  void Flush() {
    m_bSending = m_bSending && SendAll(m_nConnection, std::span<const char>{m_Chunk}.first(m_nUsed), m_SendWait);  // a page that went away needs nothing more
    m_nUsed = 0;
  }

private:
  int m_nConnection = kNoSocket;            ///< The connection; `kNoSocket` until the constructor sets it.
  /// How long a send may make no progress, as `SendAll()` takes it:
  /// `kLiveSendMilliseconds` until the constructor sets the server's.
  std::chrono::milliseconds m_SendWait{kLiveSendMilliseconds};
  /// Whether words are still sent: `true` by default, then whether the head
  /// went out, as the constructor is told, and `false` from a failed send on.
  bool m_bSending = true;
  std::array<char, kChunkBytes> m_Chunk{};  ///< The words not sent yet, little endian; zeroed at the start.
  /// The bytes of `m_Chunk` in use, from `0` to `kChunkBytes` and even; `0`
  /// at the start and after each send.
  std::size_t m_nUsed = 0;
};

/**
 * @brief A parameter of a query as an `int`.
 * @param query The query.
 * @param key The parameter's name.
 * @return Its value; `0` if it is missing, no number or outside `kAnyInt`.
 */
int Parameter(std::string_view query, std::string_view key) {
  return static_cast<int>(http::QueryNumber(query, key, kAnyInt).value_or(0));
}

}  // namespace

bool LiveServer::Listen(std::uint16_t port) {
  const std::optional<LoopbackListener> listening = ListenOnLoopback(port, kLiveConnections);
  if (!listening) {
    return false;
  }
  m_nListener = listening->socket;
  m_nPort = listening->port;
  return true;
}

void LiveServer::SetSoundRate(unsigned rate) {
  m_nSoundRate = rate;
  m_nSoundSamples = 0;
  static_cast<void>(m_Sound.Allocate(std::size_t{rate} * kLiveSoundSeconds));  // without the memory it keeps none, and the page plays none
}

void LiveServer::AddSound(std::span<const std::int16_t> samples, unsigned channels) {
  const std::span<std::int16_t> room = m_Sound.Span();
  if (room.empty() || channels == 0) {
    return;
  }
  const std::size_t frames = samples.size() / channels;
  // Only the newest frames of a write longer than the room are kept, and the
  // oldest kept make room for the rest.
  const std::size_t skipped = frames > room.size() ? frames - room.size() : 0;
  const std::size_t adding = frames - skipped;
  if (m_nSoundSamples + adding > room.size()) {
    const std::size_t dropped = m_nSoundSamples + adding - room.size();
    std::ranges::copy(room.subspan(dropped, m_nSoundSamples - dropped), room.begin());
    m_nSoundSamples -= dropped;
  }
  for (std::size_t frame = skipped; frame < frames; ++frame) {
    int sum = 0;
    for (unsigned channel = 0; channel < channels; ++channel) {
      sum += At(samples, (frame * channels) + channel);
    }
    At(room, m_nSoundSamples) = static_cast<std::int16_t>(sum / static_cast<int>(channels));
    ++m_nSoundSamples;
  }
}

void LiveServer::Poll() {
  if (m_nListener == kNoSocket) {
    return;
  }
  for (int count = 0; count < kLiveConnections; ++count) {
    const std::optional<AcceptedConnection> accepted = AcceptWaiting(m_nListener);
    if (!accepted) {
      return;
    }
    Answer(accepted->connection);
    CloseSocket(accepted->connection);
  }
}

void LiveServer::Answer(int connection) {
  std::array<char, http::kHeadBytesMax> received{};
  std::size_t count = 0;
  http::RequestHead head;
  http::HeadResult result;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kRequestMilliseconds);
  while (result.state == http::HeadState::kIncomplete) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    pollfd waiting{.fd = connection, .events = POLLIN, .revents = 0};
    if (left <= 0 || poll(&waiting, 1, static_cast<int>(left)) <= 0) {
      break;
    }
    const int got = TcpReceive(connection, std::as_writable_bytes(std::span<char>{received}.subspan(count)));
    if (got == kBroken) {
      break;
    }
    count += static_cast<std::size_t>(got);
    result = http::ParseRequestHead(std::string_view{received.data(), count}, head);
  }
  // A request that is not whole, or not a GET, has no path, which no route has.
  const std::string_view path = result.state == http::HeadState::kComplete && head.method == http::Method::kGet ? head.path : std::string_view{};
  if (path == kPagePath) {
    SendPage(connection);
  } else if (path == kFramePath) {
    SendFrame(connection);
  } else if (path == kSoundPath) {
    SendSound(connection);
  } else if (path == kKeyPath) {
    TakeKey(head.query);
    SendOk(connection, m_SendWait, kTextType, {});
  } else if (path == kMousePath) {
    TakeMouse(head.query);
    SendOk(connection, m_SendWait, kTextType, {});
  } else {
    SendNotFound(connection, m_SendWait);
  }
}

void LiveServer::SendPage(int connection) const {
  std::ifstream file(m_PagePath, std::ios::binary);
  if (!file.is_open()) {
    SendNotFound(connection, m_SendWait);
    return;
  }
  const std::string page{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  SendOk(connection, m_SendWait, kPageType, page);
}

void LiveServer::SendFrame(int connection) const {
  const prvsly_screen screen = m_pPicture->Screen();
  const std::uint16_t *first = m_pPicture->Shown();
  if (first == nullptr || screen.width <= 0 || screen.height <= 0) {
    SendOk(connection, m_SendWait, kBytesType, {});
    return;
  }
  const auto width = static_cast<std::size_t>(screen.width);
  const auto height = static_cast<std::size_t>(screen.height);
  const auto pitch = static_cast<std::size_t>(screen.pitch);
  WordSender body(connection, m_SendWait, SendOkHead(connection, m_SendWait, kBytesType, kFrameSizeBytes + (width * height * kWordBytes)));
  body.Put(static_cast<std::uint16_t>(width));
  body.Put(static_cast<std::uint16_t>(height));
  const std::span<const std::uint16_t> shown{first, ((height - 1) * pitch) + width};
  for (std::size_t row = 0; row < height; ++row) {
    for (std::size_t column = 0; column < width; ++column) {
      body.Put(At(shown, (row * pitch) + column));
    }
  }
  body.Flush();
}

void LiveServer::SendSound(int connection) {
  const std::span<const std::int16_t> kept = m_Sound.Span().first(m_nSoundSamples);
  m_nSoundSamples = 0;
  const std::string rate = std::to_string(m_nSoundRate);
  WordSender body(connection, m_SendWait,
                  SendOkHead(connection, m_SendWait, kBytesType, kept.size() * kWordBytes,
                             http::HeaderField{.name = kSoundRateField, .value = rate}));
  for (const std::int16_t sample : kept) {
    body.Put(static_cast<std::uint16_t>(sample));
  }
  body.Flush();
}

void LiveServer::TakeKey(std::string_view query) {
  const auto usage = static_cast<unsigned>(Parameter(query, kUsageKey));
  static_cast<void>(m_pInput->Push({.usage = static_cast<std::uint8_t>(usage & kUsageMask), .pressed = Parameter(query, kPressedKey) != 0}));  // a full queue loses the key, as a keyboard does
}

void LiveServer::TakeMouse(std::string_view query) {
  m_pInput->Move({.dx = Parameter(query, kRightKey),
                  .dy = Parameter(query, kDownKey),
                  .buttons = static_cast<unsigned>(Parameter(query, kButtonsKey))});
}

}  // namespace prvsly::desktop
