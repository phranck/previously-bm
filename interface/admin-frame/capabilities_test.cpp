/**
 * @file capabilities_test.cpp
 * @brief Tests what the admin says it offers the page (`capabilities.hpp`): a capability is on exactly where a set of routes registers its route, and the status says so through the frame.
 *
 * The sets are the frame rig's (`frame_rig.hpp`), which has neither route, as
 * no set of this tree has, and a set built here that registers the routes a
 * terminal and an installation would stand on. The status is asked of the
 * frame as a browser asks for it, so what it says and what the frame serves
 * are held to each other.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/machine_routes.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::Capabilities;
using prvsly::admin::CookieOf;
using prvsly::admin::kPathSetup;
using prvsly::admin::kPathTerminal;
using prvsly::admin::MachineRoutes;
using prvsly::admin::Reply;
using prvsly::admin::Request;
using prvsly::admin::Rig;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RouteAccess;
using prvsly::admin::Routes;
using prvsly::admin::SendThrough;
using prvsly::admin::StatusPart;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "capabilities";
constexpr std::string_view kKeyCapabilities = "capabilities";  ///< The member the status answers them as.
constexpr std::string_view kKeyTerminal = "terminal";          ///< Whether the admin has a terminal.
constexpr std::string_view kKeySetup = "setup";                ///< Whether it takes the Installer's requests.
constexpr std::string_view kPathStatus = "/api/status";        ///< Where the status is read.
constexpr std::size_t kMachineSlot = 1;                        ///< Where the rig's sets hold the machine's routes.
constexpr std::size_t kSpareSlot = 2;                          ///< Where they hold the stream's, which a test may replace.
constexpr int kStatusNotFound = 404;                           ///< What the frame answers a route no set has.
constexpr int kStatusOk = 200;                                 ///< What a `ListedRoutes` answers a route it has.

/** @brief A route a `ListedRoutes` has: its method and its path. */
struct ListedRoute {
  Method method = Method::kGet;  ///< The method; `GET` by default.
  std::string_view path;         ///< The path; empty by default, which no request has.
};

/** @brief A set that has the routes it is given, each needing a session and answered with `{"ok":true}`, as a terminal or an installation would come to be registered. */
class ListedRoutes final : public Routes {
public:
  /**
   * @brief A set of routes.
   * @param routes The routes it has; neither the span nor the routes are copied, so they outlive the set.
   */
  explicit ListedRoutes(std::span<const ListedRoute> routes) : m_Routes(routes) {}

  /**
   * @brief Whether the set has a route.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for a route it was given, its method and its path both; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(Method method, std::string_view path) const override {
    const bool listed = std::ranges::any_of(m_Routes, [method, path](const ListedRoute &route) { return route.method == method && route.path == path; });
    return listed ? RouteAccess::kSession : RouteAccess::kNone;
  }

  /**
   * @brief Answers a route of the set with `{"ok":true}`.
   * @param request The request, which is not read.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override {
    static_cast<void>(request);
    answer.Succeed();
  }

private:
  std::span<const ListedRoute> m_Routes;  ///< The routes the set has.
};

/**
 * @brief One capability as a status's body says it.
 * @param body The body, JSON.
 * @param name The capability's member, `kKeyTerminal` or `kKeySetup`.
 * @return Its value; none where the body is no JSON, or has no `capabilities` object or no such boolean in it.
 */
std::optional<bool> CapabilityIn(const std::string &body, std::string_view name) {
  prvsly::json::Document document;
  if (!document.Parse(body)) {
    return std::nullopt;
  }
  const std::optional<prvsly::json::Value> capabilities = document.Root().Member(kKeyCapabilities);
  const std::optional<prvsly::json::Value> member = capabilities ? capabilities->Member(name) : std::nullopt;
  if (!member || (member->GetKind() != prvsly::json::Kind::kTrue && member->GetKind() != prvsly::json::Kind::kFalse)) {
    return std::nullopt;
  }
  return member->GetKind() == prvsly::json::Kind::kTrue;
}

/**
 * @brief Sends a request through the rig's frame, and fails the test if the parser does not read the test's own head.
 * @param rig The rig.
 * @param request The request.
 * @return What came back.
 */
Reply Send(Rig &rig, const RigRequest &request) {
  const prvsly::admin::RigSent sent = SendThrough(rig, request);
  Check(sent.parsed, kName, "the test's own request is a head the parser reads");
  return sent.reply;
}

/**
 * @brief A signed-in `GET`.
 * @param target The path.
 * @param session The session, as `Rig::OpenSession()` gives it.
 * @return The request.
 */
RigRequest SignedInGet(std::string_view target, const std::string &session) {
  RigRequest get;
  get.target = std::string(target);
  get.cookie = CookieOf(session);
  return get;
}

void TestNoSetOfThisTreeHasEitherRoute() {
  const Capabilities none({});
  Check(!none.Terminal() && !none.Setup(), kName, "an admin without sets offers neither");
  Rig rig;
  const Capabilities rigs(rig.route_sets);
  Check(!rigs.Terminal() && !rigs.Setup(), kName, "nor does one whose sets have neither route");
}

void TestOnlyTheRouteItselfTurnsACapabilityOn() {
  constexpr std::array<ListedRoute, 2> kOtherMethods{{{.method = Method::kPost, .path = kPathTerminal}, {.method = Method::kGet, .path = kPathSetup}}};
  ListedRoutes other_methods(kOtherMethods);
  std::array<Routes *, 1> others{&other_methods};
  const Capabilities wrong(others);
  Check(!wrong.Terminal() && !wrong.Setup(), kName, "a POST of the terminal and a GET of the setup, which the disks have, turn nothing on");
  constexpr std::array<ListedRoute, 1> kTerminal{{{.method = Method::kGet, .path = kPathTerminal}}};
  constexpr std::array<ListedRoute, 1> kSetup{{{.method = Method::kPost, .path = kPathSetup}}};
  ListedRoutes terminal(kTerminal);
  ListedRoutes setup(kSetup);
  std::array<Routes *, 2> one{&other_methods, &terminal};
  Check(Capabilities(one).Terminal() && !Capabilities(one).Setup(), kName, "a GET of the terminal in any set turns the terminal on, and only it");
  std::array<Routes *, 3> both{&other_methods, &terminal, &setup};
  Check(Capabilities(both).Terminal() && Capabilities(both).Setup(), kName, "and a POST of the setup turns the setup on");
}

void TestTheStatusSaysWhatTheFrameServes() {
  Rig rig;
  const Capabilities capabilities(rig.route_sets);
  const std::array<const StatusPart *, 1> parts{&capabilities};
  MachineRoutes machine(rig.platform, parts);
  rig.route_sets.at(kMachineSlot) = &machine;
  const std::string session = rig.OpenSession();
  const Reply unsupported = Send(rig, SignedInGet(kPathStatus, session));
  Check(unsupported.status == kStatusOk && CapabilityIn(unsupported.body, kKeyTerminal) == false && CapabilityIn(unsupported.body, kKeySetup) == false, kName,
        "the status of an admin without the routes says it offers neither");
  Check(Send(rig, SignedInGet(kPathTerminal, session)).status == kStatusNotFound && Send(rig, RigPost(kPathSetup, "{}", CookieOf(session))).status == kStatusNotFound, kName,
        "and the frame has neither route");
  constexpr std::array<ListedRoute, 2> kBoth{{{.method = Method::kGet, .path = kPathTerminal}, {.method = Method::kPost, .path = kPathSetup}}};
  ListedRoutes registered(kBoth);
  rig.route_sets.at(kSpareSlot) = &registered;
  const Reply supported = Send(rig, SignedInGet(kPathStatus, session));
  Check(CapabilityIn(supported.body, kKeyTerminal) == true && CapabilityIn(supported.body, kKeySetup) == true, kName,
        "a set registered after the capabilities were made turns both on at the next status");
  Check(Send(rig, SignedInGet(kPathTerminal, session)).status == kStatusOk && Send(rig, RigPost(kPathSetup, "{}", CookieOf(session))).status == kStatusOk, kName,
        "and the frame serves both routes it says it has");
}

}  // namespace

int main() {
  TestNoSetOfThisTreeHasEitherRoute();
  TestOnlyTheRouteItselfTurnsACapabilityOn();
  TestTheStatusSaysWhatTheFrameServes();
  return prvsly::test::Finish();
}
