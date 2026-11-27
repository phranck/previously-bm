/**
 * @file body_leases_test.cpp
 * @brief Tests the bodies lent to one answer each (`body_leases.hpp`) and the connection that gives them back (`connection.hpp`): a body lent is lent to no other answer, every one lent is none to lend, and a connection gives its body back when it has read it whole, when the body cannot be read on, and when it ends before.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::BodyLeases;
using prvsly::admin::Connection;
using prvsly::admin::DroppedLog;
using prvsly::admin::FeedRequest;
using prvsly::admin::HeldBytesBody;
using prvsly::admin::kRigNow;
using prvsly::admin::kRigSource;
using prvsly::admin::kWireBytesMax;
using prvsly::admin::Request;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RouteAccess;
using prvsly::admin::Routes;
using prvsly::admin::TakePieces;
using prvsly::test::Check;

constexpr const char *kName = "body leases";
constexpr std::string_view kPathLent = "/api/test/lent";        // the route of the tests' set, which answers with a lent body
constexpr std::size_t kLentBodies = 2;                          // the bodies the tests' set lends
constexpr std::size_t kLongBytes = 4 * kWireBytesMax;           // a body that goes out in several pieces of the wire

/** @brief The bodies the tests lend. */
using TestLeases = BodyLeases<HeldBytesBody, kLentBodies>;

/** @brief A set of one route that answers with a long body it lends, or `503` with every one lent. */
class LentRoutes final : public Routes {
public:
  TestLeases leases;  ///< The bodies; none lent at the start.

  /**
   * @brief Which route the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET` of `kPathLent`; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(prvsly::http::Method method, std::string_view path) const override {
    return method == prvsly::http::Method::kGet && path == kPathLent ? RouteAccess::kPublic : RouteAccess::kNone;
  }

  /**
   * @brief Answers with a lent body of `kLongBytes`.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override {
    static_cast<void>(request);
    TestLeases::Lease *lease = leases.Take();
    if (lease == nullptr) {
      answer.Refuse(prvsly::http::kStatusUnavailable, prvsly::admin::kReasonBodiesBusy);
      return;
    }
    if (!lease->Held().Assign(std::string(kLongBytes, 'x'))) {
      lease->Release();
      answer.Refuse(prvsly::http::kStatusUnavailable, prvsly::admin::kReasonBodiesBusy);
      return;
    }
    answer.SetSource(*lease, "application/octet-stream");
  }
};

/** @brief The frame with the tests' set in place of the rig's own. */
struct LentRig {
  Rig rig;             ///< The frame and everything behind it.
  LentRoutes routes;   ///< The set under test.
  DroppedLog log;      ///< Where the connections' lines go.

  /** @brief The set in place of the rig's routes. */
  LentRig() { rig.route_sets.at(0) = &routes; }

  /**
   * @brief A connection that has asked for the long body and sent the first piece of it.
   * @return The connection, still sending.
   */
  std::unique_ptr<Connection> Sending() {
    auto link = std::make_unique<Connection>(*rig.frame, log, kRigSource, kRigNow);
    FeedRequest(*link, RigGet(kPathLent));
    static_cast<void>(TakePieces(*link, kRigNow, 1));
    return link;
  }
};

/** @brief A body that counts its lifecycle hook calls. */
class CountingBody final : public prvsly::admin::BodySource {
public:
  mutable std::size_t releases = 0;  ///< Release() calls observed by the test.

  /** @brief No bytes. @return `0`. */
  [[nodiscard]] std::size_t Size() const override { return 0; }

  /** @brief No bytes. @param offset Unused. @param out Unused. @return `0`. */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override {
    static_cast<void>(offset);
    static_cast<void>(out);
    return 0;
  }

  /** @brief Counts the release. */
  void Release() const override { ++releases; }
};

void TestALentBodyIsLentToNoOther() {
  TestLeases leases;
  TestLeases::Lease *first = leases.Take();
  TestLeases::Lease *second = leases.Take();
  Check(first != nullptr && second != nullptr && first != second && leases.LentCount() == kLentBodies, kName, "each answer is lent a body of its own");
  Check(leases.Take() == nullptr, kName, "and with every body lent there is none to lend");
  first->Release();
  Check(leases.LentCount() == 1 && leases.Take() == first, kName, "a body given back is lent again, and only that one");
}

void TestTheLeaseInvokesTheHeldBodysRelease() {
  BodyLeases<CountingBody, 1> leases;
  auto *lease = leases.Take();
  lease->Release();
  Check(lease->Held().releases == 1 && !lease->Lent(), kName, "release invokes the held body and frees its slot");
  lease->Release();
  Check(lease->Held().releases == 1, kName, "a repeated release does not repeat the body's lifecycle transition");
  Check(leases.Take() == lease, kName, "the slot can be reused immediately");
  lease->Release();
  Check(lease->Held().releases == 2, kName, "and its next lifecycle invokes the hook again");
}

void TestTheConnectionGivesTheBodyBackOnceItIsSent() {
  LentRig rig;
  const auto link = rig.Sending();
  Check(rig.routes.leases.LentCount() == 1, kName, "the body is lent while the connection sends it");
  const std::string rest = TakePieces(*link, kRigNow, 0);
  Check(!rest.empty() && rig.routes.leases.LentCount() == 0, kName, "and given back once it is sent whole");
}

void TestTheConnectionGivesTheBodyBackWhenItEnds() {
  LentRig rig;
  auto first = rig.Sending();
  auto second = rig.Sending();
  Check(rig.routes.leases.LentCount() == kLentBodies, kName, "two connections sending hold both bodies");
  const prvsly::admin::RigSent busy = prvsly::admin::SendThrough(rig.rig, RigGet(kPathLent));
  Check(busy.reply.status == 503 && busy.source_body.empty(), kName, "so a third request gets none, and no body of theirs");
  first.reset();
  Check(rig.routes.leases.LentCount() == 1, kName, "a connection that ends before its body is sent gives it back");
  const prvsly::admin::RigSent served = prvsly::admin::SendThrough(rig.rig, RigGet(kPathLent));
  Check(served.reply.status == 200 && served.source_body.size() == kLongBytes && rig.routes.leases.LentCount() == 1, kName, "which the next request is lent");
}

void TestABodyWithoutMemoryIsEmpty() {
  constexpr std::array<std::uint8_t, 1> bytes{7};
  prvsly::test::SetAllocationFailure(true);
  HeldBytesBody body;
  Check(body.Room(1024).empty() && body.Size() == 0, kName, "a body whose buffer cannot be allocated is empty");
  Check(!body.Assign(bytes) && !body.Assign("text") && body.Size() == 0, kName, "and both assignments report the failure without holding partial content");
  prvsly::test::SetAllocationFailure(false);
  Check(body.Assign(bytes) && body.Size() == bytes.size(), kName, "an assignment works once memory is available again");
  Check(body.Assign(std::span<const std::uint8_t>{}) && body.Size() == 0, kName, "and assigning no bytes succeeds without an allocation");
}

}  // namespace

int main() {
  TestALentBodyIsLentToNoOther();
  TestTheLeaseInvokesTheHeldBodysRelease();
  TestTheConnectionGivesTheBodyBackOnceItIsSent();
  TestTheConnectionGivesTheBodyBackWhenItEnds();
  TestABodyWithoutMemoryIsEmpty();
  return prvsly::test::Finish();
}
