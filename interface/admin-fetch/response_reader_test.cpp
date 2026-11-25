/**
 * @file response_reader_test.cpp
 * @brief Tests how a response is read as it arrives (`response_reader.hpp`): heads, bodies by length, in chunks and up to the end, in one piece and byte by byte, and what breaks them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-fetch/response_reader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::BytesOfText;
using prvsly::fetch::BodyProgress;
using prvsly::fetch::BodySink;
using prvsly::fetch::HeadProgress;
using prvsly::fetch::HeadStep;
using prvsly::fetch::kResponseHeadBytesMax;
using prvsly::fetch::ResponseReader;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "response reader";

/// A step that hands a response over in one piece.
constexpr std::size_t kWholeStep = std::numeric_limits<std::size_t>::max();

/// A step that hands a response over byte by byte.
constexpr std::size_t kByteStep = 1;

/// A step that cuts a response at odd places.
constexpr std::size_t kOddStep = 7;

/// The steps every response is read in.
constexpr std::array kSteps{kWholeStep, kByteStep, kOddStep};

/** @brief A sink that keeps the body, and stops once it holds a number of bytes. */
class KeptBody final : public BodySink {
public:
  /**
   * @brief Starts empty.
   * @param stop_after How many bytes it takes before it asks to stop; none of them by default.
   */
  explicit KeptBody(std::size_t stop_after = std::string::npos) : m_nStopAfter(stop_after) {}

  bool Take(std::span<const std::uint8_t> piece) override {
    m_Body.append(prvsly::TextOfBytes(piece));
    return m_Body.size() < m_nStopAfter;
  }

  /** @brief The body taken so far. @return Its bytes as text. */
  [[nodiscard]] const std::string &Body() const { return m_Body; }

private:
  std::string m_Body{};                         ///< The body taken so far; empty at the start.
  std::size_t m_nStopAfter = std::string::npos;  ///< How many bytes it takes before it stops; `npos`, never, by default.
};

/** @brief What reading a whole response gave. */
struct Read {
  HeadProgress head = HeadProgress::kMore;   ///< How far the head got; `kMore` by default.
  BodyProgress body = BodyProgress::kMore;   ///< How far the body got, after the connection ended where it was still `kMore`; `kMore` by default.
  int status = 0;                            ///< The status; `0` by default.
  std::string location{};                    ///< The redirect's `Location`; empty by default.
  std::string body_text{};                   ///< The body as the sink took it; empty by default.
};

/**
 * @brief Reads a response handed over in pieces, then ends the connection.
 * @param response The bytes the server sends.
 * @param step The bytes per piece.
 * @param stop_after How many bytes of the body the sink takes before it stops; all by default.
 * @return What the reader made of it.
 */
Read ReadResponse(std::string_view response, std::size_t step, std::size_t stop_after = std::string::npos) {
  ResponseReader reader;
  KeptBody sink(stop_after);
  Read read;
  std::span<const std::uint8_t> rest = BytesOfText(response);
  while (!rest.empty() && read.head != HeadProgress::kBroken && read.body == BodyProgress::kMore) {
    std::span<const std::uint8_t> piece = rest.first(std::min(step, rest.size()));
    rest = rest.subspan(piece.size());
    if (read.head == HeadProgress::kMore) {
      const HeadStep head = reader.TakeHead(piece);
      read.head = head.progress;
      if (head.progress != HeadProgress::kWhole) {
        continue;
      }
      piece = piece.subspan(head.used);
    }
    read.body = reader.TakeBody(piece, sink);
  }
  if (read.head == HeadProgress::kWhole && read.body == BodyProgress::kMore) {
    read.body = reader.Closed();
  }
  read.status = reader.Status();
  read.location = std::string(reader.Location());
  read.body_text = sink.Body();
  return read;
}

/**
 * @brief Checks that a response reads whole, in every step, with a status and a body.
 * @param response The bytes the server sends.
 * @param status The status expected.
 * @param body The body expected.
 * @param what What the check shows.
 */
void CheckWhole(std::string_view response, int status, std::string_view body, const char *what) {
  for (const std::size_t step : kSteps) {
    const Read read = ReadResponse(response, step);
    Check(read.head == HeadProgress::kWhole && read.body == BodyProgress::kWhole && read.status == status && read.body_text == body, kName, what);
  }
}

/**
 * @brief Checks that a response's head breaks, in every step.
 * @param response The bytes the server sends.
 * @param what What the check shows.
 */
void CheckBrokenHead(std::string_view response, const char *what) {
  for (const std::size_t step : kSteps) {
    Check(ReadResponse(response, step).head == HeadProgress::kBroken, kName, what);
  }
}

/**
 * @brief Checks that a response's head reads and its body breaks, in every step.
 * @param response The bytes the server sends.
 * @param what What the check shows.
 */
void CheckBrokenBody(std::string_view response, const char *what) {
  for (const std::size_t step : kSteps) {
    const Read read = ReadResponse(response, step);
    Check(read.head == HeadProgress::kWhole && read.body == BodyProgress::kBroken, kName, what);
  }
}

/** @brief Checks bodies by length, in chunks and up to the end of the connection. */
void TestBodiesAreRead() {
  CheckWhole("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nServer: nginx\r\n\r\nhelloEXTRA", 200, "hello", "a body by length ends at its length, and what follows is left alone");
  CheckWhole("HTTP/1.1 200 OK\r\ncontent-length:  5 \r\nContent-Length: 5\r\n\r\nhello", 200, "hello", "the name is read in any case, blanks around the value are cut, and the same length twice is one");
  CheckWhole("HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n5\r\nhello\r\n6;name=value\r\n world\r\nA \r\n0123456789\r\n0\r\nChecksum: x\r\n\r\nEXTRA", 200, "hello world0123456789",
             "a chunked body joins its chunks, takes extensions and trailers, and ends at the blank line");
  CheckWhole("HTTP/1.0 200 OK\r\n\r\nuntil the end", 200, "until the end", "a body without a length ends with the connection");
  CheckWhole("HTTP/1.1 200\r\nContent-Length: 0\r\n\r\n", 200, "", "a status without a reason and an empty body by length are whole");
  CheckWhole("HTTP/1.1 204 No Content\r\n\r\nignored", 204, "", "a 204 has no body");
  CheckWhole("HTTP/1.1 304 Not Modified\r\nContent-Length: 9\r\n\r\n", 304, "", "a 304 has no body, whatever its length says");
}

/** @brief Checks the redirect's location and the length a head gives. */
void TestTheHeadIsRead() {
  const Read read = ReadResponse("HTTP/1.1 302 Found\r\nLocation:  https://ia800.us.archive.org/x.iso \r\nlocation: https://example.org/\r\nContent-Length: 0\r\n\r\n", kOddStep);
  Check(read.status == 302 && read.location == "https://ia800.us.archive.org/x.iso", kName, "a redirect gives its first Location without blanks at its ends");
  ResponseReader reader;
  const std::string_view response = "HTTP/1.1 200 OK\r\nContent-Length: 1234\r\n\r\nbody";
  const HeadStep step = reader.TakeHead(BytesOfText(response));
  Check(step.progress == HeadProgress::kWhole && step.used == response.size() - 4, kName, "a head reports the bytes of the head, and the rest is the body's");
  Check(reader.ContentLength() == 1234, kName, "a head with a length gives it");
  ResponseReader chunked;
  (void)chunked.TakeHead(BytesOfText("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"));
  Check(!chunked.ContentLength().has_value(), kName, "a chunked head gives no length");
}

/** @brief Checks heads that break the response. */
void TestBrokenHeads() {
  CheckBrokenHead("HTTP/2 200 OK\r\n\r\n", "another version breaks it");
  CheckBrokenHead("HTTP/1.1 20 OK\r\n\r\n", "a status of two digits breaks it");
  CheckBrokenHead("HTTP/1.1 200OK\r\n\r\n", "a status without the blank before its reason breaks it");
  CheckBrokenHead("HTTP/1.1 099 Low\r\n\r\n", "a status below 100 breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nNo colon\r\n\r\n", "a header line without a colon breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nName : value\r\n\r\n", "a blank before the colon breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nName: value\r\n folded\r\n\r\n", "a folded line breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nName: a\rb\r\n\r\n", "a lone carriage return breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\nName: value\n\n\r\n\r\n", "a line ended by LF alone breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nName: a\x01" "b\r\n\r\n", "a control character breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\n", "two lengths that differ break it");
  for (const std::string_view length : {"-1", "+5", "5, 5", "5 5", "0x5", "", "1234567890123456789"}) {
    std::string response = "HTTP/1.1 200 OK\r\nContent-Length: ";
    response.append(length).append("\r\n\r\n");
    CheckBrokenHead(response, "a length that is not one to 18 digits breaks it");
  }
  CheckBrokenHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n", "a coding other than chunked breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", "a list of codings breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nTransfer-Encoding: chunked\r\n\r\n", "chunked twice breaks it");
  CheckBrokenHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 5\r\n\r\n", "a coding beside a length breaks it");
  std::string long_head = "HTTP/1.1 200 OK\r\nName: ";
  long_head.append(kResponseHeadBytesMax, 'x').append("\r\n\r\n");
  CheckBrokenHead(long_head, "a head longer than its limit breaks it");
  std::string just_fitting = "HTTP/1.1 200 OK\r\nName: ";
  just_fitting.append(kResponseHeadBytesMax - just_fitting.size() - 4, 'x').append("\r\n\r\n");
  CheckWhole(just_fitting, 200, "", "a head of exactly its limit reads");
}

/** @brief Checks bodies that break the response, and a sink that stops it. */
void TestBrokenBodies() {
  CheckBrokenBody("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nshort", "a body by length that ends early breaks it");
  CheckBrokenBody("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhel", "a chunked body that ends early breaks it");
  CheckBrokenBody("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nz\r\n", "a chunk size that is not hexadecimal breaks it");
  CheckBrokenBody("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n\r\n", "an empty chunk size breaks it");
  CheckBrokenBody("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1000000000000000\r\n", "a chunk size of 16 digits breaks it");
  CheckBrokenBody("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\nhello\r\n0\r\n\r\n", "a size line ended by LF alone breaks it");
  CheckBrokenBody("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhelloX\r\n0\r\n\r\n", "a chunk not ended by CR LF breaks it");
  std::string long_line = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;";
  long_line.append(prvsly::fetch::kChunkLineBytesMax, 'x').append("\r\nhello\r\n0\r\n\r\n");
  CheckBrokenBody(long_line, "a size line longer than its limit breaks it");
  for (const std::size_t step : kSteps) {
    const Read read = ReadResponse("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n0123456789", step, 3);
    Check(read.body == BodyProgress::kStopped && read.body_text.size() >= 3, kName, "a sink that asks to stop ends the body as stopped");
  }
}

}  // namespace

int main() {
  TestBodiesAreRead();
  TestTheHeadIsRead();
  TestBrokenHeads();
  TestBrokenBodies();
  return prvsly::test::Finish();
}
