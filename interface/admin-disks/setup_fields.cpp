/**
 * @file setup_fields.cpp
 * @brief What `GET /api/setup` answers: see `setup_fields.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/setup_fields.hpp"

#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-frame/installed_systems.hpp"

#include <cstdint>
#include <optional>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeySystems = "systems";        ///< Every system there is.
constexpr std::string_view kKeyIdentifier = "identifier";  ///< A system's identifier.
constexpr std::string_view kKeyName = "name";              ///< Its name.
constexpr std::string_view kKeySize = "size";              ///< Its archive's bytes.
constexpr std::string_view kKeyUnpacked = "unpacked";      ///< What its disk takes on the card.
constexpr std::string_view kKeyHere = "here";              ///< Whether its disk is on the card; for the emulator, whether it is there.
constexpr std::string_view kKeyBooting = "booting";        ///< Whether the machine boots its disk.
constexpr std::string_view kKeyDefault = "default";        ///< The system a new machine boots.
constexpr std::string_view kKeyEmulator = "emulator";      ///< The emulator.
constexpr std::string_view kKeyVersion = "version";        ///< Its version.
constexpr std::string_view kKeyNewest = "newest";          ///< The newest there is to install, which on the device is none.
constexpr std::string_view kKeyNewer = "newer";            ///< Whether that is newer, which on the device is never.
constexpr std::string_view kKeyNeeds = "needs";            ///< What has to be free for a system.
constexpr std::string_view kKeyRoom = "room";              ///< What is free, or `null`.
constexpr std::string_view kKeyProgress = "progress";      ///< The copy's record, or `null`.

}  // namespace

void WriteSetupFields(json::Writer &out, DiskStore &store, const Slots &slots, const CopyJob &job, std::string_view version, next::CardFolder &scratch,
                      const Capabilities &capabilities) {
  const std::string_view booting = BootingImage(slots);
  out.Key(kKeySystems);
  out.BeginArray();
  for (const KnownSystem &system : kKnownSystems) {
    const std::optional<TextLine> disk = DiskOf(store, system, scratch);
    out.BeginObject();
    out.Key(kKeyIdentifier);
    out.String(system.identifier);
    out.Key(kKeyName);
    out.String(system.name);
    out.Key(kKeySize);
    out.Integer(static_cast<std::int64_t>(system.archive_bytes));
    out.Key(kKeyUnpacked);
    out.Integer(static_cast<std::int64_t>(kUnpackedBytes));
    out.Key(kKeyHere);
    out.Bool(disk.has_value());
    out.Key(kKeyBooting);
    out.Bool(disk && !booting.empty() && disk->View() == booting);
    out.EndObject();
  }
  out.EndArray();
  out.Key(kKeyDefault);
  out.String(kDefaultSystem);
  out.Key(kKeyEmulator);
  out.BeginObject();
  out.Key(kKeyHere);
  out.Bool(kEmulatorInstalled);
  out.Key(kKeyVersion);
  out.String(version);
  out.Key(kKeyNewest);
  out.Null();
  out.Key(kKeyNewer);
  out.Bool(false);
  out.EndObject();
  out.Key(kKeyNeeds);
  out.Integer(static_cast<std::int64_t>(kRoomBytes));
  out.Key(kKeyRoom);
  if (const std::optional<std::uint64_t> room = store.FreeBytes()) {
    out.Integer(static_cast<std::int64_t>(*room));
  } else {
    out.Null();
  }
  out.Key(kKeyProgress);
  if (job.State() == CopyState::kNone) {
    out.Null();
  } else {
    job.WriteRecord(out);
  }
  capabilities.WriteMember(out);
}

}  // namespace prvsly::admin
