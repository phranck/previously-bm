/**
 * @file answer_test.cpp
 * @brief Tests the bytes an answer is written as (`answer.hpp`): status line, fields, cookie, body, a body from a source, a stream, a `304`, the fields a route adds, and the replacement of a body that did not fit.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::BytesBody;
using prvsly::admin::kReasonPasswordRefused;
using prvsly::admin::kReasonServerError;
using prvsly::admin::ScriptedStream;
using prvsly::admin::SessionId;
using prvsly::http::kStatusForbidden;
using prvsly::http::kStatusOk;
using prvsly::test::Check;

constexpr const char *kName = "answer";
constexpr std::size_t kBodyBytes = 64;
constexpr std::size_t kOutBytes = 1024;
constexpr std::string_view kHeadEnd = "\r\n\r\n";

/** @brief An answer's bytes and the buffers behind them. */
struct Written {
  std::array<char, kBodyBytes> body{};  ///< The answer's body buffer.
  std::array<char, kOutBytes> out{};    ///< Where the bytes went.
  std::size_t size = 0;                 ///< How many bytes were written; `0` by default.

  /** @brief The bytes. @return The whole answer. */
  [[nodiscard]] std::string_view Text() const { return {out.data(), size}; }
  /** @brief The head. @return The bytes up to the blank line. */
  [[nodiscard]] std::string_view Head() const { return Text().substr(0, Text().find(kHeadEnd)); }
  /** @brief The body. @return The bytes after the blank line. */
  [[nodiscard]] std::string_view BodyText() const { return Text().substr(Text().find(kHeadEnd) + kHeadEnd.size()); }
};

/** @brief Whether a head has a line. @param head The head. @param line The line without its CR LF. @return `true` if it is there whole. */
bool HasLine(std::string_view head, std::string_view line) {
  const std::string wrapped = "\r\n" + std::string(line) + "\r\n";
  return (std::string(head) + "\r\n").find(wrapped) != std::string::npos || head.starts_with(std::string(line) + "\r\n");
}

/** @brief Whether a head has a field. @param head The head. @param name The field's name. @return `true` if some line starts with it. */
bool HasField(std::string_view head, std::string_view name) { return head.find("\r\n" + std::string(name) + ":") != std::string_view::npos; }

SessionId OneSession() {
  SessionId session{};
  std::ranges::fill(session, 'a');
  return session;
}

void TestSucceed() {
  Written written;
  Answer answer(written.body);
  answer.Succeed();
  written.size = answer.Write(written.out);
  Check(written.Head().starts_with("HTTP/1.1 200 OK\r\n"), kName, "status line of a success");
  Check(written.BodyText() == R"({"ok":true})", kName, "body of a success");
  Check(HasLine(written.Head(), "Content-Type: application/json; charset=utf-8"), kName, "content type is JSON in UTF-8");
  Check(HasLine(written.Head(), "Cache-Control: no-store"), kName, "nothing is cached");
  Check(HasLine(written.Head(), "X-Content-Type-Options: nosniff"), kName, "nothing is sniffed");
  Check(HasLine(written.Head(), "Content-Length: 11"), kName, "content length is the body's");
  Check(!HasField(written.Head(), "Set-Cookie") && !HasField(written.Head(), "Server") && !HasField(written.Head(), "Connection"), kName,
        "no cookie, no server banner, no close");
}

void TestRefuse() {
  Written written;
  Answer answer(written.body);
  answer.Refuse(403, kReasonPasswordRefused);
  written.size = answer.Write(written.out);
  Check(written.Head().starts_with("HTTP/1.1 403 Forbidden\r\n"), kName, "status line of a refusal");
  Check(written.BodyText() == R"({"ok":false,"reason":"password.refused"})", kName, "body of a refusal names the reason");
  Check(answer.Status() == 403 && answer.Reason() == kReasonPasswordRefused, kName, "status and reason can be read back");
}

void TestCookie() {
  Written opened;
  Answer open_answer(opened.body);
  open_answer.Succeed();
  open_answer.OpenSession(OneSession());
  opened.size = open_answer.Write(opened.out);
  const std::string expected = "Set-Cookie: previously_session=" + std::string(64, 'a') + "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Strict";
  Check(HasLine(opened.Head(), expected), kName, "a session is handed over in a cookie that scripts cannot read and other sites do not send");

  Written ended;
  Answer end_answer(ended.body);
  end_answer.Succeed();
  end_answer.EndSession();
  ended.size = end_answer.Write(ended.out);
  Check(HasLine(ended.Head(), "Set-Cookie: previously_session=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict"), kName, "a session is taken away with an empty cookie");
}

void TestClosing() {
  Written written;
  Answer answer(written.body);
  answer.Succeed();
  answer.CloseConnection();
  written.size = answer.Write(written.out);
  Check(HasLine(written.Head(), "Connection: close") && answer.Closing(), kName, "an answer that ends the connection says so");
}

void TestOwnBody() {
  Written written;
  Answer answer(written.body);
  answer.Body().BeginObject();
  answer.Body().Key("claimed");
  answer.Body().Bool(true);
  answer.Body().EndObject();
  written.size = answer.Write(written.out);
  Check(written.Head().starts_with("HTTP/1.1 200 OK\r\n") && written.BodyText() == R"({"claimed":true})", kName, "a route's own body is sent with status 200");

  Written conflict;
  Answer other(conflict.body);
  other.SetStatus(409);
  other.Body().BeginObject();
  other.Body().EndObject();
  conflict.size = other.Write(conflict.out);
  Check(conflict.Head().starts_with("HTTP/1.1 409 Conflict\r\n"), kName, "a route may set another status");
}

void TestBodyThatDidNotFit() {
  Written written;
  Answer answer(written.body);
  answer.Body().String(std::string(kBodyBytes, 'x'));
  answer.OpenSession(OneSession());
  written.size = answer.Write(written.out);
  Check(written.Head().starts_with("HTTP/1.1 500 Internal Server Error\r\n"), kName, "a body that did not fit becomes an internal error");
  Check(written.BodyText() == std::string(R"({"ok":false,"reason":")") + std::string(kReasonServerError) + R"("})", kName, "whose body names its reason");
  Check(HasLine(written.Head(), "Connection: close") && !HasField(written.Head(), "Set-Cookie"), kName, "that ends the connection and hands over no session");
}

void TestSource() {
  const std::array<std::uint8_t, 5> bytes{'h', 'e', 'l', 'l', 'o'};
  const BytesBody source(bytes);
  Written written;
  Answer answer(written.body);
  answer.SetSource(source, "text/html; charset=utf-8");
  answer.SetCacheControl("no-cache");
  Check(answer.AddField("ETag", "\"abc\"") && answer.AddField("Referrer-Policy", "no-referrer"), kName, "fields are added to an answer");
  written.size = answer.Write(written.out);
  Check(answer.Source() == &source, kName, "the answer hands on its source");
  Check(written.Head().starts_with("HTTP/1.1 200 OK\r\n") && written.BodyText().empty(), kName, "an answer with a source writes its head and leaves the body to the connection");
  Check(HasLine(written.Head(), "Content-Type: text/html; charset=utf-8") && HasLine(written.Head(), "Content-Length: 5"), kName, "with the source's type and size");
  Check(HasLine(written.Head(), "Cache-Control: no-cache") && !HasLine(written.Head(), "Cache-Control: no-store"), kName, "and the cache control the route set");
  Check(HasLine(written.Head(), "X-Content-Type-Options: nosniff") && HasLine(written.Head(), "ETag: \"abc\"") && HasLine(written.Head(), "Referrer-Policy: no-referrer"), kName,
        "the added fields follow the ones every answer has");
  Check(written.Head().find("ETag") < written.Head().find("Content-Length"), kName, "and come before the length");
}

void TestSourceOfNoBytes() {
  const BytesBody source(std::span<const std::uint8_t>{});
  Written written;
  Answer answer(written.body);
  answer.SetSource(source, "text/plain");
  written.size = answer.Write(written.out);
  Check(HasLine(written.Head(), "Content-Length: 0") && written.BodyText().empty(), kName, "a source of no bytes gives a length of 0");
}

void TestStream() {
  ScriptedStream stream;
  Written written;
  Answer answer(written.body);
  answer.OpenStream(stream);
  written.size = answer.Write(written.out);
  Check(written.Text() ==
            "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\nretry: 2000\n\n",
        kName, "a stream is written as its head and the line that sets the browser's wait before it connects again");
  Check(!HasField(written.Head(), "Content-Length") && answer.Closing(), kName, "its head has no length and says the connection closes");
  Check(answer.Stream() == &stream && answer.Source() == nullptr && answer.Status() == kStatusOk, kName, "the answer hands on its stream and has no source");
  Written plain;
  Answer other(plain.body);
  other.Succeed();
  Check(other.Stream() == nullptr, kName, "an answer that opens no stream has none");
}

void TestStreamTakesThePlaceOfEveryOtherBody() {
  const std::array<std::uint8_t, 5> bytes{'h', 'e', 'l', 'l', 'o'};
  const BytesBody source(bytes);
  ScriptedStream stream;
  Written written;
  Answer answer(written.body);
  answer.Body().String(std::string(kBodyBytes, 'x'));
  answer.Refuse(kStatusForbidden, kReasonPasswordRefused);
  answer.NotModified();
  answer.OpenStream(stream);
  answer.SetSource(source, "text/plain");
  written.size = answer.Write(written.out);
  Check(written.Head().starts_with("HTTP/1.1 200 OK\r\n") && HasLine(written.Head(), "Content-Type: text/event-stream") && written.BodyText() == "retry: 2000\n\n", kName,
        "a stream takes the place of a body that did not fit, a refusal, a 304 and a source, before it or after it");
  Check(answer.Source() == nullptr && answer.Reason().empty() && answer.Status() == kStatusOk, kName, "and the answer says what it sends");
}

void TestNotModified() {
  Written written;
  Answer answer(written.body);
  answer.NotModified();
  Check(answer.AddField("ETag", "\"abc\""), kName, "a 304 takes the file's tag");
  written.size = answer.Write(written.out);
  Check(written.Head().starts_with("HTTP/1.1 304 Not Modified\r\n") && written.BodyText().empty(), kName, "a 304 has its own status line and no body");
  Check(HasLine(written.Head(), "ETag: \"abc\"") && !HasField(written.Head(), "Content-Type") && !HasField(written.Head(), "Content-Length"), kName,
        "it keeps the tag and gives neither a type nor a length");
}

void TestTooManyFields() {
  Written written;
  Answer answer(written.body);
  for (std::size_t added = 0; added < prvsly::admin::kExtraFieldsMax; ++added) {
    Check(answer.AddField("X-Field", "value"), kName, "a field is added up to the limit");
  }
  Check(!answer.AddField("X-Over", "value"), kName, "one more is refused");
  answer.Succeed();
  written.size = answer.Write(written.out);
  Check(!HasField(written.Head(), "X-Over"), kName, "and is not written");
}

void TestSourceBytes() {
  std::array<std::uint8_t, 10> bytes{};
  std::iota(bytes.begin(), bytes.end(), std::uint8_t{'a'});
  const BytesBody source(bytes);
  std::array<char, 4> piece{};
  Check(source.Size() == bytes.size(), kName, "a body of bytes has their size");
  Check(source.Read(0, piece) == 4 && std::string_view(piece.data(), 4) == "abcd", kName, "a piece is read from the start");
  Check(source.Read(8, piece) == 2 && std::string_view(piece.data(), 2) == "ij", kName, "a piece at the end is the rest");
  Check(source.Read(10, piece) == 0 && source.Read(11, piece) == 0, kName, "nothing is read from the end or beyond");
}

void TestOutThatIsTooSmall() {
  Written written;
  Answer answer(written.body);
  answer.Succeed();
  const std::size_t whole = answer.Write(written.out);
  std::array<char, kOutBytes> exact{};
  Check(answer.Write(std::span<char>(exact).first(whole)) == whole, kName, "an answer fits a buffer of exactly its size");
  Check(answer.Write(std::span<char>(exact).first(whole - 1)) == 0, kName, "one byte less writes nothing");
  Check(answer.Write(std::span<char>(exact).first(10)) == 0, kName, "a buffer smaller than the head writes nothing");
}

}  // namespace

int main() {
  TestSucceed();
  TestRefuse();
  TestCookie();
  TestClosing();
  TestOwnBody();
  TestBodyThatDidNotFit();
  TestSource();
  TestSourceOfNoBytes();
  TestStream();
  TestStreamTakesThePlaceOfEveryOtherBody();
  TestNotModified();
  TestTooManyFields();
  TestSourceBytes();
  TestOutThatIsTooSmall();
  return prvsly::test::Finish();
}
