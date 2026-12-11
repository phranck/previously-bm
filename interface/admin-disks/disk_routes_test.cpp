/**
 * @file disk_routes_test.cpp
 * @brief Tests the routes about the disks (`disk_routes.hpp`): which routes exist, how a body is read, what each route answers and what it asks of the NeXT's drives, the tree of files and the state of the systems, and the one copy at a time.
 *
 * Each test hands a request to the routes as the frame would and reads the
 * answer, its body parsed with the admin's own JSON reader. The machine is
 * `MemoryDiskStore`; the platform is `FixedPlatform`, whose status
 * `MachineRoutes` writes. `GET /api/files` goes to `ConfigurationRoutes`
 * over an empty `MemoryMachineStore`, with the routes as its one
 * `FolderPart`, as the admin is put together.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_folder.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-disks/disk_routes.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-disks/release_test_disk.hpp"
#include "interface/admin-disks/system_fetcher.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/machine_routes.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-machine/configuration_routes.hpp"
#include "interface/admin-machine/memory_machine_store.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::Capabilities;
using prvsly::admin::ConfigurationRoutes;
using prvsly::admin::DiskRoutes;
using prvsly::admin::FixedPlatform;
using prvsly::admin::FolderPart;
using prvsly::admin::JobRecord;
using prvsly::admin::KnownSystem;
using prvsly::admin::SystemFetcher;
using prvsly::admin::MachineRoutes;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::MemoryMachineStore;
using prvsly::admin::NextDiskHolding;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::Routes;
using prvsly::admin::kTestVersion33;
using prvsly::admin::kTestVersion42;
using prvsly::http::Method;
using prvsly::json::Document;
using prvsly::test::Check;

constexpr const char *kName = "disk routes";
constexpr std::size_t kAnswerBytes = 256;
constexpr std::size_t kTextBytes = 128;
constexpr std::string_view kDisk33 = "/disks/nextstep-3.3.dd";
constexpr std::string_view kDisk42 = "/disks/Openstep 4.2 HD Image With Previous/OS42.dd";
constexpr std::string_view kDisc = "/disks/discs/developer.iso";
/// A disk on the card that is no known system's: `/disks/blank.dd`.
constexpr std::string_view kOtherDisk = "/disks/blank.dd";
/// A disk copied onto the card under a name of the user's: `/disks/nextstep-3.3.img`, as the test Pis boot it.
constexpr std::string_view kCopiedDisk = "/disks/nextstep-3.3.img";
/// A disk taken out of its archive's folder and put into the disks folder as it is: `/disks/OS42_2GB.dd`.
constexpr std::string_view kMovedDisk = "/disks/OS42_2GB.dd";
constexpr double kNow = 50.0;
constexpr int kTicksMax = 100;
/// What the setup says the rig's two sets offer: no terminal, catalog or ROM, and no `POST /api/setup`, since the disks have its `GET` alone.
constexpr std::string_view kNeitherCapability = R"("capabilities":{"terminal":false,"software":false,"dimension_rom":false,"setup":[]})";
/// What it says with a fetcher: no terminal, catalog or ROM, and the one job `fetch`.
constexpr std::string_view kFetchCapability = R"("capabilities":{"terminal":false,"software":false,"dimension_rom":false,"setup":["fetch"]})";
/// The ticks a test fetch runs for before it ends.
constexpr int kFetchTicks = 3;

/** @brief A fetch that writes nothing: it records what it was asked and ends after `kFetchTicks` ticks. */
class TestFetcher final : public SystemFetcher {
public:
  [[nodiscard]] bool Running() const override { return m_Record.running; }
  [[nodiscard]] const JobRecord *Record() const override { return m_Started ? &m_Record : nullptr; }

  void Start(const KnownSystem *system, std::int64_t started_at, double now, prvsly::next::CardFolder &scratch) override {
    static_cast<void>(now);
    static_cast<void>(scratch);
    m_Started = true;
    m_Record = JobRecord{.job = prvsly::admin::kJobFetch, .system = system, .step = "system", .started_at = started_at, .running = true};
    systems.push_back(system);
    m_TicksLeft = kFetchTicks;
  }

  void Tick(double now) override {
    if (m_Record.running && --m_TicksLeft == 0) {
      m_Record.Succeed(now);
    }
  }

  std::vector<const KnownSystem *> systems;  ///< The system of each `Start()`, in order; empty by default.

private:
  JobRecord m_Record;     ///< The record of the last fetch; no job by default.
  bool m_Started = false; ///< Whether `Start()` was called; `false` by default.
  int m_TicksLeft = 0;    ///< The ticks until the fetch ends; `0` by default.
};

/** @brief An answer, its status, its reason and its whole body. */
struct Served {
  int status = 0;            ///< The status; `0` until served.
  std::string reason;        ///< The reason for the log; empty for none.
  std::string body;          ///< The body, the answer's own or its source's.
  Document document;         ///< The body, parsed.
  bool parsed = false;       ///< Whether the body is JSON.

  /**
   * @brief A member of the body's object, as text.
   * @param key The key.
   * @return Its text; none for no such string.
   */
  [[nodiscard]] std::optional<std::string> Text(std::string_view key) const {
    const std::optional<prvsly::json::Value> member = document.Root().Member(key);
    std::array<char, kTextBytes> text{};
    const std::optional<std::size_t> length = member ? member->Text(text) : std::nullopt;
    return length ? std::optional<std::string>(std::string(text.data(), *length)) : std::nullopt;
  }

  /**
   * @brief A member of the body's object, as a whole number.
   * @param key The key.
   * @return It; none for no such number.
   */
  [[nodiscard]] std::optional<std::int64_t> Number(std::string_view key) const {
    const std::optional<prvsly::json::Value> member = document.Root().Member(key);
    return member ? member->Integer() : std::nullopt;
  }

  /**
   * @brief What kind a member of the body's object is.
   * @param key The key.
   * @return Its kind; none for no such member.
   */
  [[nodiscard]] std::optional<prvsly::json::Kind> KindOf(std::string_view key) const {
    const std::optional<prvsly::json::Value> member = document.Root().Member(key);
    return member ? std::optional(member->GetKind()) : std::nullopt;
  }

  /**
   * @brief Whether the body holds a text.
   * @param part The text.
   * @return `true` if it does.
   */
  [[nodiscard]] bool Has(std::string_view part) const { return body.find(part) != std::string::npos; }

  /**
   * @brief Whether the answer is an outcome of this status and reason, with `ok` to match.
   * @param expected The status, `200` or `409`.
   * @param told The reason.
   * @return `true` if it is.
   */
  [[nodiscard]] bool Outcome(int expected, std::string_view told) const {
    const std::optional<prvsly::json::Value> ok = document.Root().Member("ok");
    const bool ok_matches = ok && ok->GetKind() == (expected == prvsly::http::kStatusOk ? prvsly::json::Kind::kTrue : prvsly::json::Kind::kFalse);
    return parsed && status == expected && ok_matches && Text("reason") == told;
  }
};

/** @brief The routes, their machine, their platform and its status, the routes that answer the tree of files with theirs, and what the two sets offer. */
struct Rig {
  /**
   * @brief A rig whose routes have a fetcher or none.
   * @param fetcher The fetch `POST /api/setup` starts; `nullptr` by default, for routes without that route.
   */
  explicit Rig(SystemFetcher *fetcher = nullptr) : routes{store, platform, status, capabilities, fetcher} {}

  MemoryDiskStore store;                         ///< The card and the drives.
  FixedPlatform platform;                        ///< The machine's facts.
  MachineRoutes status{platform};                ///< The machine's whole status: its facts alone, as no part is added.
  DiskRoutes routes;                             ///< The routes, which read `capabilities` only at a request.
  MemoryMachineStore machines;                   ///< Where the tree's routes find `previous.cfg` and the saved configurations: neither, so Machines holds System alone.
  std::array<FolderPart *, 1> folders{&routes};  ///< The tree's parts: the routes alone.
  ConfigurationRoutes files{machines, folders};  ///< The routes that answer `GET /api/files`.
  std::array<Routes *, 2> sets{&files, &routes};  ///< The sets an admin would give the frame: the tree's and the disks'.
  Capabilities capabilities{sets};               ///< What the two offer: neither a terminal nor `POST /api/setup`.

  /**
   * @brief Gives a request to the set that has its route, `files` before `routes` as the admin asks them, and reads the answer whole.
   * @param method The method.
   * @param path The path.
   * @param body The body.
   * @return The answer.
   */
  std::unique_ptr<Served> Serve(Method method, std::string_view path, std::string_view body = {}) {
    const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(path) + " HTTP/1.1\r\nHost: next5\r\n\r\n";
    prvsly::http::RequestHead head;
    Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
    std::array<char, kAnswerBytes> storage{};
    Answer answer(storage);
    Routes &owner = files.AccessOf(method, path) != RouteAccess::kNone ? static_cast<Routes &>(files) : static_cast<Routes &>(routes);
    owner.Handle(Request{.head = &head, .body = body, .source = 0, .now = kNow}, answer);
    auto served = std::make_unique<Served>();
    served->status = answer.Status();
    served->reason = std::string(answer.Reason());
    if (const prvsly::admin::BodySource *source = answer.Source()) {
      served->body.resize(source->Size());
      static_cast<void>(source->Read(0, served->body));
      source->Release();  // as the connection gives a body back once it is read
    } else {
      served->body = std::string(answer.Body().Written());
    }
    served->parsed = served->document.Parse(served->body);
    return served;
  }

  /** @brief Puts NeXTSTEP 3.3's disk, OPENSTEP 4.2's in its archive's folder, and a disc on the card, and boots 3.3. */
  void Fill() {
    store.Put(kDisk33, "disk 3.3");
    store.Put(kDisk42, "disk 4.2");
    store.declared_bytes.insert_or_assign(std::string(kDisk42), prvsly::admin::kSmallestDiskBytes);
    store.Put(kDisc, "disc");
    store.slots.at(0) = {.device = prvsly::next::ScsiDevice::HardDisk, .inserted = true, .write_protected = false, .image = {}};
    store.slots.at(0).image.Set(kDisk33);
  }

  /** @brief Moves the copy on until it ends. */
  void RunTheCopy() {
    for (int tick = 0; tick < kTicksMax; ++tick) {
      routes.Tick(kNow);
    }
  }
};

void TestWhichRoutesExist() {
  Rig rig;
  constexpr std::array<std::string_view, 5> kWrites{"/api/disk", "/api/disc", "/api/disc/eject", "/api/disk/backup", "/api/disk/restore"};
  Check(rig.routes.AccessOf(Method::kGet, "/api/setup") == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, "/api/setup") == RouteAccess::kNone, kName,
        "what is read needs a session and is a GET");
  Check(rig.routes.AccessOf(Method::kGet, "/api/files") == RouteAccess::kNone && rig.files.AccessOf(Method::kGet, "/api/files") == RouteAccess::kSession, kName,
        "the tree of files is the configuration's routes' to answer");
  for (const std::string_view path : kWrites) {
    Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
          "what changes the machine needs a session and is a POST");
  }
  Check(rig.routes.AccessOf(Method::kGet, "/api/files/x") == RouteAccess::kNone && rig.routes.AccessOf(Method::kPost, "/api/disks") == RouteAccess::kNone, kName,
        "no other path is a route of the set");
}

void TestABodyHoldsTheRoutesKeysOnly() {
  Rig rig;
  rig.Fill();
  constexpr std::array<std::string_view, 5> kPaths{"/api/disk", "/api/disc", "/api/disc/eject", "/api/disk/backup", "/api/disk/restore"};
  constexpr std::array<std::string_view, 4> kUnreadable{R"({"more":1})", R"({"disk":"a","disk":"b"})", "[1]", "not json"};
  for (const std::string_view path : kPaths) {
    for (const std::string_view body : kUnreadable) {
      const auto served = rig.Serve(Method::kPost, path, body);
      Check(served->status == prvsly::http::kStatusBadRequest && served->Text("reason") == "request.unreadable", kName,
            "an unknown key, a key twice, or no object is unreadable");
    }
  }
  Check(rig.Serve(Method::kPost, "/api/disk/backup", R"({"system":"nextstep-3.3","backup":"x.dd"})")->status == prvsly::http::kStatusBadRequest, kName,
        "a copy made takes no name of a copy");
  Check(rig.store.boot_requests == 0 && rig.store.disc_requests == 0 && !rig.store.folders.contains("/disks/backups"), kName, "and nothing unreadable reaches the machine");
}

void TestTheDiskTheMachineBoots() {
  Rig rig;
  rig.Fill();
  const auto unknown = rig.Serve(Method::kPost, "/api/disk", R"({"disk":"nextstep-9.9"})");
  Check(unknown->Outcome(409, "disk.no-such") && unknown->Text("asked") == "nextstep-9.9" && unknown->reason == "disk.no-such", kName,
        "an unknown system is no such disk, handed back, and logged with its reason");
  Check(unknown->Text("model") == "Test Machine" && unknown->Text("boot") == FixedPlatform::kBoot && unknown->Text("commit") == "abc1234", kName,
        "and the machine's status rides along");
  const auto pattern = rig.Serve(Method::kPost, "/api/disk", R"({"disk":"../previously.password"})");
  Check(pattern->Outcome(409, "disk.no-such") && pattern->KindOf("asked") == prvsly::json::Kind::kNull, kName, "a name outside the rule is not looked up nor handed back");
  Check(rig.Serve(Method::kPost, "/api/disk", "")->KindOf("asked") == prvsly::json::Kind::kNull, kName, "a request that names nothing names no disk");
  const auto absent = rig.Serve(Method::kPost, "/api/disk", R"({"disk":"openstep-4.0"})");
  Check(absent->Outcome(409, "disk.not-here") && absent->Text("name") == "OPENSTEP 4.0", kName, "a system whose disk is not on the card is not here");
  const auto same = rig.Serve(Method::kPost, "/api/disk", R"({"disk":"nextstep-3.3"})");
  Check(same->Outcome(200, "disk.was-already-set") && same->Text("machine") == "NeXTSTEP 3.3" && rig.store.boot_requests == 0, kName,
        "the disk it boots already asks for nothing");
  const auto other = rig.Serve(Method::kPost, "/api/disk", R"({"disk":"openstep-4.2"})");
  Check(other->Outcome(200, "disk.booting") && other->Text("machine") == "OPENSTEP 4.2" && other->Number("lines") == 1 && rig.store.boot_requests == 1 &&
            rig.store.slots.at(0).image.View() == kDisk42,
        kName, "another disk is asked for, from its archive's folder, and the settings it changes are counted");
  rig.store.requests_wait = true;
  Check(rig.Serve(Method::kPost, "/api/disk", R"({"disk":"nextstep-3.3"})")->Outcome(409, "setup.request-refused"), kName, "while a request of the drives waits, another is refused");
}

void TestTheDiscs() {
  Rig rig;
  rig.Fill();
  Check(rig.Serve(Method::kPost, "/api/disc", R"({"disc":"other.iso"})")->Outcome(409, "disc.no-such"), kName, "a disc not in the folder is no such disc");
  Check(rig.Serve(Method::kPost, "/api/disc", R"({"disc":"../nextstep-3.3.dd"})")->Outcome(409, "disc.no-such") && rig.store.disc_requests == 0, kName,
        "a name outside the rule is no such disc either");
  const auto in = rig.Serve(Method::kPost, "/api/disc", R"({"disc":"developer.iso"})");
  Check(in->Outcome(200, "disc.inserted") && in->Text("machine") == "developer.iso" && in->Number("lines") == 4, kName, "a disc goes in, four settings written");
  Check(rig.store.slots.at(1).inserted && rig.store.slots.at(1).image.View() == kDisc && rig.store.slots.at(1).device == prvsly::next::ScsiDevice::CdRom &&
            rig.store.slots.at(1).write_protected,
        kName, "into the first free drive, as a write protected CD-ROM");
  for (std::size_t slot = 2; slot < prvsly::admin::kSlots; ++slot) {
    rig.store.slots.at(slot).inserted = true;
  }
  Check(rig.Serve(Method::kPost, "/api/disc", R"({"disc":"developer.iso"})")->Outcome(409, "disc.no-free-slot"), kName, "with every drive taken there is no free one");
  Check(rig.Serve(Method::kPost, "/api/disc/eject", R"({"slot":0})")->Outcome(409, "disc.that-is-the-disk"), kName, "the disk the machine boots is no disc");
  constexpr std::array<std::string_view, 4> kNoSlots{R"({"slot":7})", R"({"slot":-1})", R"({"slot":"1"})", "{}"};
  for (const std::string_view body : kNoSlots) {
    Check(rig.Serve(Method::kPost, "/api/disc/eject", body)->Outcome(409, "disc.no-such-slot"), kName, "a drive outside the seven, or none, is no such drive");
  }
  rig.store.slots.at(6).inserted = false;
  Check(rig.Serve(Method::kPost, "/api/disc/eject", R"({"slot":6})")->Outcome(409, "disc.nothing-there"), kName, "an empty drive holds nothing");
  const auto out = rig.Serve(Method::kPost, "/api/disc/eject", R"({"slot":1})");
  Check(out->Outcome(200, "disc.ejected") && out->Text("machine") == "developer.iso" && out->Number("lines") == 2 && !rig.store.slots.at(1).inserted &&
            rig.store.slots.at(1).device == prvsly::next::ScsiDevice::CdRom,
        kName, "a disc comes out, named by its file, and the drive stays a CD-ROM drive, as the Control Board's Eject leaves it");
}

void TestTheTreeOfFiles() {
  Rig empty;
  const auto bare = empty.Serve(Method::kGet, "/api/files");
  // With the eleven machines the tree holds more values than the reader takes, so it is read by its text.
  Check(bare->status == 200 && bare->body.starts_with(R"({"name":"Previously","icon":"home","path":"/","kind":"folder","writable":true,"entries":[{"name":"Apps",)"), kName,
        "the tree is the root folder, Apps first");
  Check(bare->Has(R"("path":"/Apps/Grab.app","kind":"application","opens":"grab","version":"1.0.3")") && bare->Has(R"("path":"/Documents/Pictures")") &&
            bare->Has(R"("path":"/Machines/System","kind":"folder","writable":false)") && bare->body.find("\"/Documents\"") < bare->body.find("\"/Machines\""),
        kName, "it holds the applications, Documents and Machines, Machines last");
  Check(!bare->Has("\"/Disks\"") && !bare->Has("\"/Discs\""), kName, "and no Disks nor Discs where nothing is on the card");
  Rig rig;
  rig.Fill();
  rig.store.Put("/disks/backups/nextstep-3.3_1.dd", "one");
  rig.store.Put("/disks/backups/nextstep-3.3_2.dd", "two!");
  rig.store.Put("/disks/backups/nextstep-3.3_3.dd.new", "half");
  rig.store.Put("/disks/discs/notes.txt", "not a disc");
  rig.store.slots.at(4) = {.device = prvsly::next::ScsiDevice::CdRom, .inserted = true, .write_protected = true, .image = {}};
  rig.store.slots.at(4).image.Set(kDisc);
  const auto tree = rig.Serve(Method::kGet, "/api/files");
  // The whole tree holds more values than the reader takes in a request's body, so it is read by its text.
  Check(tree->status == 200 && tree->Has(R"({"id":"nextstep-3.3","name":"NeXTSTEP 3.3","icon":"winchester","path":"/Disks/nextstep-3.3","kind":"disk","booting":true,"bytes":8})") &&
            tree->Has(R"("id":"openstep-4.2","name":"OPENSTEP 4.2","icon":"winchester","path":"/Disks/openstep-4.2","kind":"disk","booting":false,"bytes":536870912})"),
        kName, "the disks on the card, the one it boots marked");
  const std::size_t second = tree->body.find(R"("id":"nextstep-3.3_2.dd","name":"NeXTSTEP 3.3 2")");
  const std::size_t first = tree->body.find(R"("id":"nextstep-3.3_1.dd","name":"NeXTSTEP 3.3 1")");
  Check(second != std::string::npos && first != std::string::npos && second < first && tree->Has(R"("kind":"backup","system":"nextstep-3.3","bytes":4)"), kName,
        "the copies under Backups, newest first");
  Check(!tree->Has("_3.dd.new") && !tree->Has("notes.txt"), kName, "a copy cut short and a file that is no disc are not listed");
  Check(tree->Has(R"({"id":"developer.iso","name":"developer","icon":"cdrom","path":"/Discs/developer.iso","kind":"disc","slot":4,"iso":false,"bytes":4})"), kName,
        "the disc, and the drive it is in");
}

void TestTheStateOfTheSystems() {
  Rig rig;
  rig.Fill();
  rig.store.free_bytes = 1234;
  const auto setup = rig.Serve(Method::kGet, "/api/setup");
  Check(setup->parsed && setup->status == 200 && setup->Text("default") == "nextstep-3.3" && setup->Number("needs") == 2512774400 && setup->Number("room") == 1234 &&
            setup->KindOf("progress") == prvsly::json::Kind::kNull,
        kName, "the setup says the default, what a system needs, the room and no copy yet");
  Check(setup->Has(R"({"identifier":"nextstep-3.3","name":"NeXTSTEP 3.3","size":60508875,"unpacked":2012774400,"here":true,"booting":true})") &&
            setup->Has(R"({"identifier":"openstep-4.2","name":"OPENSTEP 4.2","size":75010299,"unpacked":2012774400,"here":true,"booting":false})") &&
            setup->Has(R"({"identifier":"nextstep-2.2","name":"NeXTSTEP 2.2","size":23459626,"unpacked":2012774400,"here":false,"booting":false})"),
        kName, "each of the six with whether it is here and booted");
  Check(setup->Has(R"("emulator":{"here":true,"version":"1.2.3-test","newest":null,"newer":false})"), kName, "the emulator is the kernel's own");
  Check(setup->Has(kNeitherCapability), kName, "and the setup says the admin takes no installation and has no terminal, as no set registers either route");
  rig.store.free_bytes.reset();
  Check(rig.Serve(Method::kGet, "/api/setup")->KindOf("room") == prvsly::json::Kind::kNull, kName, "a card that cannot say its room says none");
}

void TestWhetherASystemIsOnTheCard() {
  Rig empty;
  Check(!empty.routes.AnySystemHere(), kName, "a card nothing has been installed on has no system, which the status's ready says");
  Rig unpacked;
  unpacked.store.Put(kDisk42, "disk 4.2");
  unpacked.store.declared_bytes.insert_or_assign(std::string(kDisk42), prvsly::admin::kSmallestDiskBytes);
  Check(unpacked.routes.AnySystemHere(), kName, "a disk in its archive's folder is a system on the card");
  Rig filled;
  filled.Fill();
  Check(filled.routes.AnySystemHere(), kName, "and so is one under its own name");
  Rig others;
  others.store.Put(kOtherDisk, "blank");
  others.store.Put(kDisc, "disc");
  Check(!others.routes.AnySystemHere() && others.store.listings == 1 && others.store.file_lookups == 0, kName,
        "a disks folder without a system's file or folder is listed once and looked into no further");
  Rig crowded;
  for (std::size_t row = 0; row <= prvsly::next::kFolderRows; ++row) {
    crowded.store.Put("/disks/blank-" + std::to_string(row) + ".dd", "blank");
  }
  crowded.store.Put(kDisk33, "disk 3.3");
  Check(crowded.routes.AnySystemHere(), kName, "a system past what one listing holds is found by its name");
}

void TestTheSystemTheMachineBoots() {
  Rig empty;
  Check(!empty.routes.BootedSystem(), kName, "a machine whose drives hold no disk boots no system");
  Rig rig;
  rig.Fill();
  Check(rig.routes.BootedSystem() == "nextstep-3.3", kName, "the disk of the first drive is a known system's, which is the one booted");
  rig.store.slots.at(0).image.Set(kDisk42);
  Check(rig.routes.BootedSystem() == "openstep-4.2", kName, "and so is one in its archive's folder");
  rig.store.Put(kOtherDisk, "blank");
  rig.store.slots.at(0).image.Set(kOtherDisk);
  Check(!rig.routes.BootedSystem(), kName, "a disk that is no known system's boots none");
  rig.store.slots.at(0).inserted = false;
  Check(!rig.routes.BootedSystem(), kName, "nor does a drive that holds nothing");
}

void TestTheSystemADiskHoldsWhateverItsName() {
  Rig rig;
  rig.store.Put(kCopiedDisk, NextDiskHolding(kTestVersion33));
  rig.store.slots.at(0) = {.device = prvsly::next::ScsiDevice::HardDisk, .inserted = true, .write_protected = false, .image = {}};
  rig.store.slots.at(0).image.Set(kCopiedDisk);
  Check(rig.routes.BootedSystem() == "nextstep-3.3", kName, "a disk under a name of the user's is the system its version file names");
  const int reads = rig.store.reads;
  Check(rig.routes.BootedSystem() == "nextstep-3.3" && rig.store.reads == reads, kName, "and its disk is read once, not at every ask");
  rig.store.Put(kMovedDisk, NextDiskHolding(kTestVersion42));
  rig.store.slots.at(0).image.Set(kMovedDisk);
  Check(rig.routes.BootedSystem() == "openstep-4.2", kName, "and so is one moved out of its archive's folder");
  rig.store.Put(kDisk33, NextDiskHolding(kTestVersion42));
  rig.store.slots.at(0).image.Set(kDisk33);
  Check(rig.routes.BootedSystem() == "openstep-4.2", kName, "what the disk holds counts before its name");
  rig.store.Put(kOtherDisk, NextDiskHolding("5.0\n"));
  rig.store.slots.at(0).image.Set(kOtherDisk);
  Check(!rig.routes.BootedSystem(), kName, "a disk whose release is no known system's boots none");
  const auto files = rig.Serve(Method::kGet, "/api/files");
  Check(files->status == 200, kName, "and the tree of files is still answered");
}

void TestOneCopyAtATime() {
  Rig rig;
  rig.Fill();
  rig.store.slots.at(0).inserted = false;
  Check(rig.Serve(Method::kPost, "/api/disk/backup", R"({"system":"nextstep-9.9"})")->Outcome(409, "setup.no-such-system"), kName, "a system there is none of is refused");
  const auto taken = rig.Serve(Method::kPost, "/api/disk/backup", R"({"system":"nextstep-3.3"})");
  Check(taken->Outcome(200, "setup.asked") && taken->Text("job") == "back-up" && taken->Has(R"("progress":{"do":"back-up","system":"nextstep-3.3")") &&
            taken->Has(R"("systems":[)") && taken->Has(kNeitherCapability),
        kName, "a copy is taken, and the setup with its record and what the admin offers rides along");
  const auto second = rig.Serve(Method::kPost, "/api/disk/restore", R"({"system":"nextstep-3.3","backup":"nextstep-3.3_1.dd"})");
  Check(second->Outcome(409, "setup.one-at-a-time") && second->reason == "setup.one-at-a-time", kName, "a second while it runs is refused");
  rig.RunTheCopy();
  Check(rig.store.files.at("/disks/backups/nextstep-3.3_1.dd") == "disk 3.3", kName, "the copy is made between the requests");
  const auto back = rig.Serve(Method::kPost, "/api/disk/restore", R"({"system":"nextstep-3.3","backup":"nextstep-3.3_1.dd"})");
  Check(back->Outcome(200, "setup.asked") && back->Text("job") == "restore", kName, "once it is done the next is taken");
  const auto during = rig.Serve(Method::kGet, "/api/setup");
  rig.RunTheCopy();
  const auto finished = rig.Serve(Method::kGet, "/api/setup");
  Check(during->Has(R"("finished_at":null)") && finished->Has(R"("do":"restore")") && finished->Has(R"("ok":true)"), kName, "and its record is read through the setup");
}

void TestTheFetchOfASystem() {
  TestFetcher fetcher;
  Rig rig(&fetcher);
  rig.Fill();
  rig.store.slots.at(0).inserted = false;
  Check(rig.routes.AccessOf(Method::kPost, "/api/setup") == RouteAccess::kSession && rig.capabilities.Setup(), kName,
        "with a fetcher the setup's POST needs a session, and the admin takes installation requests");
  Check(rig.Serve(Method::kGet, "/api/setup")->Has(kFetchCapability), kName, "and the setup names fetch as the one job it takes");
  Check(rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch","more":1})")->status == prvsly::http::kStatusBadRequest, kName, "a key it does not take is unreadable");
  constexpr std::array<std::string_view, 4> kNoJobs{R"({"do":"install","system":"nextstep-3.3"})", R"({"do":"remove"})", R"({"do":1})", R"({"system":"nextstep-3.3"})"};
  for (const std::string_view body : kNoJobs) {
    Check(rig.Serve(Method::kPost, "/api/setup", body)->Outcome(409, "setup.no-such-job"), kName, "a job it does not take, or none, is no such job");
  }
  Check(rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch","system":"nextstep-9.9"})")->Outcome(409, "setup.no-such-system") &&
            rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch","system":"../x"})")->Outcome(409, "setup.no-such-system"),
        kName, "a system there is none of is refused");
  Check(fetcher.systems.empty(), kName, "and nothing refused starts a fetch");
  const auto taken = rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch","system":"nextstep-2.2"})");
  Check(taken->Outcome(200, "setup.asked") && taken->Text("job") == "fetch" && taken->Has(R"("progress":{"do":"fetch","system":"nextstep-2.2")") &&
            taken->Has(kFetchCapability),
        kName, "a fetch is taken, and the setup with its record rides along");
  Check(fetcher.systems.size() == 1 && fetcher.systems.front() == prvsly::admin::FindSystem("nextstep-2.2"), kName, "for the system the request named");
  Check(rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch","system":"nextstep-3.0"})")->Outcome(409, "setup.one-at-a-time") &&
            rig.Serve(Method::kPost, "/api/disk/backup", R"({"system":"nextstep-3.3"})")->Outcome(409, "setup.one-at-a-time"),
        kName, "while it runs neither a second fetch nor a copy is taken");
  rig.RunTheCopy();
  Check(!fetcher.Running() && rig.Serve(Method::kGet, "/api/setup")->Has(R"("ok":true)"), kName, "the routes' tick moves the fetch on until it ends");
  Check(rig.Serve(Method::kPost, "/api/disk/backup", R"({"system":"nextstep-3.3"})")->Outcome(200, "setup.asked"), kName, "then a copy is taken");
  Check(rig.Serve(Method::kGet, "/api/setup")->Has(R"("progress":{"do":"back-up")"), kName, "and its record, the later, is the setup's progress");
  Check(rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch"})")->Outcome(409, "setup.one-at-a-time"), kName, "and while the copy runs no fetch is taken");
  rig.RunTheCopy();
  Check(rig.Serve(Method::kPost, "/api/setup", R"({"do":"fetch"})")->Outcome(200, "setup.asked") && fetcher.systems.size() == 2 && fetcher.systems.back() == nullptr,
        kName, "a fetch that names no system is the fetcher's to record as such");
  Check(rig.Serve(Method::kGet, "/api/setup")->Has(R"("progress":{"do":"fetch")"), kName, "and the newer fetch is the progress again");
}

void TestEveryKeptBodyHeld() {
  Rig rig;
  for (std::size_t body = 0; body < prvsly::admin::kJsonBodiesMax; ++body) {
    std::array<char, kAnswerBytes> storage{};
    Answer answer(storage);
    const std::string raw = "GET /api/setup HTTP/1.1\r\nHost: next5\r\n\r\n";
    prvsly::http::RequestHead head;
    static_cast<void>(prvsly::http::ParseRequestHead(raw, head));
    rig.routes.Handle(Request{.head = &head, .body = {}, .source = 0, .now = kNow}, answer);
  }
  const auto busy = rig.Serve(Method::kGet, "/api/setup");
  Check(busy->status == prvsly::http::kStatusUnavailable && busy->Text("reason") == prvsly::admin::kReasonBodiesBusy, kName, "with every body held for an answer still going out the admin is busy");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestABodyHoldsTheRoutesKeysOnly();
  TestTheDiskTheMachineBoots();
  TestTheDiscs();
  TestTheTreeOfFiles();
  TestTheStateOfTheSystems();
  TestWhetherASystemIsOnTheCard();
  TestTheSystemTheMachineBoots();
  TestTheSystemADiskHoldsWhateverItsName();
  TestOneCopyAtATime();
  TestTheFetchOfASystem();
  TestEveryKeptBodyHeld();
  return prvsly::test::Finish();
}
