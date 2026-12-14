/**
 * @file configuration_routes_test.cpp
 * @brief Tests the routes of the machine's configuration (`configuration_routes.hpp`): which routes exist, the settled draft, the Machines tree, the saved configurations, the machine chosen, and what the status adds.
 *
 * Each test hands a request to the routes as the frame would, with an
 * answer buffer of the size the connection gives one, and reads the answer.
 * The store is `MemoryMachineStore`. The expected JSON of the settled draft,
 * the tree's entries and the saved file is what the Python admin answers for
 * the same request, printed by `files.tree()`, `saved.save()` and the body
 * of `Handler._settled_configuration()` run with `python3 -I`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/fixed_systems.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-machine/configuration_routes.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_settings.hpp"
#include "interface/admin-machine/memory_machine_store.hpp"
#include "interface/admin-machine/previous_config.hpp"
#include "interface/admin-machine/saved_configurations.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::ConfigurationRoutes;
using prvsly::admin::FixedSystems;
using prvsly::admin::MemoryMachineStore;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::StoredFile;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "configuration routes";

/// A configuration as the editor posts it, the one `kPythonSavedFile` keeps.
constexpr std::string_view kMyCube =
    R"({"kind":1,"turbo":true,"mhz":33,"colour":false,"dimensions":[32,0,0],"banks":[32,32,0,0],"dsp":"none","dsp_memory":96,"floppy":true,"optical":false,"ethernet":true,"socket":"twisted-pair","printer":true})";

/// The Python admin's file after `saved.save(path, "My Cube", kMyCube)`.
constexpr std::string_view kPythonSavedFile =
    "{\n  \"version\": 1,\n  \"machines\": [\n    {\n      \"name\": \"My Cube\",\n      \"kind\": 1,\n      \"turbo\": true,\n      \"mhz\": 33,\n      \"colour\": false,\n"
    "      \"dimensions\": [\n        32,\n        0,\n        0\n      ],\n      \"banks\": [\n        32,\n        32,\n        0,\n        0\n      ],\n"
    "      \"dsp\": \"none\",\n      \"dsp_memory\": 96,\n      \"floppy\": true,\n      \"optical\": false,\n      \"ethernet\": true,\n      \"socket\": \"twisted-pair\",\n"
    "      \"printer\": true\n    }\n  ]\n}\n";

/// With no ARM speed known, the answer to `GET /api/machine/settled?kind=2&turbo=1&colour=1&mhz=33&banks=32%2C32%2C32%2C32&dsp=with-rom&dsp_memory=96&floppy=1&ethernet=1&socket=twisted-pair`.
constexpr std::string_view kSettledStation =
    R"({"configuration":{"kind":2,"turbo":true,"mhz":33,"colour":true,"dimensions":[0,0,0],"banks":[32,32,32,32],"dsp":"with-rom","dsp_memory":96,"floppy":true,"optical":false,"ethernet":true,"socket":"twisted-pair","printer":false},)"
    R"("machine":{"kind":2,"model":"NeXTstation","enclosure":"station","turbo":true,"colour":true,"nitro":false,"dimension":false,"cpu":"68040","mhz":33,"memory_mb":128,"banks":[32,32,32,32],"rtc":"MCCS1850","scsi":"NCR53C90A","nbic":false},)"
    R"("offers":{"kinds":[{"kind":0,"model":"NeXT Computer"},{"kind":1,"model":"NeXTcube"},{"kind":2,"model":"NeXTstation"}],"turbo":true,"colour":true,"dimension_slots":[],"dimension_memory":[4,16,32,64],"clocks":[16,20,25,33],"memory":[8,16,32,64,128],"banks":[[8,32],[0,2,8,32],[0,2,8,32],[0,2,8,32]],"dsps":["none","plain","with-rom"],"dsp_memory":[24,96],"floppy":true,"optical":false,"ethernet":true,"printer":true,"sockets":["thin-wire","twisted-pair"]}})";

/// The Python admin's answer to `GET /api/machine/settled` with no query.
constexpr std::string_view kPythonSettledEmpty =
    R"({"configuration":{"kind":1,"turbo":false,"mhz":25,"colour":false,"dimensions":[0,0,0],"banks":[4,4,0,0],"dsp":"plain","dsp_memory":96,"floppy":false,"optical":false,"ethernet":false,"socket":"thin-wire","printer":false},)"
    R"("machine":{"kind":1,"model":"NeXTcube","enclosure":"cube","turbo":false,"colour":false,"nitro":false,"dimension":false,"cpu":"68040","mhz":25,"memory_mb":8,"banks":[4,4,0,0],"rtc":"MC68HC68T1","scsi":"NCR53C90A","nbic":true},)"
    R"("offers":{"kinds":[{"kind":0,"model":"NeXT Computer"},{"kind":1,"model":"NeXTcube"},{"kind":2,"model":"NeXTstation"}],"turbo":true,"colour":false,"dimension_slots":[2,4,6],"dimension_memory":[4,16,32,64],"clocks":[16,20,25,33],"memory":[8,16,32,64],"banks":[[4,16],[0,1,4,16],[0,1,4,16],[0,1,4,16]],"dsps":["none","plain","with-rom"],"dsp_memory":[24,96],"floppy":true,"optical":true,"ethernet":true,"printer":true,"sockets":[]}})";

/// The Python admin's answer to `GET /api/machine/settled?kind=1&dimensions=16%2C0%2C64&memory=32&floppy=1&optical=1&printer=1`.
constexpr std::string_view kPythonSettledCube =
    R"({"configuration":{"kind":1,"turbo":false,"mhz":25,"colour":false,"dimensions":[16,0,64],"banks":[16,16,0,0],"dsp":"plain","dsp_memory":96,"floppy":true,"optical":true,"ethernet":false,"socket":"thin-wire","printer":true},)"
    R"("machine":{"kind":1,"model":"NeXTcube","enclosure":"cube","turbo":false,"colour":false,"nitro":false,"dimension":true,"cpu":"68040","mhz":25,"memory_mb":32,"banks":[16,16,0,0],"rtc":"MC68HC68T1","scsi":"NCR53C90A","nbic":true},)"
    R"("offers":{"kinds":[{"kind":0,"model":"NeXT Computer"},{"kind":1,"model":"NeXTcube"},{"kind":2,"model":"NeXTstation"}],"turbo":true,"colour":false,"dimension_slots":[2,4,6],"dimension_memory":[4,16,32,64],"clocks":[16,20,25,33],"memory":[8,16,32,64],"banks":[[4,16],[0,1,4,16],[0,1,4,16],[0,1,4,16]],"dsps":["none","plain","with-rom"],"dsp_memory":[24,96],"floppy":true,"optical":true,"ethernet":true,"printer":true,"sockets":[]}})";

/// The head of the tree's root as Python's `files.tree()` writes it, up to its entries.
constexpr std::string_view kPythonRootHead = R"({"name":"Previously","icon":"home","path":"/","kind":"folder","writable":true,"entries":[)";
/// The head of the Machines folder, up to its entries.
constexpr std::string_view kPythonMachinesHead = R"({"name":"Machines","icon":"folder","path":"/Machines","kind":"folder","writable":true,"entries":[)";
/// The head of the System folder, up to its entries.
constexpr std::string_view kPythonSystemHead = R"({"name":"System","icon":"folder","path":"/Machines/System","kind":"folder","writable":false,"entries":[)";
/// The head of the User folder, up to its entries.
constexpr std::string_view kPythonUserHead = R"({"name":"User","icon":"folder","path":"/Machines/User","kind":"folder","writable":true,"entries":[)";

/// The first entry of System.
constexpr std::string_view kPythonSystemFirst =
    R"({"kind":"machine","model":"NeXT Computer","enclosure":"cube","turbo":false,"colour":false,"nitro":false,"dimension":false,"cpu":"68030","mhz":25,"memory_mb":64,"banks":[16,16,16,16],"rtc":"MC68HC68T1","scsi":"NCR53C90","nbic":true,)"
    R"("id":"next-computer","name":"NeXT Computer","path":"/Machines/System/next-computer","set":"system",)"
    R"("configuration":{"kind":0,"turbo":false,"mhz":25,"colour":false,"dimensions":[0,0,0],"banks":[16,16,16,16],"dsp":"plain","dsp_memory":24,"floppy":false,"optical":true,"ethernet":true,"socket":"thin-wire","printer":false}})";

/// The sixth entry of System, a Nitro.
constexpr std::string_view kPythonSystemNitro =
    R"({"kind":"machine","model":"NeXTcube","enclosure":"cube","turbo":true,"colour":false,"nitro":true,"dimension":false,"cpu":"68040","mhz":40,"memory_mb":128,"banks":[32,32,32,32],"rtc":"MCCS1850","scsi":"NCR53C90A","nbic":true,)"
    R"("id":"nextcube-turbo-nitro","name":"NeXTcube Turbo Nitro","path":"/Machines/System/nextcube-turbo-nitro","set":"system",)"
    R"("configuration":{"kind":1,"turbo":true,"mhz":40,"colour":false,"dimensions":[0,0,0],"banks":[32,32,32,32],"dsp":"plain","dsp_memory":96,"floppy":true,"optical":false,"ethernet":true,"socket":"thin-wire","printer":false}})";

/// The entry of User for `kPythonSavedFile`.
constexpr std::string_view kPythonUserEntry =
    R"({"kind":"machine","model":"NeXTcube","enclosure":"cube","turbo":true,"colour":false,"nitro":false,"dimension":true,"cpu":"68040","mhz":33,"memory_mb":64,"banks":[32,32,0,0],"rtc":"MCCS1850","scsi":"NCR53C90A","nbic":true,)"
    R"("id":"My Cube","name":"My Cube","path":"/Machines/User/My Cube","set":"user",)"
    R"("configuration":{"kind":1,"turbo":true,"mhz":33,"colour":false,"dimensions":[32,0,0],"banks":[32,32,0,0],"dsp":"none","dsp_memory":96,"floppy":true,"optical":false,"ethernet":true,"socket":"twisted-pair","printer":true}})";

/** @brief An answer, its JSON and the body of a source read whole. */
struct Served {
  std::array<char, prvsly::admin::kAnswerBodyBytesMax> body{};  ///< The answer's JSON buffer, as large as a connection's.
  Answer answer{body};                                           ///< The answer.
  std::string json;                                              ///< The JSON body, or the source's bytes where the answer has one.

  /** @brief Whether the body holds a text. @param text What to look for. @return `true` if it does. */
  [[nodiscard]] bool Has(std::string_view text) const { return json.find(text) != std::string::npos; }
};

/** @brief The routes and their store. */
struct Rig {
  MemoryMachineStore store;                                  ///< Where both files are.
  prvsly::admin::FixedEmulator emulator;                     ///< What a machine written starts.
  unsigned arm_megahertz = 0;                               ///< Highest ARM clock on the test host.
  ConfigurationRoutes routes{store, {}, nullptr, {}, &emulator, arm_megahertz};  ///< The routes.
};

/**
 * @brief The bytes of a source, read in pieces as a connection reads it.
 * @param source The source.
 * @return Its bytes.
 */
std::string WholeOf(const prvsly::admin::BodySource &source) {
  std::string bytes;
  std::array<char, 1000> piece{};
  while (bytes.size() < source.Size()) {
    const std::size_t read = source.Read(bytes.size(), piece);
    if (read == 0) {
      break;
    }
    bytes.append(piece.data(), read);
  }
  return bytes;
}

/**
 * @brief Gives a request to the routes.
 * @param rig The routes.
 * @param method The method.
 * @param target The path and a query.
 * @param body The body.
 * @param served What it was answered with.
 */
void Serve(Rig &rig, Method method, std::string_view target, std::string_view body, Served &served) {
  const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(target) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  rig.routes.Handle(Request{.head = &head, .body = body, .source = 0, .now = 0.0}, served.answer);
  served.json = served.answer.Source() != nullptr ? WholeOf(*served.answer.Source()) : std::string(served.answer.Body().Written());
  Check(!served.answer.Body().Failed(), kName, "every answer fits the buffer a connection gives it");
}

/**
 * @brief Posts a body.
 * @param rig The routes.
 * @param path The path.
 * @param body The body.
 * @param served What it was answered with.
 */
void Post(Rig &rig, std::string_view path, std::string_view body, Served &served) { Serve(rig, Method::kPost, path, body, served); }

/**
 * @brief The text `previous.cfg` holds for a machine of the catalogue, written into an empty file.
 * @param identifier The machine's identifier.
 * @return The text.
 */
std::string ConfigOf(std::string_view identifier) {
  return prvsly::admin::ApplySettled({}, prvsly::admin::Settle(prvsly::admin::FindMachine(identifier)->machine)).text;
}

void TestWhichRoutesExist() {
  Rig rig;
  for (const std::string_view path : {"/api/machine/settled", "/api/files"}) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kNone, kName,
          "what is read needs a session, with GET only");
  }
  for (const std::string_view path : {"/api/machine", "/api/machine/save", "/api/machine/rename", "/api/machine/remove"}) {
    Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
          "what changes something needs a session, with POST only");
  }
  for (const std::string_view path : {"/api/machine/", "/api/machines", "/api/files/", "/api/status", "/api/machine/settled/x"}) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kNone, kName,
          "no other path is a route of the set");
  }
}

void TestTheSettledDraft() {
  Rig rig;
  Served station;
  Serve(rig, Method::kGet, "/api/machine/settled?kind=2&turbo=1&colour=1&mhz=33&banks=32%2C32%2C32%2C32&dsp=with-rom&dsp_memory=96&floppy=1&ethernet=1&socket=twisted-pair", {}, station);
  Check(station.answer.Status() == 200 && station.json == kSettledStation, kName, "a Turbo board alone does not unlock 40 MHz");
  Served empty;
  Serve(rig, Method::kGet, "/api/machine/settled", {}, empty);
  Check(empty.json == kPythonSettledEmpty, kName, "a draft of nothing is the Python admin's machine of nothing");
  Served cube;
  Serve(rig, Method::kGet, "/api/machine/settled?kind=1&dimensions=16%2C0%2C64&memory=32&floppy=1&optical=1&printer=1", {}, cube);
  Check(cube.json == kPythonSettledCube, kName, "boards in slots and a total of memory settle as the Python admin settles them");
  Rig fast{.arm_megahertz = 2400};
  Served overclocked;
  Serve(fast, Method::kGet, "/api/machine/settled?kind=1&mhz=80", {}, overclocked);
  Check(overclocked.Has(R"("clocks":[16,20,25,33,40,50,60,80])") && overclocked.Has(R"("mhz":80)") && overclocked.Has(R"("nitro":false)"),
        kName, "a fast Pi offers and keeps 80 MHz without a Turbo board");
  Served blank;
  Serve(rig, Method::kGet, "/api/machine/settled?kind=&turbo=yes&banks=", {}, blank);
  Check(blank.json == kPythonSettledEmpty, kName, "an empty value is none, and a flag is on only for 1");
}

void TestTheTreeOfTheMachines() {
  Rig rig;
  Served tree;
  Serve(rig, Method::kGet, "/api/files", {}, tree);
  Check(tree.answer.Status() == 200 && tree.answer.Source() != nullptr && tree.json.starts_with(std::string(kPythonRootHead) + std::string(kPythonMachinesHead) + std::string(kPythonSystemHead)),
        kName, "the root holds Machines, which holds System, each with the Python admin's members in its order");
  Check(tree.Has(std::string(kPythonSystemHead) + std::string(kPythonSystemFirst) + ",") && tree.Has(std::string(kPythonSystemNitro)), kName,
        "an entry of System is the Python admin's, kind written over in its place");
  Check(tree.json.ends_with("}]}]}]}") && !tree.Has("\"User\""), kName, "without a saved configuration there is no User folder");
  std::size_t entries = 0;
  for (std::size_t at = tree.json.find("\"set\":\"system\""); at != std::string::npos; at = tree.json.find("\"set\":\"system\"", at + 1)) {
    ++entries;
  }
  Check(entries == prvsly::admin::kCatalogueSize, kName, "System holds the eleven");
  Check(tree.Has(R"("id":"nextstation-turbo-color-nitro","name":"NeXTstation Turbo Color Nitro","path":"/Machines/System/nextstation-turbo-color-nitro")"), kName,
        "the last of them as well");

  rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
  Served saved;
  Serve(rig, Method::kGet, "/api/files", {}, saved);
  Check(saved.Has(std::string("]},") + std::string(kPythonUserHead) + std::string(kPythonUserEntry) + "]}]}]}"), kName,
        "a saved configuration is in User after System, written as the Python admin writes it");
  Check(tree.answer.Source()->Size() == tree.json.size() && WholeOf(*tree.answer.Source()) == tree.json, kName,
        "a tree that may still be sending keeps its bytes while a newer one is made");

  rig.store.MakeUnreadable(StoredFile::kSavedMachines);
  Served unreadable;
  Serve(rig, Method::kGet, "/api/files", {}, unreadable);
  Check(unreadable.json == tree.json, kName, "a saved file that cannot be read leaves User out, as one with nothing in it");
  rig.store.Put(StoredFile::kSavedMachines, "not json");
  Served broken;
  Serve(rig, Method::kGet, "/api/files", {}, broken);
  Check(broken.json == tree.json, kName, "so does one that is no list of configurations");
}

void TestATreeStillBeingSentIsNeverWrittenOver() {
  Rig rig;
  // The first tree holds a saved configuration no later tree holds, so a tree written over it shows.
  Served kept;
  Post(rig, "/api/machine/save", std::string(R"({"name":"First Cube","configuration":)") + std::string(kMyCube) + "}", kept);
  Check(kept.answer.Status() == 200, kName, "the first tree's own configuration is kept");
  Served first;
  Serve(rig, Method::kGet, "/api/files", {}, first);
  Check(first.Has("First Cube"), kName, "and is in the first tree");
  // Every request after the first finds another tree than the one before it, so each is a new text.
  for (std::size_t made = 1; made < prvsly::admin::kTreesKept; ++made) {
    if (made % 2 == 1) {
      rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
    } else {
      rig.store.MakeUnreadable(StoredFile::kSavedMachines);
    }
    Served next;
    Serve(rig, Method::kGet, "/api/files", {}, next);
    Check(next.answer.Status() == 200, kName, "each connection is lent a tree of its own");
  }
  rig.store.MakeUnreadable(StoredFile::kSavedMachines);  // the last request above found a saved file, so this tree differs from it
  Served past;
  Serve(rig, Method::kGet, "/api/files", {}, past);
  Check(past.answer.Status() == 503 && past.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName,
        "with every tree still being sent, one more request is refused");
  Check(WholeOf(*first.answer.Source()) == first.json, kName, "and the first tree still being sent keeps its bytes");
  first.answer.Source()->Release();
  rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
  Served again;
  Serve(rig, Method::kGet, "/api/files", {}, again);
  Check(again.answer.Status() == 200 && again.Has(std::string(kPythonUserHead)), kName, "a tree given back is lent again");
}

void TestSavingAConfiguration() {
  Rig rig;
  Served kept;
  Post(rig, "/api/machine/save", std::string(R"({"name":"  My Cube ","configuration":)") + std::string(kMyCube) + "}", kept);
  Check(kept.answer.Status() == 200 && kept.json == R"({"ok":true,"reason":"saved.kept","name":"My Cube"})", kName, "a configuration is kept under its name, without the blanks around it");
  Check(rig.store.Text(StoredFile::kSavedMachines) == std::string(kPythonSavedFile), kName, "and the file holds what the Python admin writes");

  const std::array<std::pair<std::string_view, std::string_view>, 6> refused{{
      {R"({"configuration":{}})", R"({"ok":false,"reason":"saved.name-needed"})"},
      {R"({"name":"0123456789012345678901234567890123456789012345678"})", R"({"ok":false,"reason":"saved.name-too-long","most":48})"},
      {R"({"name":"a/b"})", R"({"ok":false,"reason":"saved.name-has-a-separator"})"},
      {R"({"name":"a\u0007b"})", R"({"ok":false,"reason":"saved.name-has-a-control-character"})"},
      {R"({"name":"nextcube turbo"})", R"({"ok":false,"reason":"saved.name-taken","name":"nextcube turbo"})"},
      {R"({"name":"New","replacing":"Nobody"})", R"({"ok":false,"reason":"saved.no-such","asked":"Nobody"})"},
  }};
  for (const auto &[body, expected] : refused) {
    Served served;
    Post(rig, "/api/machine/save", body, served);
    Check(served.answer.Status() == 409 && served.json == expected, kName, "a name or a replacement that cannot be is refused with its reason and values");
  }
  Served taken;
  Post(rig, "/api/machine/save", R"({"name":"my cube"})", taken);
  Check(taken.json == R"({"ok":false,"reason":"saved.name-taken","name":"my cube"})", kName, "a saved configuration's name is taken in any case");
  Served replaced;
  Post(rig, "/api/machine/save", R"({"name":"Other","replacing":"My Cube","configuration":{"kind":2}})", replaced);
  Check(replaced.json == R"({"ok":true,"reason":"saved.kept","name":"Other"})" && rig.store.Text(StoredFile::kSavedMachines)->find("\"name\": \"My Cube\"") == std::string::npos, kName,
        "a saved one is replaced under a new name");
  Served empty;
  Post(rig, "/api/machine/save", {}, empty);
  Check(empty.answer.Status() == 409 && empty.json == R"({"ok":false,"reason":"saved.name-needed"})", kName, "an empty body names nothing");
}

void TestSavingWhereTheFileFails() {
  Rig rig;
  rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
  rig.store.FailNextReplace();
  Served unwritten;
  Post(rig, "/api/machine/save", R"({"name":"Second"})", unwritten);
  Check(unwritten.answer.Status() == 409 && unwritten.json == R"({"ok":false,"reason":"saved.could-not-write","detail":"cannot write"})", kName,
        "a file that cannot be written is said so");
  Check(rig.store.Text(StoredFile::kSavedMachines) == std::string(kPythonSavedFile), kName, "and holds what it held");
  rig.store.MakeUnreadable(StoredFile::kSavedMachines);
  Served unread;
  Post(rig, "/api/machine/save", R"({"name":"Second"})", unread);
  Check(unread.answer.Status() == 409 && unread.json == R"({"ok":false,"reason":"saved.not-readable","detail":"cannot read"})", kName,
        "a file that cannot be read changes nothing and is said so");
  rig.store.Put(StoredFile::kSavedMachines, "[1,2]");
  Served broken;
  Post(rig, "/api/machine/save", R"({"name":"Second"})", broken);
  Check(broken.answer.Status() == 409 && broken.Has(R"({"ok":false,"reason":"saved.not-readable","detail":")") && !broken.Has(R"("detail":"")") &&
            rig.store.Text(StoredFile::kSavedMachines) == "[1,2]",
        kName, "nor does one that is no list, with why it is none");
  Check(rig.store.Replaces() == 1, kName, "only the write that failed was tried");
}

void TestRenamingAndRemoving() {
  Rig rig;
  rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
  Served renamed;
  Post(rig, "/api/machine/rename", R"({"machine":"My Cube","name":"Cube Two"})", renamed);
  Check(renamed.answer.Status() == 200 && renamed.json == R"({"ok":true,"reason":"saved.renamed","name":"Cube Two","was":"My Cube"})", kName,
        "a saved configuration is renamed, with the name it had");
  Check(rig.store.Text(StoredFile::kSavedMachines)->find("\"name\": \"Cube Two\"") != std::string::npos, kName, "in the file");
  Served nobody;
  Post(rig, "/api/machine/rename", R"({"machine":"My Cube","name":"Three"})", nobody);
  Check(nobody.answer.Status() == 409 && nobody.json == R"({"ok":false,"reason":"saved.no-such","asked":"My Cube"})", kName, "a name nobody has is refused, the name handed back");
  Served catalogue;
  Post(rig, "/api/machine/rename", R"({"machine":"nextcube","name":"Three"})", catalogue);
  Check(catalogue.json == R"({"ok":false,"reason":"saved.no-such","asked":"nextcube"})", kName, "a machine of the catalogue cannot be renamed");
  Served removed;
  Post(rig, "/api/machine/remove", R"({"machine":"Cube Two"})", removed);
  Check(removed.answer.Status() == 200 && removed.json == R"({"ok":true,"reason":"saved.removed","name":"Cube Two"})", kName, "a saved configuration is taken away");
  Served gone;
  Post(rig, "/api/machine/remove", {}, gone);
  Check(gone.answer.Status() == 409 && gone.json == R"({"ok":false,"reason":"saved.no-such","asked":null})", kName, "a request naming none is handed back null");
  Served number;
  Post(rig, "/api/machine/remove", R"({"machine":7})", number);
  Check(number.json == R"({"ok":false,"reason":"saved.no-such","asked":7})", kName, "and a number as the number it was");
  Served list;
  Post(rig, "/api/machine/remove", R"({"machine":[1]})", list);
  Check(list.json == R"({"ok":false,"reason":"saved.no-such","asked":null})", kName, "an array or an object is handed back as null");
}

void TestUnreadableBodies() {
  Rig rig;
  for (const std::string_view path : {"/api/machine", "/api/machine/save", "/api/machine/rename", "/api/machine/remove"}) {
    for (const std::string_view body : {"not json", "[1]", "\"text\"", "{\"a\":"}) {
      Served served;
      Post(rig, path, body, served);
      Check(served.answer.Status() == 400 && served.answer.Reason() == prvsly::admin::kReasonUnreadable, kName, "a body that is no JSON object is unreadable");
    }
  }
  Check(rig.store.Replaces() == 0, kName, "and changes nothing");
}

void TestChoosingAMachine() {
  Rig rig;
  rig.store.Put(StoredFile::kEmulatorConfig, "[System]\nnMachineType = 0\n\n[Sound]\nbEnableSound = TRUE\n");
  const prvsly::AppliedConfig expected =
      prvsly::admin::ApplySettled(*rig.store.Text(StoredFile::kEmulatorConfig), prvsly::admin::Settle(prvsly::admin::FindMachine("nextcube-turbo")->machine));
  Served chosen;
  Post(rig, "/api/machine", R"({"machine":"nextcube-turbo"})", chosen);
  Check(chosen.answer.Status() == 200 &&
            chosen.json.starts_with(R"({"ok":true,"reason":"machine.running","machine":"NeXTcube Turbo","lines":)" + std::to_string(expected.changed) + ",\"configuration\":{"),
        kName, "a machine of the catalogue is running, by its name and the lines that changed");
  Check(rig.emulator.TimesAsked(prvsly::admin::kAskedFileSettings) == 1, kName, "the NeXT is asked to start with the file the machine was written into");
  Check(rig.store.Text(StoredFile::kEmulatorConfig) == expected.text && expected.changed > 0, kName, "previous.cfg holds what ApplySettled wrote");
  const prvsly::Settings written = prvsly::admin::WrittenFor(prvsly::admin::Settle(prvsly::admin::FindMachine("nextcube-turbo")->machine));
  bool every = true;
  for (const prvsly::Setting &setting : written.entries) {
    every = every && rig.store.Text(StoredFile::kEmulatorConfig)->find(std::string(setting.key) + " = " + setting.value + "\n") != std::string::npos;
  }
  Check(every && rig.store.Text(StoredFile::kEmulatorConfig)->find("bEnableSound = TRUE") != std::string::npos, kName,
        "every key of WrittenFor stands in it, and the rest is as it was");
  Check(chosen.Has(R"("catalogue":"nextcube-turbo"})"), kName, "and the answer says what the file holds now, as the status does");

  Served again;
  Post(rig, "/api/machine", R"({"machine":"nextcube-turbo"})", again);
  Check(again.answer.Status() == 200 && again.json.starts_with(R"({"ok":true,"reason":"machine.was-already-set","machine":"NeXTcube Turbo","configuration":)"), kName,
        "the machine the file holds already is said to be set");
  Check(rig.store.Replaces() == 1 && rig.emulator.TimesAsked(prvsly::admin::kAskedFileSettings) == 1, kName, "and the file is not written again, nor the NeXT started");

  rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
  Served saved;
  Post(rig, "/api/machine", R"({"machine":"My Cube"})", saved);
  Check(saved.answer.Status() == 200 && saved.json.starts_with(R"({"ok":true,"reason":"machine.running","machine":"My Cube","lines":)") &&
            saved.Has(R"("catalogue":"My Cube"})"),
        kName, "a saved configuration is set by its name, and the status names it");
}

/// `previous.cfg` as the admin reads it before it writes a machine into it: a NeXT Computer with its sound on.
constexpr std::string_view kSoundOnConfig = "[System]\nnMachineType = 0\n\n[Sound]\nbEnableSound = TRUE\n";
/// The same file as the emulator saves it between the admin's read and its write: the sound switched off in the Cockpit.
constexpr std::string_view kSoundOffConfig = "[System]\nnMachineType = 0\n\n[Sound]\nbEnableSound = FALSE\n";

/** @brief A save of the emulator between the admin's read and its write stays: the machine is written into the emulator's text. */
void TestChoosingAMachineWhileTheEmulatorSaves() {
  Rig rig;
  rig.store.Put(StoredFile::kEmulatorConfig, kSoundOnConfig);
  rig.store.ChangeBeforeNextReplace(kSoundOffConfig);
  Served chosen;
  Post(rig, "/api/machine", R"({"machine":"nextcube-turbo"})", chosen);
  const prvsly::AppliedConfig expected = prvsly::admin::ApplySettled(kSoundOffConfig, prvsly::admin::Settle(prvsly::admin::FindMachine("nextcube-turbo")->machine));
  Check(chosen.answer.Status() == 200 && rig.store.Text(StoredFile::kEmulatorConfig) == expected.text, kName,
        "a save of the emulator between the admin's read and its write stays, with the machine written into it");
}

void TestChoosingAMachineThatCannotBe() {
  Rig rig;
  Served nobody;
  Post(rig, "/api/machine", R"({"machine":"nextpad"})", nobody);
  Check(nobody.answer.Status() == 409 && nobody.json.starts_with(R"({"ok":false,"reason":"machine.no-such","asked":"nextpad","configuration":null,"error":"no such file"})"), kName,
        "a machine nobody has is refused, the identifier handed back");
  Served nothing;
  Post(rig, "/api/machine", {}, nothing);
  Check(nothing.json.starts_with(R"({"ok":false,"reason":"machine.no-such","asked":null,)"), kName, "a request naming none is handed back null");
  Served absent;
  Post(rig, "/api/machine", R"({"machine":"nextcube"})", absent);
  Check(absent.answer.Status() == 409 && absent.json.starts_with(R"({"ok":false,"reason":"file.not-readable","detail":"cannot read",)"), kName,
        "a previous.cfg that is not there cannot be written into");
  rig.store.Put(StoredFile::kEmulatorConfig, "[System]\n");
  rig.store.FailNextReplace();
  Served unwritten;
  Post(rig, "/api/machine", R"({"machine":"nextcube"})", unwritten);
  Check(unwritten.answer.Status() == 409 && unwritten.json.starts_with(R"({"ok":false,"reason":"file.not-readable","detail":"cannot write",)") &&
            rig.store.Text(StoredFile::kEmulatorConfig) == "[System]\n",
        kName, "a previous.cfg that cannot be written is said so, and holds what it held");
  Check(rig.emulator.AskedFor().empty(), kName, "and no machine that was not written starts the NeXT");
  rig.store.MakeUnreadable(StoredFile::kSavedMachines);
  Served unread;
  Post(rig, "/api/machine", R"({"machine":"Mine"})", unread);
  Check(unread.answer.Status() == 409 && unread.json.starts_with(R"({"ok":false,"reason":"saved.not-readable","detail":"cannot read",)"), kName,
        "a name the catalogue lacks, while the saved file cannot be read, is said so");
  Served catalogue;
  Post(rig, "/api/machine", R"({"machine":"nextcube"})", catalogue);
  Check(catalogue.answer.Status() == 200, kName, "while a machine of the catalogue does not need the saved file");
}

/**
 * @brief The members the status adds, as a status object holding nothing else writes them.
 * @param routes The routes.
 * @return The JSON.
 */
std::string StatusOf(const ConfigurationRoutes &routes) {
  std::array<char, prvsly::admin::kAnswerBodyBytesMax> buffer{};
  prvsly::json::Writer writer(buffer);
  writer.BeginObject();
  routes.WriteStatus(writer);
  writer.EndObject();
  Check(!writer.Failed(), kName, "the status fits the buffer a connection gives an answer");
  return std::string(writer.Written());
}

/**
 * @brief What follows the configuration in the status of a store that knows no file's time, on a machine with no system's disk.
 * @param configured Whether `previous.cfg` reads as a configuration.
 * @return The file's members and the readiness, and the end of the status's object.
 */
std::string TailOf(bool configured) {
  return std::string(R"(,"file":{"changed_at":null,"newer_than_the_machine":null,"written_by_us":null},"ready":{"emulator":true,"system":false,"configuration":)") +
         (configured ? "true" : "false") + R"(,"set_up":false}})";
}

void TestSavedClocks() {
  for (const int mhz : {40, 50, 60, 80}) {
    for (const bool turbo : {false, true}) {
      for (const bool variable : {false, true}) {
        Rig rig{.arm_megahertz = 2400};
        const std::string speed = variable ? "bRealtime = TRUE\n" : "bRealtime = FALSE\n";
        rig.store.Put(StoredFile::kEmulatorConfig, "[System]\nnCpuFreq = 25\n" + speed);
        const std::string clock = std::to_string(mhz);
        const std::string draft = std::string(R"({"name":"Clock","configuration":{"kind":1,"turbo":)") +
                                  (turbo ? "true" : "false") + R"(,"mhz":)" + clock + "}}";
        Served saved;
        Post(rig, "/api/machine/save", draft, saved);
        Check(saved.answer.Status() == 200, kName, "the faster clock can be saved");
        Served loaded;
        Post(rig, "/api/machine", R"({"machine":"Clock"})", loaded);
        const auto text = rig.store.Text(StoredFile::kEmulatorConfig);
        Check(loaded.answer.Status() == 200 && text && text->find("nCpuFreq = " + clock + "\n") != std::string::npos &&
                  text->find(speed) != std::string::npos,
              kName, "loading a saved machine writes its clock and preserves Variable Speed");
        const std::string status = StatusOf(rig.routes);
        Check(status.find(R"("mhz":)" + clock + ",") != std::string::npos &&
                  status.find(turbo && mhz == 40 ? R"("nitro":true)" : R"("nitro":false)") != std::string::npos,
              kName, "reading previous.cfg recovers the clock and identifies only a Turbo at 40 MHz as Nitro");
      }
    }
  }
}

void TestTheStatus() {
  Rig rig;
  Check(StatusOf(rig.routes) == R"({"configuration":null,"error":"no such file")" + TailOf(false), kName, "a previous.cfg that is not there is no configuration, and said so");
  rig.store.MakeUnreadable(StoredFile::kEmulatorConfig);
  Check(StatusOf(rig.routes) == R"({"configuration":null,"error":"no such file")" + TailOf(false), kName, "so is one that cannot be read, as configparser skips it");
  rig.store.Put(StoredFile::kEmulatorConfig, "nMachineType = 1\n");
  Check(StatusOf(rig.routes) ==
            std::string(R"({"configuration":null,"error":")") + std::string(prvsly::ConfigProblemText(prvsly::ConfigProblem::kNoSectionHeader)) + "\"" + TailOf(false),
        kName, "one that is no configuration says why");
  rig.store.Put(StoredFile::kEmulatorConfig, ConfigOf("nextstation-color"));
  Check(StatusOf(rig.routes) ==
            R"({"configuration":{"kind":2,"model":"NeXTstation","enclosure":"station","turbo":false,"colour":true,"nitro":false,"dimension":false,"cpu":"68040","mhz":25,"memory_mb":32,"banks":[8,8,8,8],"rtc":"MC68HC68T1","scsi":"NCR53C90A","nbic":false,"disk":null,"catalogue":"nextstation-color"})" +
                TailOf(true),
        kName, "a machine of the catalogue is described, with no disk and its identifier");
  rig.store.Put(StoredFile::kEmulatorConfig, ConfigOf("nextcube-turbo-nitro") + "[HardDisk]\nbDiskInserted0 = TRUE\nszImageName0 = /disks/NeXTSTEP 3.3.img\n");
  const std::string nitro = StatusOf(rig.routes);
  Check(nitro.find(R"("nitro":true,)") != std::string::npos && nitro.ends_with(R"("disk":"NeXTSTEP 3.3.img","catalogue":"nextcube-turbo-nitro"})" + TailOf(true)), kName,
        "a Nitro is told from its plain twin, and the disk it boots is named");

  const prvsly::admin::SavedRead read = prvsly::admin::ParseSaved(kPythonSavedFile);
  rig.store.Put(StoredFile::kEmulatorConfig, prvsly::admin::ApplySettled({}, read.machines->front().machine).text);
  Check(StatusOf(rig.routes).ends_with(R"("disk":null,"catalogue":null})" + TailOf(true)), kName, "a machine of nobody's is described with no identifier");
  rig.store.Put(StoredFile::kSavedMachines, kPythonSavedFile);
  Check(StatusOf(rig.routes).ends_with(R"("disk":null,"catalogue":"My Cube"})" + TailOf(true)), kName, "and by its name once it is saved");
  rig.store.MakeUnreadable(StoredFile::kSavedMachines);
  Check(StatusOf(rig.routes).ends_with(R"("catalogue":null})" + TailOf(true)), kName, "a saved file that cannot be read leaves the catalogue alone to match");
}

/// When the test's `previous.cfg` was written: `1790000000`, seconds since 1970 UTC, a moment in 2026.
constexpr std::int64_t kWrittenAt = 1'790'000'000;

void TestTheStatusSaysWhatTheFileIsAndWhetherTheMachineIsSetUp() {
  MemoryMachineStore store;
  FixedSystems systems;
  const ConfigurationRoutes routes{store, {}, &systems};
  store.SetChangedAt(StoredFile::kEmulatorConfig, kWrittenAt);
  const std::string written = StatusOf(routes);
  Check(written.find(R"("file":{"changed_at":)" + std::to_string(kWrittenAt) + R"(,"newer_than_the_machine":null,"written_by_us":null})") != std::string::npos, kName,
        "the file says when it was written, as the store has it, and leaves what the device keeps no record of null");
  Check(written.find(R"("ready":{"emulator":true,"system":false,"configuration":false,"set_up":false})") != std::string::npos, kName,
        "a machine with neither a system nor a configuration is not set up");
  systems.here = true;
  Check(StatusOf(routes).find(R"("ready":{"emulator":true,"system":true,"configuration":false,"set_up":false})") != std::string::npos, kName,
        "a system alone does not set it up");
  store.Put(StoredFile::kEmulatorConfig, ConfigOf("nextcube"));
  Check(StatusOf(routes).ends_with(R"("ready":{"emulator":true,"system":true,"configuration":true,"set_up":true}})"), kName,
        "a system and a configuration together do, the emulator being the kernel's own");
  systems.here = false;
  Check(StatusOf(routes).ends_with(R"("ready":{"emulator":true,"system":false,"configuration":true,"set_up":false}})"), kName,
        "and a configuration without a system does not");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestTheSettledDraft();
  TestTheTreeOfTheMachines();
  TestATreeStillBeingSentIsNeverWrittenOver();
  TestSavingAConfiguration();
  TestSavingWhereTheFileFails();
  TestRenamingAndRemoving();
  TestUnreadableBodies();
  TestChoosingAMachine();
  TestChoosingAMachineWhileTheEmulatorSaves();
  TestChoosingAMachineThatCannotBe();
  TestSavedClocks();
  TestTheStatus();
  TestTheStatusSaysWhatTheFileIsAndWhetherTheMachineIsSetUp();
  return prvsly::test::Finish();
}
