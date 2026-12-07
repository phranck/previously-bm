//
// serial_text_test.cpp
//
// Tests the log's text on its way to the serial port
// (core/log/serial_text.hpp): every byte arrives once and in order, each
// line feed as a line feed and a carriage return, also when the port takes
// a few bytes at a time or none for a while; a port's error stops the text.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/log/serial_text.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

/// What the port answers for an error: `-1`.
constexpr int kPortError = -1;
/// What a port with room for a whole line takes a call: `1000` bytes.
constexpr std::size_t kRoomy = 1000;
/// What a nearly full port takes a call: `7` bytes, so a piece goes in many calls.
constexpr std::size_t kNearlyFull = 7;
/// What a fuller port takes a call: `5` bytes.
constexpr std::size_t kFuller = 5;
/// The long burst holds at least this many pieces: `10`.
constexpr std::size_t kBurstPieces = 10;
/// The burst's lines grow by one byte up to this length, then start again at none: `96`.
constexpr std::size_t kLongestBurstLine = 96;
/// The text of the error check is this many pieces: `3`.
constexpr std::size_t kErrorPieces = 3;
/// The call from which the port of the error check fails: `4`, inside the text's first piece.
constexpr std::size_t kFailingCall = 4;

/** @brief A serial port whose transmit buffer takes a few bytes per call, and none on every third call. */
class SlowPort {
public:
  /**
   * @brief A port that takes up to `per_call` bytes a call, and fails from call `fail_at` on.
   * @param per_call The most bytes one call takes, more than `0`.
   * @param fail_at The call that answers `kPortError` first, counted from `0`; `kNever` for none.
   */
  SlowPort(std::size_t per_call, std::size_t fail_at) : m_PerCall(per_call), m_FailAt(fail_at) {}

  /// A `fail_at` that is never reached: the largest `std::size_t`.
  static constexpr std::size_t kNever = static_cast<std::size_t>(-1);
  /// Every this many calls one takes nothing, as a full buffer does: `3`.
  static constexpr std::size_t kFullEvery = 3;

  /**
   * @brief Takes bytes from the front of `bytes`, as `SendPiece()` asks a port.
   * @param bytes What the port is given.
   * @return The bytes taken, `0` on every `kFullEvery`th call; `kPortError` from call `fail_at` on.
   */
  int operator()(std::span<const char> bytes) {
    const std::size_t call = m_Calls++;
    if (call >= m_FailAt) {
      return kPortError;
    }
    if (call % kFullEvery == kFullEvery - 1) {
      return 0;
    }
    const std::size_t taken = bytes.size() < m_PerCall ? bytes.size() : m_PerCall;
    m_Sent.append(bytes.data(), taken);
    return static_cast<int>(taken);
  }

  /** @return Everything the port took, in order. */
  [[nodiscard]] const std::string &Sent() const { return m_Sent; }

private:
  std::size_t m_PerCall;  ///< The most bytes one call takes, from the constructor.
  std::size_t m_FailAt;   ///< The first call that fails, from the constructor.
  std::size_t m_Calls = 0;  ///< The calls so far; `0` at the start.
  std::string m_Sent;       ///< What the port took; empty at the start.
};

/**
 * @brief The text as the port has to receive it: each `'\n'` as `"\n\r"`.
 * @param text The log's text.
 * @return It with the line ends the port sends.
 */
std::string Expected(std::string_view text) {
  std::string out;
  for (const char byte : text) {
    out += byte == prvsly::serial_text::kLineFeed ? std::string(prvsly::serial_text::kLineEnd) : std::string(1, byte);
  }
  return out;
}

/**
 * @brief Sends `text` to `port` with `SendWhole()`.
 * @param text The text.
 * @param port The port, which keeps what it took.
 * @return What `SendWhole()` answered.
 */
bool Send(std::string_view text, SlowPort &port) {
  return prvsly::serial_text::SendWhole(std::span<const char>(text.data(), text.size()),
                                        [&port](std::span<const char> bytes) { return port(bytes); });
}

void TestShortLine() {
  const char *name = "short line";
  SlowPort port(kRoomy, SlowPort::kNever);
  const std::string_view line = "speed 100%\n";
  Check(Send(line, port), name, "is sent");
  Check(port.Sent() == Expected(line), name, "with its line feed followed by a carriage return");
}

void TestLongBurst() {
  const char *name = "long burst";
  // Line feeds fall at every place of a piece, and the port takes a few bytes a call.
  std::string text;
  for (std::size_t index = 0; text.size() < kBurstPieces * prvsly::serial_text::kPieceBytes; ++index) {
    text += std::string(index % (kLongestBurstLine + 1), 'x') + '\n';
  }
  SlowPort port(kNearlyFull, SlowPort::kNever);
  Check(Send(text, port), name, "is sent");
  Check(port.Sent() == Expected(text), name, "every byte once and in order, though the port took a few at a time");
}

void TestLineFeedAtPieceEnd() {
  const char *name = "line feed at a piece's end";
  // The line feed falls on the piece's last byte, so its line end does not fit and goes into the next piece.
  const std::string text = std::string(prvsly::serial_text::kPieceBytes - 1, 'y') + "\nz\n";
  SlowPort port(kFuller, SlowPort::kNever);
  Check(Send(text, port), name, "is sent");
  Check(port.Sent() == Expected(text), name, "keeps its line end whole");
}

void TestNothing() {
  const char *name = "nothing";
  SlowPort port(kFuller, 0);
  Check(Send("", port), name, "asks the port for nothing");
  Check(port.Sent().empty(), name, "and sends nothing");
}

void TestError() {
  const char *name = "port error";
  const std::string text(kErrorPieces * prvsly::serial_text::kPieceBytes, 'e');
  SlowPort port(kFuller, kFailingCall);
  Check(!Send(text, port), name, "is answered");
  Check(port.Sent().size() < text.size(), name, "and the rest is not sent");
}

}  // namespace

int main() {
  TestShortLine();
  TestLongBurst();
  TestLineFeedAtPieceEnd();
  TestNothing();
  TestError();
  return prvsly::test::Finish();
}
