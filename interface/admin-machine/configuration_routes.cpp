/**
 * @file configuration_routes.cpp
 * @brief The routes of the machine's configuration: see `configuration_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/configuration_routes.hpp"

#include "core/memory/span_at.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_editor.hpp"
#include "interface/admin-machine/machine_json.hpp"
#include "interface/admin-machine/machine_settings.hpp"
#include "interface/admin-machine/previous_config.hpp"
#include "interface/admin-machine/saved_configurations.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathSettled = "/api/machine/settled";  ///< `GET`: what a draft settles into.
constexpr std::string_view kPathFiles = "/api/files";              ///< `GET`: the File Viewer's tree.
constexpr std::string_view kPathMachine = "/api/machine";          ///< `POST`: writes a machine into `previous.cfg`.
constexpr std::string_view kPathSave = "/api/machine/save";        ///< `POST`: keeps a configuration under a name.
constexpr std::string_view kPathRename = "/api/machine/rename";    ///< `POST`: gives a saved configuration another name.
constexpr std::string_view kPathRemove = "/api/machine/remove";    ///< `POST`: takes a saved configuration away.

/// What an empty request body reads as: an object with no members, as the Python admin's `_sent()` answers `{}` for it.
constexpr std::string_view kEmptyObject = "{}";

// The query parameters of `GET /api/machine/settled`, the Python admin's names.
constexpr std::string_view kQueryKind = "kind";              ///< The machine type, as a number.
constexpr std::string_view kQueryTurbo = "turbo";            ///< Whether a turbo board is seated, a flag.
constexpr std::string_view kQueryColour = "colour";          ///< Whether the color board is seated, a flag.
constexpr std::string_view kQueryDimensions = "dimensions";  ///< Each NeXTdimension board's memory, comma separated.
constexpr std::string_view kQueryMhz = "mhz";                ///< The clock in megahertz.
constexpr std::string_view kQueryMemory = "memory";          ///< The total of memory in megabytes.
constexpr std::string_view kQueryBanks = "banks";            ///< The four banks, comma separated.
constexpr std::string_view kQueryDsp = "dsp";                ///< The DSP's name.
constexpr std::string_view kQueryDspMemory = "dsp_memory";   ///< The DSP's memory in kilobytes.
constexpr std::string_view kQueryFloppy = "floppy";          ///< Whether it has a floppy drive, a flag.
constexpr std::string_view kQueryOptical = "optical";        ///< Whether it has a magneto-optical drive, a flag.
constexpr std::string_view kQueryEthernet = "ethernet";      ///< Whether it is on the network, a flag.
constexpr std::string_view kQuerySocket = "socket";          ///< The ethernet socket's name.
constexpr std::string_view kQueryPrinter = "printer";        ///< Whether the printer port is in use, a flag.
/// The value of a flag that is on: `"1"`. Any other value, and none, is off, as the Python admin reads it.
constexpr std::string_view kFlagOn = "1";

// The members of the answers.
constexpr std::string_view kKeyConfiguration = "configuration";  ///< A machine's values; in the status, what `previous.cfg` describes, or `null`; in its `ready`, whether it reads as a configuration.
constexpr std::string_view kKeyMachine = "machine";              ///< In the settled answer the description; in a request and an answer about a machine chosen, its identifier or name.
constexpr std::string_view kKeyOffers = "offers";                ///< What may be chosen beside a machine.
constexpr std::string_view kKeyError = "error";                  ///< Why the status has no configuration.
constexpr std::string_view kKeyDisk = "disk";                    ///< The disk the machine boots, or `null`.
constexpr std::string_view kKeyCatalogue = "catalogue";          ///< Which configuration `previous.cfg` holds exactly, or `null`.
constexpr std::string_view kKeyName = "name";                    ///< A name: in a request the one given, in an answer the one kept, taken or removed, and a folder's or an entry's.
constexpr std::string_view kKeyWas = "was";                      ///< The name a renamed configuration had.
constexpr std::string_view kKeyMost = "most";                    ///< The most characters a name may have.
constexpr std::string_view kKeyAsked = "asked";                  ///< What a request named, handed back.
constexpr std::string_view kKeyDetail = "detail";                ///< Why a file could not be read or written.
constexpr std::string_view kKeyLines = "lines";                  ///< How many lines of `previous.cfg` changed.
constexpr std::string_view kKeyReplacing = "replacing";          ///< In a request to save, the saved configuration it takes the place of.

// The status's `file` and `ready`, the Python admin's `config.file_state()` and `Handler._ready()`, under the names the page reads (`answers.d.ts`).
constexpr std::string_view kKeyFile = "file";                                  ///< What `previous.cfg` says about itself.
constexpr std::string_view kKeyChangedAt = "changed_at";                       ///< In `file`: when it was last written, seconds since 1970 UTC, or `null`.
constexpr std::string_view kKeyNewerThanTheMachine = "newer_than_the_machine";  ///< In `file`: whether it was written after the running emulator read it.
constexpr std::string_view kKeyWrittenByUs = "written_by_us";                  ///< In `file`: whether it is still the one the admin wrote last.
constexpr std::string_view kKeyReady = "ready";                                ///< Whether the machine has been set up, and what is missing.
constexpr std::string_view kKeyEmulator = "emulator";                          ///< In `ready`: whether the emulator is on the machine.
constexpr std::string_view kKeySystem = "system";                              ///< In `ready`: whether a system's disk is on it.
constexpr std::string_view kKeySetUp = "set_up";                               ///< In `ready`: all three together.

// The tree, as the Python admin's `files.tree()` writes it.
constexpr std::string_view kKeyIcon = "icon";          ///< A folder's icon.
constexpr std::string_view kKeyPath = "path";          ///< Where a folder or an entry is.
constexpr std::string_view kKeyKind = "kind";          ///< What sort of thing a folder or an entry is.
constexpr std::string_view kKeyWritable = "writable";  ///< Whether a folder's entries may be changed.
constexpr std::string_view kKeyEntries = "entries";    ///< What a folder holds.
constexpr std::string_view kKeyId = "id";              ///< An entry's identifier.
constexpr std::string_view kKeySet = "set";            ///< Which set a machine belongs to.
constexpr std::string_view kKindFolder = "folder";     ///< The `kind` of a folder.
constexpr std::string_view kKindMachine = "machine";   ///< The `kind` of a machine, written over its machine type.
constexpr std::string_view kRootName = "Previously";   ///< The root's name, Python's `ROOT`.
constexpr std::string_view kRootPath = "/";            ///< The root's path.
constexpr std::string_view kHomeIcon = "home";         ///< The root's icon, Python's `HOME_ICON`.
constexpr std::string_view kFolderIcon = "folder";     ///< Every other folder's icon, Python's `FOLDER_ICON`.
constexpr std::string_view kMachinesName = "Machines";           ///< The folder of the machines.
constexpr std::string_view kMachinesPath = "/Machines";          ///< Its path.
constexpr std::string_view kSystemName = "System";               ///< The folder of the catalogue's machines, which cannot be changed.
constexpr std::string_view kSystemPath = "/Machines/System";     ///< Its path.
constexpr std::string_view kUserName = "User";                   ///< The folder of the saved configurations.
constexpr std::string_view kUserPath = "/Machines/User";         ///< Its path.
constexpr std::string_view kSetSystem = "system";                ///< The `set` of a machine in System, Python's `SYSTEM`.
constexpr std::string_view kSetUser = "user";                    ///< The `set` of one in User, Python's `USER`.
constexpr std::string_view kPathSeparator = "/";                 ///< Between a folder's path and an entry's identifier.

/** @brief The saved configurations as the store holds them, or why they cannot be read. */
struct SavedList {
  std::optional<std::vector<SavedMachine>> machines{};  ///< The configurations, none where the file is absent; `std::nullopt` where it cannot be read.
  std::string_view detail{};                             ///< Why it cannot be read; empty where it reads.
};

/**
 * @brief The saved configurations of a text the store read.
 * @param outcome What the read found.
 * @param text The text, where it was found.
 * @return The configurations: none for an absent file, `kDetailCannotRead` for one that failed, and what `ParseSaved()` makes of a text.
 */
SavedList SavedOf(ReadOutcome outcome, std::string_view text) {
  switch (outcome) {
    case ReadOutcome::kAbsent:
      return {.machines = std::vector<SavedMachine>{}, .detail = {}};
    case ReadOutcome::kFailed:
      return {.machines = std::nullopt, .detail = kDetailCannotRead};
    case ReadOutcome::kFound:
      break;
  }
  SavedRead read = ParseSaved(text);
  return {.machines = std::move(read.machines), .detail = read.detail};
}

/**
 * @brief Reads the saved configurations.
 * @param store The store.
 * @return As `SavedOf()`.
 */
SavedList ReadSaved(MachineStore &store) {
  std::string text;
  const ReadOutcome outcome = store.Read(StoredFile::kSavedMachines, text);
  return SavedOf(outcome, text);
}

/**
 * @brief A value of the query as the Python admin's `parse_qs()` gives it.
 * @param query The query.
 * @param key The parameter.
 * @return The value decoded; `std::nullopt` where the parameter is not there or empty, which `parse_qs()` leaves out. A parameter sent twice counts the first time.
 */
std::optional<std::string> Chosen(std::string_view query, std::string_view key) {
  const std::optional<std::string_view> value = http::QueryValue(query, key);
  if (!value || value->empty()) {
    return std::nullopt;
  }
  return http::FormDecoded(*value);
}

/**
 * @brief A text as a view, or none.
 * @param text The text; it outlives the view.
 * @return A view of it, or `std::nullopt` for none.
 */
std::optional<std::string_view> ViewOf(const std::optional<std::string> &text) { return text ? std::optional<std::string_view>{*text} : std::nullopt; }

/**
 * @brief Writes a value a request sent, handed back as the Python admin hands it back.
 *
 * `null`, `true`, `false`, a whole number and a string come back as they
 * were sent, and none as `null`. An array, an object and a number with a
 * fraction or an exponent come back as `null`, since a name or an
 * identifier is none of them.
 *
 * @param writer A writer at a value's place.
 * @param value What the request sent, none for nothing.
 */
void WriteAsked(json::Writer &writer, const std::optional<json::Value> &value) {
  if (!value) {
    writer.Null();
    return;
  }
  const json::Kind kind = value->GetKind();
  if (kind == json::Kind::kTrue || kind == json::Kind::kFalse) {
    writer.Bool(kind == json::Kind::kTrue);
    return;
  }
  if (const std::optional<std::int64_t> number = value->Integer()) {
    writer.Integer(*number);
    return;
  }
  if (const std::optional<std::string> text = TextOf(value)) {
    writer.String(*text);
    return;
  }
  writer.Null();
}

/**
 * @brief Opens an outcome's answer: its status, `ok` and `reason`.
 *
 * The caller writes the values the reason carries and closes the object.
 *
 * @param answer The answer.
 * @param done Whether the request worked: `200` and `true`, or `409` and `false`.
 * @param reason One of the names in `reasons.hpp`.
 * @return The answer's body, the object open.
 */
json::Writer &OpenOutcome(Answer &answer, bool done, std::string_view reason) {
  answer.SetStatus(done ? http::kStatusOk : http::kStatusConflict);
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kAnswerKeyOk);
  body.Bool(done);
  body.Key(kAnswerKeyReason);
  body.String(reason);
  return body;
}

/** @brief A refused outcome that names what failed, such as the file's error text. */
struct DetailedOutcome {
  std::string_view reason{};  ///< One of the names in `reasons.hpp`; empty by default.
  std::string_view detail{};  ///< What failed, in English; empty by default.
};

/**
 * @brief Writes a refused outcome whose one value is what failed, and closes it.
 * @param answer The answer.
 * @param outcome The reason and what failed.
 */
void AnswerDetail(Answer &answer, const DetailedOutcome &outcome) {
  json::Writer &body = OpenOutcome(answer, false, outcome.reason);
  body.Key(kKeyDetail);
  body.String(outcome.detail);
  body.EndObject();
}

/**
 * @brief Writes the values a change of the saved configurations carries, as `answers.d.ts` names them.
 * @param body The outcome's object, open.
 * @param change The change.
 * @param asked What the request named, handed back for `kReasonSavedNoSuch`.
 */
void WriteSavedValues(json::Writer &body, const SavedChange &change, const std::optional<json::Value> &asked) {
  if (change.reason == kReasonSavedKept || change.reason == kReasonSavedNameTaken || change.reason == kReasonSavedRemoved || change.reason == kReasonSavedRenamed) {
    body.Key(kKeyName);
    body.String(change.name);
  }
  if (change.reason == kReasonSavedRenamed) {
    body.Key(kKeyWas);
    body.String(change.was);
  } else if (change.reason == kReasonSavedNameTooLong) {
    body.Key(kKeyMost);
    body.Integer(static_cast<std::int64_t>(kLongestName));
  } else if (change.reason == kReasonSavedNoSuch) {
    body.Key(kKeyAsked);
    WriteAsked(body, asked);
  }
}

/** @brief The members a folder of the tree is named by, before its entries. */
struct FolderHead {
  std::string_view name{};  ///< The folder's name as the viewer shows it; empty by default.
  std::string_view icon{};  ///< The name of its picture; empty by default.
  std::string_view path{};  ///< Its path from the root; empty by default.
};

/**
 * @brief Writes a folder's members up to its entries, and opens them.
 * @param writer A writer at a value's place.
 * @param head The folder's name, icon and path.
 * @param writable Whether its entries may be changed.
 */
void OpenFolder(json::Writer &writer, const FolderHead &head, bool writable) {
  writer.BeginObject();
  writer.Key(kKeyName);
  writer.String(head.name);
  writer.Key(kKeyIcon);
  writer.String(head.icon);
  writer.Key(kKeyPath);
  writer.String(head.path);
  writer.Key(kKeyKind);
  writer.String(kKindFolder);
  writer.Key(kKeyWritable);
  writer.Bool(writable);
  writer.Key(kKeyEntries);
  writer.BeginArray();
}

/**
 * @brief Closes a folder `OpenFolder()` opened.
 * @param writer The writer.
 */
void CloseFolder(json::Writer &writer) {
  writer.EndArray();
  writer.EndObject();
}

/** @brief One machine as an entry of the tree. */
struct Entry {
  std::string_view identifier{};  ///< What it is named by; empty by default.
  std::string_view name{};        ///< What a person reads; empty by default.
  std::string_view folder{};      ///< The path of the folder it sits in; empty by default.
  std::string_view set{};         ///< `kSetSystem` or `kSetUser`; empty by default.
};

/**
 * @brief Writes a machine as an entry, as the Python admin's `files._machine()`.
 * @param writer A writer at a value's place.
 * @param machine The machine.
 * @param entry Where it is and what it is called.
 */
void WriteEntry(json::Writer &writer, const SettledMachine &machine, const Entry &entry) {
  writer.BeginObject();
  WriteDescriptionAs(writer, Describe(SettingsOf(machine)), kKindMachine);
  writer.Key(kKeyId);
  writer.String(entry.identifier);
  writer.Key(kKeyName);
  writer.String(entry.name);
  writer.Key(kKeyPath);
  writer.String(std::string(entry.folder) + std::string(kPathSeparator) + std::string(entry.identifier));
  writer.Key(kKeySet);
  writer.String(entry.set);
  writer.Key(kKeyConfiguration);
  writer.BeginObject();
  WriteValues(writer, machine);
  writer.EndObject();
  writer.EndObject();
}

/**
 * @brief Writes the tree: the root, holding the parts' folders and then Machines, holding System and, where there is a saved configuration, User.
 * @param writer A writer at a value's place.
 * @param saved The saved configurations; none where they cannot be read.
 * @param folders The parts whose folders come before Machines, in order; none for Machines alone.
 */
void WriteTree(json::Writer &writer, std::span<const SavedMachine> saved, std::span<FolderPart *const> folders) {
  OpenFolder(writer, {kRootName, kHomeIcon, kRootPath}, true);
  for (FolderPart *part : folders) {
    part->WriteFolders(writer);
  }
  OpenFolder(writer, {kMachinesName, kFolderIcon, kMachinesPath}, true);
  OpenFolder(writer, {kSystemName, kFolderIcon, kSystemPath}, false);
  for (const CatalogueMachine &machine : kCatalogue) {
    WriteEntry(writer, Settle(machine.machine), {.identifier = machine.identifier, .name = machine.name, .folder = kSystemPath, .set = kSetSystem});
  }
  CloseFolder(writer);
  if (!saved.empty()) {
    OpenFolder(writer, {kUserName, kFolderIcon, kUserPath}, true);
    for (const SavedMachine &machine : saved) {
      WriteEntry(writer, machine.machine, {.identifier = machine.name, .name = machine.name, .folder = kUserPath, .set = kSetUser});
    }
    CloseFolder(writer);
  }
  CloseFolder(writer);
  CloseFolder(writer);
}

/**
 * @brief Writes what `previous.cfg` says the machine is set to, as `ConfigurationRoutes::WriteStatus()` describes it.
 * @param body The object, open.
 * @param store The store.
 * @return `true` if the file reads as a configuration, which the status's `ready` answers as `configuration`; `false` where `configuration` is `null`.
 */
bool WriteConfiguration(json::Writer &body, MachineStore &store) {
  std::string text;
  body.Key(kKeyConfiguration);
  if (store.Read(StoredFile::kEmulatorConfig, text) != ReadOutcome::kFound) {
    body.Null();
    body.Key(kKeyError);
    body.String(kDetailNoSuchFile);
    return false;
  }
  const ConfigRead read = ParseConfig(text);
  if (!read.settings) {
    body.Null();
    body.Key(kKeyError);
    body.String(ConfigProblemText(read.problem));
    return false;
  }
  // The eleven first, so a saved configuration that holds the same values as
  // one of them is named as that one, as the Python admin's `_choices()`.
  const SavedList saved = ReadSaved(store);
  std::vector<SettledMachine> machines;
  std::vector<std::string_view> names;
  for (const CatalogueMachine &machine : kCatalogue) {
    machines.push_back(Settle(machine.machine));
    names.push_back(machine.identifier);
  }
  if (saved.machines) {
    for (const SavedMachine &machine : *saved.machines) {
      machines.push_back(machine.machine);
      names.push_back(machine.name);
    }
  }
  const FileDescription description = DescribeFile(*read.settings);
  const std::optional<std::size_t> match = MatchFile(*read.settings, machines);
  body.BeginObject();
  WriteDescription(body, description.machine);
  body.Key(kKeyDisk);
  if (description.disk) {
    body.String(*description.disk);
  } else {
    body.Null();
  }
  body.Key(kKeyCatalogue);
  if (match) {
    body.String(At(std::span<const std::string_view>{names}, *match));
  } else {
    body.Null();
  }
  body.EndObject();
  return true;
}

/**
 * @brief Writes `file`, what `previous.cfg` says about itself, as `ConfigurationRoutes::WriteStatus()` describes it.
 * @param body The status object, open.
 * @param store The store.
 */
void WriteFile(json::Writer &body, MachineStore &store) {
  body.Key(kKeyFile);
  body.BeginObject();
  // The card's own time of the file's last write (`CardMachineStore::ChangedAt()`, from FAT's modified time).
  body.Key(kKeyChangedAt);
  if (const std::optional<std::int64_t> changed_at = store.ChangedAt(StoredFile::kEmulatorConfig)) {
    body.Integer(*changed_at);
  } else {
    body.Null();
  }
  // No source on the device. Previous reads `previous.cfg` once, when the kernel starts it
  // (`RunPrevious()` in `emulator/previous/machine/previous_run.cpp`), and nothing records when it last read or saved the file.
  body.Key(kKeyNewerThanTheMachine);
  body.Null();
  // No source on the device either. The F12 menu (`machine::WriteNextSettings()` from `interface/f12/front/menu_front.cpp`) and the disk routes' requests (`emulator/previous/machine/requests.cpp`)
  // write the file through Previous's one `Configuration_Save()`, the machine chosen goes through the store, and none of them leaves a note of what it wrote.
  body.Key(kKeyWrittenByUs);
  body.Null();
  body.EndObject();
}

/// How often a machine chosen is written into `previous.cfg` before the admin gives up, each time from a new read where the emulator saved the file between the read and the write: `3`. The emulator saves it once for each change of its settings, so a second change within one write is already rare.
constexpr std::size_t kMachineWriteAttempts = 3;

/** @brief What writing a machine chosen into `previous.cfg` did. */
struct MachineWrite {
  bool readable = false;    ///< Whether the file read whole; `false` by default.
  bool written = false;     ///< Whether the file holds the machine now, written or held already; `false` by default.
  std::size_t changed = 0;  ///< How many of its lines the write replaced or added; `0` by default, and where it held the machine already.
};

/**
 * @brief Writes a machine into `previous.cfg`, which the emulator saves too.
 *
 * Each attempt reads the file, works the machine into its text (`ApplySettled()`) and replaces it only where it still holds what was read (`MachineStore::ReplaceIfUnchanged()`). Where the emulator saved the file in between, the next attempt starts from the emulator's text, so its save is kept; after `kMachineWriteAttempts` such attempts the write gives up.
 *
 * @param store The store.
 * @param chosen The machine.
 * @return What the write did; neither readable nor written where the file does not read whole, and readable but not written where it could not be written or kept changing.
 */
MachineWrite WriteMachine(MachineStore &store, const SettledMachine &chosen) {
  for (std::size_t attempt = 0; attempt < kMachineWriteAttempts; ++attempt) {
    std::string text;
    if (store.Read(StoredFile::kEmulatorConfig, text) != ReadOutcome::kFound) {
      return {};
    }
    const AppliedConfig applied = ApplySettled(text, chosen);
    if (applied.changed == 0) {
      return {.readable = true, .written = true, .changed = 0};
    }
    const Replacement replaced = store.ReplaceIfUnchanged(StoredFile::kEmulatorConfig, {.was = text, .becomes = applied.text});
    if (replaced != Replacement::kChanged) {
      return {.readable = true, .written = replaced == Replacement::kReplaced, .changed = applied.changed};
    }
  }
  return {.readable = true, .written = false, .changed = 0};
}

/**
 * @brief Writes `ready`, whether the machine has been set up, as `ConfigurationRoutes::WriteStatus()` describes it.
 * @param body The status object, open.
 * @param systems Whether a system's disk is on the machine; `nullptr` for none.
 * @param configured Whether `previous.cfg` reads as a configuration, as `WriteConfiguration()` found.
 */
void WriteReady(json::Writer &body, InstalledSystems *systems, bool configured) {
  // `DiskRoutes::AnySystemHere()`, which looks for each known system's disk on the card as `GET /api/setup` does.
  const bool system = systems != nullptr && systems->AnySystemHere();
  body.Key(kKeyReady);
  body.BeginObject();
  body.Key(kKeyEmulator);
  body.Bool(kEmulatorInstalled);
  body.Key(kKeySystem);
  body.Bool(system);
  body.Key(kKeyConfiguration);
  body.Bool(configured);
  body.Key(kKeySetUp);
  body.Bool(kEmulatorInstalled && system && configured);
  body.EndObject();
}

}  // namespace

RouteAccess ConfigurationRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool read = method == http::Method::kGet && (path == kPathSettled || path == kPathFiles);
  const bool change = method == http::Method::kPost && (path == kPathMachine || path == kPathSave || path == kPathRename || path == kPathRemove);
  return read || change ? RouteAccess::kSession : RouteAccess::kNone;
}

void ConfigurationRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  if (request.head->method == http::Method::kGet) {
    if (path == kPathSettled) {
      AnswerSettled(request.head->query, answer);
    } else {
      AnswerFiles(answer);
    }
    return;
  }
  json::Document document;
  if (!document.Parse(request.body.empty() ? kEmptyObject : request.body) || document.Root().GetKind() != json::Kind::kObject) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (path == kPathMachine) {
    AnswerMachine(document.Root(), answer);
  } else {
    AnswerSavedChange(path, document.Root(), answer);
  }
}

void ConfigurationRoutes::WriteStatus(json::Writer &body) const {
  const bool configured = WriteConfiguration(body, *m_pStore);
  WriteFile(body, *m_pStore);
  WriteReady(body, m_pSystems, configured);
}

void ConfigurationRoutes::AnswerSettled(std::string_view query, Answer &answer) {
  const std::optional<std::string> kind = Chosen(query, kQueryKind);
  const std::optional<std::string> dimensions = Chosen(query, kQueryDimensions);
  const std::optional<std::string> mhz = Chosen(query, kQueryMhz);
  const std::optional<std::string> memory = Chosen(query, kQueryMemory);
  const std::optional<std::string> banks = Chosen(query, kQueryBanks);
  const std::optional<std::string> dsp = Chosen(query, kQueryDsp);
  const std::optional<std::string> dsp_memory = Chosen(query, kQueryDspMemory);
  const std::optional<std::string> socket = Chosen(query, kQuerySocket);
  const SettledMachine machine = Drafted({.kind = ViewOf(kind),
                                          .turbo = Chosen(query, kQueryTurbo) == kFlagOn,
                                          .colour = Chosen(query, kQueryColour) == kFlagOn,
                                          .dimensions = ViewOf(dimensions),
                                          .mhz = ViewOf(mhz),
                                          .memory = ViewOf(memory),
                                          .banks = ViewOf(banks),
                                          .dsp = ViewOf(dsp),
                                          .dsp_memory = ViewOf(dsp_memory),
                                          .floppy = Chosen(query, kQueryFloppy) == kFlagOn,
                                          .optical = Chosen(query, kQueryOptical) == kFlagOn,
                                          .ethernet = Chosen(query, kQueryEthernet) == kFlagOn,
                                          .socket = ViewOf(socket),
                                          .printer = Chosen(query, kQueryPrinter) == kFlagOn});
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyConfiguration);
  body.BeginObject();
  WriteValues(body, machine);
  body.EndObject();
  body.Key(kKeyMachine);
  body.BeginObject();
  WriteDescription(body, Describe(SettingsOf(machine)));
  body.EndObject();
  body.Key(kKeyOffers);
  body.BeginObject();
  WriteOffers(body, OffersOf(machine));
  body.EndObject();
  body.EndObject();
}

void ConfigurationRoutes::AnswerFiles(Answer &answer) {
  const SavedList saved = ReadSaved(*m_pStore);
  m_Draft.assign(kTreeBytesMax + (m_Folders.size() * kFolderPartBytesMax), '\0');
  json::Writer writer(m_Draft);
  WriteTree(writer, saved.machines.value_or(std::vector<SavedMachine>{}), m_Folders);
  if (writer.Failed()) {
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  m_Draft.resize(writer.Written().size());
  const Tree &newest = At(std::span<const Tree>{m_Trees}, m_nNewest);
  if (!newest.made || newest.json != m_Draft) {
    // A tree a connection may still be sending stays as it is; the new one
    // takes the place of the oldest. The swap keeps each `std::string` where
    // it is, so the `TextBody` over it stays valid.
    m_nNewest = newest.made ? (m_nNewest + 1) % kTreesKept : m_nNewest;
    Tree &tree = At(std::span<Tree>{m_Trees}, m_nNewest);
    tree.json.swap(m_Draft);
    tree.made = true;
  }
  answer.SetSource(At(std::span<const Tree>{m_Trees}, m_nNewest).body, kJsonContentType);
}

void ConfigurationRoutes::AnswerSavedChange(std::string_view path, const json::Value &body, Answer &answer) {
  const SavedList saved = ReadSaved(*m_pStore);
  if (!saved.machines) {
    AnswerDetail(answer, {kReasonSavedNotReadable, saved.detail});
    return;
  }
  const std::optional<json::Value> machine = body.Member(kKeyMachine);
  std::optional<json::Value> asked = machine;
  SavedChange change;
  if (path == kPathSave) {
    asked = body.Member(kKeyReplacing);
    change = SaveMachine(*saved.machines, {.name = body.Member(kKeyName), .configuration = body.Member(kKeyConfiguration), .replacing = asked});
  } else if (path == kPathRename) {
    change = RenameMachine(*saved.machines, {.machine = machine, .name = body.Member(kKeyName)});
  } else {
    change = RemoveMachine(*saved.machines, machine);
  }
  if (change.done) {
    const std::optional<std::string> text = SerializeSaved(change.machines);
    if (!text || !m_pStore->Replace(StoredFile::kSavedMachines, *text)) {
      AnswerDetail(answer, {kReasonSavedCouldNotWrite, kDetailCannotWrite});
      return;
    }
  }
  json::Writer &out = OpenOutcome(answer, change.done, change.reason);
  WriteSavedValues(out, change, asked);
  out.EndObject();
}

void ConfigurationRoutes::AnswerMachine(const json::Value &body, Answer &answer) {
  const std::optional<json::Value> asked = body.Member(kKeyMachine);
  const std::optional<std::string> identifier = TextOf(asked);
  const CatalogueMachine *catalogue = identifier ? FindMachine(*identifier) : nullptr;
  std::optional<SettledMachine> chosen;
  std::string name;
  if (catalogue != nullptr) {
    chosen = Settle(catalogue->machine);
    name = catalogue->name;
  } else {
    // The eleven first, then what somebody saved, as the Python admin's
    // `change.to_machine()`, so only a name the catalogue lacks needs the file.
    const SavedList saved = ReadSaved(*m_pStore);
    if (!saved.machines) {
      json::Writer &out = OpenOutcome(answer, false, kReasonSavedNotReadable);
      out.Key(kKeyDetail);
      out.String(saved.detail);
      WriteConfiguration(out, *m_pStore);
      out.EndObject();
      return;
    }
    const SavedMachine *found = identifier ? FindSaved(*saved.machines, *identifier) : nullptr;
    if (found != nullptr) {
      chosen = found->machine;
      name = found->name;
    }
  }
  if (!chosen) {
    json::Writer &out = OpenOutcome(answer, false, kReasonMachineNoSuch);
    out.Key(kKeyAsked);
    WriteAsked(out, asked);
    WriteConfiguration(out, *m_pStore);
    out.EndObject();
    return;
  }
  const MachineWrite write = WriteMachine(*m_pStore, *chosen);
  json::Writer &out = OpenOutcome(answer, write.written, !write.written ? kReasonFileNotReadable : write.changed == 0 ? kReasonMachineWasAlreadySet : kReasonMachineSetForNextStart);
  if (!write.written) {
    out.Key(kKeyDetail);
    out.String(write.readable ? kDetailCannotWrite : kDetailCannotRead);
  } else {
    out.Key(kKeyMachine);
    out.String(name);
    if (write.changed != 0) {
      out.Key(kKeyLines);
      out.Integer(static_cast<std::int64_t>(write.changed));
    }
  }
  WriteConfiguration(out, *m_pStore);
  out.EndObject();
}

}  // namespace prvsly::admin
