/**
 * @file response_head_test.cpp
 * @brief Tests the head of an answer (`response_head.hpp`): the status line with its reason, the fields given, the length, the closing header, and a head that does not fit its buffer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/response_head.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <string>

namespace {

using prvsly::http::HeaderField;
using prvsly::http::ReasonPhrase;
using prvsly::http::WriteResponseHead;
using prvsly::test::Check;

constexpr const char *kName = "response head";

/// The head written for the given parts, or `"<none>"`.
std::string Written(int status, std::span<const HeaderField> fields, std::uint64_t length, bool closing, std::size_t room = 512) {
  std::array<char, 512> buffer{};
  const std::size_t bytes = WriteResponseHead({.status = status, .fields = fields, .content_length = length, .closing = closing},
                                              std::span<char>{buffer}.first(room));
  return bytes == 0 ? std::string("<none>") : std::string(buffer.data(), bytes);
}

void TestReasons() {
  Check(ReasonPhrase(101) == "Switching Protocols" && ReasonPhrase(200) == "OK" && ReasonPhrase(304) == "Not Modified" && ReasonPhrase(400) == "Bad Request" &&
            ReasonPhrase(403) == "Forbidden" && ReasonPhrase(404) == "Not Found" && ReasonPhrase(409) == "Conflict" &&
            ReasonPhrase(413) == "Content Too Large" && ReasonPhrase(414) == "URI Too Long" && ReasonPhrase(421) == "Misdirected Request" &&
            ReasonPhrase(429) == "Too Many Requests" && ReasonPhrase(431) == "Request Header Fields Too Large" &&
            ReasonPhrase(500) == "Internal Server Error" && ReasonPhrase(501) == "Not Implemented" &&
            ReasonPhrase(503) == "Service Unavailable" && ReasonPhrase(505) == "HTTP Version Not Supported",
        kName, "every status the server answers has its reason");
  Check(ReasonPhrase(299) == "Unknown", kName, "another status has none of its own");
}

void TestHead() {
  const std::array<HeaderField, 2> fields{{{.name = "Content-Type", .value = "application/json; charset=utf-8"},
                                           {.name = "Cache-Control", .value = "no-store"}}};
  Check(Written(200, fields, 12, false) ==
            "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nCache-Control: no-store\r\nContent-Length: 12\r\n\r\n",
        kName, "the status line, the fields in order, the length, and the blank line");
  Check(Written(403, {}, 0, true) == "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", kName,
        "no fields, a length of 0, and a closing connection");
  Check(Written(200, {}, 18446744073709551615ULL, false).find("Content-Length: 18446744073709551615\r\n") != std::string::npos, kName,
        "the largest length");
}

void TestHeadWithoutLength() {
  std::array<char, 512> buffer{};
  const std::array<HeaderField, 1> fields{{{.name = "ETag", .value = "\"abc\""}}};
  const std::size_t bytes = WriteResponseHead({.status = 304, .fields = fields, .content_length = 7, .closing = false, .with_length = false}, buffer);
  Check(std::string(buffer.data(), bytes) == "HTTP/1.1 304 Not Modified\r\nETag: \"abc\"\r\n\r\n", kName, "a head that gives no length ends after its fields");
}

void TestRoom() {
  const std::string whole = Written(200, {}, 5, false);
  Check(Written(200, {}, 5, false, whole.size()) == whole, kName, "a head that fills the buffer is written");
  Check(Written(200, {}, 5, false, whole.size() - 1) == "<none>", kName, "a head one byte too long is not written at all");
  Check(Written(200, {}, 5, false, 0) == "<none>", kName, "an empty buffer takes nothing");
}

}  // namespace

int main() {
  TestReasons();
  TestHead();
  TestHeadWithoutLength();
  TestRoom();
  return prvsly::test::Finish();
}
