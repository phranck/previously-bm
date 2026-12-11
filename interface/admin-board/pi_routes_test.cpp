/**
 * @file pi_routes_test.cpp
 * @brief Tests the routes about the board (`pi_routes.hpp`) through the frame: who may read them, what they answer, and which requests they leave alone.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-board/pi_routes.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::FixedBoard;
using prvsly::admin::NumberIn;
using prvsly::admin::PiRoutes;
using prvsly::admin::Reply;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::SendThrough;
using prvsly::admin::TextOf;
using prvsly::test::Check;

constexpr const char *kName = "pi routes";
constexpr std::string_view kPathPi = "/api/pi";
constexpr std::string_view kPathNotifications = "/api/notifications";
constexpr std::string_view kForeignHost = "evil.example:8810";
constexpr std::int64_t kFixedUptime = 42;  // the uptime a FixedPlatform gives
constexpr std::uint32_t kUnderVoltageNow = 0x1;
constexpr double kHot = 90.0;

/** @brief Puts the board's routes in place of the rig's own. @param rig The rig. @param routes The routes. */
void Use(Rig &rig, PiRoutes &routes) { rig.route_sets.at(0) = &routes; }

void TestTheBoardIsReadWithoutASession() {
  Rig rig;
  rig.Claim("the right password");
  FixedBoard board;
  PiRoutes routes(rig.platform, board);
  Use(rig, routes);
  const Reply pi = SendThrough(rig, RigGet(kPathPi)).reply;
  Check(pi.status == 200 && TextOf(pi.body, "model") == "Test Machine" && TextOf(pi.body, "product") == "Test Product" && TextOf(pi.body, "version") == "1.2.3-test" && NumberIn(pi.body, "uptime_seconds") == kFixedUptime, kName,
        "the board's state is public and tells the product, its version, the machine's model and uptime");
  Check(TextOf(pi.body, "board") == "pi5", kName, "and which board it is");
  const Reply notifications = SendThrough(rig, RigGet(kPathNotifications)).reply;
  Check(notifications.status == 200 && notifications.body == R"({"notifications":[]})", kName, "a quiet board has nothing to say");
}

void TestWhatIsWorthSayingIsSaid() {
  Rig rig;
  FixedBoard board;
  board.SetThrottled(kUnderVoltageNow);
  board.SetTemperature(kHot);
  PiRoutes routes(rig.platform, board);
  Use(rig, routes);
  const Reply notifications = SendThrough(rig, RigGet(kPathNotifications)).reply;
  Check(notifications.status == 200 && notifications.body.find(R"("name":"power")") != std::string::npos && notifications.body.find(R"("name":"temperature")") != std::string::npos, kName,
        "weak power and heat reach the notifications");
}

void TestOnlyAGetIsAnswered() {
  Rig rig;
  rig.Claim("the right password");
  FixedBoard board;
  PiRoutes routes(rig.platform, board);
  Use(rig, routes);
  Check(SendThrough(rig, RigPost(kPathPi)).reply.status == 403, kName, "a POST to the board's state finds no session");
  Check(SendThrough(rig, RigPost(kPathNotifications)).reply.status == 403, kName, "nor does one to the notifications");
  Check(SendThrough(rig, RigGet("/api/pi/nowhere")).reply.status == 404, kName, "a route the set does not have is not answered by it");
  Check(SendThrough(rig, RigGet("/api/pi?x=1")).reply.status == 200, kName, "a query does not change the route");
}

void TestAHostThatIsNotThisMachineIsRefusedBeforeTheBoardIsRead() {
  Rig rig;
  FixedBoard board;
  PiRoutes routes(rig.platform, board);
  Use(rig, routes);
  const Reply refused = SendThrough(rig, RigGet(kPathPi, kForeignHost)).reply;
  Check(refused.status == 421 && TextOf(refused.body, "reason") == prvsly::admin::kReasonAnotherHost, kName, "a name that is not this machine's is refused before the board is read");
}

}  // namespace

int main() {
  TestTheBoardIsReadWithoutASession();
  TestWhatIsWorthSayingIsSaid();
  TestOnlyAGetIsAnswered();
  TestAHostThatIsNotThisMachineIsRefusedBeforeTheBoardIsRead();
  return prvsly::test::Finish();
}
