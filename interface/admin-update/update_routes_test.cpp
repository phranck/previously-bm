/**
 * @file update_routes_test.cpp
 * @brief Tests the routes of the update (`update_routes.hpp`): who may ask them, the members the page reads, a lookup behind the answer, the install asked for and refused while one runs, the notes in the shape the notes window reads, and the choice to look on its own with the lookups it makes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-update/update_routes.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::FixedPlatform;
using prvsly::admin::ReadReply;
using prvsly::admin::MemoryUpdateChoice;
using prvsly::admin::ReleaseUpdating;
using prvsly::admin::Reply;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::UpdateChoice;
using prvsly::admin::UpdateRoutes;
using prvsly::fetch::MemoryTransport;
using prvsly::fetch::OkResponse;
using prvsly::http::Method;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "update routes";

/// GitHub's list: 1.3.0 and 1.2.4, which share their first paragraph, and the 1.2.0 before them, each with a German block.
constexpr std::string_view kList =
    R"([{"tag_name":"v1.3.0","body":"Faster disks.\n\nMore.\n\n## Updating\n\nPress.\n\n<details lang=\"de\"><summary>Deutsch</summary>\n\nSchnellere Platten.\n</details>","assets":[]},)"
    R"({"tag_name":"v1.2.4","body":"Faster disks.\n\nFix.","assets":[]},)"
    R"({"tag_name":"v1.2.0","body":"Old.","assets":[]}])";

/**
 * @brief Sends a request to the routes alone, as the frame hands one on once it has granted access.
 * @param routes The routes.
 * @param method `GET` or `POST`.
 * @param target The path and a query.
 * @param now The time in seconds.
 * @param body The request's body; none by default.
 * @return The answer's bytes, read back, with a body read from its source where it has one.
 */
Reply Ask(UpdateRoutes &routes, std::string_view method, std::string_view target, double now, std::string_view body = {}) {
  const std::string raw = std::string{method} + " " + std::string{target} + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n";
  prvsly::http::RequestHead head;
  static_cast<void>(prvsly::http::ParseRequestHead(raw, head));
  std::array<char, prvsly::admin::kAnswerBodyBytesMax> buffer{};
  Answer answer(buffer);
  routes.Handle(Request{.head = &head, .body = body, .now = now}, answer);
  std::array<char, prvsly::admin::kWireBytesMax> out{};
  Reply reply = ReadReply({out.data(), answer.Write(out)});
  if (const prvsly::admin::BodySource *source = answer.Source()) {
    reply.body.assign(source->Size(), '\0');
    reply.body.resize(source->Read(0, std::span<char>(reply.body)));
    source->Release();
  }
  return reply;
}

/** @brief A choice that cannot be kept, as a card that refuses the write: looking, and every `Keep()` fails. */
class RefusingUpdateChoice final : public UpdateChoice {
public:
  /**
   * @brief The choice, which never changes.
   * @return `true`.
   */
  [[nodiscard]] bool Automatic() override { return true; }

  /**
   * @brief Fails to keep a choice.
   * @param automatic The choice, which is not kept.
   * @return `false`, always.
   */
  [[nodiscard]] bool Keep(bool automatic) override {
    static_cast<void>(automatic);
    return false;
  }
};

/** @brief The routes over a GitHub that holds `kList`, at `1.2.3-test`. */
struct Routes {
  FixedPlatform platform{};      ///< The machine, at `1.2.3-test`.
  MemoryTransport transport{};   ///< GitHub.
  MemoryUpdateChoice choice{};   ///< Where the choice is kept; looking at the start.
  /// The routes under test; without a runner, so a lookup runs in the next tick.
  UpdateRoutes routes{platform, choice, ReleaseUpdating{.transport = &transport, .kernel_name = "previously-pi5.img"}};

  /**
   * @brief A GitHub that holds `kList`, and the choice kept before the routes first read it.
   * @param automatic Whether the machine looks on its own; `false` by default, so a tick runs only the lookups a test asks for.
   */
  explicit Routes(bool automatic = false) {
    transport.answers[std::string{prvsly::admin::kReleaseListAddress}] = OkResponse(kList);
    static_cast<void>(choice.Keep(automatic));
  }

  /**
   * @brief Asks for a lookup and lets it run.
   * @param now The time in seconds.
   */
  void Look(double now) {
    static_cast<void>(Ask(routes, "GET", "/api/update?check=1", now));
    routes.Tick(now);
  }
};

/** @brief Checks who may ask which route. */
void TestAccess() {
  const Routes set;
  for (const std::string_view path : {"/api/update", "/api/updates", "/api/update/notes"}) {
    Check(set.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession, kName, "reading the update, the updates and the notes needs a session");
  }
  for (const std::string_view path : {"/api/update", "/api/updates", "/api/updates/look"}) {
    Check(set.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession, kName, "asking for the install, keeping the choice and asking for a lookup need a session");
  }
  Check(set.routes.AccessOf(Method::kPost, "/api/update/notes") == RouteAccess::kNone && set.routes.AccessOf(Method::kGet, "/api/updates/look") == RouteAccess::kNone &&
            set.routes.AccessOf(Method::kGet, "/api/update/") == RouteAccess::kNone,
        kName, "nothing else is a route of the set");
}

/** @brief Checks the update's members before and after a lookup, and that the answer never waits for GitHub. */
void TestTheUpdate() {
  Routes set;
  const Reply before = Ask(set.routes, "GET", "/api/update", 0.0);
  Check(before.status == 200 && before.body == R"({"installed":"1.2.3-test","published":null,"newer":false,"progress":null})", kName,
        "before a lookup the update names the release that runs and nothing published");
  Check(set.transport.asked.empty(), kName, "reading it without check asks GitHub nothing");
  const Reply asked = Ask(set.routes, "GET", "/api/update?check=1", 1.0);
  Check(asked.body == before.body && set.transport.asked.empty(), kName, "the answer that asks for a lookup carries what was known, since the lookup runs behind it");
  set.routes.Tick(1.0);
  const Reply after = Ask(set.routes, "GET", "/api/update", 2.0);
  Check(after.body == R"({"installed":"1.2.3-test","published":"1.3.0","newer":true,"progress":null})", kName, "after it the newest release is published and newer");
}

/** @brief Checks the choice to look on its own: read once, kept, refused where it names nothing, and answered `409` where the card refuses it. */
void TestTheChoice() {
  Routes set(true);
  Check(Ask(set.routes, "GET", "/api/updates", 0.0).body == R"({"automatic":true})", kName, "a machine looks on its own until somebody says otherwise");
  const Reply manual = Ask(set.routes, "POST", "/api/updates", 1.0, R"({"automatic":false})");
  Check(manual.status == 200 && manual.body == R"({"ok":true,"automatic":false})" && !set.choice.Automatic(), kName, "the choice to look only when asked is kept and answered");
  Check(Ask(set.routes, "GET", "/api/updates", 2.0).body == R"({"automatic":false})", kName, "and read back");
  for (const std::string_view body : {"", "{}", R"({"automatic":1})", R"({"automatic":"false"})", "[false]", "{"}) {
    const Reply refused = Ask(set.routes, "POST", "/api/updates", 3.0, body);
    Check(refused.status == 400 && refused.body.find(R"("reason":"request.unreadable")") != std::string::npos, kName, "a body without a boolean automatic is refused 400 request.unreadable");
  }
  Check(!set.choice.Automatic(), kName, "and the kept choice stays");

  FixedPlatform platform{};
  MemoryTransport transport{};
  RefusingUpdateChoice card{};
  UpdateRoutes refusing{platform, card, ReleaseUpdating{.transport = &transport, .kernel_name = "previously-pi5.img"}};
  const Reply conflict = Ask(refusing, "POST", "/api/updates", 4.0, R"({"automatic":false})");
  Check(conflict.status == 409 && conflict.body == R"({"ok":false,"automatic":true})", kName, "a choice the card refuses is answered 409 with the choice that stays");
}

/** @brief Checks Check Now and the lookups the machine makes on its own: hourly while it looks, none while it does not. */
void TestTheLookups() {
  Routes manual;
  const Reply look = Ask(manual.routes, "POST", "/api/updates/look", 0.0);
  Check(look.status == 200 && look.body == R"({"ok":true,"automatic":false})" && manual.transport.asked.empty(), kName, "Check Now answers ok and the choice at once, and asks GitHub nothing yet");
  manual.routes.Tick(0.0);
  Check(manual.transport.asked.size() == 1, kName, "the lookup it asks for runs in the next tick");
  manual.routes.Tick(7200.0);
  Check(manual.transport.asked.size() == 1, kName, "a machine that looks only when asked looks no more");

  Routes automatic(true);
  automatic.routes.Tick(0.0);
  Check(automatic.transport.asked.size() == 1, kName, "a machine that looks on its own looks at its first tick");
  automatic.routes.Tick(3599.0);
  Check(automatic.transport.asked.size() == 1, kName, "and not again within the hour");
  automatic.routes.Tick(3600.0);
  Check(automatic.transport.asked.size() == 1, kName, "the watch runs every five minutes, so not within five minutes of the last");
  automatic.routes.Tick(3899.0);
  Check(automatic.transport.asked.size() == 2, kName, "but at its first run after the hour is up");
  Check(Ask(automatic.routes, "GET", "/api/update", 3900.0).body.find(R"("progress":null)") != std::string::npos, kName, "looking never installs: no install was asked for");
}

/** @brief Checks the install asked for, and refused while one is asked for. */
void TestTheInstall() {
  Routes set;
  const Reply taken = Ask(set.routes, "POST", "/api/update", 10.0);
  Check(taken.status == 200 && prvsly::admin::TrueIn(taken.body, "ok") && prvsly::admin::TextOf(taken.body, "reason") == prvsly::admin::kReasonSetupAsked &&
            prvsly::admin::TextOf(taken.body, "job") == "update-tool",
        kName, "an install is asked for with ok, setup.asked and the job update-tool");
  Check(taken.body.find(R"("progress":{"do":"update-tool")") != std::string::npos && taken.body.find(R"("step":"tool-package","done":1,"of":2)") != std::string::npos &&
            taken.body.find(R"("doing":"fetching")") != std::string::npos,
        kName, "its progress runs at the first of two steps, fetching");
  const Reply refused = Ask(set.routes, "POST", "/api/update", 11.0);
  Check(refused.status == 409 && !prvsly::admin::TrueIn(refused.body, "ok") && prvsly::admin::TextOf(refused.body, "reason") == prvsly::admin::kReasonOneAtATime, kName,
        "a second while the first is asked for is answered 409 setup.one-at-a-time");
  set.routes.Tick(12.0);
  const Reply ended = Ask(set.routes, "GET", "/api/update", 13.0);
  Check(ended.body.find(R"("reason":"setup.cannot-fetch","name":"previously-pi5.img")") != std::string::npos && ended.body.find(R"("published":"1.3.0")") != std::string::npos, kName,
        "an install of a release without the files ends setup.cannot-fetch, naming the kernel, and the list it read is published");
}

/** @brief Checks the notes in the shape the notes window reads. */
void TestTheNotes() {
  Routes set;
  const Reply empty = Ask(set.routes, "GET", "/api/update/notes", 0.0);
  Check(empty.status == 200 && empty.body == R"({"version":null,"notes":"","since":false,"versions":[],"installed":"1.2.3-test","newer":[]})", kName,
        "before a lookup the notes are empty, and asking for them asks for a lookup");
  set.routes.Tick(0.0);
  Check(set.transport.asked.size() == 1, kName, "which runs in the next tick");
  const Reply newest = Ask(set.routes, "GET", "/api/update/notes?language=de", 30.0);
  Check(newest.body == R"({"version":"1.3.0","notes":"Schnellere Platten.","since":false,"versions":[{"first":"1.2.4","last":"1.3.0"},{"first":"1.2.0","last":"1.2.0"}],)"
                       R"("installed":"1.2.3-test","newer":["1.3.0","1.2.4"]})",
        kName, "the newest release's notes in the page's language, the runs of releases, and the versions newer than the one that runs");
  const Reply one = Ask(set.routes, "GET", "/api/update/notes?version=1.2.4", 31.0);
  Check(prvsly::admin::TextOf(one.body, "version") == "1.3.0" && prvsly::admin::TextOf(one.body, "notes") == "Faster disks.\n\nMore.", kName,
        "a version names its run, whose newest release's notes are shown, without the section about updating");
  const Reply old = Ask(set.routes, "GET", "/api/update/notes?version=1.2.0&language=xx-evil", 32.0);
  Check(prvsly::admin::TextOf(old.body, "notes") == "Old.", kName, "an older run's own notes, and a language that is no code reads English");
  const Reply since = Ask(set.routes, "GET", "/api/update/notes?since=1", 33.0);
  Check(prvsly::admin::TrueIn(since.body, "since") && prvsly::admin::TextOf(since.body, "notes") == "# 1.3.0\n\nFaster disks.\n\nMore.\n\n# 1.2.4\n\nFaster disks.\n\nFix.", kName,
        "since=1 gives every newer release's notes as one document");
}

}  // namespace

int main() {
  TestAccess();
  TestTheUpdate();
  TestTheChoice();
  TestTheLookups();
  TestTheInstall();
  TestTheNotes();
  using prvsly::admin::TrialResult;
  for (const auto outcome : {TrialResult::Ordinary, TrialResult::Promoted, TrialResult::Reverted, TrialResult::Repair}) {
    Routes set;
    set.routes.ReportTrial(outcome, 1.0);
    const auto reply = Ask(set.routes, "GET", "/api/update", 2.0);
    const auto expected = outcome == TrialResult::Ordinary ? R"("progress":null)" : outcome == TrialResult::Promoted ? R"("ok":true)" :
                          outcome == TrialResult::Reverted ? R"("reason":"setup.boot-reverted")" : R"("reason":"setup.boot-repair")";
    Check(reply.status == 200 && reply.body.find(expected) != std::string::npos && set.transport.asked.empty(), kName,
          "the startup result reaches the Cockpit before any release lookup");
  }
  return prvsly::test::Finish();
}
