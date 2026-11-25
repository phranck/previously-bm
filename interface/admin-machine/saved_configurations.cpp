/**
 * @file saved_configurations.cpp
 * @brief The configurations somebody saved: see `saved_configurations.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/saved_configurations.hpp"

#include "core/settings/config_text.hpp"
#include "core/text/any_case.hpp"
#include "core/text/trim.hpp"
#include "core/text/utf8.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-machine/machine_json.hpp"

#include <algorithm>
#include <memory>

namespace prvsly::admin {

namespace {

/// What the file says about itself.
constexpr std::string_view kVersionKey = "version";
/// The configurations, an array.
constexpr std::string_view kMachinesKey = "machines";
/// A configuration's name, which is its identifier.
constexpr std::string_view kNameKey = "name";
/// What a name may not hold, since the File Viewer's way to it is `/Machines/User/<name>`.
constexpr char kSeparator = '/';
/// The last character below a blank, which a name may not hold.
constexpr char kLastControl = '\x1f';
/// Ends the file, after the JSON, as the Python admin writes it.
constexpr char kLineEnd = '\n';

/// Why a text is no file of saved configurations: no JSON the admin reads.
constexpr std::string_view kNotJson = "is no JSON the admin reads";
/// Why: more bytes than `kSavedFileBytesMax`.
constexpr std::string_view kTooLarge = "is larger than the admin reads";
/// Why: no object with an array `machines`.
constexpr std::string_view kNoList = "holds no list of machines";
/// Why: more configurations than `kSavedMachinesMax`.
constexpr std::string_view kTooMany = "holds more configurations than the admin keeps";
/// Why: an entry with no name.
constexpr std::string_view kNoName = "holds a configuration with no name";

/// The table a file is read into: too large for a stack, so it lives on the heap.
using SavedDocument = json::DocumentOf<kSavedNodesMax>;

/**
 * @brief A refusal of a file.
 * @param detail Why it cannot be read.
 * @return The answer that holds no list.
 */
SavedRead NotReadable(std::string_view detail) { return {.machines = std::nullopt, .detail = detail}; }

/**
 * @brief A posted name, as the Python admin's `(name or "").strip()` reads it.
 * @param name The member, none where it was not posted.
 * @return The string without the blanks around it; empty for anything that is
 *         no string.
 */
std::string NameOf(const std::optional<json::Value> &name) {
  const std::optional<std::string> text = json::TextOf(name);
  return text ? std::string(TrimmedText(*text, kPythonBlanks)) : std::string{};
}

/**
 * @brief Where a posted identifier stands in the list.
 * @param machines The configurations.
 * @param identifier The member, none where it was not posted.
 * @return The place of the configuration of that name; `std::nullopt` for none,
 *         `null`, anything that is no string, and a name nothing has.
 */
std::optional<std::size_t> PlaceOf(std::span<const SavedMachine> machines, const std::optional<json::Value> &identifier) {
  const std::optional<std::string> name = json::TextOf(identifier);
  if (!name) {
    return std::nullopt;
  }
  const auto found = std::ranges::find(machines, *name, &SavedMachine::name);
  return found != machines.end() ? std::optional<std::size_t>{static_cast<std::size_t>(found - machines.begin())} : std::nullopt;
}

/**
 * @brief Whether a name is one a new or renamed configuration may not have.
 * @param name The name, trimmed.
 * @param machines The configurations saved now.
 * @param at The one being written, which does not count against itself; none
 *        where one is added.
 * @return `true` where a catalogue machine's name or identifier, or another
 *         saved configuration's name, is the same in any case.
 */
bool Taken(std::string_view name, std::span<const SavedMachine> machines, std::optional<std::size_t> at) {
  const bool catalogue = std::ranges::any_of(kCatalogue, [name](const CatalogueMachine &entry) {
    return EqualAnyCase(entry.name, name) || EqualAnyCase(entry.identifier, name);
  });
  if (catalogue) {
    return true;
  }
  for (std::size_t place = 0; place < machines.size(); ++place) {
    if (place != at && EqualAnyCase(machines.subspan(place).front().name, name)) {
      return true;
    }
  }
  return false;
}

/**
 * @brief Why a name cannot be used, as the Python admin's `_why_not()`.
 * @param name The name, trimmed.
 * @param machines The configurations saved now.
 * @param at The one being written, none where one is added.
 * @return The reason, or `std::nullopt` where the name can be used.
 */
std::optional<std::string_view> WhyNot(std::string_view name, std::span<const SavedMachine> machines, std::optional<std::size_t> at) {
  if (name.empty()) {
    return kReasonSavedNameNeeded;
  }
  if (CountCodePoints(name) > kLongestName) {
    return kReasonSavedNameTooLong;
  }
  if (name.find(kSeparator) != std::string_view::npos) {
    return kReasonSavedNameHasASeparator;
  }
  if (std::ranges::any_of(name, [](char character) { return static_cast<unsigned char>(character) <= static_cast<unsigned char>(kLastControl); })) {
    return kReasonSavedNameHasAControlCharacter;
  }
  if (Taken(name, machines, at)) {
    return kReasonSavedNameTaken;
  }
  return std::nullopt;
}

/**
 * @brief A change that was refused.
 * @param reason Why.
 * @param name The name the answer names, if any.
 * @return The change, the list not part of it.
 */
SavedChange Refusal(std::string_view reason, std::string name = {}) {
  return {.done = false, .reason = reason, .machines = {}, .name = std::move(name), .was = {}};
}

}  // namespace

SavedRead ParseSaved(std::string_view text) {
  if (text.size() > kSavedFileBytesMax) {
    return NotReadable(kTooLarge);
  }
  const auto document = std::make_unique<SavedDocument>();
  if (!document->Parse(text)) {
    return NotReadable(kNotJson);
  }
  const std::optional<json::Value> entries = document->Root().Member(kMachinesKey);
  if (!entries || entries->GetKind() != json::Kind::kArray) {
    return NotReadable(kNoList);
  }
  if (entries->Size() > kSavedMachinesMax) {
    return NotReadable(kTooMany);
  }
  std::vector<SavedMachine> machines;
  for (std::size_t position = 0; position < entries->Size(); ++position) {
    const std::optional<json::Value> entry = entries->At(position);
    const std::string name = NameOf(entry ? entry->Member(kNameKey) : std::nullopt);
    if (name.empty()) {
      return NotReadable(kNoName);
    }
    machines.push_back({.name = name, .machine = Settle(MachineFromValues(entry))});
  }
  return {.machines = std::move(machines), .detail = {}};
}

std::optional<std::string> SerializeSaved(std::span<const SavedMachine> machines) {
  if (machines.size() > kSavedMachinesMax) {
    return std::nullopt;
  }
  std::string buffer(kSavedFileBytesMax, '\0');
  json::Writer writer(buffer, kSavedIndent);
  writer.BeginObject();
  writer.Key(kVersionKey);
  writer.Integer(kSavedVersion);
  writer.Key(kMachinesKey);
  writer.BeginArray();
  for (const SavedMachine &machine : machines) {
    writer.BeginObject();
    writer.Key(kNameKey);
    writer.String(machine.name);
    WriteValues(writer, machine.machine);
    writer.EndObject();
  }
  writer.EndArray();
  writer.EndObject();
  if (writer.Failed() || writer.Written().size() >= kSavedFileBytesMax) {
    return std::nullopt;
  }
  return std::string(writer.Written()) + kLineEnd;
}

const SavedMachine *FindSaved(std::span<const SavedMachine> machines, std::string_view identifier) {
  const auto found = std::ranges::find(machines, identifier, &SavedMachine::name);
  return found != machines.end() ? &*found : nullptr;
}

SavedChange SaveMachine(std::span<const SavedMachine> machines, const SaveRequest &request) {
  const std::string wanted = NameOf(request.name);
  const std::optional<std::size_t> at = PlaceOf(machines, request.replacing);
  const bool replaces = request.replacing && request.replacing->GetKind() != json::Kind::kNull;
  if (replaces && !at) {
    return Refusal(kReasonSavedNoSuch);
  }
  if (const std::optional<std::string_view> refused = WhyNot(wanted, machines, at)) {
    return Refusal(*refused, *refused == kReasonSavedNameTaken ? wanted : std::string{});
  }
  SavedChange change{.done = true, .reason = kReasonSavedKept, .machines = {machines.begin(), machines.end()}, .name = wanted, .was = {}};
  SavedMachine kept{.name = wanted, .machine = Settle(MachineFromValues(request.configuration))};
  if (at) {
    change.machines.at(*at) = std::move(kept);
  } else {
    change.machines.push_back(std::move(kept));
  }
  return change;
}

SavedChange RenameMachine(std::span<const SavedMachine> machines, const RenameRequest &request) {
  const std::optional<std::size_t> at = PlaceOf(machines, request.machine);
  if (!at) {
    return Refusal(kReasonSavedNoSuch);
  }
  const std::string wanted = NameOf(request.name);
  if (const std::optional<std::string_view> refused = WhyNot(wanted, machines, at)) {
    return Refusal(*refused, *refused == kReasonSavedNameTaken ? wanted : std::string{});
  }
  SavedChange change{.done = true, .reason = kReasonSavedRenamed, .machines = {machines.begin(), machines.end()}, .name = wanted, .was = {}};
  change.was = change.machines.at(*at).name;
  change.machines.at(*at).name = wanted;
  return change;
}

SavedChange RemoveMachine(std::span<const SavedMachine> machines, const std::optional<json::Value> &identifier) {
  const std::optional<std::size_t> at = PlaceOf(machines, identifier);
  if (!at) {
    return Refusal(kReasonSavedNoSuch);
  }
  SavedChange change{.done = true, .reason = kReasonSavedRemoved, .machines = {machines.begin(), machines.end()}, .name = {}, .was = {}};
  change.name = change.machines.at(*at).name;
  change.machines.erase(change.machines.begin() + static_cast<std::ptrdiff_t>(*at));
  return change;
}

}  // namespace prvsly::admin
