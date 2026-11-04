//
// request_head_test.cpp
//
// Tests the one parser every request goes through
// (interface/admin-http/request_head.hpp): what it reads from a head, how it
// tells a head that is not yet whole from one it refuses, and each thing it
// refuses, with the status the answer carries.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-http/request_head.hpp"
#include "core/testing/check.hpp"

#include <string>
#include <string_view>

namespace {

using prvsly::http::HeadResult;
using prvsly::http::HeadState;
using prvsly::http::Method;
using prvsly::http::RequestHead;
using prvsly::http::Version;
using prvsly::test::Check;

constexpr const char *kName = "request head";

/// A head with the given lines between the request line and the blank line.
std::string Head(const std::string &request_line, const std::string &headers) {
  return request_line + "\r\n" + headers + "\r\n";
}

/// The refusal status of a head, or `0` if it is whole or incomplete.
int Refused(const std::string &text) {
  RequestHead head;
  const HeadResult result = prvsly::http::ParseRequestHead(text, head);
  return result.state == HeadState::kRefused ? result.status : 0;
}

/// Whether a head is incomplete.
bool Incomplete(const std::string &text) {
  RequestHead head;
  return prvsly::http::ParseRequestHead(text, head).state == HeadState::kIncomplete;
}

void TestReading() {
  RequestHead head;
  const std::string text = Head("GET /api/health?a=1&b=2 HTTP/1.1", "Host: next4.local\r\nCookie: previously_session=abc\r\nX-Empty:\r\nX-Padded: \t value \t \r\n");
  const HeadResult result = prvsly::http::ParseRequestHead(text, head);
  Check(result.state == HeadState::kComplete && result.length == text.size(), kName, "a whole head, and its length up to the blank line's end");
  Check(head.method == Method::kGet && head.version == Version::kHttp11 && head.target == "/api/health?a=1&b=2" &&
            head.path == "/api/health" && head.query == "a=1&b=2",
        kName, "method, version, target, path and query");
  Check(head.host == "next4.local" && !head.content_length, kName, "the host, and no length");
  Check(head.Header("cookie") == "previously_session=abc" && head.Header("COOKIE") == "previously_session=abc" && !head.Header("absent"), kName,
        "a header by any case of its name");
  Check(head.Header("x-empty") == "" && head.Header("x-padded") == "value", kName, "an empty value, and one with blanks around it");
  Check(head.keeps_alive, kName, "HTTP/1.1 keeps the connection");
}

void TestTargets() {
  RequestHead head;
  Check(prvsly::http::ParseRequestHead(Head("GET / HTTP/1.1", "Host: a\r\n"), head).state == HeadState::kComplete && head.path == "/" && head.query.empty(),
        kName, "the root");
  Check(prvsly::http::ParseRequestHead(Head("GET /a? HTTP/1.1", "Host: a\r\n"), head).state == HeadState::kComplete && head.path == "/a" && head.query.empty(),
        kName, "an empty query");
  Check(prvsly::http::ParseRequestHead(Head("POST /api/session HTTP/1.1", "Host: a\r\nContent-Length: 12\r\n"), head).state == HeadState::kComplete &&
            head.method == Method::kPost && head.content_length == 12,
        kName, "a POST and its length");
  Check(prvsly::http::ParseRequestHead(Head("GET /%2e%2e/x HTTP/1.1", "Host: a\r\n"), head).state == HeadState::kComplete && head.path == "/%2e%2e/x",
        kName, "the target is not decoded");
}

void TestPipelining() {
  RequestHead head;
  const std::string first = Head("GET /a HTTP/1.1", "Host: a\r\n");
  const std::string second = Head("GET /b HTTP/1.1", "Host: a\r\n");
  const std::string both = first + second;
  const HeadResult result = prvsly::http::ParseRequestHead(both, head);
  Check(result.state == HeadState::kComplete && result.length == first.size() && head.path == "/a", kName,
        "of two requests in a row the first is read and its length is its own");
}

void TestIncomplete() {
  Check(Incomplete("") && Incomplete("GET") && Incomplete("GET / HTTP/1.1\r\n") && Incomplete("GET / HTTP/1.1\r\nHost: a\r\n") &&
            Incomplete("GET / HTTP/1.1\r\nHost: a\r\n\r"),
        kName, "a head that is not yet whole waits");
}

void TestLineEndings() {
  Check(Refused("GET / HTTP/1.1\nHost: a\n\n") == 400, kName, "a bare LF is refused at once, not waited for");
  Check(Refused("GET / HTTP/1.1\r\nHost: a\r\nX: a\nb\r\n\r\n") == 400, kName, "a bare LF inside a head");
  Check(Refused("GET / HTTP/1.1\r\nHost: a\rX: b\r\n\r\n") == 400, kName, "a bare CR inside a head");
  Check(Refused(std::string("GET / HTTP/1.1\r\nHost: a") + '\0' + "\r\n\r\n") == 400, kName, "a NUL");
  Check(Refused(Head("GET / HTTP/1.1", "Host: a\r\nX: a\x01" "b\r\n")) == 400, kName, "a control character in a value");
}

void TestRequestLine() {
  Check(Refused(Head("GET /x", "Host: a\r\n")) == 400 && Refused(Head("GET", "Host: a\r\n")) == 400 && Refused(Head("", "Host: a\r\n")) == 400, kName,
        "a request line of fewer than three parts");
  Check(Refused(Head("GET /a b HTTP/1.1", "Host: a\r\n")) == 400 && Refused(Head("GET  /a HTTP/1.1", "Host: a\r\n")) == 400, kName,
        "a space in the target, or two spaces between the parts");
  Check(Refused(Head("GET x HTTP/1.1", "Host: a\r\n")) == 400 && Refused(Head("GET http://a/ HTTP/1.1", "Host: a\r\n")) == 400 &&
            Refused(Head("GET * HTTP/1.1", "Host: a\r\n")) == 400,
        kName, "a target that is not in origin form");
  Check(Refused(Head("PUT /a HTTP/1.1", "Host: a\r\n")) == 501 && Refused(Head("DELETE /a HTTP/1.1", "Host: a\r\n")) == 501 &&
            Refused(Head("get /a HTTP/1.1", "Host: a\r\n")) == 501 && Refused(Head("HEAD /a HTTP/1.1", "Host: a\r\n")) == 501,
        kName, "another method is 501");
  Check(Refused(Head("GET /a HTTP/2.0", "Host: a\r\n")) == 505 && Refused(Head("GET /a HTTP/0.9", "Host: a\r\n")) == 505 &&
            Refused(Head("GET /a HTTP/1.2", "Host: a\r\n")) == 505,
        kName, "another HTTP version is 505");
  Check(Refused(Head("GET /a FOO/1.1", "Host: a\r\n")) == 400 && Refused(Head("GET /a HTTP/1", "Host: a\r\n")) == 400 &&
            Refused(Head("GET /a http/1.1", "Host: a\r\n")) == 400,
        kName, "a version that is no HTTP version is 400");
  Check(Refused(Head("GET /" + std::string(2100, 'a') + " HTTP/1.1", "Host: a\r\n")) == 414, kName, "a request line past 2048 bytes is 414");
  Check(Refused("GET /" + std::string(2100, 'a')) == 414, kName, "also before its line ends");
  Check(!Refused(Head("GET /" + std::string(2000, 'a') + " HTTP/1.1", "Host: a\r\n")), kName, "a request line within 2048 bytes passes");
}

void TestHeaders() {
  Check(Refused(Head("GET / HTTP/1.1", "Host: a\r\n b\r\n")) == 400 && Refused(Head("GET / HTTP/1.1", "Host: a\r\n\tb\r\n")) == 400, kName,
        "a folded line");
  Check(Refused(Head("GET / HTTP/1.1", "Host : a\r\n")) == 400 && Refused(Head("GET / HTTP/1.1", "Host a\r\n")) == 400 &&
            Refused(Head("GET / HTTP/1.1", ": a\r\nHost: a\r\n")) == 400 && Refused(Head("GET / HTTP/1.1", "Ho st: a\r\n")) == 400,
        kName, "a blank before the colon, no colon, no name, a blank in the name");
  Check(Refused(Head("GET / HTTP/1.1", "")) == 400 && Refused(Head("GET / HTTP/1.1", "X: a\r\n")) == 400, kName, "no Host");
  Check(Refused(Head("GET / HTTP/1.1", "Host: a\r\nHost: a\r\n")) == 400 && Refused(Head("GET / HTTP/1.1", "Host: a\r\nhost: b\r\n")) == 400, kName,
        "Host twice, in any case");
  Check(Refused(Head("POST / HTTP/1.1", "Host: a\r\nTransfer-Encoding: chunked\r\n")) == 501 &&
            Refused(Head("POST / HTTP/1.1", "Host: a\r\ntransfer-encoding: identity\r\n")) == 501,
        kName, "Transfer-Encoding, with any value, is 501");
}

void TestContentLength() {
  const auto length_of = [](const std::string &headers) {
    RequestHead head;
    const bool whole = prvsly::http::ParseRequestHead(Head("POST / HTTP/1.1", "Host: a\r\n" + headers), head).state == HeadState::kComplete;
    return whole ? head.content_length : std::optional<std::uint64_t>{};
  };
  Check(length_of("Content-Length: 0\r\n") == 0 && length_of("Content-Length: 65536\r\n") == 65536 && length_of("Content-Length: 9999999999\r\n") == 9999999999ULL &&
            length_of("Content-Length:  12 \r\n") == 12,
        kName, "a length of up to ten digits, blanks around it left out");
  Check(length_of("Content-Length: 12\r\nContent-Length: 12\r\n") == 12, kName, "the same length twice is that length");
  for (const std::string bad : {"", "abc", "+5", "-1", "1 2", "1_000", "12345678901", "0x10", "1.5", "\xD9\xA1"}) {
    Check(Refused(Head("POST / HTTP/1.1", "Host: a\r\nContent-Length: " + bad + "\r\n")) == 400, kName, "a length that is not 1 to 10 digits is 400");
  }
  Check(Refused(Head("POST / HTTP/1.1", "Host: a\r\nContent-Length: 1\r\nContent-Length: 2\r\n")) == 400, kName, "two different lengths are 400");
}

void TestLimits() {
  Check(Refused("GET / HTTP/1.1\r\nHost: a\r\nX: " + std::string(9000, 'a')) == 431, kName, "a head past 8 KiB without its end is 431 at once");
  Check(Refused(Head("GET / HTTP/1.1", "Host: a\r\nX: " + std::string(8200, 'a') + "\r\n")) == 431, kName, "also a whole head past 8 KiB");
  Check(!Refused(Head("GET / HTTP/1.1", "Host: a\r\nX: " + std::string(8000, 'a') + "\r\n")), kName, "a head within 8 KiB passes");
  std::string many;
  for (int index = 0; index < 63; ++index) {
    many += "X" + std::to_string(index) + ": a\r\n";
  }
  Check(!Refused(Head("GET / HTTP/1.1", "Host: a\r\n" + many)), kName, "64 header lines pass");
  Check(Refused(Head("GET / HTTP/1.1", "Host: a\r\n" + many + "X63: a\r\n")) == 431, kName, "65 header lines are 431");
}

void TestKeepAlive() {
  const auto keeps = [](const std::string &version, const std::string &headers) {
    RequestHead head;
    return prvsly::http::ParseRequestHead(Head("GET / " + version, "Host: a\r\n" + headers), head).state == HeadState::kComplete && head.keeps_alive;
  };
  Check(keeps("HTTP/1.1", "") && keeps("HTTP/1.1", "Connection: keep-alive\r\n") && keeps("HTTP/1.1", "Connection: closed\r\n"), kName,
        "HTTP/1.1 keeps the connection unless it says close");
  Check(!keeps("HTTP/1.1", "Connection: close\r\n") && !keeps("HTTP/1.1", "connection: Keep-Alive, CLOSE\r\n"), kName,
        "close ends it, among a list too, in any case");
  Check(!keeps("HTTP/1.0", "") && !keeps("HTTP/1.0", "Connection: keep-alive\r\n"), kName, "HTTP/1.0 ends it");
}

void TestMethodNames() {
  Check(prvsly::http::MethodName(Method::kGet) == "GET" && prvsly::http::MethodName(Method::kPost) == "POST", kName, "a method is named as a request writes it");
}

}  // namespace

int main() {
  TestMethodNames();
  TestReading();
  TestTargets();
  TestPipelining();
  TestIncomplete();
  TestLineEndings();
  TestRequestLine();
  TestHeaders();
  TestContentLength();
  TestLimits();
  TestKeepAlive();
  return prvsly::test::Finish();
}
