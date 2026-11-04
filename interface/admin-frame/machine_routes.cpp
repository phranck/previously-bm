/**
 * @file machine_routes.cpp
 * @brief The routes about the machine: see `machine_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/machine_routes.hpp"

#include "interface/admin-frame/reasons.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathStatus = "/api/status";    ///< `GET`: what the machine says about itself.
constexpr std::string_view kPathReboot = "/api/reboot";    ///< `POST`: restarts the machine once the answer is out.
constexpr std::string_view kPathUpdate = "/api/update";    ///< `GET`: the build that runs and the newest release, which the Raspberry Pi window reads; a `?check=1` changes nothing.
constexpr std::string_view kPathUpdates = "/api/updates";  ///< `GET`: whether the machine looks for updates on its own, which Preferences reads.
constexpr std::string_view kKeyModel = "model";            ///< Answered by the status: what the machine is.
constexpr std::string_view kKeyCommit = "commit";          ///< Answered by it: the commit the build was made from.
constexpr std::string_view kKeyTestBuild = "test_build";   ///< Answered by it: whether the build answers the test endpoints.
constexpr std::string_view kKeyBoot = "boot";              ///< Answered by it: the name of the start the machine is in, the page's name for it.
constexpr std::string_view kKeyInstalled = "installed";    ///< Answered by the update: the build that runs, its commit, or `null` where the platform names none.
constexpr std::string_view kKeyPublished = "published";    ///< Answered by it: the newest release, always `null` since the machine has no source.
constexpr std::string_view kKeyNewer = "newer";            ///< Answered by it: whether that release is newer than the build that runs, always `kNothingNewer`.
constexpr std::string_view kKeyProgress = "progress";      ///< Answered by it: how a replacement is getting on, always `null` since none can start.
constexpr std::string_view kKeyAutomatic = "automatic";    ///< Answered by the updates: whether the machine looks on its own, always `kLooksOnItsOwn`.

/// What the update answers as `newer`: `false`, since no release is known that could be newer than the build that runs.
constexpr bool kNothingNewer = false;

/// What the updates answer as `automatic`: `false`, since the machine has nowhere to look.
constexpr bool kLooksOnItsOwn = false;

/**
 * @brief Writes a text, or `null` where it is empty.
 * @param body The writer, after a key.
 * @param text The text; empty for `null`.
 */
void TextOrNull(json::Writer &body, std::string_view text) {
  if (text.empty()) {
    body.Null();
  } else {
    body.String(text);
  }
}

}  // namespace

RouteAccess MachineRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool reading = method == http::Method::kGet && (path == kPathStatus || path == kPathUpdate || path == kPathUpdates);
  if (reading || (method == http::Method::kPost && path == kPathReboot)) {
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
  if (request.head->path == kPathUpdate) {
    WriteUpdate(body);
  } else if (request.head->path == kPathUpdates) {
    body.Key(kKeyAutomatic);
    body.Bool(kLooksOnItsOwn);
    body.Key(kAnswerKeyReason);
    body.String(kReasonUpdateNoSource);
  } else {
    WriteStatus(body);
  }
  body.EndObject();
}

void MachineRoutes::WriteStatus(json::Writer &body) const {
  const MachineFacts facts = m_pPlatform->Facts();
  body.Key(kKeyModel);
  body.String(facts.model);
  body.Key(kKeyCommit);
  body.String(facts.commit);
  body.Key(kKeyTestBuild);
  body.Bool(facts.test_build);
  // The platform drew it when it was made (`boot_name.hpp`): `PiPlatform` from the Pi's hardware random number generator, `HostPlatform` from the operating system's.
  body.Key(kKeyBoot);
  TextOrNull(body, facts.boot);
  for (const StatusPart *part : m_Parts) {
    part->WriteStatus(body);
  }
}

void MachineRoutes::WriteUpdate(json::Writer &body) const {
  // The members are the Python admin's `_update()` where no release is known, so `update.js` draws the window as it does there.
  body.Key(kKeyInstalled);
  TextOrNull(body, m_pPlatform->Facts().commit);
  body.Key(kKeyPublished);
  body.Null();
  body.Key(kKeyNewer);
  body.Bool(kNothingNewer);
  body.Key(kKeyProgress);
  body.Null();
  body.Key(kAnswerKeyReason);
  body.String(kReasonUpdateNoSource);
}

}  // namespace prvsly::admin
