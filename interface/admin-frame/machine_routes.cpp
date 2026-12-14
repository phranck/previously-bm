/**
 * @file machine_routes.cpp
 * @brief The routes about the machine: see `machine_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/machine_routes.hpp"
#include "core/storage/boot_medium.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathStatus = "/api/status";    ///< `GET`: what the machine says about itself.
constexpr std::string_view kPathReboot = "/api/reboot";    ///< `POST`: restarts the machine once the answer is out.
constexpr std::string_view kKeyModel = "model";            ///< Answered by the status: what the machine is.
constexpr std::string_view kKeyCommit = "commit";          ///< Answered by it: the commit the build was made from.
constexpr std::string_view kKeyTestBuild = "test_build";   ///< Answered by it: whether the build answers the test endpoints.
constexpr std::string_view kKeyBoot = "boot";              ///< Answered by it: the name of the start the machine is in, the page's name for it.


}  // namespace

RouteAccess MachineRoutes::AccessOf(http::Method method, std::string_view path) const {
  if ((method == http::Method::kGet && path == kPathStatus) || (method == http::Method::kPost && path == kPathReboot)) {
    return RouteAccess::kSession;
  }
  return RouteAccess::kNone;
}

void MachineRoutes::Handle(const Request &request, Answer &answer) {
  if (request.head->method == http::Method::kPost) {
    answer.Succeed();
    answer.RequestPower(PowerAction::kRestart);
    return;
  }
  json::Writer &body = answer.Body();
  body.BeginObject();
  WriteStatus(body);
  body.EndObject();
}

void MachineRoutes::WriteStatus(json::Writer &body) const {
  const MachineFacts facts = m_pPlatform->Facts();
  body.Key(kKeyModel);
  body.String(facts.model);
  if (facts.test_build) {
    // The test driver needs the actual mounted medium. CM Lite and USB
    // starts cannot be distinguished from eMMC by the model alone.
    body.Key("emmc_mounted");
    body.Bool(card::mounted_device == card::Device::EmbeddedMmc);
  }
  body.Key(kKeyCommit);
  body.String(facts.commit);
  body.Key(kKeyTestBuild);
  body.Bool(facts.test_build);
  // The platform drew it when it was made (`boot_name.hpp`): `PiPlatform` from the Pi's hardware random number generator, `HostPlatform` from the operating system's.
  body.Key(kKeyBoot);
  json::WriteTextOrNull(body, facts.boot);
  for (const StatusPart *part : m_Parts) {
    part->WriteStatus(body);
  }
}

}  // namespace prvsly::admin
