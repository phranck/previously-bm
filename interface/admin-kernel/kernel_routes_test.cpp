/**
 * @file kernel_routes_test.cpp
 * @brief Tests the route that installs a kernel (`kernel_routes.hpp`): that it needs a session, how a kernel's pieces are taken, and how a piece is refused.
 *
 * Each test hands a request to the routes as the frame would and reads the
 * answer; the store is `MemoryKernelStore`. One test asks through the frame,
 * so a request without a session is seen refused.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-kernel/kernel_routes.hpp"
#include "interface/admin-kernel/memory_kernel_store.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::KernelRoutes;
using prvsly::admin::MemoryKernelStore;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "kernel routes";
constexpr std::size_t kBodyBytes = 256;
constexpr std::size_t kHeadBytes = 2048;
/// The kernel the tests send, in pieces of `kPieceBytes`.
constexpr std::string_view kKernel = "AAAABBBBCC";
/// The bytes of a piece.
constexpr std::size_t kPieceBytes = 4;
constexpr int kOk = 200;           ///< HTTP's OK.
constexpr int kBadRequest = 400;   ///< HTTP's Bad Request.
constexpr int kForbidden = 403;    ///< HTTP's Forbidden, which the frame answers a change without a session with.
constexpr int kConflict = 409;     ///< HTTP's Conflict.
constexpr int kUnavailable = 503;  ///< HTTP's Service Unavailable.

/** @brief An answer to a request, and what it was written as. */
struct Served {
  std::array<char, kBodyBytes> body{};  ///< The answer's JSON buffer.
  std::array<char, kHeadBytes> out{};   ///< Where the answer went.
  std::string written;                  ///< The bytes written, the head and a JSON body.
  Answer answer{body};                  ///< The answer.

  /** @brief Whether what was written holds a text. @param text What to look for. @return `true` if it does. */
  [[nodiscard]] bool Has(std::string_view text) const { return written.find(text) != std::string::npos; }
};

/** @brief The routes and their store. */
struct Rig {
  MemoryKernelStore store;       ///< Where the kernel is kept.
  KernelRoutes routes{store};    ///< The routes.
};

/**
 * @brief Gives a request to the routes.
 * @param routes The routes.
 * @param method The method.
 * @param target The request target: the path and a query.
 * @param piece The body.
 * @param served What it was answered with.
 */
void Serve(KernelRoutes &routes, Method method, std::string_view target, std::string_view piece, Served &served) {
  const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(target) + " HTTP/1.1\r\nHost: localhost\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  routes.Handle(Request{.head = &head, .body = piece, .source = 0, .now = 0.0}, served.answer);
  const std::size_t size = served.answer.Write(served.out);
  served.written = std::string(served.out.data(), size);
}

/**
 * @brief The target of a piece of the test kernel.
 * @param offset Where the piece begins.
 * @param total The length of the kernel the piece says.
 * @return `/api/kernel` with the piece's query.
 */
std::string PieceTarget(std::size_t offset, std::size_t total) { return "/api/kernel?offset=" + std::to_string(offset) + "&total=" + std::to_string(total); }

/**
 * @brief Sends a piece of the test kernel.
 * @param routes The routes.
 * @param offset Where the piece begins.
 * @param served What it was answered with.
 */
void SendPiece(KernelRoutes &routes, std::size_t offset, Served &served) {
  Serve(routes, Method::kPost, PieceTarget(offset, kKernel.size()), kKernel.substr(offset, kPieceBytes), served);
}

void TestWhichRoutesExist() {
  Rig rig;
  Check(rig.routes.AccessOf(Method::kPost, "/api/kernel") == RouteAccess::kSession, kName, "a piece of a kernel is for a session, with POST");
  Check(rig.routes.AccessOf(Method::kGet, "/api/kernel") == RouteAccess::kNone && rig.routes.AccessOf(Method::kPost, "/api/kernels") == RouteAccess::kNone &&
            rig.routes.AccessOf(Method::kPost, "/api/test/kernel") == RouteAccess::kNone,
        kName, "no other method or path is a route of the set");
}

void TestAKernelInPieces() {
  Rig rig;
  Served first;
  Served second;
  Served last;
  SendPiece(rig.routes, 0, first);
  SendPiece(rig.routes, kPieceBytes, second);
  Check(first.answer.Status() == kOk && second.answer.Status() == kOk && rig.store.placed.empty(), kName, "the pieces before the last are answered ok and put nothing in place");
  SendPiece(rig.routes, 2 * kPieceBytes, last);
  Check(last.answer.Status() == kOk && last.Has("{\"ok\":true}") && rig.store.placed == kKernel, kName, "the last piece is answered ok and the whole kernel is in place");
}

void TestAKernelThatIsRefused() {
  Rig rig;
  Served skipped;
  SendPiece(rig.routes, kPieceBytes, skipped);
  Check(skipped.answer.Status() == kConflict && skipped.answer.Reason() == "kernel.upload-out-of-order", kName, "a piece that continues no kernel is a conflict");
  const std::array<std::string_view, 6> unreadable{"/api/kernel", "/api/kernel?offset=0", "/api/kernel?total=10", "/api/kernel?offset=11&total=10",
                                                   "/api/kernel?offset=x&total=10", "/api/kernel?offset=0&total=33554433"};
  for (const std::string_view target : unreadable) {
    Served served;
    Serve(rig.routes, Method::kPost, target, "AAAA", served);
    Check(served.answer.Status() == kBadRequest && served.answer.Reason() == "request.unreadable", kName, "a piece with no usable offset and total is unreadable");
  }
  Served empty;
  Serve(rig.routes, Method::kPost, "/api/kernel?offset=0&total=10", {}, empty);
  Check(empty.answer.Status() == kBadRequest && rig.store.begins == 0, kName, "a piece with no bytes is unreadable and begins nothing");
  rig.store.append_fails = true;
  Served unkept;
  SendPiece(rig.routes, 0, unkept);
  Check(unkept.answer.Status() == kUnavailable && unkept.answer.Reason() == "kernel.upload-not-kept", kName, "a piece the store cannot keep is unavailable");
}

void TestAPieceWithoutASessionIsRefused() {
  prvsly::admin::Rig framed;
  MemoryKernelStore store;
  KernelRoutes routes{store};
  framed.route_sets.at(0) = &routes;
  const std::string target = PieceTarget(0, kKernel.size());
  const prvsly::admin::RigSent refused = prvsly::admin::SendThrough(framed, prvsly::admin::RigPost(target, kKernel));
  Check(refused.reply.status == kForbidden && store.begins == 0, kName, "a piece from a browser that is not signed in is refused and begins nothing");
  const std::string cookie = prvsly::admin::CookieOf(framed.OpenSession());
  const prvsly::admin::RigSent taken = prvsly::admin::SendThrough(framed, prvsly::admin::RigPost(target, kKernel, cookie));
  Check(taken.reply.status == kOk && store.placed == kKernel, kName, "the same piece from a browser signed in puts the kernel in place");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestAKernelInPieces();
  TestAKernelThatIsRefused();
  TestAPieceWithoutASessionIsRefused();
  return prvsly::test::Finish();
}
