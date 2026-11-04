/**
 * @file test_routes_test.cpp
 * @brief Tests the routes only a test build has (`test_routes.hpp`): which routes exist, what each hands to the machine, and how a refusal of the machine is answered.
 *
 * Each test hands a request to the routes as the frame would and reads the
 * answer. The machine is a fake that records what it was asked and gives the
 * replies the test sets.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-test/test_machine.hpp"
#include "interface/admin-test/test_routes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::TestApiReply;
using prvsly::TestApiScreenshot;
using prvsly::admin::Answer;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::TestMachine;
using prvsly::admin::TestRoutes;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "test routes";
constexpr std::size_t kBodyBytes = 256;
constexpr std::size_t kHeadBytes = 2048;
constexpr std::array<std::uint8_t, 5> kLogBytes{'l', 'o', 'g', '\n', '!'};
constexpr std::array<unsigned char, 4> kPpmBytes{'P', '6', 0x00, 0xFF};

/** @brief A machine that records what it was asked and gives the replies a test sets. */
class FakeMachine final : public TestMachine {
public:
  TestApiScreenshot screenshot{.reply = {}, .ppm = kPpmBytes};  ///< What `Screen()` gives; a PPM of `kPpmBytes` by default.
  TestApiReply key_reply{};                                     ///< What `Key()` gives; `200` by default.
  TestApiReply mouse_reply{};                                   ///< What `Mouse()` gives; `200` by default.
  TestApiReply card_reply{};                                    ///< What `Card()` gives; `200` by default.
  TestApiReply wifi_reply{};                                    ///< What `RemoveWifi()` gives; `200` by default.
  bool log_readable = true;                                     ///< Whether `OpenLog()` gives the log; `true` by default.
  std::optional<std::string_view> claim_code{"12345678"};       ///< What `ClaimCode()` gives; a code by default.
  std::string asked;                                            ///< The last call as `name:query`; empty at the start.

  /**
   * @brief The screen.
   * @return `screenshot`; after `SetLarge()` a large PPM of the call's own byte, in the one buffer the next call writes over, as the capture's buffer on the Pi.
   */
  TestApiScreenshot Screen() override {
    asked = "screen";
    if (m_bLarge) {
      ++m_nCalls;
      std::ranges::fill(m_Capture, static_cast<unsigned char>(kFirstMark + m_nCalls));
      return {.reply = {}, .ppm = m_Capture};
    }
    return screenshot;
  }

  /** @brief A key. @param query The query. @return `key_reply`. */
  TestApiReply Key(std::string_view query) override {
    asked = "key:" + std::string(query);
    return key_reply;
  }

  /** @brief The mouse. @param query The query. @return `mouse_reply`. */
  TestApiReply Mouse(std::string_view query) override {
    asked = "mouse:" + std::string(query);
    return mouse_reply;
  }

  /** @brief The test card. @param query The query. @return `card_reply`. */
  TestApiReply Card(std::string_view query) override {
    asked = "card:" + std::string(query);
    return card_reply;
  }

  /** @brief Removes the Wi-Fi file. @return `wifi_reply`. */
  TestApiReply RemoveWifi() override {
    asked = "remove-wifi";
    return wifi_reply;
  }

  /**
   * @brief The log, in a body of its own that holds a copy of it.
   * @return A body of `kLogBytes`, or after `SetLarge()` a large log of the call's own byte; `kAbsent` if `log_readable` is not set; `kBusy` if `kBodiesPerConnection` bodies are lent.
   */
  prvsly::admin::OpenedBody OpenLog() override {
    asked = "log";
    if (!log_readable) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kAbsent};
    }
    Bodies::Lease *lease = m_Logs.Take();
    if (lease == nullptr) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    if (m_bLarge) {
      ++m_nCalls;
      lease->Held().Assign(LargeOf(m_nCalls));
    } else {
      lease->Held().Assign(kLogBytes);
    }
    return {.body = lease, .outcome = prvsly::admin::BodyOpen::kOpened};
  }

  /** @brief The claim code the machine shows. @return `claim_code`. */
  std::optional<std::string_view> ClaimCode() override { return claim_code; }

  /** @brief Makes every screen and log large and unlike the one before, so each takes several pieces of a connection's wire. */
  void SetLarge() { m_bLarge = true; }

  /**
   * @brief What the screen or the log of a call after `SetLarge()` holds.
   * @param call The call, from `1`.
   * @return Its bytes.
   */
  static std::string LargeOf(unsigned call) { return std::string(kLargeBytes, static_cast<char>(kFirstMark + call)); }

private:
  static constexpr std::size_t kLargeBytes = 4 * prvsly::admin::kWireBytesMax;  ///< The bytes of a large screen or log: more than the two pieces an answer has read when another request comes.
  static constexpr unsigned char kFirstMark = 'a';  ///< The byte a large screen or log of call `0` would be of; call `n` is of the `n`-th byte after it.

  /// The bodies the machine lends, one per connection the admin keeps.
  using Bodies = prvsly::admin::BodyLeases<prvsly::admin::HeldBytesBody, prvsly::admin::kBodiesPerConnection>;

  Bodies m_Logs;                                              ///< The log's bodies lent to answers; none lent at the start.
  bool m_bLarge = false;                                      ///< Whether screens and logs are large; `false` by default.
  unsigned m_nCalls = 0;                                      ///< The calls of `Screen()` and `OpenLog()` since `SetLarge()`; `0` by default.
  std::array<unsigned char, kLargeBytes> m_Capture{};         ///< The one buffer of large screens; all `0` by default.
};

/** @brief An answer to a request, and what it was written as. */
struct Served {
  std::array<char, kBodyBytes> body{};  ///< The answer's JSON buffer.
  std::array<char, kHeadBytes> out{};   ///< Where the answer went.
  std::string written;                  ///< The bytes written, the head and a JSON body.
  Answer answer{body};                  ///< The answer.

  /** @brief Whether what was written holds a text. @param text What to look for. @return `true` if it does. */
  [[nodiscard]] bool Has(std::string_view text) const { return written.find(text) != std::string::npos; }
};

/** @brief The routes and their machine. */
struct Rig {
  FakeMachine machine;           ///< The machine the routes drive.
  TestRoutes routes{machine};    ///< The routes.
};

/**
 * @brief Gives a request to the routes.
 * @param routes The routes.
 * @param method The method.
 * @param target The request target: the path and a query.
 * @param piece The body.
 * @param served What it was answered with.
 */
void Serve(TestRoutes &routes, Method method, std::string_view target, std::string_view piece, Served &served) {
  const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(target) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  routes.Handle(Request{.head = &head, .body = piece, .source = 0, .now = 0.0}, served.answer);
  const std::size_t size = served.answer.Write(served.out);
  served.written = std::string(served.out.data(), size);
}

void TestWhichRoutesExist() {
  Rig rig;
  const std::array<std::string_view, 2> reads{"/api/test/screen", "/api/test/log"};
  const std::array<std::string_view, 3> writes{"/api/test/key", "/api/test/mouse", "/api/test/card"};
  for (const std::string_view path : reads) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kNone, kName,
          "what is read is for a session, with GET only");
  }
  for (const std::string_view path : writes) {
    Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
          "what changes the machine is for a session, with POST only");
  }
  Check(rig.routes.AccessOf(Method::kGet, "/api/test") == RouteAccess::kNone && rig.routes.AccessOf(Method::kGet, "/api/test/screens") == RouteAccess::kNone &&
            rig.routes.AccessOf(Method::kPost, "/api/test/kernel") == RouteAccess::kNone,
        kName, "no other path is a route of the set, the kernel's neither, which every build has");
}

void TestTheScreen() {
  Rig rig;
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/screen", {}, shown);
  std::array<char, 8> piece{};
  Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && shown.answer.Source()->Size() == kPpmBytes.size(), kName, "the screen is answered with the PPM as its body");
  Check(shown.Has("Content-Type: image/x-portable-pixmap") && shown.Has("Content-Length: 4"), kName, "of the right type and length");
  Check(shown.answer.Source()->Read(0, piece) == kPpmBytes.size() && piece.at(0) == 'P' && static_cast<unsigned char>(piece.at(3)) == 0xFF, kName, "which reads the PPM's bytes");
  rig.machine.screenshot = {.reply = {.status = 503, .text = "no picture yet\n"}, .ppm = {}};
  Served refused;
  Serve(rig.routes, Method::kGet, "/api/test/screen", {}, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "no picture yet" && refused.answer.Source() == nullptr, kName,
        "a screen the machine cannot give is refused with its reason, without the line end");
}

void TestKeysTheMouseAndTheCard() {
  Rig rig;
  Served key;
  Serve(rig.routes, Method::kPost, "/api/test/key?usage=4&pressed=2&id=7", {}, key);
  Check(key.answer.Status() == 200 && key.Has("{\"ok\":true}") && rig.machine.asked == "key:usage=4&pressed=2&id=7", kName, "a key request goes to the machine with its query, and is answered ok");
  Served mouse;
  Serve(rig.routes, Method::kPost, "/api/test/mouse?dx=1&dy=-2&buttons=0", {}, mouse);
  Check(mouse.answer.Status() == 200 && rig.machine.asked == "mouse:dx=1&dy=-2&buttons=0", kName, "so does a mouse request");
  Served card;
  Serve(rig.routes, Method::kPost, "/api/test/card?show=1", {}, card);
  Check(card.answer.Status() == 200 && rig.machine.asked == "card:show=1", kName, "and a card request");
  Served bare;
  Serve(rig.routes, Method::kPost, "/api/test/key", {}, bare);
  Check(rig.machine.asked == "key:", kName, "a request with no query gives the machine an empty one");
  rig.machine.key_reply = {.status = 400, .text = "usage needed\n"};
  rig.machine.mouse_reply = {.status = 503, .text = "the emulator is not reading the mouse\n"};
  rig.machine.card_reply = {.status = 400, .text = "show=0|1 needed\n"};
  Served bad_key;
  Serve(rig.routes, Method::kPost, "/api/test/key?usage=1", {}, bad_key);
  Served bad_mouse;
  Serve(rig.routes, Method::kPost, "/api/test/mouse?dx=1", {}, bad_mouse);
  Served bad_card;
  Serve(rig.routes, Method::kPost, "/api/test/card", {}, bad_card);
  Check(bad_key.answer.Status() == 400 && bad_key.answer.Reason() == "usage needed", kName, "a key the machine refuses is refused with its reason");
  Check(bad_mouse.answer.Status() == 503 && bad_mouse.answer.Reason() == "the emulator is not reading the mouse", kName, "a mouse movement the machine does not take is refused so");
  Check(bad_card.answer.Status() == 400 && bad_card.answer.Reason() == "show=0|1 needed", kName, "a card request the machine refuses is refused with its reason");
}

void TestRemovingWifi() {
  Rig rig;
  Check(rig.routes.AccessOf(Method::kPost, "/api/test/remove-wifi") == RouteAccess::kSession &&
            rig.routes.AccessOf(Method::kGet, "/api/test/remove-wifi") == RouteAccess::kNone,
        kName, "removing the Wi-Fi file is for a session, with POST only");
  Served removed;
  Serve(rig.routes, Method::kPost, "/api/test/remove-wifi", {}, removed);
  Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-wifi", kName,
        "the route asks the machine to remove the Wi-Fi file and answers ok");
  rig.machine.wifi_reply = {.status = 503, .text = "test.wifi-not-removed\n"};
  Served refused;
  Serve(rig.routes, Method::kPost, "/api/test/remove-wifi", {}, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "test.wifi-not-removed" && refused.answer.Source() == nullptr, kName,
        "a Wi-Fi file the machine cannot remove is refused with its reason");
}

void TestTheLog() {
  Rig rig;
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/log", {}, shown);
  std::array<char, 8> piece{};
  Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && shown.Has("Content-Type: text/plain; charset=utf-8") && shown.Has("Content-Length: 5"), kName,
        "the log is answered as plain text of its size");
  Check(shown.answer.Source()->Read(0, piece) == kLogBytes.size() && std::string_view(piece.data(), kLogBytes.size()) == "log\n!", kName, "which reads the log's bytes");
  rig.machine.log_readable = false;
  Served unreadable;
  Serve(rig.routes, Method::kGet, "/api/test/log", {}, unreadable);
  Check(unreadable.answer.Status() == 503 && unreadable.answer.Reason() == "test.log-unreadable" && unreadable.answer.Source() == nullptr, kName, "a log that cannot be read is refused");
}

void TestTheClaimCodeOnTheScreen() {
  Rig rig;
  Check(rig.routes.AccessOf(Method::kGet, "/api/test/claim-code") == prvsly::admin::RouteAccess::kPublic && rig.routes.AccessOf(Method::kPost, "/api/test/claim-code") == RouteAccess::kNone, kName,
        "the claim code is read with GET, without a session, since a machine without a password has none to give");
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/claim-code", {}, shown);
  Check(shown.answer.Status() == 200 && shown.Has(R"({"code":"12345678"})"), kName, "it is the code the machine shows");
  rig.machine.claim_code = std::nullopt;
  Served none;
  Serve(rig.routes, Method::kGet, "/api/test/claim-code", {}, none);
  Check(none.answer.Status() == 404 && none.answer.Reason() == "test.no-claim-code", kName, "a machine that shows none says so");
}

void TestEveryBodyLentIsBusy() {
  Rig rig;
  std::array<Served, prvsly::admin::kTestScreensLent> screens{};
  for (Served &screen : screens) {
    Serve(rig.routes, Method::kGet, "/api/test/screen", {}, screen);
  }
  Served third;
  Serve(rig.routes, Method::kGet, "/api/test/screen", {}, third);
  Check(screens.back().answer.Status() == 200 && third.answer.Status() == 503 && third.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName,
        "a screen asked for while every copy is still going out is busy");
  std::array<Served, prvsly::admin::kBodiesPerConnection> logs{};
  for (Served &log : logs) {
    Serve(rig.routes, Method::kGet, "/api/test/log", {}, log);
  }
  Served more;
  Serve(rig.routes, Method::kGet, "/api/test/log", {}, more);
  Check(logs.back().answer.Status() == 200 && more.answer.Status() == 503 && more.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName,
        "a log asked for while every body of the machine is lent is busy");
}

/** @brief The test routes behind the frame and a session, so two connections can ask them at once. */
struct FramedRig {
  prvsly::admin::Rig rig;             ///< The frame and everything behind it.
  FakeMachine machine;                ///< The machine the routes drive.
  TestRoutes routes{machine};         ///< The routes.
  prvsly::admin::RigRequest request;  ///< A GET from a signed-in browser, of the route the test sets.

  /** @brief The routes in place of the rig's own, large screens and logs, and a session. */
  FramedRig() {
    rig.route_sets.at(0) = &routes;
    machine.SetLarge();
    request.cookie = prvsly::admin::CookieOf(rig.OpenSession());
  }

  /**
   * @brief Two GETs of one route at once (`TwoAnswersAtOnce()`).
   * @param target The route.
   * @return The answers to the first and to the second.
   */
  std::array<prvsly::admin::Reply, 2> TwoAtOnce(std::string_view target) {
    request.target = std::string(target);
    return prvsly::admin::TwoAnswersAtOnce(*rig.frame, request, request);
  }
};

void TestTwoScreensAtOnceEachGetTheirOwn() {
  FramedRig rig;
  const std::array<prvsly::admin::Reply, 2> replies = rig.TwoAtOnce("/api/test/screen");
  Check(replies.at(1).status == 200 && replies.at(1).body == FakeMachine::LargeOf(2), kName, "the screen answered in between is its own");
  Check(replies.at(0).status == 200 && replies.at(0).body == FakeMachine::LargeOf(1), kName, "and the one sent around it is still its own, whole");
}

void TestTwoLogsAtOnceEachGetTheirOwn() {
  FramedRig rig;
  const std::array<prvsly::admin::Reply, 2> replies = rig.TwoAtOnce("/api/test/log");
  Check(replies.at(1).status == 200 && replies.at(1).body == FakeMachine::LargeOf(2), kName, "the log answered in between is the log as it was then");
  Check(replies.at(0).status == 200 && replies.at(0).body == FakeMachine::LargeOf(1), kName, "and the one sent around it is still the log as it was at its own request, whole");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestTheScreen();
  TestKeysTheMouseAndTheCard();
  TestRemovingWifi();
  TestTheLog();
  TestEveryBodyLentIsBusy();
  TestTheClaimCodeOnTheScreen();
  TestTwoScreensAtOnceEachGetTheirOwn();
  TestTwoLogsAtOnceEachGetTheirOwn();
  return prvsly::test::Finish();
}
