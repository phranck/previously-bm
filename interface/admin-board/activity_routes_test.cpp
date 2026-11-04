/**
 * @file activity_routes_test.cpp
 * @brief Tests the routes Activity Monitor reads (`activity_routes.hpp`) through the frame: the answer, the load that is kept without a request, and who may open how many streams.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/activity_routes.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::ActivityRoutes;
using prvsly::admin::CoreTime;
using prvsly::admin::EventStream;
using prvsly::admin::FixedBoard;
using prvsly::admin::kEventBytesMax;
using prvsly::admin::kLoadSampleSeconds;
using prvsly::admin::kReasonAnotherHost;
using prvsly::admin::kReasonAnotherOrigin;
using prvsly::admin::kReasonTooManyStreams;
using prvsly::admin::kRigNow;
using prvsly::admin::kRigOwnPage;
using prvsly::admin::kStreamsInAll;
using prvsly::admin::kStreamsPerSource;
using prvsly::admin::Reply;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::SourceAddress;
using prvsly::admin::TextOf;
using prvsly::test::Check;

constexpr const char *kName = "activity routes";
constexpr std::string_view kPathActivity = "/api/activity";
constexpr std::string_view kPathStream = "/api/activity/stream";
constexpr std::string_view kForeignHost = "evil.example:8810";
constexpr std::string_view kForeignPage = "http://evil.example:8810";
constexpr SourceAddress kFirstSource = 0x0a000001;
constexpr SourceAddress kSecondSource = 0x0a000002;
constexpr SourceAddress kThirdSource = 0x0a000003;

/** @brief The rig with the activity routes in place of the rig's own. */
struct Setup {
  Rig rig;                  ///< The frame and everything behind it.
  FixedBoard board;         ///< The board.
  ActivityRoutes routes;    ///< The routes under test.

  /** @brief A setup whose frame asks the activity routes first. */
  Setup() : routes(rig.platform, board) { rig.route_sets.at(0) = &routes; }

  /** @brief Sets the one core's times. @param busy_seconds The busy seconds. @param total_seconds The total seconds. */
  void SetCore(double busy_seconds, double total_seconds) {
    const std::array<CoreTime, 1> cores{{{.busy_seconds = busy_seconds, .total_seconds = total_seconds}}};
    board.SetCores(cores);
  }
};

/**
 * @brief Opens a stream.
 * @param setup The setup.
 * @param source Where the request comes from.
 * @param origin The `Origin` header; none if empty, which is the default.
 * @return What came back.
 */
RigSent OpenStream(Setup &setup, SourceAddress source, std::string_view origin = {}) {
  RigRequest request = RigGet(kPathStream, prvsly::admin::kRigHost, origin);
  request.source = source;
  return SendThrough(setup.rig, request);
}

void TestEverythingActivityMonitorDrawsIsAnswered() {
  Setup setup;
  setup.SetCore(0, 100);
  const Reply first = SendThrough(setup.rig, RigGet(kPathActivity)).reply;
  Check(first.status == 200 && TextOf(first.body, "model") == "Test Machine" && TextOf(first.body, "board") == "pi5", kName, "the answer is public and tells the model and the board");
  Check(first.body.find(R"("memory":{"total_mb":8192,"available_mb":7000})") != std::string::npos && first.body.find(R"("emulator":null)") != std::string::npos, kName,
        "and the memory, and no emulator while none runs");
  Check(first.body.find(R"("load":null)") != std::string::npos && first.body.ends_with(R"("cores":null})"), kName, "before the load and the cores have been read twice they are gaps");
  setup.SetCore(50, 200);
  const Reply second = SendThrough(setup.rig, RigGet(kPathActivity)).reply;
  Check(second.body.ends_with(R"("cores":[50.0]})"), kName, "the next answer has the share since the last one, for the one core there is");
}

void TestTheLoadIsKeptWithoutARequest() {
  Setup setup;
  setup.SetCore(0, 100);
  setup.routes.Tick(kRigNow);
  setup.SetCore(100, 200);
  setup.routes.Tick(kRigNow + kLoadSampleSeconds);
  const Reply reply = SendThrough(setup.rig, RigGet(kPathActivity)).reply;
  Check(reply.body.find(R"("load":{"one":)") != std::string::npos && reply.body.find(R"("cores":1})") != std::string::npos, kName,
        "the load is read at every step of the server, so a request after two of them has one");
}

void TestOnlyAGetOfTheTwoRoutesIsAnswered() {
  Setup setup;
  setup.rig.Claim("the right password");
  Check(SendThrough(setup.rig, RigPost(kPathActivity)).reply.status == 403, kName, "a POST to the answer finds no session");
  Check(SendThrough(setup.rig, RigPost(kPathStream)).reply.status == 403, kName, "nor does one to the stream");
  Check(SendThrough(setup.rig, RigGet("/api/activity/nowhere")).reply.status == 404, kName, "a route the set does not have is not answered by it");
  const Reply foreign = SendThrough(setup.rig, RigGet(kPathActivity, kForeignHost)).reply;
  Check(foreign.status == 421 && TextOf(foreign.body, "reason") == kReasonAnotherHost, kName, "a name that is not this machine's is refused before the board is read");
}

void TestTheStreamIsOpenedWithoutASession() {
  Setup setup;
  setup.rig.Claim("the right password");
  const RigSent opened = OpenStream(setup, kFirstSource);
  Check(opened.stream != nullptr && opened.reply.status == 200 && opened.reply.HeadHas("Content-Type: text/event-stream") && opened.reply.closing, kName,
        "the stream is public and answers with event-stream, ending with the connection");
  std::array<char, kEventBytesMax> out{};
  const std::size_t size = opened.stream->Next(kRigNow, out);
  Check(std::string_view(out.data(), size).starts_with("event: rest\ndata: {"), kName, "and its first event is the rest");
}

void TestAPageOfAnotherOriginIsRefused() {
  Setup setup;
  const RigSent foreign = OpenStream(setup, kFirstSource, kForeignPage);
  Check(foreign.stream == nullptr && foreign.reply.status == 403 && TextOf(foreign.reply.body, "reason") == kReasonAnotherOrigin, kName,
        "a stream that a page of another origin asks for is refused");
  Check(OpenStream(setup, kFirstSource, kRigOwnPage).stream != nullptr, kName, "one the machine's own page asks for is opened");
  Check(OpenStream(setup, kFirstSource).stream != nullptr, kName, "and so is one that says nothing about its page, as a browser may for a request to its own origin");
  Check(OpenStream(setup, kFirstSource, "null").stream == nullptr, kName, "but one from an origin that is `null` is refused");
}

void TestASourceHoldsFourStreams() {
  Setup setup;
  for (std::size_t held = 0; held < kStreamsPerSource; ++held) {
    Check(OpenStream(setup, kFirstSource).stream != nullptr, kName, "a source may open as many streams as it is allowed");
  }
  const RigSent refused = OpenStream(setup, kFirstSource);
  Check(refused.stream == nullptr && refused.reply.status == 503 && TextOf(refused.reply.body, "reason") == kReasonTooManyStreams, kName, "and no more, which is answered 503");
  Check(OpenStream(setup, kSecondSource).stream != nullptr, kName, "another source is not held back by it");
}

void TestTheAdminHoldsEightStreamsInAll() {
  Setup setup;
  std::vector<EventStream *> open;
  for (std::size_t held = 0; held < kStreamsInAll; ++held) {
    const SourceAddress source = held < kStreamsPerSource ? kFirstSource : kSecondSource;
    open.push_back(OpenStream(setup, source).stream);
    Check(open.back() != nullptr, kName, "streams from two sources fill the admin's places");
  }
  const RigSent refused = OpenStream(setup, kThirdSource);
  Check(refused.stream == nullptr && refused.reply.status == 503, kName, "a third source finds none left");
  open.front()->Ended();
  Check(OpenStream(setup, kThirdSource).stream != nullptr, kName, "and a place that is given back is taken by the next one that asks");
}

}  // namespace

int main() {
  TestEverythingActivityMonitorDrawsIsAnswered();
  TestTheLoadIsKeptWithoutARequest();
  TestOnlyAGetOfTheTwoRoutesIsAnswered();
  TestTheStreamIsOpenedWithoutASession();
  TestAPageOfAnotherOriginIsRefused();
  TestASourceHoldsFourStreams();
  TestTheAdminHoldsEightStreamsInAll();
  return prvsly::test::Finish();
}
