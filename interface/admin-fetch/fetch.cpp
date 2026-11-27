/**
 * @file fetch.cpp
 * @brief The admin's HTTPS client: see `fetch.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-fetch/fetch.hpp"

#include "core/text/text_bytes.hpp"
#include "interface/admin-fetch/web_address.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace prvsly::fetch {

namespace {

/// The status of a resource moved for good: `301`.
constexpr int kStatusMovedPermanently = 301;

/// The status of a resource found elsewhere for now: `302`.
constexpr int kStatusFound = 302;

/// The status that sends a client to another resource: `303`.
constexpr int kStatusSeeOther = 303;

/// The status of a resource elsewhere for now, the method kept: `307`.
constexpr int kStatusTemporaryRedirect = 307;

/// The status of a resource moved for good, the method kept: `308`.
constexpr int kStatusPermanentRedirect = 308;

/// The redirects `Fetch()` follows.
constexpr std::array kRedirectStatuses{kStatusMovedPermanently, kStatusFound, kStatusSeeOther, kStatusTemporaryRedirect, kStatusPermanentRedirect};

/// The first status of a success: `200`.
constexpr int kFirstSuccessStatus = 200;

/// The first status after the successes: `300`.
constexpr int kAfterSuccessStatus = 300;

/// What starts an https address, which a redirect's path from `/` gets in front of it.
constexpr std::string_view kSchemeStart = "https://";

/// What starts a redirect to a path on the same host: `'/'`.
constexpr char kPathStart = '/';

/// What starts a redirect to another host without a scheme, which `Fetch()` refuses: `"//"`.
constexpr std::string_view kNetworkPathStart = "//";

/// What stands between a host and its port: `':'`.
constexpr char kPortSeparator = ':';

/// The name the client gives itself in `User-Agent`.
constexpr std::string_view kUserAgent = "Previously";

/** @brief A sink that hands pieces on until the body passes its limit. */
class LimitedSink final : public BodySink {
public:
  /**
   * @brief Wraps a sink.
   * @param sink Where the pieces go.
   * @param most_bytes The most bytes it hands on; one more stops the body.
   */
  LimitedSink(BodySink &sink, std::uint64_t most_bytes) : m_pSink(&sink), m_nMostBytes(most_bytes) {}

  bool Take(std::span<const std::uint8_t> piece) override {
    if (piece.size() > m_nMostBytes - m_nBytes) {
      m_bTooLong = true;
      return false;
    }
    m_nBytes += piece.size();
    return m_pSink->Take(piece);
  }

  /** @brief How many bytes went on. @return From `0` to the limit. */
  [[nodiscard]] std::uint64_t Bytes() const { return m_nBytes; }

  /** @brief Whether the body passed the limit. @return `true` once a piece would have. */
  [[nodiscard]] bool TooLong() const { return m_bTooLong; }

private:
  BodySink *m_pSink = nullptr;     ///< Where the pieces go; none until the constructor sets it.
  std::uint64_t m_nMostBytes = 0;  ///< The most bytes it hands on; `0` until the constructor sets it.
  std::uint64_t m_nBytes = 0;      ///< How many went on; `0` at the start.
  bool m_bTooLong = false;         ///< Whether a piece passed the limit; `false` at the start.
};

/** @brief What one request to one address gave. */
struct Hop {
  FetchOutcome outcome = FetchOutcome::kDone;  ///< How it ended; `kDone` by default, and for a redirect.
  int status = 0;                              ///< The response's status; `0` where none arrived, and by default.
  std::string location{};                      ///< A redirect's `Location`; empty for any other response, and by default.
};

/**
 * @brief Whether a status is a redirect `Fetch()` follows.
 * @param status Any status.
 * @return `true` for one of `kRedirectStatuses`.
 */
bool IsRedirect(int status) { return std::ranges::find(kRedirectStatuses, status) != kRedirectStatuses.end(); }

/**
 * @brief The request for an address.
 * @param address The address.
 * @param accept The `Accept` header's value; empty sends none.
 * @return The request line and its headers, with the blank line.
 */
std::string RequestFor(const WebAddress &address, std::string_view accept) {
  std::string request = "GET ";
  request.append(address.target).append(" HTTP/1.1\r\nHost: ").append(address.host);
  if (address.port != kHttpsPort) {
    request.push_back(kPortSeparator);
    request.append(std::to_string(address.port));
  }
  request.append("\r\nUser-Agent: ").append(kUserAgent).append("\r\n");
  if (!accept.empty()) {
    request.append("Accept: ").append(accept).append("\r\n");
  }
  request.append("Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
  return request;
}

/**
 * @brief Where a redirect goes.
 * @param from The address redirected.
 * @param location The redirect's `Location`.
 * @return @p location itself, or for a path from `/` (and not `//`) the same scheme, host and port before it; `ReadWebAddress()` judges it next.
 */
std::string RedirectTarget(const WebAddress &from, std::string_view location) {
  if (location.empty() || location.front() != kPathStart || location.starts_with(kNetworkPathStart)) {
    return std::string(location);
  }
  std::string target(kSchemeStart);
  target.append(from.host);
  if (from.port != kHttpsPort) {
    target.push_back(kPortSeparator);
    target.append(std::to_string(from.port));
  }
  target.append(location);
  return target;
}

/**
 * @brief Reads a response once its head is whole.
 * @param reader The reader, its head whole.
 * @param request What the fetch asks.
 * @param hop Where the status, a redirect's location, and how it ended go.
 * @return `true` where the body is to be read; `false` where `hop` is final.
 */
bool BodyWanted(const ResponseReader &reader, const FetchRequest &request, Hop &hop) {
  hop.status = reader.Status();
  if (IsRedirect(hop.status)) {
    hop.location = std::string(reader.Location());
    hop.outcome = hop.location.empty() ? FetchOutcome::kUnreadable : FetchOutcome::kDone;
    return false;
  }
  if (hop.status < kFirstSuccessStatus || hop.status >= kAfterSuccessStatus) {
    hop.outcome = FetchOutcome::kStatus;
    return false;
  }
  const std::optional<std::uint64_t> length = reader.ContentLength();
  if (length && *length > request.most_bytes) {
    hop.outcome = FetchOutcome::kTooLong;
    return false;
  }
  return true;
}

/**
 * @brief What a body's progress means for the fetch.
 * @param progress How far the body is.
 * @param sink The sink that counted it.
 * @return `kDone` for a whole body, `kTooLong` and `kStopped` for a body the sink stopped, `kUnreadable` for a broken one; none while more is to come.
 */
std::optional<FetchOutcome> BodyOutcome(BodyProgress progress, const LimitedSink &sink) {
  switch (progress) {
    case BodyProgress::kMore:
      return std::nullopt;
    case BodyProgress::kWhole:
      return FetchOutcome::kDone;
    case BodyProgress::kStopped:
      return sink.TooLong() ? FetchOutcome::kTooLong : FetchOutcome::kStopped;
    case BodyProgress::kBroken:
      return FetchOutcome::kUnreadable;
  }
  return FetchOutcome::kUnreadable;
}

/**
 * @brief Asks one address and reads its response.
 * @param transport The board's DNS and TLS, its connection open.
 * @param request What the fetch asks.
 * @param sink Where the body goes.
 * @return How it ended, its status, and a redirect's location.
 */
Hop ReadResponse(Transport &transport, const FetchRequest &request, LimitedSink &sink) {
  Hop hop;
  ResponseReader reader;
  std::array<std::uint8_t, kReceiveBytes> buffer{};
  bool head_whole = false;
  while (true) {
    const std::optional<std::size_t> received = transport.Receive(buffer);
    if (!received) {
      hop.outcome = FetchOutcome::kUnreachable;
      return hop;
    }
    if (*received == 0) {
      hop.outcome = head_whole ? BodyOutcome(reader.Closed(), sink).value_or(FetchOutcome::kUnreadable) : FetchOutcome::kUnreadable;
      return hop;
    }
    std::span<const std::uint8_t> piece = std::span<const std::uint8_t>(buffer).first(*received);
    if (!head_whole) {
      const HeadStep step = reader.TakeHead(piece);
      if (step.progress == HeadProgress::kBroken) {
        hop.outcome = FetchOutcome::kUnreadable;
        return hop;
      }
      if (step.progress == HeadProgress::kMore) {
        continue;
      }
      head_whole = true;
      if (!BodyWanted(reader, request, hop)) {
        return hop;
      }
      piece = piece.subspan(step.used);
    }
    if (const std::optional<FetchOutcome> outcome = BodyOutcome(reader.TakeBody(piece, sink), sink)) {
      hop.outcome = *outcome;
      return hop;
    }
  }
}

/**
 * @brief Connects to an address's host and asks it.
 * @param transport The board's DNS and TLS.
 * @param request What the fetch asks.
 * @param address The address, its host allowed.
 * @param sink Where the body goes.
 * @return How it ended, its status, and a redirect's location; the connection stays open for the caller to close.
 */
Hop Ask(Transport &transport, const FetchRequest &request, const WebAddress &address, LimitedSink &sink) {
  const std::optional<Ipv4Address> resolved = transport.Resolve(address.host);
  if (!resolved) {
    return Hop{.outcome = FetchOutcome::kUnreachable};
  }
  if (!IsPublicAddress(*resolved)) {
    return Hop{.outcome = FetchOutcome::kNotAllowed};
  }
  if (!transport.Open(*resolved, address.host, address.port, request.silence_seconds)) {
    return Hop{.outcome = FetchOutcome::kUnreachable};
  }
  const std::string asked = RequestFor(address, request.accept);
  if (!transport.Send(BytesOfText(asked))) {
    return Hop{.outcome = FetchOutcome::kUnreachable};
  }
  return ReadResponse(transport, request, sink);
}

}  // namespace

std::string_view OutcomeName(FetchOutcome outcome) {
  switch (outcome) {
    case FetchOutcome::kDone:
      return "done";
    case FetchOutcome::kNotAllowed:
      return "not allowed";
    case FetchOutcome::kNotReady:
      return "not ready";
    case FetchOutcome::kUnreachable:
      return "unreachable";
    case FetchOutcome::kStatus:
      return "status";
    case FetchOutcome::kUnreadable:
      return "unreadable";
    case FetchOutcome::kTooLong:
      return "too long";
    case FetchOutcome::kStopped:
      return "stopped";
    case FetchOutcome::kRedirectLoop:
      return "redirect loop";
  }
  return "unreadable";
}

FetchResult Fetch(Transport &transport, const FetchRequest &request, BodySink &sink) {
  LimitedSink limited(sink, request.most_bytes);
  std::string address(request.address);
  int status = 0;
  for (int redirects = 0;; ++redirects) {
    const std::optional<WebAddress> read = ReadWebAddress(address);
    if (!read || !HostAllowed(read->host, request.hosts)) {
      return FetchResult{.outcome = FetchOutcome::kNotAllowed, .status = status, .bytes = limited.Bytes()};
    }
    if (redirects == 0 && !transport.Ready()) {
      return FetchResult{.outcome = FetchOutcome::kNotReady, .status = status, .bytes = 0};
    }
    const Hop hop = Ask(transport, request, *read, limited);
    transport.Close();
    status = hop.status;
    if (hop.outcome != FetchOutcome::kDone || hop.location.empty()) {
      return FetchResult{.outcome = hop.outcome, .status = status, .bytes = limited.Bytes()};
    }
    if (redirects == kRedirectsMax) {
      return FetchResult{.outcome = FetchOutcome::kRedirectLoop, .status = status, .bytes = limited.Bytes()};
    }
    address = RedirectTarget(*read, hop.location);
  }
}

}  // namespace prvsly::fetch
