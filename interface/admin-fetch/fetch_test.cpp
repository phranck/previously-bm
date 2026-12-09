/**
 * @file fetch_test.cpp
 * @brief Tests the admin's HTTPS client (`fetch.hpp`) through a transport of its own: which addresses and redirects it asks, the request it sends, and how a fetch ends.
 *
 * The hosts and the addresses allowed and refused are those of the Python
 * admin's `test_fetching.py`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-fetch/no_transport.hpp"
#include "interface/admin-fetch/web_address.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::fetch::AllowedHost;
using prvsly::fetch::BodySink;
using prvsly::fetch::Fetch;
using prvsly::fetch::FetchOutcome;
using prvsly::fetch::FetchRequest;
using prvsly::fetch::FetchResult;
using prvsly::fetch::Ipv4Address;
using prvsly::fetch::kHttpsPort;
using prvsly::fetch::kReceiveBytes;
using prvsly::fetch::kRedirectsMax;
using prvsly::fetch::NoTransport;
using prvsly::fetch::OutcomeName;
using prvsly::fetch::Transport;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "fetch";

/// The hosts `test_fetching.py` allows.
constexpr std::array kHosts{
    AllowedHost{.name = "api.github.com"},
    AllowedHost{.name = "github.com"},
    AllowedHost{.name = "githubusercontent.com", .below = true},
};

/// A public address every name of the tests resolves to unless a test says otherwise.
constexpr Ipv4Address kPublic{140, 82, 121, 6};

/// The most bytes a test's body may have.
constexpr std::uint64_t kMostBytes = 64;

/// The silence a test's request allows.
constexpr unsigned kSilenceSeconds = 20;

/// The most plaintext one TLS record carries: `16384`, 2 to the 14th (RFC 8446 section 5.1), which mbed TLS hands over at most per read.
constexpr std::size_t kTlsRecordBytes = 16384;

/** @brief A transport that answers from a script and records what it was asked. */
class ScriptedTransport final : public Transport {
public:
  bool Ready() override {
    ++ready_calls;
    return ready;
  }

  std::optional<Ipv4Address> Resolve(std::string_view host) override {
    resolved.emplace_back(host);
    const auto found = addresses.find(std::string(host));
    if (found != addresses.end()) {
      return found->second;
    }
    return unknown_resolves ? std::nullopt : std::optional<Ipv4Address>{kPublic};
  }

  bool Open(const Ipv4Address & /*address*/, std::string_view host, std::uint16_t port, unsigned silence_seconds) override {
    opened.push_back(std::string(host) + ":" + std::to_string(port));
    silence = silence_seconds;
    if (open_fails || responses.empty()) {
      return false;
    }
    current = responses.front();
    responses.pop_front();
    position = 0;
    return true;
  }

  bool Send(std::span<const std::uint8_t> bytes) override {
    sent.emplace_back(prvsly::TextOfBytes(bytes));
    return true;
  }

  std::optional<std::size_t> Receive(std::span<std::uint8_t> into) override {
    if (position == current.size()) {
      return silent_end ? std::nullopt : std::optional<std::size_t>{0};
    }
    largest_ask = std::max(largest_ask, into.size());
    const std::size_t count = std::min({into.size(), current.size() - position, piece});
    std::copy_n(current.begin() + static_cast<std::ptrdiff_t>(position), count, into.begin());
    position += count;
    return count;
  }

  void Close() override { ++closes; }

  bool ready = true;                                          ///< What `Ready()` says; `true` by default.
  bool open_fails = false;                                    ///< Whether `Open()` fails; `false` by default.
  bool silent_end = false;                                    ///< Whether the end of a response is silence rather than a close; `false` by default.
  bool unknown_resolves = false;                              ///< Whether a name not in `addresses` resolves to none rather than `kPublic`; `false` by default.
  std::size_t piece = std::numeric_limits<std::size_t>::max();  ///< The most bytes one `Receive()` gives; all by default.
  std::map<std::string, Ipv4Address> addresses{};             ///< Names that resolve to an address of their own; none by default.
  std::deque<std::string> responses{};                        ///< What each connection answers, in order; none by default.
  int ready_calls = 0;                                        ///< How often `Ready()` was asked; `0` at the start.
  int closes = 0;                                             ///< How often `Close()` was called; `0` at the start.
  unsigned silence = 0;                                       ///< The silence the last `Open()` was given; `0` at the start.
  std::size_t largest_ask = 0;                                ///< The most bytes one `Receive()` was offered room for; `0` at the start.
  std::vector<std::string> resolved{};                        ///< The names resolved, in order; none at the start.
  std::vector<std::string> opened{};                          ///< The hosts and ports opened, `host:port`, in order; none at the start.
  std::vector<std::string> sent{};                            ///< The requests sent, in order; none at the start.

private:
  std::string current{};      ///< The response of the open connection; empty at the start.
  std::size_t position = 0;   ///< How much of it went; `0` at the start.
};

/** @brief A sink that keeps the body, and stops once it holds a number of bytes. */
class KeptBody final : public BodySink {
public:
  bool Take(std::span<const std::uint8_t> piece) override {
    body.append(prvsly::TextOfBytes(piece));
    return body.size() < stop_after;
  }

  std::string body{};                                         ///< The body taken so far; empty at the start.
  std::size_t stop_after = std::numeric_limits<std::size_t>::max();  ///< How many bytes it takes before it asks to stop; never by default.
};

/**
 * @brief A request for an address with the tests' hosts and limits.
 * @param address The address.
 * @return The request.
 */
FetchRequest RequestFor(std::string_view address) {
  return FetchRequest{.address = address, .hosts = kHosts, .accept = "application/json", .most_bytes = kMostBytes, .silence_seconds = kSilenceSeconds};
}

/**
 * @brief A redirect.
 * @param status The status, such as `302`.
 * @param location Where it goes.
 * @return The response.
 */
std::string Redirect(int status, std::string_view location) {
  return "HTTP/1.1 " + std::to_string(status) + " Moved\r\nLocation: " + std::string(location) + "\r\nContent-Length: 0\r\n\r\n";
}

/// A response with a body of five bytes.
constexpr std::string_view kHello = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello";

/** @brief Checks that a first address that is no https address of an allowed host asks nothing at all. */
void TestARefusedAddressAsksNothing() {
  for (const std::string_view address : {"https://github.com.example.com/x", "https://example.com/x", "http://github.com/x", "file:///etc/passwd", "", "https://uploads.github.com/x"}) {
    ScriptedTransport transport;
    KeptBody sink;
    const FetchResult result = Fetch(transport, RequestFor(address), sink);
    Check(result.outcome == FetchOutcome::kNotAllowed && transport.ready_calls == 0 && transport.resolved.empty() && transport.opened.empty(), kName,
          "a refused first address asks nothing");
  }
}

/** @brief Checks a fetch that works, and the request it sends. */
void TestAnAllowedAddressIsFetched() {
  ScriptedTransport transport;
  transport.responses.emplace_back(kHello);
  transport.piece = 3;
  KeptBody sink;
  const FetchResult result = Fetch(transport, RequestFor("https://api.github.com/repos/x/releases?per_page=1#top"), sink);
  Check(result.outcome == FetchOutcome::kDone && result.status == 200 && result.bytes == 5 && sink.body == "hello", kName, "an allowed address gives its body");
  Check(transport.sent.size() == 1 &&
            transport.sent.front() ==
                "GET /repos/x/releases?per_page=1 HTTP/1.1\r\nHost: api.github.com\r\nUser-Agent: Previously\r\nAccept: application/json\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
        kName, "the request asks the target without the fragment, names the host, and asks for no coding and no second request");
  Check(transport.opened == std::vector<std::string>{"api.github.com:443"} && transport.silence == kSilenceSeconds && transport.closes == 1, kName,
        "the connection goes to the host's HTTPS port with the request's silence, and is closed");
  ScriptedTransport ported;
  ported.responses.emplace_back(kHello);
  KeptBody ported_sink;
  FetchRequest request = RequestFor("https://github.com:8443");
  request.accept = "";
  (void)Fetch(ported, request, ported_sink);
  Check(ported.sent.size() == 1 && ported.sent.front() == "GET / HTTP/1.1\r\nHost: github.com:8443\r\nUser-Agent: Previously\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n", kName,
        "a port of its own goes into Host, no path asks for /, and no Accept is sent without one");
}

/** @brief Checks which redirects are followed. */
void TestRedirectsGoOnlyToAllowedHosts() {
  ScriptedTransport followed;
  followed.responses = {Redirect(302, "https://release-assets.githubusercontent.com/a.iso"), Redirect(307, "/b.iso?x=1"), std::string(kHello)};
  KeptBody sink;
  const FetchResult result = Fetch(followed, RequestFor("https://github.com/x/releases/download/v1/a.iso"), sink);
  Check(result.outcome == FetchOutcome::kDone && sink.body == "hello", kName, "a redirect to an allowed host is followed");
  Check(followed.opened == std::vector<std::string>{"github.com:443", "release-assets.githubusercontent.com:443", "release-assets.githubusercontent.com:443"} && followed.closes == 3, kName,
        "each hop opens its own connection and closes it");
  Check(followed.sent.size() == 3 && followed.sent.back().starts_with("GET /b.iso?x=1 HTTP/1.1\r\nHost: release-assets.githubusercontent.com\r\n"), kName, "a path from / stays on the same host");
  for (const std::string_view location : {"https://example.com/x", "http://github.com/x", "//example.com/x", "x.iso", "https://github.com.example.com/"}) {
    ScriptedTransport refused;
    refused.responses = {Redirect(301, location), std::string(kHello)};
    KeptBody refused_sink;
    const FetchResult refused_result = Fetch(refused, RequestFor("https://github.com/x"), refused_sink);
    Check(refused_result.outcome == FetchOutcome::kNotAllowed && refused_result.status == 301 && refused.opened.size() == 1 && refused_sink.body.empty(), kName,
          "a redirect to another host, to http, or to a relative path ends the fetch");
  }
  ScriptedTransport no_location;
  no_location.responses = {"HTTP/1.1 302 Found\r\nContent-Length: 0\r\n\r\n"};
  KeptBody no_location_sink;
  Check(Fetch(no_location, RequestFor("https://github.com/x"), no_location_sink).outcome == FetchOutcome::kUnreadable, kName, "a redirect without a Location is unreadable");
}

/** @brief Checks that a chain of redirects ends after `kRedirectsMax`. */
void TestRedirectsEnd() {
  ScriptedTransport most;
  for (int hop = 0; hop < kRedirectsMax; ++hop) {
    most.responses.push_back(Redirect(302, "/next"));
  }
  most.responses.emplace_back(kHello);
  KeptBody most_sink;
  Check(Fetch(most, RequestFor("https://github.com/x"), most_sink).outcome == FetchOutcome::kDone, kName, "as many redirects as allowed are followed");
  ScriptedTransport loop;
  for (int hop = 0; hop <= kRedirectsMax; ++hop) {
    loop.responses.push_back(Redirect(302, "/next"));
  }
  loop.responses.emplace_back(kHello);
  KeptBody loop_sink;
  const FetchResult looped = Fetch(loop, RequestFor("https://github.com/x"), loop_sink);
  Check(looped.outcome == FetchOutcome::kRedirectLoop && loop.opened.size() == kRedirectsMax + 1, kName, "one redirect more ends the fetch");
}

/** @brief Checks that a host is reached only at a public address, and the failures before a response. */
void TestTheNetworkFails() {
  ScriptedTransport inside;
  inside.addresses["github.com"] = Ipv4Address{192, 168, 1, 10};
  inside.responses.emplace_back(kHello);
  KeptBody sink;
  Check(Fetch(inside, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kNotAllowed && inside.opened.empty(), kName,
        "an allowed name that resolves into a private network reaches nothing");
  ScriptedTransport loopback;
  loopback.addresses["release-assets.githubusercontent.com"] = Ipv4Address{127, 0, 0, 1};
  loopback.responses = {Redirect(302, "https://release-assets.githubusercontent.com/a"), std::string(kHello)};
  Check(Fetch(loopback, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kNotAllowed && loopback.opened.size() == 1, kName,
        "a redirect's host is resolved and judged the same way");
  ScriptedTransport not_ready;
  not_ready.ready = false;
  Check(Fetch(not_ready, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kNotReady && not_ready.resolved.empty(), kName, "a transport that is not ready asks nothing");
  ScriptedTransport unknown;
  unknown.unknown_resolves = true;
  Check(Fetch(unknown, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kUnreachable && unknown.opened.empty(), kName, "a name that does not resolve is unreachable");
  ScriptedTransport refused;
  refused.open_fails = true;
  Check(Fetch(refused, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kUnreachable && refused.closes == 1, kName,
        "a connection or certificate that fails is unreachable, and closed");
  ScriptedTransport silent;
  silent.silent_end = true;
  silent.responses = {"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nhel"};
  Check(Fetch(silent, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kUnreachable, kName, "a server that goes silent is unreachable");
}

/** @brief Checks how a response ends a fetch. */
void TestResponsesEndTheFetch() {
  ScriptedTransport missing;
  missing.responses = {"HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found"};
  KeptBody missing_sink;
  const FetchResult not_found = Fetch(missing, RequestFor("https://github.com/x"), missing_sink);
  Check(not_found.outcome == FetchOutcome::kStatus && not_found.status == 404 && missing_sink.body.empty(), kName, "a status other than a success or a redirect ends the fetch with it");
  ScriptedTransport long_head;
  long_head.responses = {"HTTP/1.1 200 OK\r\nContent-Length: 65\r\n\r\n"};
  KeptBody long_sink;
  const FetchResult too_long = Fetch(long_head, RequestFor("https://github.com/x"), long_sink);
  Check(too_long.outcome == FetchOutcome::kTooLong && too_long.bytes == 0, kName, "a length above the most bytes ends the fetch before the body");
  ScriptedTransport long_chunks;
  long_chunks.responses = {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n40\r\n" + std::string(kMostBytes, 'x') + "\r\n1\r\ny\r\n0\r\n\r\n"};
  KeptBody chunk_sink;
  const FetchResult chunks = Fetch(long_chunks, RequestFor("https://github.com/x"), chunk_sink);
  Check(chunks.outcome == FetchOutcome::kTooLong && chunks.bytes == kMostBytes && chunk_sink.body.size() == kMostBytes, kName, "a body without a length ends the fetch once it passes the most bytes");
  ScriptedTransport exact;
  exact.responses = {"HTTP/1.0 200 OK\r\n\r\n" + std::string(kMostBytes, 'x')};
  KeptBody exact_sink;
  Check(Fetch(exact, RequestFor("https://github.com/x"), exact_sink).outcome == FetchOutcome::kDone && exact_sink.body.size() == kMostBytes, kName, "a body of exactly the most bytes is whole");
  ScriptedTransport early;
  early.responses = {"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nhel"};
  KeptBody early_sink;
  Check(Fetch(early, RequestFor("https://github.com/x"), early_sink).outcome == FetchOutcome::kUnreadable, kName, "a body that ends early is unreadable");
  ScriptedTransport garbled;
  garbled.responses = {"SSH-2.0-OpenSSH\r\n\r\n"};
  KeptBody garbled_sink;
  Check(Fetch(garbled, RequestFor("https://github.com/x"), garbled_sink).outcome == FetchOutcome::kUnreadable, kName, "an answer that is no HTTP response is unreadable");
  ScriptedTransport stopped;
  stopped.responses.emplace_back(kHello);
  stopped.piece = 2;
  KeptBody stopping_sink;
  stopping_sink.stop_after = 2;
  Check(Fetch(stopped, RequestFor("https://github.com/x"), stopping_sink).outcome == FetchOutcome::kStopped, kName, "a sink that asks to stop stops the fetch");
}

/** @brief Checks that each receive has room for a whole TLS record, so a record arrives in one call. */
void TestAReceiveTakesAWholeRecord() {
  ScriptedTransport transport;
  transport.responses.emplace_back(kHello);
  KeptBody sink;
  (void)Fetch(transport, RequestFor("https://github.com/x"), sink);
  Check(transport.largest_ask == kReceiveBytes && kReceiveBytes >= kTlsRecordBytes, kName, "a receive offers room for a whole TLS record");
}

/** @brief Checks that the desktop's transport fetches nothing, and that each of its calls fails. */
void TestNoTransportFetchesNothing() {
  NoTransport transport;
  KeptBody sink;
  Check(Fetch(transport, RequestFor("https://github.com/x"), sink).outcome == FetchOutcome::kNotReady && sink.body.empty(), kName, "a fetch through no transport is not ready");
  std::array<std::uint8_t, 1> byte{};
  Check(!transport.Resolve("github.com") && !transport.Open(kPublic, "github.com", kHttpsPort, kSilenceSeconds) && !transport.Send(byte) && !transport.Receive(byte), kName,
        "no transport resolves, opens, sends or receives anything");
  transport.Close();
}

/** @brief Checks that every outcome has a name of its own for the log. */
void TestOutcomesHaveNames() {
  const std::array outcomes{FetchOutcome::kDone,       FetchOutcome::kNotAllowed, FetchOutcome::kNotReady, FetchOutcome::kUnreachable,  FetchOutcome::kStatus,
                            FetchOutcome::kUnreadable, FetchOutcome::kTooLong,    FetchOutcome::kStopped,  FetchOutcome::kRedirectLoop};
  std::vector<std::string_view> names;
  for (const FetchOutcome outcome : outcomes) {
    names.push_back(OutcomeName(outcome));
  }
  std::ranges::sort(names);
  Check(std::ranges::adjacent_find(names) == names.end() && std::ranges::none_of(names, [](std::string_view name) { return name.empty(); }), kName, "each outcome has a name, and no two share one");
  Check(OutcomeName(FetchOutcome::kUnreachable) == "unreachable", kName, "an outcome is named after its enumerator");
}

}  // namespace

int main() {
  TestOutcomesHaveNames();
  TestARefusedAddressAsksNothing();
  TestAnAllowedAddressIsFetched();
  TestRedirectsGoOnlyToAllowedHosts();
  TestRedirectsEnd();
  TestTheNetworkFails();
  TestResponsesEndTheFetch();
  TestAReceiveTakesAWholeRecord();
  TestNoTransportFetchesNothing();
  return prvsly::test::Finish();
}
