/**
 * @file request_log_test.cpp
 * @brief Tests the line logged for a request (`request_log.hpp`): which requests are logged, what the line holds, and that a request cannot write a line of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/request_log.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::kCutCauseBytesMax;
using prvsly::admin::kCutLineBytesMax;
using prvsly::admin::kLogLineBytesMax;
using prvsly::admin::kLogNoRoute;
using prvsly::admin::kLogRouteBytesMax;
using prvsly::admin::LogEntry;
using prvsly::admin::ShouldLog;
using prvsly::admin::WriteCutLine;
using prvsly::admin::WriteLogLine;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "request log";
constexpr prvsly::admin::SourceAddress kSource = 0xC0A80114;  // 192.168.1.20
constexpr std::size_t kLongRoute = 200;
constexpr std::size_t kLongReason = 64;
constexpr std::uint64_t kCutSent = 524288;    // the bytes of an answer that went, in the cut line's example
constexpr std::uint64_t kCutTotal = 1048576;  // the bytes that answer has

/** @brief The line for an entry. @param entry What happened. @return The line; empty if it did not fit. */
std::string Line(const LogEntry &entry) {
  std::array<char, kLogLineBytesMax> out{};
  const std::size_t size = WriteLogLine(entry, out);
  return {out.data(), size};
}

void TestWhichRequestsAreLogged() {
  Check(ShouldLog("/api/health", 200) && ShouldLog("/api/session", 403), kName, "a route under /api/ is logged, also when it worked");
  Check(!ShouldLog("/index.html", 200) && !ShouldLog("/", 304) && !ShouldLog("/apix", 200), kName, "a file that was served is not");
  Check(ShouldLog("/missing.png", 404) && ShouldLog("/x", 400) && !ShouldLog("/x", 399), kName, "any answer from 400 up is");
}

void TestTheLine() {
  Check(Line({.source = kSource, .method = Method::kPost, .path = "/api/session", .status = 403, .reason = "password.refused"}) ==
            "192.168.1.20 POST /api/session 403 password.refused",
        kName, "address, method, route, status and reason");
  Check(Line({.source = 0x0a000007, .method = Method::kGet, .path = "/api/health", .status = 200, .reason = {}}) == "10.0.0.7 GET /api/health 200", kName,
        "no reason, no trailing blank");
  Check(Line({.source = kSource, .method = Method::kGet, .path = kLogNoRoute, .status = 400, .reason = "request.unreadable"}) == "192.168.1.20 GET - 400 request.unreadable", kName,
        "a head that could not be read has no route");
}

void TestARequestCannotWriteALineOfItsOwn() {
  const std::string forged = Line({.source = kSource, .method = Method::kGet, .path = "/api/x\r\n10.9.9.9 POST /api/password 200", .status = 404, .reason = {}});
  Check(forged == "192.168.1.20 GET /api/x\\x0d\\x0a10.9.9.9\\x20POST\\x20/api/password\\x20200 404", kName, "a line end and blanks in a route are written as hexadecimal");
  Check(forged.find('\n') == std::string::npos && forged.find('\r') == std::string::npos, kName, "so the line has no line end");
  Check(Line({.source = kSource, .method = Method::kGet, .path = "/a\\b", .status = 404, .reason = {}}) == "192.168.1.20 GET /a\\x5cb 404", kName,
        "a backslash is escaped, so an escape in a route is not mistaken for ours");
  Check(Line({.source = kSource, .method = Method::kGet, .path = "/caf\xc3\xa9\x7f\x01", .status = 404, .reason = {}}) == "192.168.1.20 GET /caf\\xc3\\xa9\\x7f\\x01 404", kName,
        "bytes past ASCII, DEL and controls are written as hexadecimal in lower case");
}

void TestALongRouteIsCut() {
  const std::string route(kLongRoute, 'a');
  const std::string line = Line({.source = kSource, .method = Method::kGet, .path = route, .status = 404, .reason = {}});
  Check(line == "192.168.1.20 GET " + std::string(kLogRouteBytesMax, 'a') + "... 404", kName, "a route is cut at the most bytes and ends in three dots");
  const std::string exact(kLogRouteBytesMax, 'a');
  Check(Line({.source = kSource, .method = Method::kGet, .path = exact, .status = 404, .reason = {}}) == "192.168.1.20 GET " + exact + " 404", kName,
        "a route of exactly the most bytes is not cut");
}

void TestTheCutLine() {
  std::array<char, kCutLineBytesMax> out{};
  const LogEntry answer{.source = kSource, .method = Method::kGet, .path = "/api/test/log", .status = 200, .reason = {}};
  const std::size_t size = WriteCutLine({.answer = answer, .sent = kCutSent, .total = kCutTotal, .cause = "the send broke"}, out);
  Check(std::string(out.data(), size) == "192.168.1.20 GET /api/test/log 200 cut short after 524288 of 1048576 bytes: the send broke", kName,
        "the line for an answer cut short is the request's line, then how many of its bytes went and why it ended");
  const std::string route(kLongRoute, '\x01');
  const std::string cause(kLongReason + kLongReason, 'c');
  const std::size_t worst = WriteCutLine({.answer = {.source = 0xFFFFFFFF, .method = Method::kPost, .path = route, .status = 503, .reason = std::string(kLongReason, 'r')},
                                          .sent = std::numeric_limits<std::uint64_t>::max(),
                                          .total = std::numeric_limits<std::uint64_t>::max(),
                                          .cause = cause},
                                         out);
  Check(worst > 0 && std::string_view(out.data(), worst).ends_with(": " + std::string(kCutCauseBytesMax, 'c')), kName,
        "the longest cut line fits the buffer made for it, with its cause cut at the most bytes");
}

void TestTheWorstLineFits() {
  const std::string route(kLongRoute, '\x01');
  const std::string reason(kLongReason, 'r');
  const std::string line = Line({.source = 0xFFFFFFFF, .method = Method::kPost, .path = route, .status = 503, .reason = reason});
  Check(!line.empty() && line.size() <= kLogLineBytesMax, kName, "the longest line fits the buffer made for it");
  std::array<char, 8> small{};
  Check(WriteLogLine({.source = kSource, .method = Method::kGet, .path = "/api/health", .status = 200, .reason = {}}, small) == 0, kName, "a buffer that is too small writes nothing");
}

}  // namespace

int main() {
  TestWhichRequestsAreLogged();
  TestTheLine();
  TestARequestCannotWriteALineOfItsOwn();
  TestALongRouteIsCut();
  TestTheCutLine();
  TestTheWorstLineFits();
  return prvsly::test::Finish();
}
