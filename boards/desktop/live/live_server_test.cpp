/**
 * @file live_server_test.cpp
 * @brief Tests the live page's server (`boards/desktop/live/live_server.hpp`) over real sockets on the loopback.
 *
 * Each case connects to the server on a free port, sends a request, lets the
 * server poll until it answers and reads the whole answer: the page, the
 * frame's bytes, the sound and its rate, the keys and the mouse reaching the
 * simulator's input, and `404` for anything else, for a request that never
 * comes and for one cut short. A frame larger than the sockets' buffers goes
 * to a client that reads late, and to one that goes away, on a thread of
 * their own while the server sends. Every client's read waits a bounded time.
 *
 *   make -f scripts/build/host_tests.mk build/host/boards/desktop/live/live_server_test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/input/sim_input.hpp"
#include "boards/desktop/live/live_server.hpp"
#include "boards/desktop/network/host_network.hpp"
#include "boards/desktop/picture/sim_picture.hpp"
#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using prvsly::desktop::LiveServer;
using prvsly::desktop::SimInput;
using prvsly::desktop::SimPicture;
using prvsly::test::Check;

constexpr const char *kName = "live server";
/// The loopback's address, where the server listens.
constexpr const char *kLoopback = "127.0.0.1";
/// The live page's file, by its absolute path: `PRVSLY_LIVE_PAGE`, which the build sets for this test
/// (`boards/desktop/live/module.mk`), as it does for the simulator.
constexpr const char *kPageFile = PRVSLY_LIVE_PAGE;
/// A page file that does not exist, so `/` cannot be answered with a page.
constexpr const char *kMissingPageFile = "/nonexistent/prvsly-live-page.html";
/// What a request's head ends with after its request line: the `Host` line the parser asks for, and the blank line.
constexpr std::string_view kHeadEnd = " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
/// What separates an answer's head from its body.
constexpr std::string_view kBodyStart = "\r\n\r\n";
/// The status line of an answer that worked.
constexpr std::string_view kOkLine = "HTTP/1.1 200 ";
/// The status line of a route the server does not have.
constexpr std::string_view kNotFoundLine = "HTTP/1.1 404 ";
/// The bytes read from the answer at a time.
constexpr std::size_t kReadChunkBytes = 4096;
/// A sound rate the page plays, low, so two seconds of it fit the sockets' buffers: `8000` Hz.
constexpr unsigned kLowRate = 8000;
/// A second sound rate, the Pi 4 and 5's HDMI's: `48000` Hz.
constexpr unsigned kHdmiRate = 48000;
/// The frames past two seconds at `kLowRate` that a test writes, so the oldest of them are dropped.
constexpr unsigned kExtraFrames = 100;
/// The frames of the first of two writes that together pass two seconds.
constexpr unsigned kFirstWriteFrames = 10000;
/// The bits in a byte.
constexpr unsigned kByteBits = 8;
/// A byte's bits.
constexpr unsigned kByteMask = 0xFF;
/// The width of the frame buffer the frame test opens.
constexpr int kBufferWidth = 4;
/// Its height.
constexpr int kBufferHeight = 3;
/// The side of the part of it shown, a square at `1`, `1`.
constexpr int kViewSide = 2;
/// The bytes before the frame's pixels: its width and its height, two bytes each.
constexpr std::size_t kFrameHeaderBytes = 4;
/// The NeXT's screen's width, which the emulator opens its picture with: `1120` pixels.
constexpr int kNextWidth = 1120;
/// The NeXT's screen's height: `832` rows. Its frame, about 1.9 MB, is far more than the sockets' buffers hold.
constexpr int kNextHeight = 832;
/// How long a test's client waits for the next bytes of an answer before it gives up: `2` seconds, so no test waits
/// forever for a server that went wrong.
constexpr int kClientWaitSeconds = 2;
/// A slow client's receive buffer: `4096` bytes, set before it connects, so the host cannot grow it and a frame
/// cannot fit the sockets' buffers.
constexpr int kSmallReceiveBytes = 4096;
/// How long a slow client waits before it starts reading: `50` milliseconds, long enough for the server to fill the
/// sockets' buffers and wait for room.
constexpr std::chrono::milliseconds kSlowReaderPause{50};
/// How long the slow reader's server lets a connection take no byte: `60` seconds, where the simulator's
/// `kLiveSendMilliseconds` is `200` milliseconds. A loaded host can hold the reader's thread past `200` milliseconds
/// (up to `9.7` seconds measured under background QoS beside 24 busy processes), and the server would then cut the
/// frame short. No run waits this out, because the reader closes its connection whatever it read, which ends the
/// server's send at once.
constexpr std::chrono::seconds kPatientSendWait{60};
/// The first part of a request whose rest never comes.
constexpr std::string_view kCutRequest = "GET /fra";
/// How long a test waits for an answer after each of the server's polls: `10` milliseconds.
constexpr int kAnswerWaitMilliseconds = 10;
/// The polls a test lets the server make for one answer before it gives up: `200`, two seconds of
/// `kAnswerWaitMilliseconds`.
constexpr int kPollsMax = 200;
/// The pause between the server's polls while a client reads on a thread of its own: `1` millisecond.
constexpr std::chrono::milliseconds kPollPause{1};
/// How much earlier than `kRequestMilliseconds` the server may give up on a request: `1` millisecond, as it counts the
/// time left in whole milliseconds and stops once less than one is left.
constexpr std::chrono::milliseconds kRequestRounding{1};
/// The most an answer that comes at once may take: `50` milliseconds, a quarter of `kRequestMilliseconds`, so a server
/// that waits out the request's time instead is told apart.
constexpr std::chrono::milliseconds kAtOnce{50};

/** @brief An answer, split at its blank line. */
struct Answer {
  std::string head;  ///< The status line and the fields; empty if nothing came.
  std::string body;  ///< The body; empty if none came.
};

/**
 * @brief Connects to the server, with a bounded wait for each read.
 * @param server The server, listening.
 * @param receive_bytes The receive buffer, set before the connection is made; `0` keeps the host's own.
 * @return The connection, `0` or more; below `0` if it failed.
 */
int Connect(const LiveServer &server, int receive_bytes) {
  const int connection = socket(AF_INET, SOCK_STREAM, 0);
  if (connection < 0) {
    return connection;
  }
  prvsly::desktop::PreventSigpipe(connection);
  if (receive_bytes != 0) {
    static_cast<void>(setsockopt(connection, SOL_SOCKET, SO_RCVBUF, &receive_bytes, sizeof receive_bytes));
  }
  const timeval wait{.tv_sec = kClientWaitSeconds, .tv_usec = 0};
  static_cast<void>(setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(server.Port());
  address.sin_addr.s_addr = inet_addr(kLoopback);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the BSD socket API takes an IPv4 address as a sockaddr
  if (connect(connection, reinterpret_cast<const sockaddr *>(&address), sizeof address) != 0) {
    prvsly::desktop::CloseSocket(connection);
    return prvsly::desktop::kCannotConnect;
  }
  return connection;
}

/**
 * @brief Lets the server poll until a client's answer arrives, or `kPollsMax` times.
 *
 * The host may hand the server a connection a moment after the client's `connect()` returns, so a single poll can find
 * none waiting yet.
 *
 * @param server The server, listening.
 * @param connection The client's connection, whose answer, or close, ends the polls.
 */
void PollUntilAnswered(LiveServer &server, int connection) {
  for (int polls = 0; polls < kPollsMax; ++polls) {
    server.Poll();
    pollfd answer{.fd = connection, .events = POLLIN, .revents = 0};
    if (poll(&answer, 1, kAnswerWaitMilliseconds) > 0) {
      return;
    }
  }
}

/**
 * @brief Lets the server poll while a client reads on a thread of its own, then waits for that thread.
 * @param server The server, listening.
 * @param reader The client's thread, whose reads wait a bounded time each, so it ends.
 * @param reading `true` until the thread has finished with its connection.
 */
void PollWhileReading(LiveServer &server, std::thread &reader, const std::atomic<bool> &reading) {
  while (reading) {
    server.Poll();
    std::this_thread::sleep_for(kPollPause);
  }
  reader.join();
}

/**
 * @brief Sends a request's bytes.
 * @param connection The connection.
 * @param text The bytes, any.
 */
void SendText(int connection, std::string_view text) {
  static_cast<void>(send(connection, text.data(), text.size(), 0));
}

/**
 * @brief Sends a whole request.
 * @param connection The connection.
 * @param request_line The request line without its version, such as `GET /frame`.
 */
void SendRequest(int connection, std::string_view request_line) {
  std::string request{request_line};
  request += kHeadEnd;
  SendText(connection, request);
}

/**
 * @brief Reads an answer until the server closes the connection, then closes it.
 * @param connection The connection, which waits `kClientWaitSeconds` at most for each read.
 * @return The answer, split at its blank line; what came, as its head, without one.
 */
Answer ReadAnswer(int connection) {
  std::string received;
  std::array<char, kReadChunkBytes> chunk{};
  for (ssize_t got = recv(connection, chunk.data(), chunk.size(), 0); got > 0; got = recv(connection, chunk.data(), chunk.size(), 0)) {
    received.append(chunk.data(), static_cast<std::size_t>(got));
  }
  prvsly::desktop::CloseSocket(connection);
  const std::size_t split = received.find(kBodyStart);
  if (split == std::string::npos) {
    return {.head = received, .body = {}};
  }
  return {.head = received.substr(0, split), .body = received.substr(split + kBodyStart.size())};
}

/**
 * @brief Sends a request to the server, lets it poll until it answers, and reads the whole answer.
 * @param server The server, listening.
 * @param request_line The request line without its version, such as `GET /frame`.
 * @return The answer; empty if the connection failed.
 */
Answer Exchange(LiveServer &server, std::string_view request_line) {
  const int connection = Connect(server, 0);
  if (connection < 0) {
    return {};
  }
  SendRequest(connection, request_line);
  PollUntilAnswered(server, connection);
  return ReadAnswer(connection);
}

/**
 * @brief Whether an answer's status line starts as given.
 * @param answer The answer.
 * @param line The status line's start, such as `kOkLine`.
 * @return `true` if it does.
 */
bool Status(const Answer &answer, std::string_view line) { return answer.head.starts_with(line); }

/**
 * @brief A field of an answer's head.
 * @param answer The answer.
 * @param name The field's name as written.
 * @return Its value, or `std::nullopt` without it.
 */
std::optional<std::string> Field(const Answer &answer, std::string_view name) {
  const std::string start = "\r\n" + std::string{name} + ": ";
  const std::size_t found = answer.head.find(start);
  if (found == std::string::npos) {
    return std::nullopt;
  }
  const std::size_t value = found + start.size();
  return answer.head.substr(value, answer.head.find("\r\n", value) - value);
}

/**
 * @brief The 16-bit little-endian words of a body.
 * @param body The body, of an even size.
 * @return Its words, signed.
 */
std::vector<std::int16_t> Words(const std::string &body) {
  std::vector<std::int16_t> words;
  for (std::size_t index = 0; index + 1 < body.size(); index += 2) {
    const unsigned low = static_cast<unsigned char>(body.at(index));
    const unsigned high = static_cast<unsigned char>(body.at(index + 1));
    words.push_back(static_cast<std::int16_t>(low | (high << kByteBits)));
  }
  return words;
}

/**
 * @brief Mono samples counting up from `0`.
 * @param frames How many.
 * @return Them: `0`, `1`, `2` and so on.
 */
std::vector<std::int16_t> CountingSamples(std::size_t frames) {
  std::vector<std::int16_t> samples(frames);
  for (std::size_t index = 0; index < frames; ++index) {
    samples.at(index) = static_cast<std::int16_t>(index);
  }
  return samples;
}

/**
 * @brief Opens the picture at the NeXT's size, every pixel its own index's low 16 bits, and shows all of it.
 * @param picture The picture.
 * @return `true` once it is open.
 */
bool OpenCountingNextScreen(SimPicture &picture) {
  if (!picture.Open(kNextWidth, kNextHeight)) {
    return false;
  }
  const std::span<std::uint16_t> pixels = picture.Pixels();
  for (std::size_t index = 0; index < pixels.size(); ++index) {
    prvsly::At(pixels, index) = static_cast<std::uint16_t>(index);
  }
  picture.SetView({.left = 0, .top = 0, .width = kNextWidth, .height = kNextHeight});
  return true;
}

/**
 * @brief Whether a body is the frame `OpenCountingNextScreen()` shows.
 * @param body The body.
 * @return `true` if it is its width, its height, then each pixel's index, little endian.
 */
bool IsCountingNextFrame(const std::string &body) {
  const std::vector<std::int16_t> words = Words(body);
  const std::size_t pixels = std::size_t{kNextWidth} * kNextHeight;
  if (body.size() != kFrameHeaderBytes + (2 * pixels) || words.at(0) != kNextWidth || words.at(1) != kNextHeight) {
    return false;
  }
  for (std::size_t index = 0; index < pixels; ++index) {
    if (static_cast<std::uint16_t>(words.at(2 + index)) != static_cast<std::uint16_t>(index)) {
      return false;
    }
  }
  return true;
}

void TestTheServerListensOnAFreePort() {
  SimInput input;
  SimPicture picture;
  LiveServer first(input, picture, kPageFile);
  LiveServer second(input, picture, kPageFile);
  Check(first.Port() == 0, kName, "no port before it listens");
  Check(first.Listen(0) && first.Port() != 0, kName, "it listens on a free port");
  Check(!second.Listen(first.Port()), kName, "a second server on the same port does not");
}

void TestThePageIsServed() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  std::ifstream file(kPageFile, std::ios::binary);
  const std::string page{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const Answer answer = Exchange(server, "GET /");
  Check(Status(answer, kOkLine) && !page.empty() && answer.body == page, kName, "/ is the page, as its file has it");
  Check(Field(answer, "Content-Type") == "text/html; charset=utf-8", kName, "the page is HTML");
  Check(Field(answer, "Cache-Control") == "no-store" && Field(answer, "Connection") == "close", kName,
        "no answer is kept, and the connection ends after it");
}

void TestAMissingPageIsNotFound() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kMissingPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const Answer answer = Exchange(server, "GET /");
  Check(Status(answer, kNotFoundLine) && answer.body.empty(), kName, "/ is not found where the page's file is missing");
}

void TestAnythingElseIsNotFound() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  Check(Status(Exchange(server, "GET /nothing"), kNotFoundLine), kName, "an unknown path is not found");
  Check(Status(Exchange(server, "GET /frame/"), kNotFoundLine), kName, "a path is matched whole");
  Check(Status(Exchange(server, "POST /key?u=4&p=1"), kNotFoundLine) && !input.Next(), kName,
        "another method is not found and presses nothing");
  Check(Status(Exchange(server, "HELLO"), kNotFoundLine), kName, "a request that is none is not found");
}

void TestNoFrameIsAnEmptyAnswer() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const Answer answer = Exchange(server, "GET /frame");
  Check(Status(answer, kOkLine) && answer.body.empty(), kName, "before the emulator opens its picture, /frame is empty");
}

void TestTheFrameIsItsSizeThenItsPixels() {
  SimInput input;
  SimPicture picture;
  Check(picture.Open(kBufferWidth, kBufferHeight), kName, "the picture opens");
  const std::span<std::uint16_t> pixels = picture.Pixels();
  for (std::size_t index = 0; index < pixels.size(); ++index) {
    prvsly::At(pixels, index) = static_cast<std::uint16_t>((0x0100U * index) + index);
  }
  picture.SetView({.left = 1, .top = 1, .width = kViewSide, .height = kViewSide});
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const Answer answer = Exchange(server, "GET /frame");
  Check(Status(answer, kOkLine) && Field(answer, "Content-Type") == "application/octet-stream", kName, "/frame is bytes");
  const std::vector<std::int16_t> words = Words(answer.body);
  Check(answer.body.size() == kFrameHeaderBytes + (2U * kViewSide * kViewSide), kName, "four bytes, then two a pixel shown");
  Check(words.size() >= 2 && words.at(0) == kViewSide && words.at(1) == kViewSide, kName, "the width, then the height, little endian");
  const std::vector<std::int16_t> expected{0x0505, 0x0606, 0x0909, 0x0A0A};
  Check(words.size() == 2 + expected.size() && std::vector<std::int16_t>(words.begin() + 2, words.end()) == expected, kName,
        "then the part shown, row by row, each pixel little endian");
}

void TestKeysReachTheInput() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  Check(Status(Exchange(server, "GET /key?u=4&p=1"), kOkLine), kName, "/key is answered");
  std::optional<input::KeyChange> change = input.Next();
  Check(change && change->usage == 4 && change->pressed, kName, "the key pressed reaches the input");
  static_cast<void>(Exchange(server, "GET /key?u=260&p=0"));
  change = input.Next();
  Check(change && change->usage == static_cast<std::uint8_t>(260U & kByteMask) && !change->pressed, kName, "a usage keeps its low byte; p=0 lets go");
  static_cast<void>(Exchange(server, "GET /key"));
  change = input.Next();
  Check(change && change->usage == 0 && !change->pressed, kName, "without parameters, usage 0 let go");
}

void TestTheMouseReachesTheInputAndItsQueryIsRead() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  Check(Status(Exchange(server, "GET /mouse?x=5&y=-3&b=1"), kOkLine), kName, "/mouse is answered");
  std::optional<input::MouseMotion> motion = input.TakeMouse();
  Check(motion && motion->dx == 5 && motion->dy == -3 && motion->buttons == 1, kName, "the movement and buttons reach the input");
  static_cast<void>(Exchange(server, "GET /mouse?y=2"));
  motion = input.TakeMouse();
  Check(motion && motion->dx == 0 && motion->dy == 2 && motion->buttons == 0, kName, "a parameter left out is 0");
  static_cast<void>(Exchange(server, "GET /mouse?x=abc&y=7x&b=1"));
  motion = input.TakeMouse();
  Check(motion && motion->dx == 0 && motion->dy == 0 && motion->buttons == 1, kName, "a value that is no number is 0");
  static_cast<void>(Exchange(server, "GET /mouse?x=1&x=9&bx=4&b=2"));
  motion = input.TakeMouse();
  Check(motion && motion->dx == 1 && motion->buttons == 2, kName, "the first parameter of a name counts, and only that name");
}

void TestTheSoundIsMonoAtTheOutputsRate() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  server.SetSoundRate(kHdmiRate);
  const std::vector<std::int16_t> stereo{100, 300, -50, -150};
  server.AddSound(stereo, 2);
  Answer answer = Exchange(server, "GET /audio");
  Check(Status(answer, kOkLine) && Field(answer, "X-Sound-Rate") == std::to_string(kHdmiRate), kName,
        "/audio names the output's rate");
  Check(Words(answer.body) == std::vector<std::int16_t>{200, -100}, kName, "the frames mixed to mono, the average of their channels");
  answer = Exchange(server, "GET /audio");
  Check(answer.body.empty() && Field(answer, "X-Sound-Rate") == std::to_string(kHdmiRate), kName,
        "what was fetched is gone, and the rate stays");
}

void TestTheSoundKeepsTheNewestTwoSeconds() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  server.SetSoundRate(kLowRate);
  const std::size_t two_seconds = 2 * std::size_t{kLowRate};
  const std::vector<std::int16_t> samples = CountingSamples(two_seconds + kExtraFrames);
  const std::span<const std::int16_t> all{samples};
  const std::vector<std::int16_t> newest(all.last(two_seconds).begin(), all.last(two_seconds).end());
  server.AddSound(samples, 1);
  Check(Words(Exchange(server, "GET /audio").body) == newest, kName,
        "one write of more than two seconds keeps its newest two, each sample little endian");
  server.AddSound(all.first(kFirstWriteFrames), 1);
  server.AddSound(all.subspan(kFirstWriteFrames), 1);
  Check(Words(Exchange(server, "GET /audio").body) == newest, kName, "two writes that pass two seconds drop the oldest");
  server.AddSound(all.first(kExtraFrames), 1);
  server.SetSoundRate(kHdmiRate);
  const Answer answer = Exchange(server, "GET /audio");
  Check(answer.body.empty() && Field(answer, "X-Sound-Rate") == std::to_string(kHdmiRate), kName,
        "a new rate starts the sound again at that rate");
}

void TestNoSoundIsKeptWithoutRoomOrChannels() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const std::vector<std::int16_t> stereo{100, 300, -50, -150};
  server.AddSound(stereo, 2);
  Answer answer = Exchange(server, "GET /audio");
  Check(answer.body.empty() && Field(answer, "X-Sound-Rate") == "0", kName, "before a rate there is no room, and nothing is kept");
  server.SetSoundRate(kLowRate);
  server.AddSound(stereo, 0);
  answer = Exchange(server, "GET /audio");
  Check(Status(answer, kOkLine) && answer.body.empty(), kName, "frames of no channels keep nothing");
}

void TestNothingIsAnsweredBeforeListen() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  server.Poll();
  Check(server.Port() == 0, kName, "a poll before it listens does nothing");
}

void TestARequestThatNeverComesIsNotFound() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const int connection = Connect(server, 0);
  const auto start = std::chrono::steady_clock::now();
  PollUntilAnswered(server, connection);
  const auto waited = std::chrono::steady_clock::now() - start;
  Check(Status(ReadAnswer(connection), kNotFoundLine), kName, "a client that sends nothing is not found");
  Check(waited >= std::chrono::milliseconds(prvsly::desktop::kRequestMilliseconds) - kRequestRounding, kName,
        "after the request's time has run out");
}

void TestARequestCutShortIsNotFoundAtOnce() {
  SimInput input;
  SimPicture picture;
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const int connection = Connect(server, 0);
  SendText(connection, kCutRequest);
  static_cast<void>(shutdown(connection, SHUT_WR));
  const auto start = std::chrono::steady_clock::now();
  PollUntilAnswered(server, connection);
  const auto waited = std::chrono::steady_clock::now() - start;
  Check(Status(ReadAnswer(connection), kNotFoundLine), kName, "a request whose sender stops sending is not found");
  Check(waited < kAtOnce, kName, "as soon as the sender has stopped, long before the request's time runs out");
}

void TestASlowReaderGetsTheWholeFrame() {
  SimInput input;
  SimPicture picture;
  Check(OpenCountingNextScreen(picture), kName, "the picture opens at the NeXT's size");
  LiveServer server(input, picture, kPageFile, kPatientSendWait);
  Check(server.Listen(0), kName, "the server listens");
  const int connection = Connect(server, kSmallReceiveBytes);
  SendRequest(connection, "GET /frame");
  Answer answer;
  std::atomic<bool> reading{true};
  std::thread reader([connection, &answer, &reading] {
    std::this_thread::sleep_for(kSlowReaderPause);
    answer = ReadAnswer(connection);
    reading = false;
  });
  PollWhileReading(server, reader, reading);
  Check(Status(answer, kOkLine) && IsCountingNextFrame(answer.body), kName,
        "a frame larger than the sockets' buffers reaches a reader that starts late, every pixel in its place");
}

void TestAReaderThatGoesAwayEndsTheFrame() {
  SimInput input;
  SimPicture picture;
  Check(OpenCountingNextScreen(picture), kName, "the picture opens at the NeXT's size");
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the server listens");
  const int connection = Connect(server, kSmallReceiveBytes);
  SendRequest(connection, "GET /frame");
  std::atomic<bool> reading{true};
  std::thread reader([connection, &reading] {
    std::array<char, kReadChunkBytes> chunk{};
    static_cast<void>(recv(connection, chunk.data(), chunk.size(), 0));
    // Closed with bytes unread and no lingering, the connection is reset, as when a browser's tab closes.
    const linger reset{.l_onoff = 1, .l_linger = 0};
    static_cast<void>(setsockopt(connection, SOL_SOCKET, SO_LINGER, &reset, sizeof reset));
    prvsly::desktop::CloseSocket(connection);
    reading = false;
  });
  PollWhileReading(server, reader, reading);
  Check(Status(Exchange(server, "GET /key?u=4&p=1"), kOkLine), kName, "a frame whose reader went away ends, and the server answers the next");
}

/// A stalled-client test's outer cleanup deadline. Crossing it forces the old
/// implementation to end and makes the regression fail rather than hang.
constexpr std::chrono::seconds kStalledTestLimit{4};
/// Whole-millisecond rounding when the send deadline is checked.
constexpr std::chrono::milliseconds kSendRounding{1};

void TestAStalledClientTimesOutAndTheServerContinues() {
  SimInput input;
  SimPicture picture;
  Check(OpenCountingNextScreen(picture), kName, "the stalled-client picture opens at the NeXT's size");
  LiveServer server(input, picture, kPageFile);
  Check(server.Listen(0), kName, "the stalled-client server listens");
  const int connection = Connect(server, kSmallReceiveBytes);
  SendRequest(connection, "GET /frame");
  std::atomic<bool> done{false};
  const auto started = std::chrono::steady_clock::now();
  std::thread answering([&server, &done] {
    server.Poll();
    done.store(true);
  });
  bool forced = false;
  while (!done.load() && std::chrono::steady_clock::now() - started < kStalledTestLimit) {
    std::this_thread::sleep_for(kPollPause);
  }
  if (!done) {
    // The old implementation waits forever. Reset the client to release it and
    // keep the failed test's process and server usable for cleanup.
    const linger reset{.l_onoff = 1, .l_linger = 0};
    static_cast<void>(setsockopt(connection, SOL_SOCKET, SO_LINGER, &reset, sizeof reset));
    prvsly::desktop::CloseSocket(connection);
    forced = true;
  }
  answering.join();
  const auto waited = std::chrono::steady_clock::now() - started;
  Check(done && !forced && waited >= std::chrono::milliseconds(prvsly::desktop::kLiveSendMilliseconds) - kSendRounding,
        kName, "a client that reads nothing times out at the live protocol's send inactivity deadline");
  if (!forced) {
    const Answer partial = ReadAnswer(connection);
    const std::size_t whole_body = kFrameHeaderBytes + (2U * std::size_t{kNextWidth} * kNextHeight);
    Check(Status(partial, kOkLine) && partial.body.size() < whole_body, kName,
          "the stalled frame was sent in part before its connection closed");
  }
  Check(Status(Exchange(server, "GET /key?u=4&p=1"), kOkLine), kName,
        "the server answers a well-behaved client after the stalled connection");
  const std::optional<input::KeyChange> key = input.Next();
  Check(key && key->usage == 4 && key->pressed, kName, "and that later request still reaches the emulator's input");
}

}  // namespace

int main() {
  TestTheServerListensOnAFreePort();
  TestThePageIsServed();
  TestAMissingPageIsNotFound();
  TestAnythingElseIsNotFound();
  TestNoFrameIsAnEmptyAnswer();
  TestTheFrameIsItsSizeThenItsPixels();
  TestKeysReachTheInput();
  TestTheMouseReachesTheInputAndItsQueryIsRead();
  TestTheSoundIsMonoAtTheOutputsRate();
  TestTheSoundKeepsTheNewestTwoSeconds();
  TestNoSoundIsKeptWithoutRoomOrChannels();
  TestNothingIsAnsweredBeforeListen();
  TestARequestThatNeverComesIsNotFound();
  TestARequestCutShortIsNotFoundAtOnce();
  TestASlowReaderGetsTheWholeFrame();
  TestAReaderThatGoesAwayEndsTheFrame();
  TestAStalledClientTimesOutAndTheServerContinues();
  return prvsly::test::Finish();
}
