/**
 * @file capabilities_test.cpp
 * @brief Tests what the admin says it offers the page (`capabilities.hpp`): a capability is on exactly where a set of routes registers its route, the setup's names the jobs that set takes, and the status says so through the frame.
 *
 * The sets are the frame rig's (`frame_rig.hpp`), which has neither route,
 * and a set built here that registers the routes a terminal and an
 * installation stand on. That the Terminal's own set turns `terminal` on
 * while SLiRP runs, and off while it does not, `terminal_routes_test.cpp`
 * tests. The status is asked of the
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
using prvsly::admin::kPathDimensionRom;
using prvsly::admin::kPathSetup;
using prvsly::admin::kPathSoftware;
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
constexpr std::string_view kKeySoftware = "software";          ///< Whether the admin has the software catalog.
constexpr std::string_view kKeyDimensionRom = "dimension_rom"; ///< Whether the admin has the bundled NeXTdimension ROM.
constexpr std::string_view kKeySetup = "setup";                ///< The jobs the Installer may ask for.
constexpr std::string_view kPathStatus = "/api/status";        ///< Where the status is read.
constexpr std::size_t kMachineSlot = 1;                        ///< Where the rig's sets hold the machine's routes.
constexpr std::size_t kSpareSlot = 2;                          ///< Where they hold the stream's, which a test may replace.
constexpr int kStatusNotFound = 404;                           ///< What the frame answers a route no set has.
constexpr int kStatusOk = 200;                                 ///< What a `ListedRoutes` answers a route it has.
constexpr std::size_t kJobBytesMax = 32;                       ///< The longest job name `SetupIn()` reads.
constexpr std::array<std::string_view, 1> kFetchOnly{"fetch"};                ///< The jobs of a set that takes only a system's fetch, as the disks' does.
constexpr std::array<std::string_view, 2> kFetchAndForget{"fetch", "forget"}; ///< The jobs of a set that takes two.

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
   * @param jobs The jobs its `POST /api/setup` takes; none by default. Not copied either.
   */
  explicit ListedRoutes(std::span<const ListedRoute> routes, std::span<const std::string_view> jobs = {}) : m_Routes(routes), m_Jobs(jobs) {}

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

  /**
   * @brief The jobs the set was given.
   * @return Them; empty by default.
   */
  [[nodiscard]] std::span<const std::string_view> SetupJobs() const override { return m_Jobs; }

private:
  std::span<const ListedRoute> m_Routes;     ///< The routes the set has.
  std::span<const std::string_view> m_Jobs;  ///< The jobs its `POST /api/setup` takes.
};

/**
 * @brief Whether a status's body says the admin has one capability that is a switch.
 * @param body The body, JSON.
 * @param key The capability's member, such as `terminal`.
 * @return The boolean `key` of its `capabilities`; none where the body is no JSON, or has no `capabilities` object or no such boolean in it.
 */
std::optional<bool> SwitchIn(const std::string &body, std::string_view key) {
  prvsly::json::Document document;
  if (!document.Parse(body)) {
    return std::nullopt;
  }
  const std::optional<prvsly::json::Value> capabilities = document.Root().Member(kKeyCapabilities);
  const std::optional<prvsly::json::Value> member = capabilities ? capabilities->Member(key) : std::nullopt;
  if (!member || (member->GetKind() != prvsly::json::Kind::kTrue && member->GetKind() != prvsly::json::Kind::kFalse)) {
    return std::nullopt;
  }
  return member->GetKind() == prvsly::json::Kind::kTrue;
}

/**
 * @brief The jobs a status's body says the Installer may ask for.
 * @param body The body, JSON.
 * @return The array `setup` of its `capabilities`, each job joined by `,`, such as `fetch` or an empty text for `[]`; none where the body is no JSON, has no `capabilities` object, or its `setup` is no array of strings.
 */
std::optional<std::string> SetupIn(const std::string &body) {
  prvsly::json::Document document;
  if (!document.Parse(body)) {
    return std::nullopt;
  }
  const std::optional<prvsly::json::Value> capabilities = document.Root().Member(kKeyCapabilities);
  const std::optional<prvsly::json::Value> member = capabilities ? capabilities->Member(kKeySetup) : std::nullopt;
  if (!member || member->GetKind() != prvsly::json::Kind::kArray) {
    return std::nullopt;
  }
  std::string jobs;
  std::array<char, kJobBytesMax> text{};
  for (std::size_t index = 0; index < member->Size(); ++index) {
    const std::optional<prvsly::json::Value> job = member->At(index);
    const std::optional<std::size_t> length = job ? job->Text(text) : std::nullopt;
    if (!length) {
      return std::nullopt;
    }
    jobs += (index == 0 ? "" : ",") + std::string(text.data(), *length);
  }
  return jobs;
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

void TestSetsWithoutEitherRouteOfferNeither() {
  const Capabilities none({});
  Check(!none.Terminal() && !none.Setup() && none.SetupJobs().empty(), kName, "an admin without sets offers neither");
  Rig rig;
  const Capabilities rigs(rig.route_sets);
  Check(!rigs.Terminal() && !rigs.Setup() && !rigs.Software() && !rigs.DimensionRom(), kName, "nor does one whose sets have none of the routes");
}

void TestTheCatalogAndTheRomStandOnTheirGet() {
  constexpr std::array<ListedRoute, 2> kPostsOnly{{{.method = Method::kPost, .path = kPathSoftware}, {.method = Method::kPost, .path = kPathDimensionRom}}};
  ListedRoutes posts(kPostsOnly);
  std::array<Routes *, 1> only_posts{&posts};
  const Capabilities without(only_posts);
  Check(!without.Software() && !without.DimensionRom(), kName, "a POST of the catalog or of the ROM turns neither on");
  constexpr std::array<ListedRoute, 1> kSoftware{{{.method = Method::kGet, .path = kPathSoftware}}};
  constexpr std::array<ListedRoute, 1> kRom{{{.method = Method::kGet, .path = kPathDimensionRom}}};
  ListedRoutes software(kSoftware);
  ListedRoutes rom(kRom);
  std::array<Routes *, 2> catalog{&posts, &software};
  Check(Capabilities(catalog).Software() && !Capabilities(catalog).DimensionRom() && !Capabilities(catalog).Terminal(), kName,
        "a GET of the catalog turns the catalog on, and only it");
  std::array<Routes *, 2> bundled{&posts, &rom};
  Check(Capabilities(bundled).DimensionRom() && !Capabilities(bundled).Software(), kName, "and a GET of the ROM the ROM, and only it");
}

void TestOnlyTheRouteItselfTurnsACapabilityOn() {
  constexpr std::array<ListedRoute, 2> kOtherMethods{{{.method = Method::kPost, .path = kPathTerminal}, {.method = Method::kGet, .path = kPathSetup}}};
  ListedRoutes other_methods(kOtherMethods, kFetchAndForget);
  std::array<Routes *, 1> others{&other_methods};
  const Capabilities wrong(others);
  Check(!wrong.Terminal() && !wrong.Setup(), kName, "a POST of the terminal and a GET of the setup, which the disks have, turn nothing on, whatever jobs the set names");
  constexpr std::array<ListedRoute, 1> kTerminal{{{.method = Method::kGet, .path = kPathTerminal}}};
  constexpr std::array<ListedRoute, 1> kSetup{{{.method = Method::kPost, .path = kPathSetup}}};
  ListedRoutes terminal(kTerminal);
  ListedRoutes setup_without_jobs(kSetup);
  ListedRoutes setup(kSetup, kFetchOnly);
  std::array<Routes *, 2> one{&other_methods, &terminal};
  Check(Capabilities(one).Terminal() && !Capabilities(one).Setup(), kName, "a GET of the terminal in any set turns the terminal on, and only it");
  std::array<Routes *, 2> empty{&terminal, &setup_without_jobs};
  Check(!Capabilities(empty).Setup(), kName, "a POST of the setup that takes no job offers none");
  std::array<Routes *, 3> both{&other_methods, &terminal, &setup};
  const Capabilities with_both(both);
  Check(with_both.Terminal() && with_both.Setup() && with_both.SetupJobs().size() == 1 && with_both.SetupJobs().front() == "fetch", kName,
        "and a POST of the setup offers the jobs its set takes, and only those");
}

void TestTheStatusSaysWhatTheFrameServes() {
  Rig rig;
  const Capabilities capabilities(rig.route_sets);
  const std::array<const StatusPart *, 1> parts{&capabilities};
  MachineRoutes machine(rig.platform, parts);
  rig.route_sets.at(kMachineSlot) = &machine;
  const std::string session = rig.OpenSession();
  const Reply unsupported = Send(rig, SignedInGet(kPathStatus, session));
  Check(unsupported.status == kStatusOk && SwitchIn(unsupported.body, kKeyTerminal) == false && SwitchIn(unsupported.body, kKeySoftware) == false &&
            SwitchIn(unsupported.body, kKeyDimensionRom) == false && SetupIn(unsupported.body) == std::string(),
        kName, "the status of an admin without the routes says it has no terminal, no catalog and no ROM, and takes no job");
  Check(Send(rig, SignedInGet(kPathTerminal, session)).status == kStatusNotFound && Send(rig, RigPost(kPathSetup, "{}", CookieOf(session))).status == kStatusNotFound, kName,
        "and the frame has neither route");
  constexpr std::array<ListedRoute, 4> kAll{{{.method = Method::kGet, .path = kPathTerminal},
                                             {.method = Method::kPost, .path = kPathSetup},
                                             {.method = Method::kGet, .path = kPathSoftware},
                                             {.method = Method::kGet, .path = kPathDimensionRom}}};
  ListedRoutes registered(kAll, kFetchAndForget);
  rig.route_sets.at(kSpareSlot) = &registered;
  const Reply supported = Send(rig, SignedInGet(kPathStatus, session));
  Check(SwitchIn(supported.body, kKeyTerminal) == true && SwitchIn(supported.body, kKeySoftware) == true && SwitchIn(supported.body, kKeyDimensionRom) == true &&
            SetupIn(supported.body) == std::string("fetch,forget"),
        kName, "a set registered after the capabilities were made turns the terminal, the catalog and the ROM on and names its jobs at the next status");
  Check(Send(rig, SignedInGet(kPathTerminal, session)).status == kStatusOk && Send(rig, RigPost(kPathSetup, "{}", CookieOf(session))).status == kStatusOk, kName,
        "and the frame serves both routes it says it has");
}

}  // namespace

int main() {
  TestSetsWithoutEitherRouteOfferNeither();
  TestOnlyTheRouteItselfTurnsACapabilityOn();
  TestTheCatalogAndTheRomStandOnTheirGet();
  TestTheStatusSaysWhatTheFrameServes();
  return prvsly::test::Finish();
}
