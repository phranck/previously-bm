/**
 * @file software_routes_test.cpp
 * @brief Tests the routes of the software catalog (`software_routes.hpp`): which routes exist, the listing, the changes and their refusals, the covers, the lookup, the download, and the Software folder of the File Viewer's tree.
 *
 * Each test hands a request to the routes as the frame would, with an answer
 * buffer of the size the connection gives one, reads the body lent to the
 * answer, and gives it back as the connection does once it is sent. The store
 * is `MemorySoftwareStore`, the images land in a `MemoryDiscStore`, the web is
 * a `MemoryTransport`, and the system the machine boots comes from
 * `FixedSystems`. A `Rig` runs lookups and downloads inside their requests, as
 * the desktop does; a `HeldRig` runs them where a test says, as the Pi's job
 * tasks run them later. The JSON expected is what the Python admin's
 * `_software()`, `_keep_software()`, `_change_software()`,
 * `_look_up_software()`, `_download_software()` and
 * `files._software_folder()` write, with the cover's stamp of `CoverStamp()`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/fixed_systems.hpp"
#include "interface/admin-frame/job_runner.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-software/memory_disc_store.hpp"
#include "interface/admin-software/memory_software_store.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_covers.hpp"
#include "interface/admin-software/software_reasons.hpp"
#include "interface/admin-software/software_routes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::FixedSystems;
using prvsly::admin::MemoryDiscStore;
using prvsly::admin::MemorySoftwareStore;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::SoftwareRoutes;
using prvsly::fetch::MemoryTransport;
using prvsly::fetch::OkResponse;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "software routes";

/// The system the tests' machine boots where it boots one: `"nextstep-3.3"`, the one the shipped entry is for.
constexpr std::string_view kBooted = "nextstep-3.3";

/// The groups and systems every listing names, as the Python admin's `_software()` writes them.
constexpr std::string_view kPythonGroupsAndSystems =
    R"("groups":[{"identifier":"developer","name":"Developer"},{"identifier":"tools","name":"Tools"},{"identifier":"applications","name":"Applications"},{"identifier":"games","name":"Games"}],)"
    R"("systems":[{"identifier":"nextstep-2.2","name":"NeXTSTEP 2.2"},{"identifier":"nextstep-3.0","name":"NeXTSTEP 3.0"},{"identifier":"nextstep-3.2","name":"NeXTSTEP 3.2"},)"
    R"({"identifier":"nextstep-3.3","name":"NeXTSTEP 3.3"},{"identifier":"openstep-4.0","name":"OPENSTEP 4.0"},{"identifier":"openstep-4.2","name":"OPENSTEP 4.2"}],)";

/// What a package as the Python tests' `a_package()` sends: Emacs, a file for NeXTSTEP 3.3 and OPENSTEP 4.2, without a cover.
constexpr std::string_view kEmacs =
    R"({"name":"Emacs","description":"The editor.","group":"tools","version":"21.4","systems":["nextstep-3.3","openstep-4.2"],"address":"https://example.org/emacs.tar.gz",)"
    R"("size":4000000,"algorithm":"sha256","digest":"abababababababababababababababababababababababababababababababab","kind":"file","cover":""})";

/// The Developer CD as the browser sends it back, every field as shipped.
constexpr std::string_view kDeveloperSent =
    R"({"name":"NeXTSTEP 3.3 Developer","description":"Compiler, Interface Builder, Project Builder and the documentation for NeXTSTEP 3.3.","group":"developer","version":"3.3",)"
    R"("systems":["nextstep-3.3"],"address":"https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso","size":403111936,"algorithm":"sha1",)"
    R"("digest":"268c66059c3c48df3bb4d2498785f2459bfa73cd","kind":"disc","cover":"https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg"})";

/// How a listing ends where nothing was downloaded and the room cannot be told, after `removed`.
constexpr std::string_view kNoDownload = R"(,"download":null,"room":null)";

/// The first bytes of a JPEG picture, enough for `CoverKind()`.
constexpr std::array<std::uint8_t, 4> kJpeg{0xff, 0xd8, 0xff, 0xe0};

/**
 * @brief The shipped Developer CD as the Python admin's `described()` writes it, up to the end of its members.
 * @return Its members, without the closing brace.
 */
std::string DescribedDeveloper() {
  return R"({"identifier":"nextstep-3.3-developer","name":"NeXTSTEP 3.3 Developer","description":"Compiler, Interface Builder, Project Builder and the documentation for NeXTSTEP 3.3.",)"
         R"("group":"developer","version":"3.3","systems":["nextstep-3.3"],"address":"https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso","size":403111936,)"
         R"("algorithm":"sha1","digest":"268c66059c3c48df3bb4d2498785f2459bfa73cd","kind":"disc","cover":"https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg",)"
         R"("for":["NeXTSTEP 3.3"],"source":"archive.org","picture":"/api/software/cover?entry=nextstep-3.3-developer&v=)" +
         prvsly::admin::CoverStamp("https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg") + R"(","page":"https://archive.org/details/NeXTSTEP33CISC")";
}

/**
 * @brief The listing with nothing changed, as `GET /api/software` answers it.
 * @param booted What `booted` holds, as JSON.
 * @return The listing's members after `booted`, then the end of the object.
 */
std::string ShippedListing(std::string_view booted) {
  return R"("booted":)" + std::string(booted) + "," + std::string(kPythonGroupsAndSystems) + R"("entries":[)" + DescribedDeveloper() + R"(,"origin":"shipped","downloaded":false}],"removed":[])" +
         std::string(kNoDownload) + "}";
}

/** @brief An answer, its JSON buffer, and the body read from it. */
struct Served {
  std::array<char, prvsly::admin::kAnswerBodyBytesMax> body{};  ///< The answer's JSON buffer, as large as a connection's.
  Answer answer{body};                                           ///< The answer.
  std::string json;                                              ///< The body: the lent source's bytes where the answer has one, the JSON buffer otherwise.

  /** @brief Whether the body holds a text. @param text What to look for. @return `true` if it does. */
  [[nodiscard]] bool Has(std::string_view text) const { return json.find(text) != std::string::npos; }

  /**
   * @brief The answer's head, as the connection writes it.
   * @return The head's text.
   */
  [[nodiscard]] std::string Head() const {
    std::array<char, prvsly::admin::kAnswerBodyBytesMax> out{};
    return {out.data(), answer.Write(out)};
  }
};

/** @brief A log that keeps its lines. */
class KeptLog final : public prvsly::admin::LogSink {
public:
  /**
   * @brief Keeps a line.
   * @param line The line.
   */
  void Write(std::string_view line) override { lines.emplace_back(line); }

  std::vector<std::string> lines{};  ///< The lines, in order; none at the start.
};

/** @brief A runner that takes a job and runs it only when a test says so, as the Pi's job task runs it later. */
class HeldRunner final : public prvsly::admin::JobRunner {
public:
  /**
   * @brief Takes a job, where none is held.
   * @param job The job.
   * @return `true` where it is taken; `false` while another is held.
   */
  [[nodiscard]] bool Begin(prvsly::admin::Job &job) override {
    if (held != nullptr) {
      return false;
    }
    held = &job;
    return true;
  }

  /** @brief Runs the job held, whole, and lets it go. */
  void RunHeld() {
    if (held != nullptr) {
      held->Work();
      held = nullptr;
    }
  }

  prvsly::admin::Job *held = nullptr;  ///< The job taken and not run yet; `nullptr` while none is.
};

/** @brief The routes, their stores, the machine's systems, and a transport and log of their own; the lookups and downloads run inside their requests. */
struct Rig {
  MemorySoftwareStore store;    ///< Where the file of changes and the covers are.
  MemoryDiscStore discs;        ///< Where downloaded images land; empty, with room that cannot be told, at the start.
  FixedSystems systems;         ///< Which system the machine boots; none at the start.
  MemoryTransport transport;    ///< What the web answers; nothing at the start.
  KeptLog log;                  ///< The lines the routes log.
  SoftwareRoutes routes{store, discs, &systems, {.lookup_transport = &transport, .download_transport = &transport, .log = &log}};  ///< The routes.
};

/** @brief A rig whose lookups and downloads run later, each in a runner a test runs. */
struct HeldRig {
  MemorySoftwareStore store;    ///< Where the file of changes and the covers are.
  MemoryDiscStore discs;        ///< Where downloaded images land.
  FixedSystems systems;         ///< Which system the machine boots; none at the start.
  MemoryTransport transport;    ///< What the web answers; nothing at the start.
  HeldRunner lookups;           ///< Where a lookup runs.
  HeldRunner downloads;         ///< Where a download runs.
  SoftwareRoutes routes{store, discs, &systems,
                        {.lookup_transport = &transport, .download_transport = &transport, .lookup_runner = &lookups, .download_runner = &downloads, .log = nullptr}};  ///< The routes.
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

/** @brief Whether a connection is done with the body it was lent once it has read it. */
enum class Sent : std::uint8_t {
  kGivenBack,  ///< It is sent and given back, as a connection does; the default.
  kHeld,       ///< It is still being sent, so the routes cannot lend it again.
};

/**
 * @brief Reads the body of an answer, and gives what was lent back as a connection does.
 * @param served The answer.
 * @param sent Whether the body lent is given back once read; `kGivenBack` by default.
 */
void ReadServed(Served &served, Sent sent = Sent::kGivenBack) {
  const prvsly::admin::BodySource *source = served.answer.Source();
  served.json = source != nullptr ? WholeOf(*source) : std::string(served.answer.Body().Written());
  if (source != nullptr && sent == Sent::kGivenBack) {
    source->Release();
  }
  Check(!served.answer.Body().Failed(), kName, "every answer fits the buffer a connection gives it");
}

/**
 * @brief Gives a request to the routes.
 * @param rig The routes, a `Rig` or a `HeldRig`.
 * @param method The method.
 * @param target The path and a query.
 * @param body The body.
 * @param served What it was answered with.
 * @param sent Whether the body lent is given back once read; `kGivenBack` by default.
 */
template <typename AnyRig>
void Serve(AnyRig &rig, Method method, std::string_view target, std::string_view body, Served &served, Sent sent = Sent::kGivenBack) {
  const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(target) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  rig.routes.Handle(Request{.head = &head, .body = body, .source = 0, .now = 0.0}, served.answer);
  ReadServed(served, sent);
}

/**
 * @brief Posts a body.
 * @param rig The routes.
 * @param path The path.
 * @param body The body.
 * @param served What it was answered with.
 */
template <typename AnyRig>
void Post(AnyRig &rig, std::string_view path, std::string_view body, Served &served) {
  Serve(rig, Method::kPost, path, body, served);
}

/**
 * @brief A request to save, as the browser sends it.
 * @param entry The entry's fields, an object.
 * @param replacing The identifier written over, as JSON; empty to add.
 * @return The body.
 */
std::string SaveBody(std::string_view entry, std::string_view replacing = {}) {
  return R"({"entry":)" + std::string(entry) + (replacing.empty() ? std::string{} : R"(,"replacing":)" + std::string(replacing)) + "}";
}

/**
 * @brief The Software folder as the File Viewer's tree holds it, in an array of its own.
 * @param routes The routes.
 * @return The array's JSON.
 */
std::string FoldersOf(SoftwareRoutes &routes) {
  std::vector<char> buffer(prvsly::admin::kSoftwareAnswerRoomStart);
  prvsly::json::Writer writer(buffer);
  writer.BeginArray();
  routes.WriteFolders(writer);
  writer.EndArray();
  Check(!writer.Failed(), kName, "the folder fits");
  return std::string(writer.Written());
}

void TestWhichRoutesExist() {
  Rig rig;
  for (const std::string_view path : {"/api/software", "/api/software/cover"}) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession, kName, "what is read needs a session");
  }
  for (const std::string_view path : {"/api/software", "/api/software/remove", "/api/software/restore", "/api/software/lookup", "/api/software/download"}) {
    Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession, kName, "what changes something needs a session, with POST");
  }
  for (const std::string_view path : {"/api/software/remove", "/api/software/restore", "/api/software/lookup", "/api/software/download"}) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName, "and with POST only");
  }
  Check(rig.routes.AccessOf(Method::kPost, "/api/software/cover") == RouteAccess::kNone, kName, "a cover is only read");
  for (const std::string_view path : {"/api/software/", "/api/softwares", "/api/software/cover/x", "/api/files"}) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kNone, kName,
          "no other path is a route of the set");
  }
}

void TestTheListing() {
  Rig rig;
  Served shipped;
  Serve(rig, Method::kGet, "/api/software", {}, shipped);
  Check(shipped.answer.Status() == 200 && shipped.json == "{" + ShippedListing("null"), kName, "with nothing changed the catalog is the shipped list, on a machine that boots nothing");
  Check(shipped.Head().find("Cache-Control: no-store") != std::string::npos, kName, "and the browser keeps none of it");
  rig.systems.booted = kBooted;
  Served booted;
  Serve(rig, Method::kGet, "/api/software", {}, booted);
  Check(booted.json == "{" + ShippedListing(R"("nextstep-3.3")"), kName, "the system the machine boots stands beside it");

  rig.store.Put("{ not json");
  Served broken;
  Serve(rig, Method::kGet, "/api/software", {}, broken);
  Check(broken.json == booted.json, kName, "a file that cannot be read leaves the shipped list");
  rig.store.MakeUnreadable();
  Served unread;
  Serve(rig, Method::kGet, "/api/software", {}, unread);
  Check(unread.json == booted.json, kName, "as does one the card cannot read");
}

void TestChangingTheCatalog() {
  Rig rig;
  Served added;
  Post(rig, "/api/software", SaveBody(kEmacs), added);
  Check(added.answer.Status() == 200 && added.json.starts_with(R"({"ok":true,"reason":"software.kept","name":"Emacs","booted":null,)") &&
            added.Has(R"("identifier":"emacs","name":"Emacs",)") && added.Has(R"("for":["NeXTSTEP 3.3","OPENSTEP 4.2"],"source":"example.org","picture":null,"page":"","origin":"added","downloaded":false}],"removed":[],"download":null,"room":null})"),
        kName, "an entry is added, and the answer is the catalog as it stands then");
  Check(rig.store.Replaces() == 1 && rig.store.Text() && rig.store.Text()->find("\"identifier\": \"emacs\"") != std::string::npos, kName, "and the file holds it");

  Served edited;
  Post(rig, "/api/software", SaveBody(R"({"name":"GNU Emacs")" + std::string(kEmacs.substr(std::string_view(R"({"name":"Emacs")").size())), R"("emacs")"), edited);
  Check(edited.answer.Status() == 200 && edited.json.starts_with(R"({"ok":true,"reason":"software.kept","name":"GNU Emacs",)") &&
            edited.Has(R"("identifier":"emacs","name":"GNU Emacs",)"),
        kName, "an entry is written over, and keeps its identifier");

  Served removed;
  Post(rig, "/api/software/remove", R"({"entry":"nextstep-3.3-developer"})", removed);
  Check(removed.answer.Status() == 200 && removed.json.starts_with(R"({"ok":true,"reason":"software.removed","name":"NeXTSTEP 3.3 Developer",)") &&
            removed.json.ends_with(R"("removed":[)" + DescribedDeveloper() + "}]" + std::string(kNoDownload) + "}") && !removed.Has(R"("origin":"shipped")"),
        kName, "a shipped entry is removed, and listed among the removed");
  Served restored;
  Post(rig, "/api/software/restore", R"({"entry":"nextstep-3.3-developer"})", restored);
  Check(restored.answer.Status() == 200 && restored.json.starts_with(R"({"ok":true,"reason":"software.restored","name":"NeXTSTEP 3.3 Developer",)") &&
            restored.Has(DescribedDeveloper() + R"(,"origin":"shipped","downloaded":false})") && restored.json.ends_with(R"("removed":[])" + std::string(kNoDownload) + "}"),
        kName, "and brought back as shipped");

  Served changed;
  Post(rig, "/api/software", SaveBody(std::string(kDeveloperSent.substr(0, kDeveloperSent.size() - 1)) + "}", R"("nextstep-3.3-developer")"), changed);
  Check(changed.answer.Status() == 200 && changed.Has(R"("origin":"shipped")"), kName, "a shipped entry saved as shipped stays shipped");
}

void TestRefusals() {
  Rig rig;
  /** @brief A request, and the start of its answer. */
  struct Refused {
    std::string_view path;   ///< Where it is posted.
    std::string body;        ///< What is posted.
    std::string_view head;   ///< How the answer starts, up to the catalog.
  };
  const std::array<Refused, 9> refused{{
      {"/api/software", SaveBody(R"({"name":"Emacs"})"), R"({"ok":false,"reason":"software.not-an-entry","booted":)"},
      {"/api/software", "{}", R"({"ok":false,"reason":"software.not-an-entry","booted":)"},
      {"/api/software",
       SaveBody(std::string(kEmacs).replace(std::string(kEmacs).find("https://example.org"), std::string_view("https").size(), "http").replace(std::string(kEmacs).find("4000000") - 1, std::string_view("4000000").size(), "0")),
       R"({"ok":false,"reason":"software.refused","fields":["address","size"],"booted":)"},
      {"/api/software", SaveBody(kEmacs, R"("nothing")"), R"({"ok":false,"reason":"software.no-such","asked":"nothing","booted":)"},
      {"/api/software", SaveBody(kEmacs, "7"), R"({"ok":false,"reason":"software.no-such","asked":7,"booted":)"},
      {"/api/software/remove", "{}", R"({"ok":false,"reason":"software.no-such","asked":null,"booted":)"},
      {"/api/software/remove", R"({"entry":["emacs"]})", R"({"ok":false,"reason":"software.no-such","asked":null,"booted":)"},
      {"/api/software/restore", R"({"entry":"emacs"})", R"({"ok":false,"reason":"software.not-shipped","asked":"emacs","booted":)"},
      {"/api/software", SaveBody(std::string(kEmacs).replace(std::string(kEmacs).find("Emacs"), std::string_view("Emacs").size(), "NeXTSTEP 3.3 developer")),
       R"({"ok":false,"reason":"software.name-taken","name":"NeXTSTEP 3.3 developer","booted":)"},
  }};
  for (const Refused &request : refused) {
    Served served;
    Post(rig, request.path, request.body, served);
    Check(served.answer.Status() == 409 && served.json.starts_with(request.head) && served.json.ends_with(ShippedListing("null").substr(std::string_view(R"("booted":null,)").size())),
          kName, "a change that cannot be is refused with its reason and values, and the catalog as it stands");
    Check(served.json.starts_with(R"({"ok":false,"reason":")" + std::string(served.answer.Reason()) + "\""), kName, "the log names the reason the body gives");
  }
  Check(rig.store.Replaces() == 0 && !rig.store.Text(), kName, "and nothing is written");
}

void TestAFileThatCannotBeReadOrWritten() {
  Rig rig;
  rig.store.Put("{ not json");
  Served broken;
  Post(rig, "/api/software", SaveBody(kEmacs), broken);
  Check(broken.answer.Status() == 409 &&
            broken.json.starts_with(R"({"ok":false,"reason":"software.not-readable","detail":")" + std::string(prvsly::admin::kDetailNotACatalog) + R"(","booted":null,)") &&
            broken.json.ends_with(ShippedListing("null").substr(std::string_view(R"("booted":null,)").size())),
        kName, "a file that cannot be read refuses every change, says why, and leaves the shipped list");
  Served restore;
  Post(rig, "/api/software/restore", R"({"entry":"nextstep-3.3-developer"})", restore);
  Check(restore.answer.Status() == 409 && restore.json.starts_with(R"({"ok":false,"reason":"software.not-readable",)"), kName, "bringing an entry back too");
  Check(rig.store.Text() == std::string("{ not json") && rig.store.Replaces() == 0, kName, "and the file is left as it was");
  rig.store.MakeUnreadable();
  Served unread;
  Post(rig, "/api/software/remove", R"({"entry":"nextstep-3.3-developer"})", unread);
  Check(unread.json.starts_with(R"({"ok":false,"reason":"software.not-readable","detail":")" + std::string(prvsly::admin::kDetailCannotRead) + "\""), kName,
        "a file the card cannot read is said so");

  rig.store.Put(R"({"version":1,"entries":[],"removed":[]})");
  rig.store.FailNextReplace();
  Served unwritten;
  Post(rig, "/api/software", SaveBody(kEmacs), unwritten);
  Check(unwritten.answer.Status() == 409 &&
            unwritten.json.starts_with(R"({"ok":false,"reason":"software.could-not-write","detail":")" + std::string(prvsly::admin::kDetailCannotWrite) + R"(","booted":null,)") &&
            !unwritten.Has(R"("identifier":"emacs")") && rig.store.Text() == std::string(R"({"version":1,"entries":[],"removed":[]})"),
        kName, "a file that cannot be written is said so, and the catalog is as it was");
}

void TestUnreadableBodies() {
  Rig rig;
  for (const std::string_view path : {"/api/software", "/api/software/remove", "/api/software/restore", "/api/software/lookup", "/api/software/download"}) {
    for (const std::string_view body : {"not json", "[1]", "\"text\"", "{\"a\":"}) {
      Served served;
      Post(rig, path, body, served);
      Check(served.answer.Status() == 400 && served.answer.Reason() == prvsly::admin::kReasonUnreadable, kName, "a body that is no JSON object is unreadable");
    }
  }
  Check(rig.store.Replaces() == 0 && rig.transport.asked.empty() && rig.discs.Names().empty(), kName, "and changes nothing, asks nothing, and downloads nothing");
}

void TestBodiesStillBeingSent() {
  Rig rig;
  std::array<Served, prvsly::admin::kJsonBodiesMax> sending{};
  for (Served &served : sending) {
    Serve(rig, Method::kGet, "/api/software", {}, served, Sent::kHeld);
  }
  Served listing;
  Serve(rig, Method::kGet, "/api/software", {}, listing);
  Check(listing.answer.Status() == 503 && listing.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName, "with every body still being sent a listing waits");
  Served change;
  Post(rig, "/api/software", SaveBody(kEmacs), change);
  Check(change.answer.Status() == 503 && rig.store.Replaces() == 0, kName, "and a change is not made");
  Check(sending.front().json == WholeOf(*sending.front().answer.Source()), kName, "while the bodies being sent keep their bytes");
  sending.front().answer.Source()->Release();
  Served again;
  Serve(rig, Method::kGet, "/api/software", {}, again);
  Check(again.answer.Status() == 200, kName, "a body given back is lent again");
}

void TestCovers() {
  Rig rig;
  const prvsly::admin::SoftwareEntry developer = prvsly::admin::ShippedSoftware().front();
  const std::string cover = "/api/software/cover?entry=nextstep-3.3-developer&v=" + prvsly::admin::CoverStamp(developer.cover);
  Served none;
  Serve(rig, Method::kGet, cover, {}, none);
  Check(none.answer.Status() == 404 && none.answer.Reason() == prvsly::admin::kReasonNotFound, kName, "a cover not kept on the card is not found");

  std::vector<std::uint8_t> picture(kJpeg.begin(), kJpeg.end());
  picture.resize(picture.size() + 100, 0x42);
  rig.store.PutCover(prvsly::admin::KeptCoverName(developer), picture);
  Served kept;
  Serve(rig, Method::kGet, cover, {}, kept);
  Check(kept.answer.Status() == 200 && kept.json == std::string(picture.begin(), picture.end()), kName, "a kept cover is served whole");
  const std::string head = kept.Head();
  Check(head.find("image/jpeg") != std::string::npos && head.find(std::string("Cache-Control: ") + std::string(prvsly::admin::kCoverCacheControl)) != std::string::npos, kName,
        "as the picture it is, kept by the browser for a day");
  Served unstamped;
  Serve(rig, Method::kGet, "/api/software/cover?entry=nextstep-3.3-developer", {}, unstamped);
  Check(unstamped.answer.Status() == 200, kName, "the stamp only makes a changed cover a new address");

  for (const std::string_view target : {"/api/software/cover", "/api/software/cover?entry=emacs", "/api/software/cover?entry=nextstep-3.3-developer%00",
                                        "/api/software/cover?entry=nextstep-3.3-developerxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"}) {
    Served served;
    Serve(rig, Method::kGet, target, {}, served);
    Check(served.answer.Status() == 404, kName, "an entry that is not listed has no cover");
  }

  rig.store.PutCover(prvsly::admin::KeptCoverName(developer), std::array<std::uint8_t, 6>{'<', 'h', 't', 'm', 'l', '>'});
  Served html;
  Serve(rig, Method::kGet, cover, {}, html);
  Check(html.answer.Status() == 404, kName, "what is no picture is not served");
  std::vector<std::uint8_t> large(kJpeg.begin(), kJpeg.end());
  large.resize(prvsly::admin::kLargestCoverBytes + 1, 0);
  rig.store.PutCover(prvsly::admin::KeptCoverName(developer), large);
  Served past;
  Serve(rig, Method::kGet, cover, {}, past);
  Check(past.answer.Status() == 404, kName, "nor a picture past the ceiling");
  large.resize(prvsly::admin::kLargestCoverBytes);
  rig.store.PutCover(prvsly::admin::KeptCoverName(developer), large);
  Served ceiling;
  Serve(rig, Method::kGet, cover, {}, ceiling);
  Check(ceiling.answer.Status() == 200 && ceiling.json.size() == prvsly::admin::kLargestCoverBytes, kName, "while one at the ceiling is");

  Served without;
  Post(rig, "/api/software", SaveBody(std::string(kDeveloperSent).replace(std::string(kDeveloperSent).find(R"("cover":")") + std::string_view(R"("cover":")").size(), developer.cover.size(), ""),
                                      R"("nextstep-3.3-developer")"),
       without);
  Served gone;
  Serve(rig, Method::kGet, cover, {}, gone);
  Check(without.answer.Status() == 200 && gone.answer.Status() == 404 && rig.store.Covers().empty(), kName, "an entry saved without its cover has none kept");
}

void TestForgettingCovers() {
  Rig rig;
  const prvsly::admin::SoftwareEntry developer = prvsly::admin::ShippedSoftware().front();
  const std::string current = prvsly::admin::KeptCoverName(developer);
  const std::string older = std::string(developer.identifier) + ".0123456789ab";
  const std::string other = std::string(developer.identifier) + "-2.0123456789ab";
  for (const std::string &name : {current, older, other}) {
    rig.store.PutCover(name, kJpeg);
  }
  Served kept;
  Post(rig, "/api/software", SaveBody(kDeveloperSent, R"("nextstep-3.3-developer")"), kept);
  Check(kept.answer.Status() == 200 && rig.store.Covers().size() == 3, kName, "an entry saved with its cover keeps what is kept for it");
  Served removed;
  Post(rig, "/api/software/remove", R"({"entry":"nextstep-3.3-developer"})", removed);
  Check(removed.answer.Status() == 200 && rig.store.Covers() == std::vector<std::string>{other}, kName, "a removed entry's covers are deleted, every one it had, and no other entry's");
  Served restored;
  Post(rig, "/api/software/restore", R"({"entry":"nextstep-3.3-developer"})", restored);
  Check(restored.answer.Status() == 200 && rig.store.Covers() == std::vector<std::string>{other}, kName, "bringing it back deletes nothing");
  Served refused;
  Post(rig, "/api/software/remove", R"({"entry":"nextstep-3.3-developer-2"})", refused);
  Check(refused.answer.Status() == 409 && rig.store.Covers() == std::vector<std::string>{other}, kName, "a change that is refused deletes nothing");
}

void TestTheSoftwareFolder() {
  Rig rig;
  Check(FoldersOf(rig.routes) == "[]", kName, "a machine that boots nothing has no Software folder");
  rig.systems.booted = "openstep-4.0";
  Check(FoldersOf(rig.routes) == "[]", kName, "nor one whose system the catalog offers nothing for");

  rig.systems.booted = kBooted;
  const std::string developer = R"({"id":"nextstep-3.3-developer","name":"NeXTSTEP 3.3 Developer","icon":"cdrom","path":"/Software/Developer/nextstep-3.3-developer","kind":"software",)"
                                R"("bytes":403111936,"package":)" +
                                DescribedDeveloper() + R"(},"disc":null})";
  const std::string software = R"({"name":"Software","icon":"folder","path":"/Software","kind":"folder","writable":true,"entries":[)";
  const std::string developer_folder = R"({"name":"Developer","icon":"folder","path":"/Software/Developer","kind":"folder","writable":true,"entries":[)";
  const std::string tools_folder = R"({"name":"Tools","icon":"folder","path":"/Software/Tools","kind":"folder","writable":true,"entries":[)";
  Check(FoldersOf(rig.routes) == "[" + software + developer_folder + developer + "]}]}]", kName,
        "a machine booting NeXTSTEP 3.3 has the Developer CD in Developer, written as the Python admin writes it");

  Served added;
  Post(rig, "/api/software", SaveBody(kEmacs), added);
  const std::string emacs_head = R"({"id":"emacs","name":"Emacs","icon":"defaultIcon","path":"/Software/Tools/emacs","kind":"software","bytes":4000000,"package":{"identifier":"emacs",)";
  const std::string both = FoldersOf(rig.routes);
  Check(both.starts_with("[" + software + developer_folder + developer + "]}," + tools_folder + emacs_head) && both.ends_with(R"("origin")") == false &&
            both.ends_with(R"("page":""},"disc":null}]}]}])"),
        kName, "an added file stands in its group's folder after Developer, with the icon of a file");
  rig.systems.booted = "openstep-4.2";
  Check(FoldersOf(rig.routes).starts_with("[" + software + tools_folder + emacs_head), kName, "and is offered to every system it names, alone where it is alone");
  rig.store.Put("{ not json");
  rig.systems.booted = kBooted;
  Check(FoldersOf(rig.routes) == "[" + software + developer_folder + developer + "]}]}]", kName, "a file that cannot be read offers the shipped list");

  rig.discs.files["nextstep-3.3-developer.iso"] = {};
  Check(FoldersOf(rig.routes).ends_with(R"(},"disc":"/Discs/nextstep-3.3-developer.iso"}]}]}])"), kName, "a downloaded image is named where it stands in the Discs folder");
}

/// The image the download tests fetch: a few bytes, as the catalog's rules let an entry weigh as little as that.
constexpr std::string_view kDemoImage = "NeXT CD image";

/// Where `kDemoImage` is fetched from.
constexpr std::string_view kDemoAddress = "https://example.org/image.iso";

/// What the image of the entry `DemoDisc()` describes is kept as in the Discs folder.
constexpr std::string_view kDemoImageName = "demo-disc.iso";

/**
 * @brief The SHA-256 of a text, in lowercase hexadecimal.
 * @param text Any text.
 * @return Its digest's digits.
 */
std::string Sha256Of(std::string_view text) {
  prvsly::crypto::Sha256 hash;
  hash.Update({reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): a text's bytes
  const auto digest = hash.Finish();
  std::string digits(digest.size() * prvsly::kHexDigitsPerByte, '\0');
  static_cast<void>(prvsly::WriteHex(digest, digits));
  return digits;
}

/**
 * @brief A CD image entry, `kDemoImage` at `kDemoAddress`, as the browser sends it to be added.
 * @return The entry's fields, an object.
 */
std::string DemoDisc() {
  return R"({"name":"Demo Disc","description":"A disc.","group":"applications","version":"1","systems":["nextstep-3.3"],"address":")" + std::string{kDemoAddress} +
         R"(","size":)" + std::to_string(kDemoImage.size()) + R"(,"algorithm":"sha256","digest":")" + Sha256Of(kDemoImage) + R"(","kind":"disc","cover":""})";
}

void TestAListingWithAnImage() {
  Rig rig;
  rig.discs.files["nextstep-3.3-developer.iso"] = {};
  rig.discs.room = 1000;
  Served served;
  Serve(rig, Method::kGet, "/api/software", {}, served);
  Check(served.answer.Status() == 200 && served.Has(R"("origin":"shipped","downloaded":true})") && served.json.ends_with(R"("removed":[],"download":null,"room":1000})"), kName,
        "an entry whose image is in the Discs folder is downloaded, and the free bytes are said");
}

void TestALookup() {
  Rig rig;
  Served refused;
  Post(rig, "/api/software/lookup", R"({"address":"not an address"})", refused);
  Check(refused.answer.Status() == 409 && refused.answer.Reason() == "lookup.not-an-address" && refused.json == R"({"ok":false,"reason":"lookup.not-an-address"})", kName,
        "a lookup runs inside its request where nothing runs it later, and answers with its reason alone");
  Check(rig.log.lines == std::vector<std::string>{"Software lookup at archive.org: lookup.not-an-address"} && rig.transport.asked.empty(), kName,
        "the log names the host and the outcome, and nothing is asked");

  HeldRig held;
  held.transport.answers["https://archive.org/metadata/nothing-here"] = OkResponse("{}");
  Served waiting;
  Post(held, "/api/software/lookup", R"({"address":"https://archive.org/details/nothing-here"})", waiting);
  Check(waiting.answer.Late() != nullptr && !held.routes.Ready() && held.lookups.held != nullptr && held.transport.asked.empty(), kName,
        "a lookup run later leaves its request waiting");
  Served second;
  Post(held, "/api/software/lookup", R"({"address":"https://archive.org/details/nothing-here"})", second);
  Check(second.answer.Status() == 503 && second.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName, "a second lookup waits until the first is answered");
  held.lookups.RunHeld();
  Check(held.routes.Ready() && held.transport.asked == std::vector<std::string>{"https://archive.org/metadata/nothing-here"}, kName,
        "the lookup asks archive.org about the item, and is then ready");
  held.routes.Write(waiting.answer);
  ReadServed(waiting);
  Check(waiting.answer.Status() == 409 && waiting.json == R"({"ok":false,"reason":"lookup.no-such-item","item":"nothing-here"})", kName,
        "the waiting request gets the lookup's answer");
  Served third;
  Post(held, "/api/software/lookup", "{}", third);
  Check(third.answer.Late() != nullptr, kName, "once answered, the next lookup is taken");
  held.routes.Dropped();
  held.lookups.RunHeld();
}

void TestDownloadRefusals() {
  Rig rig;
  Served added;
  Post(rig, "/api/software", SaveBody(kEmacs), added);
  /** @brief A request to download, and the start of its answer. */
  struct Refused {
    std::string_view body;  ///< What is posted.
    std::string_view head;  ///< How the answer starts, up to the catalog.
  };
  const std::array<Refused, 4> refused{{
      {R"({"entry":"nothing"})", R"({"ok":false,"reason":"download.no-such-entry","booted":)"},
      {"{}", R"({"ok":false,"reason":"download.no-such-entry","booted":)"},
      {R"({"entry":["emacs"]})", R"({"ok":false,"reason":"download.no-such-entry","booted":)"},
      {R"({"entry":"emacs"})", R"({"ok":false,"reason":"download.not-a-disc","name":"Emacs","booted":)"},
  }};
  for (const Refused &request : refused) {
    Served served;
    Post(rig, "/api/software/download", request.body, served);
    Check(served.answer.Status() == 409 && served.json.starts_with(request.head) && served.json.ends_with(std::string{kNoDownload} + "}") &&
              served.answer.Reason() == served.json.substr(std::string_view(R"({"ok":false,"reason":")").size(), served.answer.Reason().size()),
          kName, "what cannot be downloaded is refused with its reason, and the catalog as it stands");
  }
  Check(rig.transport.asked.empty() && rig.discs.Names().empty() && rig.log.lines.empty(), kName, "and nothing is asked, kept or logged");

  Served added_disc;
  Post(rig, "/api/software", SaveBody(DemoDisc()), added_disc);
  rig.discs.room = kDemoImage.size() - 1;
  Served no_room;
  Post(rig, "/api/software/download", R"({"entry":"demo-disc"})", no_room);
  Check(no_room.answer.Status() == 409 &&
            no_room.json.starts_with(R"({"ok":false,"reason":"download.no-room","name":"Demo Disc","size":)" + std::to_string(kDemoImage.size()) + R"(,"free":)" +
                                     std::to_string(kDemoImage.size() - 1) + R"(,"booted":)"),
        kName, "a card without room is refused with the size and the free bytes");
}

void TestADownload() {
  Rig rig;
  rig.transport.answers[std::string{kDemoAddress}] = OkResponse(kDemoImage);
  Served added;
  Post(rig, "/api/software", SaveBody(DemoDisc()), added);
  Served started;
  Post(rig, "/api/software/download", R"({"entry":"demo-disc"})", started);
  const std::string size = std::to_string(kDemoImage.size());
  Check(added.answer.Status() == 200 && started.answer.Status() == 200 && started.json.starts_with(R"({"ok":true,"reason":"download.started","name":"Demo Disc","booted":)"), kName,
        "a disc's download starts");
  Check(started.json.ends_with(R"("download":{"entry":"demo-disc","done":)" + size + R"(,"of":)" + size +
                               R"(,"running":false,"outcome":{"reason":"download.finished","name":"Demo Disc"}},"room":null})") &&
            started.Has(R"("origin":"added","downloaded":true})"),
        kName, "run inside its request, it has finished by the answer, which lists the entry as downloaded");
  Check(rig.discs.Names() == std::vector<std::string>{std::string{kDemoImageName}} && rig.transport.asked == std::vector<std::string>{std::string{kDemoAddress}}, kName,
        "the image lands under its entry's identifier, from the catalog's address");
  Check(rig.log.lines == std::vector<std::string>{"Software download from example.org: status 200, download.finished"}, kName, "the log names the host, the status and the outcome");
  Served again;
  Post(rig, "/api/software/download", R"({"entry":"demo-disc"})", again);
  Check(again.answer.Status() == 409 && again.json.starts_with(R"({"ok":false,"reason":"download.already-there","name":"Demo Disc",)"), kName,
        "an image already there is not downloaded again");

  HeldRig held;
  held.transport.answers[std::string{kDemoAddress}] = OkResponse(kDemoImage);
  Served held_added;
  Post(held, "/api/software", SaveBody(DemoDisc()), held_added);
  Served running;
  Post(held, "/api/software/download", R"({"entry":"demo-disc"})", running);
  Check(running.answer.Status() == 200 && running.answer.Late() == nullptr &&
            running.json.ends_with(R"("download":{"entry":"demo-disc","done":0,"of":)" + size + R"(,"running":true,"outcome":null},"room":null})"),
        kName, "a download run later answers at once that it runs");
  Served busy;
  Post(held, "/api/software/download", R"({"entry":"nextstep-3.3-developer"})", busy);
  Check(busy.answer.Status() == 409 && busy.json.starts_with(R"({"ok":false,"reason":"download.busy","name":"Demo Disc",)"), kName,
        "a second download is refused with the name of the one that runs");
  held.downloads.RunHeld();
  Served listing;
  Serve(held, Method::kGet, "/api/software", {}, listing);
  Check(listing.Has(R"("outcome":{"reason":"download.finished","name":"Demo Disc"}})") && held.discs.Names() == std::vector<std::string>{std::string{kDemoImageName}}, kName,
        "the listing says how it ended");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestTheListing();
  TestChangingTheCatalog();
  TestRefusals();
  TestAFileThatCannotBeReadOrWritten();
  TestUnreadableBodies();
  TestBodiesStillBeingSent();
  TestCovers();
  TestForgettingCovers();
  TestTheSoftwareFolder();
  TestAListingWithAnImage();
  TestALookup();
  TestDownloadRefusals();
  TestADownload();
  return prvsly::test::Finish();
}
