/**
 * @file cockpit_http.hpp
 * @brief Bounded Cockpit state and conditional actions for the UTCP routes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_COCKPIT_HTTP_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_COCKPIT_HTTP_HPP_

#include "emulator/previous/machine/cockpit.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <algorithm>
#include <limits>

namespace prvsly::admin {
/// Session-only read route.
inline constexpr std::string_view kCockpitPath = "/api/cockpit";
/// Session-only operation route.
inline constexpr std::string_view kCockpitAction = "/api/cockpit/action";

/// Serialize one coherent snapshot without touching the actual menu.
/// @param body Destination.
/// @param state Published snapshot.
inline void WriteCockpit(json::Writer &body, const cockpit::Snapshot &state) {
  const auto &view = state.view;
  body.BeginObject();
  body.Key("revision");
  body.Integer(state.revision);
  body.Key("applied");
  body.Integer(state.applied);
  body.Key("pending");
  body.Bool(state.pending);
  body.Key("remote");
  body.Bool(state.remote);
  body.Key("open");
  body.Bool(view.open);
  body.Key("panel");
  body.String(view.panel);
  body.Key("selection");
  body.String(view.selection);
  body.Key("focus");
  body.String(view.focus);
  body.Key("dialog");
  body.String(view.dialog);
  body.Key("controls");
  body.BeginArray();
  for (const auto label : view.controls) {
    if (!label.empty()) body.String(label);
  }
  body.EndArray();
  body.Key("actions");
  body.BeginArray();
  for (std::size_t i = 0; i < cockpit::names.size(); ++i) {
    if (!state.pending && view.actions.at(i)) body.String(cockpit::names.at(i));
  }
  body.EndArray();
  body.Key("storage");
  body.BeginObject();
  body.Key("state");
  body.String(view.storage.state);
  body.Key("capacity_mib");
  body.Integer(view.storage.capacity);
  body.Key("boot_mib");
  body.Integer(view.storage.boot);
  body.Key("free_mib");
  body.Integer(view.storage.free);
  body.Key("target_mask");
  body.Integer(view.storage.allocated);
  body.Key("confirmed");
  body.Bool(view.storage.confirmed);
  body.EndObject();
  body.Key("preview");
  body.BeginObject();
  body.Key("mode");
  body.String(view.mode);
  body.Key("available");
  body.Bool(view.offered);
  body.Key("used_mib");
  body.Integer(view.used);
  body.Key("remaining_mib");
  body.Integer(view.storage.free - view.used);
  body.Key("disk_mib");
  body.Integer(view.disk);
  body.Key("target_mask");
  body.Integer(view.targets);
  body.EndObject();
  body.EndObject();
}

/// Accept only a revision and a closed-set operation. Never echo input.
/// @param request Authenticated same-origin POST.
/// @param answer Acceptance for processing or a refusal.
inline void PostCockpit(const Request &request, Answer &answer) {
  constexpr std::array<std::string_view, 2> fields{"revision", "action"};
  json::DocumentOf<1 + 2 * fields.size()> document;
  if (!request.head->query.empty() || !document.Parse(request.body) || !document.Root().OnlyMembers(fields)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const auto number = document.Root().Member("revision");
  const auto revision = number ? number->Integer().value_or(0) : 0;
  const auto action = document.Root().Member("action");
  constexpr std::size_t limit = 16;
  std::array<char, limit> buffer{};
  const auto length = action ? action->Text(buffer).value_or(0) : 0;
  const auto found = std::ranges::find(cockpit::names, std::string_view(buffer.data(), length));
  if (revision <= 0 || revision > std::numeric_limits<unsigned>::max() || found == cockpit::names.end()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const auto command = static_cast<cockpit::Action>(found - cockpit::names.begin());
  if (!cockpit::channel.Post(static_cast<unsigned>(revision), command)) {
    answer.Refuse(http::kStatusConflict, "cockpit.action-unavailable");
    return;
  }
  answer.Succeed();
}
} // namespace prvsly::admin
#endif
