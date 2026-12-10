/**
 * @file update_choice.cpp
 * @brief Whether the machine looks for new releases on its own: see `update_choice.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/update_choice.hpp"

#include "interface/admin-json/json_reader.hpp"

#include <optional>

namespace prvsly::admin {

namespace {

/// The member that holds the choice: `"automatic"`.
constexpr std::string_view kKeyAutomatic = "automatic";

/// The most values a kept choice is read with: `8`, the object, its key and its value with room to spare. A file with more reads as looking.
constexpr std::size_t kChoiceNodesMax = 8;

}  // namespace

std::optional<bool> ChoiceIn(std::string_view text) {
  json::DocumentOf<kChoiceNodesMax> document;
  if (!document.Parse(text) || document.Root().GetKind() != json::Kind::kObject) {
    return std::nullopt;
  }
  const std::optional<json::Value> automatic = document.Root().Member(kKeyAutomatic);
  if (!automatic) {
    return std::nullopt;
  }
  switch (automatic->GetKind()) {
    case json::Kind::kTrue:
      return true;
    case json::Kind::kFalse:
      return false;
    default:
      return std::nullopt;
  }
}

bool AutomaticIn(std::string_view text) { return ChoiceIn(text).value_or(true); }

}  // namespace prvsly::admin
