/**
 * @file emulator_routes_test.cpp
 * @brief Tests the routes about the emulated NeXT (`emulator_routes.hpp`) through the frame: who may use them, what the operations answer with the status, the Pi's restart at once and its switching off after the NeXT, the picture of the screen, and the kept pictures, as the Python service's `tests/test_server.py` asks of its routes.
 *
 * The emulator is a `FixedEmulator` and the pictures are kept in memory; the
 * frame is the rig's (`frame_rig.hpp`), with the machine's status carrying the
 * emulator's members.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-emulator/emulator_routes.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-emulator/memory_pictures.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::CookieOf;
using prvsly::admin::EmulatorRoutes;
using prvsly::admin::FixedEmulator;
using prvsly::admin::MachineRoutes;
using prvsly::admin::MemoryPictures;
using prvsly::admin::NumberIn;
using prvsly::admin::PowerAction;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::Reply;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::StatusPart;
using prvsly::admin::TextOf;
using prvsly::admin::TrueIn;
using prvsly::test::Check;

constexpr const char *kName = "emulator routes";
constexpr std::string_view kKept = "Screen 2026-09-16 08.00.00.png";
constexpr std::string_view kKeptInAQuery = "Screen%202026-09-16%2008.00.00.png";
constexpr prvsly::CardTime kMorning{.year = 2026, .month = 9, .day = 16, .hour = 8, .minute = 0, .second = 0};
constexpr std::array<std::uint8_t, 8> kPngSignature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
constexpr std::array<std::uint8_t, 4> kGifBytes{'G', 'I', 'F', '8'};
constexpr std::int64_t kRunningFor = 3600;  // how long a FixedEmulator's NeXT has run
constexpr std::int64_t kShutdownWait = 120;  // the wait a stop gives the guest, in whole seconds
constexpr std::uint32_t kGoesAfterWaits = 3;  // the waits a NeXT takes to switch itself off after its power key, more than one so the answer has to wait
constexpr std::string_view kStopRunning = R"("job":{"do":"stop","state":"running","reason":null})";  // the status's job while a stop runs

/** @brief A runner that keeps the job it is given until the test lets it run, as the Pi's task of its own runs it while the admin answers. */
class HeldRunner final : public prvsly::admin::JobRunner {
public:
  /**
   * @brief Keeps a job.
   * @param job The job.
   * @return `false` while it keeps another; `true` otherwise.
   */
  [[nodiscard]] bool Begin(prvsly::admin::Job &job) override {
    if (m_pJob != nullptr) {
      return false;
    }
    m_pJob = &job;
    return true;
  }

  /** @brief Runs the job it keeps, whole, and keeps none afterwards. */
  void RunHeld() {
    prvsly::admin::Job *job = std::exchange(m_pJob, nullptr);
    if (job != nullptr) {
      job->Work();
    }
  }

  /**
   * @brief Whether it keeps a job.
   * @return `true` from a `Begin()` that took one until `RunHeld()`; `false` at the start.
   */
  [[nodiscard]] bool Holding() const { return m_pJob != nullptr; }

private:
  prvsly::admin::Job *m_pJob = nullptr;  ///< The job kept; `nullptr` at the start.
};

/** @brief Where an `EmulatorRig`'s long jobs run. */
enum class Jobs : std::uint8_t {
  kAtOnce,  ///< Inside their request, as on the desktop; the default.
  kHeld,    ///< In a `HeldRunner`, which runs them when the test says, as the Pi's task does while the admin answers.
};

/** @brief The frame over the emulator's routes and the machine's, its status carrying theirs. */
struct EmulatorRig {
  Rig rig;                                                  ///< The frame and everything behind it.
  FixedEmulator emulator;                                   ///< The NeXT.
  MemoryPictures pictures;                                  ///< Where pictures are kept.
  HeldRunner runner;                                        ///< Where the long jobs run for `Jobs::kHeld`.
  std::array<const StatusPart *, 1> parts{&routes};         ///< The status's parts: the emulator's.
  MachineRoutes machine{rig.platform, parts};               ///< The status, with the emulator's members.
  EmulatorRoutes routes;                                    ///< The routes under test.
  std::string session;                                      ///< A cookie of a signed-in browser.

  /**
   * @brief The routes in place of the rig's own, and a session.
   * @param jobs Where the long jobs run; `Jobs::kAtOnce` by default.
   * @param pause What a picture's writing calls now and then; `nullptr`, nothing, by default.
   */
  explicit EmulatorRig(Jobs jobs = Jobs::kAtOnce, prvsly::png::Pause pause = nullptr)
      : routes(emulator, pictures, machine, pause, jobs == Jobs::kHeld ? &runner : nullptr) {
    rig.route_sets.at(0) = &routes;
    rig.route_sets.at(1) = &machine;
    pictures.SetTime(kMorning);
    session = CookieOf(rig.OpenSession());
  }

  /**
   * @brief Sends a request through the frame, and fails the test if the parser does not read the test's own head.
   * @param request The request.
   * @return What came back, the body of a source included.
   */
  RigSent Send(const RigRequest &request) {
    RigSent sent = SendThrough(rig, request);
    Check(sent.parsed, kName, "the test's own request is a head the parser reads");
    return sent;
  }

  /** @brief A GET from a signed-in browser. @param target The path and query. @return The answer. */
  RigSent Get(std::string_view target) {
    RigRequest request = RigGet(target);
    request.cookie = session;
    return Send(request);
  }

  /** @brief A POST from the page, signed in. @param target The path. @param body The body. @return The answer. */
  RigSent Post(std::string_view target, std::string_view body = {}) { return Send(RigPost(target, body, session)); }
};

/** @brief Whether a JSON member is `null`. @param body The JSON. @param key The member. @return `true` if it is there and `null`. */
bool NullIn(const std::string &body, std::string_view key) { return body.find("\"" + std::string(key) + "\":null") != std::string::npos; }

void TestEveryRouteNeedsASession() {
  EmulatorRig rig;
  for (const std::string_view target : {"/api/screen", "/api/picture?name=a.png"}) {
    const RigSent refused = rig.Send(RigGet(target));
    Check(refused.reply.status == 403 && TextOf(refused.reply.body, "reason") == prvsly::admin::kReasonPasswordRequired, kName, "a GET without a session is refused");
  }
  for (const std::string_view target : {"/api/kiosk/start", "/api/kiosk/stop", "/api/kiosk/restart", "/api/picture/delete", "/api/pi/reboot", "/api/pi/poweroff"}) {
    const RigSent refused = rig.Send(RigPost(target));
    Check(refused.reply.status == 403 && TextOf(refused.reply.body, "reason") == prvsly::admin::kReasonPasswordRequired && !refused.power, kName,
          "a POST without a session is refused, and the Pi is asked nothing");
  }
  Check(rig.emulator.AskedFor().empty() && rig.pictures.Files().empty() && rig.emulator.Running(), kName, "before anything is asked of the emulator or kept");
}

void TestTheChecksComeBeforeTheRoutes() {
  EmulatorRig rig;
  RigRequest from_another_page = RigPost("/api/kiosk/stop", {}, rig.session);
  from_another_page.origin = "http://somewhere.else";
  const RigSent foreign_page = rig.Send(from_another_page);
  Check(foreign_page.reply.status == 403 && TextOf(foreign_page.reply.body, "reason") == prvsly::admin::kReasonAnotherOrigin && rig.emulator.Running(), kName,
        "a stop from another page is refused and the NeXT runs on");
  RigRequest from_no_page = RigPost("/api/kiosk/restart", {}, rig.session);
  from_no_page.origin.clear();
  const RigSent no_page = rig.Send(from_no_page);
  Check(no_page.reply.status == 403 && rig.emulator.AskedFor().empty(), kName, "and so is one that names no page");
  RigRequest misdirected = RigGet("/api/screen", "evil.example:8810");
  misdirected.cookie = rig.session;
  const RigSent foreign_host = rig.Send(misdirected);
  Check(foreign_host.reply.status == 421 && rig.pictures.Files().empty(), kName, "a picture asked for under another name is misdirected and nothing is kept");
  for (const std::string_view target : {"/api/pi/reboot", "/api/pi/poweroff"}) {
    RigRequest foreign = RigPost(target, {}, rig.session);
    foreign.origin = "http://somewhere.else";
    const RigSent refused = rig.Send(foreign);
    Check(refused.reply.status == 403 && TextOf(refused.reply.body, "reason") == prvsly::admin::kReasonAnotherOrigin && !refused.power, kName,
          "a restart or a switching off of the Pi from another page is refused, and the Pi is asked nothing");
    RigRequest rebound = RigPost(target, {}, rig.session);
    rebound.host = "evil.example:8810";
    rebound.origin = "http://evil.example:8810";
    const RigSent elsewhere = rig.Send(rebound);
    Check(elsewhere.reply.status == 421 && !elsewhere.power, kName, "and so is one from a page that points its own name at this machine");
  }
  Check(rig.emulator.AskedFor().empty() && rig.emulator.Running(), kName, "and the NeXT runs on, asked nothing");
}

void TestTheRestartOfThePiDoesNotAskTheNeXT() {
  EmulatorRig rig;
  const RigSent restarted = rig.Post("/api/pi/reboot");
  const std::string &body = restarted.reply.body;
  Check(restarted.reply.status == 200 && TrueIn(body, "ok") && TextOf(body, "reason") == prvsly::admin::kReasonOnItsWay && TextOf(body, "action") == prvsly::admin::kActionReboot, kName,
        "a restart of the Pi is 200, on its way, and names its action");
  Check(restarted.reply.closing && restarted.power == PowerAction::kRestartAtOnce, kName, "it ends the connection and asks for the restart at once, once the answer is out");
  Check(rig.emulator.AskedFor().empty() && rig.emulator.Running() && TrueIn(body, "running"), kName, "the NeXT is not asked to switch itself off, and runs as the answer goes out");
  Check(TextOf(body, "boot") == prvsly::admin::FixedPlatform::kBoot && rig.rig.platform.Powered().empty(), kName,
        "the answer carries the whole status, and the frame leaves the restart to the server");
}

void TestThePiSwitchesOffOnlyOnceTheNeXTIsOff() {
  EmulatorRig rig;
  rig.emulator.SetGoesAfterWaits(kGoesAfterWaits);
  const RigSent switched_off = rig.Post("/api/pi/poweroff");
  const std::string &body = switched_off.reply.body;
  Check(switched_off.reply.status == 200 && TrueIn(body, "ok") && TextOf(body, "reason") == prvsly::admin::kReasonOnItsWay && TextOf(body, "action") == prvsly::admin::kActionPowerOff,
        kName, "a switching off of the Pi is 200, on its way, and names its action");
  Check(rig.emulator.TimesAsked(prvsly::admin::kAskedPower) == 1 && rig.emulator.Waits() >= kGoesAfterWaits && !rig.emulator.Running(), kName,
        "the NeXT's power key goes first, and the answer waits until the NeXT has switched itself off");
  Check(switched_off.reply.closing && switched_off.power == PowerAction::kPowerOff && !TrueIn(body, "running") && TrueIn(body, "held"), kName,
        "only then is the Pi asked to switch off, once the answer is out, with the NeXT off and held");
}

void TestALapsedSwitchingOffLeavesThePiOn() {
  EmulatorRig rig;
  rig.emulator.SetGoesAfterWaits(std::nullopt);
  const RigSent lapsed = rig.Post("/api/pi/poweroff");
  const std::string &body = lapsed.reply.body;
  Check(lapsed.reply.status == 409 && !TrueIn(body, "ok") && TextOf(body, "reason") == prvsly::admin::kReasonStillShuttingDown && NumberIn(body, "seconds") == kShutdownWait, kName,
        "a NeXT that does not switch itself off in time is answered as a lapse, with the wait that ran out");
  Check(!lapsed.power && rig.rig.platform.Powered().empty() && TrueIn(body, "running"), kName, "and the Pi is not asked to switch off, so it stays on");
  rig.emulator.SetPowerWorks(false);
  rig.emulator.SetGoesAfterWaits(1);
  const RigSent refused = rig.Post("/api/pi/poweroff");
  Check(refused.reply.status == 409 && TextOf(refused.reply.body, "reason") == prvsly::admin::kReasonPowerKeyRefused && !refused.power, kName,
        "a power key that does not go down leaves the Pi on as well");
}

void TestThePisRoutesArePostsOnly() {
  EmulatorRig rig;
  for (const std::string_view target : {"/api/pi/reboot", "/api/pi/poweroff"}) {
    const RigSent read = rig.Get(target);
    Check(read.reply.status == 404 && !read.power, kName, "a restart or a switching off of the Pi is no GET");
  }
  Check(rig.emulator.AskedFor().empty(), kName, "and asks nothing of the NeXT");
}

void TestStoppingAnswersWithTheStatus() {
  EmulatorRig rig;
  const RigSent stopped = rig.Post("/api/kiosk/stop");
  const std::string &body = stopped.reply.body;
  Check(stopped.reply.status == 200 && TrueIn(body, "ok") && TextOf(body, "reason") == prvsly::admin::kReasonShutItselfDown, kName, "a stop that worked is 200 with what happened");
  Check(!TrueIn(body, "running") && TrueIn(body, "held") && TrueIn(body, "console_active") && NullIn(body, "uptime_seconds"), kName, "and the emulator's status beside it");
  Check(TextOf(body, "model") == "Test Machine" && TextOf(body, "boot") == prvsly::admin::FixedPlatform::kBoot, kName, "which is the whole status, the machine's facts included");
}

void TestStartingAnswersWithTheStatus() {
  EmulatorRig rig;
  static_cast<void>(rig.Post("/api/kiosk/stop"));
  const RigSent started = rig.Post("/api/kiosk/start");
  Check(started.reply.status == 200 && TextOf(started.reply.body, "reason") == prvsly::admin::kReasonOnItsWayBack, kName, "a start is 200 and the NeXT is on its way back");
  Check(TrueIn(started.reply.body, "running") && !TrueIn(started.reply.body, "held") && NumberIn(started.reply.body, "uptime_seconds") == 0, kName, "running again, newly started");
  const RigSent again = rig.Post("/api/kiosk/start");
  Check(again.reply.status == 200 && TextOf(again.reply.body, "reason") == prvsly::admin::kReasonAlreadyRunning, kName, "a start of a NeXT that runs says so");
}

void TestAnOperationThatFailsIsAConflict() {
  EmulatorRig rig;
  rig.emulator.SetGoesAfterWaits(std::nullopt);
  const RigSent restarted = rig.Post("/api/kiosk/restart");
  Check(restarted.reply.status == 409 && !TrueIn(restarted.reply.body, "ok") && TextOf(restarted.reply.body, "reason") == prvsly::admin::kReasonStillShuttingDown, kName,
        "a restart whose guest does not go is 409 with why");
  Check(NumberIn(restarted.reply.body, "seconds") == kShutdownWait && TrueIn(restarted.reply.body, "running") && TrueIn(restarted.reply.body, "held"), kName,
        "with the wait that ran out and the status");
}

void TestTheStatusCarriesTheEmulator() {
  EmulatorRig rig;
  const RigSent status = rig.Get("/api/status");
  Check(status.reply.status == 200 && TrueIn(status.reply.body, "running") && !TrueIn(status.reply.body, "held") && TrueIn(status.reply.body, "console_active"), kName,
        "the status says whether the NeXT runs, is held and can be started");
  Check(NumberIn(status.reply.body, "uptime_seconds") == kRunningFor, kName, "and how long it has been running");
  rig.emulator.SetReady(false);
  Check(!TrueIn(rig.Get("/api/status").reply.body, "console_active"), kName, "an emulator that cannot start the NeXT is said so");
}

void TestTheStatusAnnouncesThePisPower() {
  EmulatorRig rig;
  Check(NullIn(rig.Get("/api/status").reply.body, "power"), kName, "the status says no restart or switching off is under way while none is");
  rig.emulator.SetPowerUnderWay(prvsly::admin::PowerUnderWay::kRestart);
  Check(TextOf(rig.Get("/api/status").reply.body, "power") == "restart", kName, "and announces a restart of the Pi under way");
  rig.emulator.SetPowerUnderWay(prvsly::admin::PowerUnderWay::kOff);
  Check(TextOf(rig.Get("/api/status").reply.body, "power") == "off", kName, "and a switching off");
}

void TestThePictureOfTheScreenIsAPngThatIsKept() {
  EmulatorRig rig;
  const RigSent shown = rig.Get("/api/screen");
  Check(shown.reply.status == 200 && shown.reply.HeadHas("Content-Type: image/png") && shown.reply.HeadHas("Cache-Control: no-store"), kName, "the screen is a PNG nobody keeps a copy of");
  Check(shown.source_body.size() > kPngSignature.size() && std::equal(kPngSignature.begin(), kPngSignature.end(), shown.source_body.begin(), [](std::uint8_t expected, char got) {
          return static_cast<std::uint8_t>(got) == expected;
        }),
        kName, "which begins as a PNG does");
  Check(shown.reply.HeadHas("Content-Length: " + std::to_string(shown.source_body.size())) && shown.reply.HeadHas("X-Previously-Kept: " + std::string(kKept)), kName,
        "of its length, and names the file it was kept as");
  const auto kept = rig.pictures.Files().find(std::string(kKept));
  Check(kept != rig.pictures.Files().end() && std::string(kept->second.begin(), kept->second.end()) == shown.source_body, kName, "which holds the same bytes");
}

void TestAPictureThatCannotBeKeptIsStillSent() {
  EmulatorRig rig;
  rig.pictures.SetFull(true);
  const RigSent shown = rig.Get("/api/screen");
  Check(shown.reply.status == 200 && !shown.source_body.empty() && !shown.reply.HeadHas(std::string(prvsly::admin::kKeptHeader)), kName,
        "a picture that cannot be kept is sent without naming a file");
}

void TestAScreenWithoutMemoryIsUnavailable() {
  const auto serve = [](EmulatorRoutes &routes, prvsly::admin::Answer &answer) {
    prvsly::http::RequestHead head{.path = "/api/screen"};
    routes.Handle({.head = &head}, answer);
  };
  std::array<char, prvsly::admin::kBodyBytesMax> body{};
  EmulatorRig rig;
  prvsly::admin::Answer refused{body};
  prvsly::test::SetAllocationFailure(true);
  serve(rig.routes, refused);
  prvsly::test::SetAllocationFailure(false);
  Check(refused.Status() == 503 && refused.Reason() == prvsly::admin::kReasonScreenUnreadable && refused.Source() == nullptr && rig.pictures.Files().empty(), kName,
        "a screen whose pixel buffer cannot be allocated is 503 and keeps no partial file");
  prvsly::admin::Answer recovered{body};
  serve(rig.routes, recovered);
  Check(recovered.Status() == 200 && recovered.Source() != nullptr, kName, "and the next screen works once memory is available again");

  EmulatorRig png_rig;
  prvsly::admin::Answer warmed{body};
  serve(png_rig.routes, warmed);
  Check(warmed.Status() == 200 && warmed.Source() != nullptr, kName, "the pixel buffer exists before the PNG buffer fails");
  prvsly::admin::Answer png_refused{body};
  prvsly::test::SetAllocationFailure(true);
  serve(png_rig.routes, png_refused);
  prvsly::test::SetAllocationFailure(false);
  Check(png_refused.Status() == 503 && png_refused.Reason() == prvsly::admin::kReasonScreenUnreadable && png_refused.Source() == nullptr && png_rig.pictures.Files().size() == 1,
        kName, "a screen whose PNG buffer cannot be allocated is 503 and keeps no partial file");
}

void TestAScreenThatCannotBeTakenSaysWhy() {
  EmulatorRig rig;
  rig.emulator.SetScreens({});
  const RigSent unreadable = rig.Get("/api/screen");
  Check(unreadable.reply.status == 503 && TextOf(unreadable.reply.body, "reason") == prvsly::admin::kReasonScreenUnreadable && rig.pictures.Files().empty(), kName,
        "a screen that cannot be read is 503 rather than an empty picture");
  rig.emulator.SetRunning(false);
  const RigSent stopped = rig.Get("/api/screen");
  Check(stopped.reply.status == 503 && TextOf(stopped.reply.body, "reason") == prvsly::admin::kReasonScreenNotRunning, kName, "and a NeXT that does not run has no screen to take");
}

void TestAKeptPictureIsServedByName() {
  EmulatorRig rig;
  static_cast<void>(rig.Get("/api/screen"));
  const RigSent served = rig.Get("/api/picture?name=" + std::string(kKeptInAQuery));
  Check(served.reply.status == 200 && served.reply.HeadHas("Content-Type: image/png") && served.reply.HeadHas("Cache-Control: no-store"), kName, "a kept picture is served by its name");
  const auto kept = rig.pictures.Files().find(std::string(kKept));
  Check(kept != rig.pictures.Files().end() && served.source_body == std::string(kept->second.begin(), kept->second.end()), kName, "with its bytes");
  rig.pictures.Put("drawing.gif", kGifBytes);
  Check(rig.Get("/api/picture?name=drawing.gif").reply.HeadHas("Content-Type: image/gif"), kName, "and as the kind of picture it is");
}

void TestNothingOutsideThePicturesIsServed() {
  EmulatorRig rig;
  static_cast<void>(rig.Get("/api/screen"));
  rig.pictures.Put("notes.txt", kGifBytes);
  for (const std::string_view target : {"/api/picture?name=..%2f..%2f..%2fetc%2fpasswd", "/api/picture?name=%2Fetc%2Fpasswd", "/api/picture?name=", "/api/picture",
                                        "/api/picture?name=nothing-of-that-name.png", "/api/picture?name=notes.txt", "/api/picture?name=%zz.png"}) {
    const RigSent refused = rig.Get(target);
    Check(refused.reply.status == 404 && TextOf(refused.reply.body, "reason") == prvsly::admin::kReasonNoSuchPicture, kName, "a name that is no kept picture is not found");
  }
}

void TestAPictureCanBeDeleted() {
  EmulatorRig rig;
  static_cast<void>(rig.Get("/api/screen"));
  const RigSent deleted = rig.Post("/api/picture/delete", R"({"name":"Screen 2026-09-16 08.00.00.png"})");
  Check(deleted.reply.status == 200 && deleted.reply.body == R"({"ok":true})" && rig.pictures.Files().empty(), kName, "a kept picture is deleted by its name");
  const RigSent again = rig.Post("/api/picture/delete", R"({"name":"Screen 2026-09-16 08.00.00.png"})");
  Check(again.reply.status == 404 && !TrueIn(again.reply.body, "ok") && TextOf(again.reply.body, "reason") == prvsly::admin::kReasonNoSuchPicture, kName,
        "and one that is not there is 404 with ok false");
}

void TestNothingOutsideThePicturesIsDeleted() {
  EmulatorRig rig;
  static_cast<void>(rig.Get("/api/screen"));
  rig.pictures.Put("notes.txt", kGifBytes);
  for (const std::string_view body : {R"({"name":"../../../etc/passwd"})", R"({"name":"/etc/passwd"})", R"({"name":""})", R"({"name":"nothing-of-that-name.png"})",
                                      R"({"name":"notes.txt"})", R"({"name":1})", R"({})", ""}) {
    Check(rig.Post("/api/picture/delete", body).reply.status == 404, kName, "a name that is no kept picture deletes nothing");
  }
  for (const std::string_view body : {"not json", R"({"name":"a.png","more":1})"}) {
    const RigSent unreadable = rig.Post("/api/picture/delete", body);
    Check(unreadable.reply.status == 400 && TextOf(unreadable.reply.body, "reason") == prvsly::admin::kReasonUnreadable, kName, "a body that is not the route's is unreadable");
  }
  Check(rig.pictures.Files().size() == 2, kName, "and the picture and the other file are still there");
}

/**
 * @brief The bytes of a picture, as a body reads them.
 * @param bytes The picture's file.
 * @return Its bytes as text.
 */
std::string BytesText(const std::vector<std::uint8_t> &bytes) { return {bytes.begin(), bytes.end()}; }

/// The emulator a pause in a picture's writing takes another picture of, as a stop's job does in its own task on the Pi; set by the test that uses it, `nullptr` otherwise.
FixedEmulator *g_pTakenInThePause = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the pause is a plain function, as the board's is

/** @brief A pause in a picture's writing in which another picture of the screen is taken, over the emulator's last. */
void TakeAnotherPicture() {
  if (g_pTakenInThePause != nullptr) {
    static_cast<void>(g_pTakenInThePause->Screen());
  }
}

void TestAPictureTakenWhileOneIsWrittenLeavesItWhole() {
  FixedEmulator alone;
  alone.SetLargeScreen();
  const std::optional<prvsly::png::RgbImage> first = alone.Screen();
  std::vector<std::uint8_t> expected(prvsly::png::PngBytesMax(first->width, first->height));
  expected.resize(prvsly::png::WritePng(*first, expected, nullptr));
  EmulatorRig rig(Jobs::kAtOnce, TakeAnotherPicture);
  rig.emulator.SetLargeScreen();
  g_pTakenInThePause = &rig.emulator;
  const RigSent shown = rig.Get("/api/screen");
  g_pTakenInThePause = nullptr;
  Check(shown.reply.status == 200 && shown.source_body == BytesText(expected), kName, "a picture taken in a pause of the writing of another leaves that one as it was taken");
}

void TestTwoPicturesOfTheScreenAtOnceEachGetTheirOwn() {
  EmulatorRig rig;
  rig.emulator.SetLargeScreen();
  rig.pictures.RecordHistory();
  RigRequest request = RigGet("/api/screen");
  request.cookie = rig.session;
  const std::array<Reply, 2> replies = prvsly::admin::TwoAnswersAtOnce(*rig.rig.frame, request, request);
  const auto &taken = rig.pictures.History();
  Check(taken.size() == 2 && taken.at(0) != taken.at(1) && taken.at(0).size() > 2 * prvsly::admin::kWireBytesMax, kName,
        "two pictures of the screen were taken, each unlike the other and longer than two pieces of the wire");
  Check(taken.size() == 2 && replies.at(1).status == 200 && replies.at(1).body == BytesText(taken.at(1)), kName, "the picture answered in between is its own");
  Check(taken.size() == 2 && replies.at(0).status == 200 && replies.at(0).body == BytesText(taken.at(0)), kName, "and the one sent around it is still its own, whole");
}

void TestAPictureOfTheScreenWithEveryBodyLentIsBusy() {
  EmulatorRig rig;
  rig.emulator.SetLargeScreen();
  RigRequest request = RigGet("/api/screen");
  request.cookie = rig.session;
  prvsly::admin::DroppedLog log;
  std::array<std::unique_ptr<prvsly::admin::Connection>, prvsly::admin::kScreensLent> sending{};
  for (std::unique_ptr<prvsly::admin::Connection> &link : sending) {
    link = std::make_unique<prvsly::admin::Connection>(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
    prvsly::admin::FeedRequest(*link, request);
    static_cast<void>(prvsly::admin::TakePieces(*link, prvsly::admin::kRigNow, 1));
  }
  const RigSent busy = rig.Send(request);
  Check(busy.reply.status == 503 && TextOf(busy.reply.body, "reason") == prvsly::admin::kReasonBodiesBusy && busy.source_body.empty(), kName,
        "with every picture of the screen still going out, another is 503 and gets none of theirs");
  sending.front().reset();
  Check(rig.Get("/api/screen").reply.status == 200, kName, "and once a connection that was sending one ends, its body is free again");
}

void TestTwoKeptPicturesAtOnceEachGetTheirOwn() {
  EmulatorRig rig;
  constexpr std::size_t kPictureBytes = 4 * prvsly::admin::kWireBytesMax;  // more than the two pieces a picture has read when the other request comes
  const std::vector<std::uint8_t> first_picture(kPictureBytes, 'f');
  const std::vector<std::uint8_t> second_picture(kPictureBytes, 's');
  rig.pictures.Put("first.png", first_picture);
  rig.pictures.Put("second.png", second_picture);
  RigRequest first = RigGet("/api/picture?name=first.png");
  first.cookie = rig.session;
  RigRequest second = RigGet("/api/picture?name=second.png");
  second.cookie = rig.session;
  const std::array<Reply, 2> replies = prvsly::admin::TwoAnswersAtOnce(*rig.rig.frame, first, second);
  Check(replies.at(1).status == 200 && replies.at(1).body == BytesText(second_picture), kName, "the kept picture answered in between is its own");
  Check(replies.at(0).status == 200 && replies.at(0).body == BytesText(first_picture), kName, "and the one sent around it is still its own, whole");
}

void TestARouteIsOnlyItsMethod() {
  EmulatorRig rig;
  Check(rig.Get("/api/kiosk/stop").reply.status == 404 && rig.Post("/api/screen").reply.status == 404 && rig.Get("/api/picture/delete").reply.status == 404, kName,
        "a route asked with another method is none");
  Check(rig.emulator.AskedFor().empty() && rig.pictures.Files().empty(), kName, "and asks nothing of the emulator");
}

/**
 * @brief Asks for the status on a connection of its own, as a browser does while the stop's connection waits.
 * @param rig The rig.
 * @return The answer, sent whole.
 */
Reply StatusMeanwhile(EmulatorRig &rig) {
  prvsly::admin::DroppedLog log;
  prvsly::admin::Connection asking(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  RigRequest status = RigGet("/api/status");
  status.cookie = rig.session;
  prvsly::admin::FeedRequest(asking, status);
  return prvsly::admin::ReadReply(prvsly::admin::TakePieces(asking, prvsly::admin::kRigNow, 0));
}

void TestTheStatusIsAnsweredWhileAStopRuns() {
  EmulatorRig rig(Jobs::kHeld);
  rig.emulator.SetGoesAfterWaits(kGoesAfterWaits);
  prvsly::admin::DroppedLog log;
  prvsly::admin::Connection stopping(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  prvsly::admin::FeedRequest(stopping, RigPost("/api/kiosk/stop", {}, rig.session));
  Check(stopping.Pending().empty() && rig.runner.Holding() && rig.emulator.Running(), kName, "a stop goes to its job, and its answer waits for the job");
  const Reply during = StatusMeanwhile(rig);
  Check(during.status == 200 && TrueIn(during.body, "running"), kName, "meanwhile the status is answered, with the NeXT still running");
  Check(during.body.find(kStopRunning) != std::string::npos, kName, "and it says that a stop runs");
  stopping.Pump(prvsly::admin::kRigNow);
  Check(stopping.Pending().empty(), kName, "the stop's answer goes on waiting while its job runs");
  rig.runner.RunHeld();
  stopping.Pump(prvsly::admin::kRigNow);
  const Reply stopped = prvsly::admin::ReadReply(prvsly::admin::TakePieces(stopping, prvsly::admin::kRigNow, 0));
  Check(stopped.status == 200 && TrueIn(stopped.body, "ok") && TextOf(stopped.body, "reason") == prvsly::admin::kReasonShutItselfDown && !TrueIn(stopped.body, "running"), kName,
        "once the job is done, the stop is answered with what came of it");
  Check(StatusMeanwhile(rig).body.find(R"("job":{"do":"stop","state":"done","reason":"guest.shut-itself-down"})") != std::string::npos, kName,
        "and the status says the stop is done, and how it ended");
}

void TestNothingElseIsAskedOfTheNeXTWhileAJobRuns() {
  EmulatorRig rig(Jobs::kHeld);
  prvsly::admin::DroppedLog log;
  prvsly::admin::Connection restarting(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  prvsly::admin::FeedRequest(restarting, RigPost("/api/kiosk/restart", {}, rig.session));
  for (const std::string_view target : {"/api/kiosk/stop", "/api/kiosk/restart", "/api/kiosk/start", "/api/pi/poweroff"}) {
    const RigSent busy = rig.Post(target);
    Check(busy.reply.status == 409 && TextOf(busy.reply.body, "reason") == prvsly::admin::kReasonKioskBusy && !busy.power, kName,
          "while a restart runs, another stop, restart, start or switching off is refused as busy");
  }
  Check(rig.emulator.AskedFor().empty(), kName, "and nothing is asked of the NeXT");
  rig.runner.RunHeld();
  Check(rig.Post("/api/kiosk/stop").reply.status == 409, kName, "a job that has ended still holds the next off until its answer is out");
  restarting.Pump(prvsly::admin::kRigNow);
  const Reply restarted = prvsly::admin::ReadReply(prvsly::admin::TakePieces(restarting, prvsly::admin::kRigNow, 0));
  Check(restarted.status == 200 && TextOf(restarted.body, "reason") == prvsly::admin::kReasonOnItsWayBack, kName, "the restart is answered once it is done");
  Check(rig.Post("/api/kiosk/start").reply.status == 200, kName, "and then the NeXT may be asked again");
}

void TestARestartThatFailsIsSaidSoInTheStatus() {
  EmulatorRig rig(Jobs::kHeld);
  rig.emulator.SetGoesAfterWaits(std::nullopt);
  prvsly::admin::DroppedLog log;
  prvsly::admin::Connection restarting(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  prvsly::admin::FeedRequest(restarting, RigPost("/api/kiosk/restart", {}, rig.session));
  Check(StatusMeanwhile(rig).body.find(R"("job":{"do":"restart","state":"running","reason":null})") != std::string::npos, kName, "the status says that a restart runs");
  rig.runner.RunHeld();
  restarting.Pump(prvsly::admin::kRigNow);
  const Reply lapsed = prvsly::admin::ReadReply(prvsly::admin::TakePieces(restarting, prvsly::admin::kRigNow, 0));
  Check(lapsed.status == 409 && TextOf(lapsed.body, "reason") == prvsly::admin::kReasonStillShuttingDown && NumberIn(lapsed.body, "seconds") == kShutdownWait, kName,
        "a restart whose guest does not go is answered 409 once its job has ended");
  Check(StatusMeanwhile(rig).body.find(R"("job":{"do":"restart","state":"failed","reason":"guest.still-shutting-down"})") != std::string::npos, kName,
        "and the status says it failed, and why");
}

void TestAJobsSwitchingOffAsksThePiOnceItsAnswerIsOut() {
  EmulatorRig rig(Jobs::kHeld);
  prvsly::admin::DroppedLog log;
  prvsly::admin::Connection switching(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  prvsly::admin::FeedRequest(switching, RigPost("/api/pi/poweroff", {}, rig.session));
  Check(switching.Pending().empty() && !switching.PowerRequested(), kName, "a switching off of the Pi waits for its stop, and asks nothing of the Pi meanwhile");
  rig.runner.RunHeld();
  switching.Pump(prvsly::admin::kRigNow);
  const Reply answered = prvsly::admin::ReadReply(prvsly::admin::TakePieces(switching, prvsly::admin::kRigNow, 0));
  Check(answered.status == 200 && TextOf(answered.body, "action") == prvsly::admin::kActionPowerOff && answered.closing && switching.PowerRequested() == PowerAction::kPowerOff, kName,
        "once the stop is done, it is answered on its way, ends the connection and asks the Pi to switch off");
}

void TestARequestBehindAWaitingOneIsAnsweredAfterIt() {
  EmulatorRig rig(Jobs::kHeld);
  prvsly::admin::DroppedLog log;
  prvsly::admin::Connection link(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
  prvsly::admin::FeedRequest(link, RigPost("/api/kiosk/stop", {}, rig.session));
  RigRequest status = RigGet("/api/status");
  status.cookie = rig.session;
  prvsly::admin::FeedRequest(link, status);
  Check(link.Pending().empty(), kName, "a request sent behind one whose answer waits for its job waits as well");
  rig.runner.RunHeld();
  link.Pump(prvsly::admin::kRigNow);
  const std::string bytes = prvsly::admin::TakePieces(link, prvsly::admin::kRigNow, 0);
  const std::size_t second = bytes.find("HTTP/1.1 ", 1);
  const Reply stopped = prvsly::admin::ReadReply(std::string_view(bytes).substr(0, second));
  const Reply after = prvsly::admin::ReadReply(second == std::string::npos ? std::string_view{} : std::string_view(bytes).substr(second));
  Check(stopped.status == 200 && TextOf(stopped.body, "reason") == prvsly::admin::kReasonShutItselfDown, kName, "the stop is answered first, once its job is done");
  Check(after.status == 200 && after.body.find(R"("job":{"do":"stop","state":"done")") != std::string::npos, kName, "and the request behind it right after, on the same connection");
}

void TestAJobWhoseConnectionEndedLetsTheNextBegin() {
  EmulatorRig rig(Jobs::kHeld);
  {
    prvsly::admin::DroppedLog log;
    prvsly::admin::Connection gone(*rig.rig.frame, log, prvsly::admin::kRigSource, prvsly::admin::kRigNow);
    prvsly::admin::FeedRequest(gone, RigPost("/api/kiosk/stop", {}, rig.session));
  }
  rig.runner.RunHeld();
  const RigSent next = rig.Post("/api/kiosk/start");
  Check(next.reply.status == 200 && TextOf(next.reply.body, "reason") == prvsly::admin::kReasonOnItsWayBack, kName,
        "a job whose connection ended before its answer leaves nobody waiting, so the NeXT may be asked again once it is done");
}

}  // namespace

int main() {
  TestEveryRouteNeedsASession();
  TestTheChecksComeBeforeTheRoutes();
  TestTheRestartOfThePiDoesNotAskTheNeXT();
  TestThePiSwitchesOffOnlyOnceTheNeXTIsOff();
  TestALapsedSwitchingOffLeavesThePiOn();
  TestThePisRoutesArePostsOnly();
  TestStoppingAnswersWithTheStatus();
  TestStartingAnswersWithTheStatus();
  TestAnOperationThatFailsIsAConflict();
  TestTheStatusCarriesTheEmulator();
  TestTheStatusAnnouncesThePisPower();
  TestThePictureOfTheScreenIsAPngThatIsKept();
  TestAPictureThatCannotBeKeptIsStillSent();
  TestAScreenWithoutMemoryIsUnavailable();
  TestAScreenThatCannotBeTakenSaysWhy();
  TestAKeptPictureIsServedByName();
  TestNothingOutsideThePicturesIsServed();
  TestAPictureCanBeDeleted();
  TestNothingOutsideThePicturesIsDeleted();
  TestARouteIsOnlyItsMethod();
  TestTwoPicturesOfTheScreenAtOnceEachGetTheirOwn();
  TestAPictureTakenWhileOneIsWrittenLeavesItWhole();
  TestAPictureOfTheScreenWithEveryBodyLentIsBusy();
  TestTwoKeptPicturesAtOnceEachGetTheirOwn();
  TestTheStatusIsAnsweredWhileAStopRuns();
  TestNothingElseIsAskedOfTheNeXTWhileAJobRuns();
  TestARestartThatFailsIsSaidSoInTheStatus();
  TestAJobsSwitchingOffAsksThePiOnceItsAnswerIsOut();
  TestARequestBehindAWaitingOneIsAnsweredAfterIt();
  TestAJobWhoseConnectionEndedLetsTheNextBegin();
  return prvsly::test::Finish();
}
