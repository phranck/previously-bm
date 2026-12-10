/**
 * @file kernel_routes_test.cpp
 * @brief Tests the route that installs a kernel (`kernel_routes.hpp`): that it needs a session, that it takes a kernel larger than any other body as one request, through the frame and through a connection, and how a kernel is refused.
 *
 * The store is `MemoryKernelStore`. The tests hand requests to the routes as
 * the frame would, send them through the frame (`SendThrough()`), or feed
 * them to a connection in the pieces a socket hands over.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-kernel/kernel_routes.hpp"
#include "interface/admin-kernel/memory_kernel_store.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::kAnswerBodyBytesMax;
using prvsly::admin::kBodyBytesMax;
using prvsly::admin::kKernelBytesMax;
using prvsly::admin::KernelRoutes;
using prvsly::admin::KernelBlocks;
using prvsly::admin::MemoryKernelStore;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "kernel routes";
/// The route, as a request names it.
constexpr std::string_view kRoute = "/api/kernel";
/// A kernel small enough to be read with its head.
constexpr std::string_view kSmallKernel = "AAAABBBBCC";
/// The bytes of a kernel larger than any other body: `2 * kBodyBytesMax + 7`, so it follows its head and ends in a short block.
constexpr std::size_t kLargeKernelBytes = 2 * kBodyBytesMax + 7;
/// The byte at a place of the large kernel: the place modulo this prime, so a piece that is cut, repeated or out of order shows.
constexpr std::size_t kPattern = 251;
/// The bytes a socket hands over at a time: `1460`, one segment of a TCP connection over Ethernet.
constexpr std::size_t kSegmentBytes = 1460;
constexpr int kOk = 200;            ///< HTTP's OK.
constexpr int kBadRequest = 400;    ///< HTTP's Bad Request.
constexpr int kForbidden = 403;     ///< HTTP's Forbidden, which the frame answers a change without a session with.
constexpr int kTooLarge = 413;      ///< HTTP's Content Too Large.
constexpr int kUnavailable = 503;   ///< HTTP's Service Unavailable.

/** @brief The large kernel. @return Its bytes. */
std::string LargeKernel() {
  std::string kernel(kLargeKernelBytes, '\0');
  for (std::size_t place = 0; place < kernel.size(); ++place) {
    kernel.at(place) = static_cast<char>(place % kPattern);
  }
  return kernel;
}

/** @brief A frame whose first set of routes is the kernel's, over a store in memory. */
struct Framed {
  prvsly::admin::Rig rig;      ///< The frame and what it stands on.
  MemoryKernelStore store;     ///< Where the kernel is kept.
  KernelBlocks blocks{store};  ///< The kernel on its way.
  KernelRoutes routes{blocks}; ///< The route.

  /** @brief The rig with the kernel's route in place of its own first set. */
  Framed() { rig.route_sets.at(0) = &routes; }
};

/**
 * @brief Hands the route a request as the frame would, with no body read.
 * @param routes The routes.
 * @param declared The `Content-Length` the request declares.
 * @param answer Where the answer goes.
 */
void HandleDeclaring(KernelRoutes &routes, const std::string &declared, Answer &answer) {
  const std::string raw = "POST " + std::string(kRoute) + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: " + declared + "\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  routes.Handle(Request{.head = &head, .body = {}, .source = 0, .now = 0.0}, answer);
}

void TestWhichRoutesExist() {
  MemoryKernelStore store;
  KernelBlocks blocks{store};
  KernelRoutes routes{blocks};
  Check(routes.AccessOf(Method::kPost, kRoute) == RouteAccess::kSession && routes.TakesBody(Method::kPost, kRoute), kName,
        "a kernel is for a session, with POST, and its body is taken as it arrives");
  Check(routes.AccessOf(Method::kGet, kRoute) == RouteAccess::kNone && routes.AccessOf(Method::kPost, "/api/kernels") == RouteAccess::kNone &&
            routes.AccessOf(Method::kPost, "/api/test/kernel") == RouteAccess::kNone && !routes.TakesBody(Method::kGet, kRoute),
        kName, "no other method or path is a route of the set, or takes a body");
}

void TestAKernelThroughTheFrame() {
  Framed small;
  const std::string cookie = prvsly::admin::CookieOf(small.rig.OpenSession());
  const prvsly::admin::RigSent taken = prvsly::admin::SendThrough(small.rig, prvsly::admin::RigPost(kRoute, kSmallKernel, cookie));
  Check(taken.reply.status == kOk && small.store.placed == kSmallKernel, kName, "a kernel read with its head is put in place");
  Framed large;
  const std::string kernel = LargeKernel();
  const prvsly::admin::RigSent whole = prvsly::admin::SendThrough(large.rig, prvsly::admin::RigPost(kRoute, kernel, prvsly::admin::CookieOf(large.rig.OpenSession())));
  Check(whole.reply.status == kOk && whole.reply.closing && large.store.placed == kernel, kName,
        "a kernel larger than any other body is taken as one request and put in place, and the connection ends after its answer");
}

void TestAKernelWithoutASessionIsRefused() {
  Framed framed;
  const prvsly::admin::RigSent small = prvsly::admin::SendThrough(framed.rig, prvsly::admin::RigPost(kRoute, kSmallKernel));
  const prvsly::admin::RigSent large = prvsly::admin::SendThrough(framed.rig, prvsly::admin::RigPost(kRoute, LargeKernel()));
  Check(small.reply.status == kForbidden && large.reply.status == kForbidden && large.reply.closing && framed.store.begins == 0, kName,
        "a kernel from a browser that is not signed in is refused and begins nothing, whatever its size");
}

void TestAKernelThatIsRefused() {
  MemoryKernelStore store;
  KernelBlocks blocks{store};
  KernelRoutes routes{blocks};
  std::array<char, kAnswerBodyBytesMax> empty_body{};
  Answer empty(empty_body);
  HandleDeclaring(routes, "0", empty);
  Check(empty.Status() == kBadRequest && empty.Reason() == prvsly::admin::kReasonUnreadable && store.begins == 0, kName, "a kernel of no bytes is unreadable and begins nothing");
  std::array<char, kAnswerBodyBytesMax> huge_body{};
  Answer huge(huge_body);
  HandleDeclaring(routes, std::to_string(kKernelBytesMax + 1), huge);
  Check(huge.Status() == kTooLarge && huge.Reason() == prvsly::admin::kReasonTooLarge && store.begins == 0, kName, "a kernel above the largest is too large and begins nothing");
  store.begin_fails = true;
  std::array<char, kAnswerBodyBytesMax> unkept_body{};
  Answer unkept(unkept_body);
  HandleDeclaring(routes, std::to_string(kKernelBytesMax), unkept);
  Check(unkept.Status() == kUnavailable && unkept.Reason() == prvsly::admin::kReasonKernelNotKept && unkept.Sink() == nullptr, kName,
        "a kernel of the largest size the store cannot begin is answered as not kept");
}

void TestOneKernelAtATime() {
  MemoryKernelStore store;
  KernelBlocks blocks{store};
  KernelRoutes routes{blocks};
  std::array<char, kAnswerBodyBytesMax> first_body{};
  Answer first(first_body);
  HandleDeclaring(routes, std::to_string(kLargeKernelBytes), first);
  Check(first.Sink() != nullptr && store.begins == 1, kName, "a kernel begins, and its body goes to the upload");
  std::array<char, kAnswerBodyBytesMax> second_body{};
  Answer second(second_body);
  HandleDeclaring(routes, std::to_string(kLargeKernelBytes), second);
  Check(second.Status() == kUnavailable && second.Reason() == prvsly::admin::kReasonBodiesBusy && second.Sink() == nullptr && store.begins == 1, kName,
        "a second kernel while the first is on its way is answered busy and touches nothing of the first");
  first.Sink()->Abandon();
  std::array<char, kAnswerBodyBytesMax> third_body{};
  Answer third(third_body);
  HandleDeclaring(routes, std::to_string(kLargeKernelBytes), third);
  Check(third.Sink() != nullptr && store.begins == 2, kName, "once the first connection ends, the next kernel begins");
}

void TestAKernelThroughAConnection() {
  Framed framed;
  prvsly::admin::DroppedLog log;
  const auto link = std::make_unique<prvsly::admin::Connection>(*framed.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  const std::string kernel = LargeKernel();
  const std::string raw = prvsly::admin::RequestText(prvsly::admin::RigPost(kRoute, kernel, prvsly::admin::CookieOf(framed.rig.OpenSession()))) + kernel;
  std::size_t fed = 0;
  while (fed < raw.size() && link->Pending().empty()) {
    const std::span<char> room = link->Space();
    const std::size_t count = std::min({room.size(), kSegmentBytes, raw.size() - fed});
    std::copy_n(raw.begin() + static_cast<std::ptrdiff_t>(fed), count, room.begin());
    link->Received(count, prvsly::admin::kRigNow);
    fed += count;
  }
  Check(fed == raw.size(), kName, "a connection takes a kernel larger than its buffer in the pieces a socket hands over, and answers only once the body is whole");
  const prvsly::admin::Reply reply = prvsly::admin::ReadReply(prvsly::admin::TakePieces(*link, prvsly::admin::kRigNow, 0));
  Check(reply.status == kOk && reply.closing && link->Done() && framed.store.placed == kernel, kName, "the kernel is in place, whole and in order, and the connection ends after its answer");
  const std::vector<std::size_t> &blocks = framed.store.blocks;
  Check(!blocks.empty() && std::all_of(blocks.begin(), blocks.end() - 1, [](std::size_t size) { return size == prvsly::admin::kKernelBlockBytes; }), kName,
        "the card is handed whole blocks, the last one short");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestAKernelThroughTheFrame();
  TestAKernelWithoutASessionIsRefused();
  TestAKernelThatIsRefused();
  TestOneKernelAtATime();
  TestAKernelThroughAConnection();
  return prvsly::test::Finish();
}
