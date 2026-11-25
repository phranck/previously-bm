/**
 * @file software_routes_test.cpp
 * @brief Tests the routes of the software catalog (`software_routes.hpp`): which routes exist, the listing, the changes and their refusals, the covers, and the Software folder of the File Viewer's tree.
 *
 * Each test hands a request to the routes as the frame would, with an answer
 * buffer of the size the connection gives one, reads the body lent to the
 * answer, and gives it back as the connection does once it is sent. The store
 * is `MemorySoftwareStore`, and the system the machine boots comes from
 * `FixedSystems`. The JSON expected is what the Python admin's `_software()`,
 * `_keep_software()`, `_change_software()` and `files._software_folder()`
 * write, without the members that belong to the downloads, and with the cover's
 * stamp of `CoverStamp()`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/fixed_systems.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-json/json_writer.hpp"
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
using prvsly::admin::MemorySoftwareStore;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::SoftwareRoutes;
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
  return R"("booted":)" + std::string(booted) + "," + std::string(kPythonGroupsAndSystems) + R"("entries":[)" + DescribedDeveloper() + R"(,"origin":"shipped"}],"removed":[]})";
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

/** @brief The routes, their store, and the machine's systems. */
struct Rig {
  MemorySoftwareStore store;                ///< Where the file of changes and the covers are.
  FixedSystems systems;                     ///< Which system the machine boots; none at the start.
  SoftwareRoutes routes{store, &systems};   ///< The routes.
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
 * @brief Gives a request to the routes.
 * @param rig The routes.
 * @param method The method.
 * @param target The path and a query.
 * @param body The body.
 * @param served What it was answered with.
 * @param sent Whether the body lent is given back once read; `kGivenBack` by default.
 */
void Serve(Rig &rig, Method method, std::string_view target, std::string_view body, Served &served, Sent sent = Sent::kGivenBack) {
  const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(target) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  rig.routes.Handle(Request{.head = &head, .body = body, .source = 0, .now = 0.0}, served.answer);
  const prvsly::admin::BodySource *source = served.answer.Source();
  served.json = source != nullptr ? WholeOf(*source) : std::string(served.answer.Body().Written());
  if (source != nullptr && sent == Sent::kGivenBack) {
    source->Release();
  }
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
  for (const std::string_view path : {"/api/software", "/api/software/remove", "/api/software/restore"}) {
    Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession, kName, "what changes something needs a session, with POST");
  }
  for (const std::string_view path : {"/api/software/remove", "/api/software/restore"}) {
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
            added.Has(R"("identifier":"emacs","name":"Emacs",)") && added.Has(R"("for":["NeXTSTEP 3.3","OPENSTEP 4.2"],"source":"example.org","picture":null,"page":"","origin":"added"}],"removed":[]})"),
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
            removed.json.ends_with(R"("removed":[)" + DescribedDeveloper() + "}]}") && !removed.Has(R"("origin":"shipped")"),
        kName, "a shipped entry is removed, and listed among the removed");
  Served restored;
  Post(rig, "/api/software/restore", R"({"entry":"nextstep-3.3-developer"})", restored);
  Check(restored.answer.Status() == 200 && restored.json.starts_with(R"({"ok":true,"reason":"software.restored","name":"NeXTSTEP 3.3 Developer",)") &&
            restored.Has(DescribedDeveloper() + R"(,"origin":"shipped"})") && restored.json.ends_with(R"("removed":[]})"),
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
  for (const std::string_view path : {"/api/software", "/api/software/remove", "/api/software/restore"}) {
    for (const std::string_view body : {"not json", "[1]", "\"text\"", "{\"a\":"}) {
      Served served;
      Post(rig, path, body, served);
      Check(served.answer.Status() == 400 && served.answer.Reason() == prvsly::admin::kReasonUnreadable, kName, "a body that is no JSON object is unreadable");
    }
  }
  Check(rig.store.Replaces() == 0, kName, "and changes nothing");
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
                                DescribedDeveloper() + "}}";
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
            both.ends_with(R"("page":""}}]}]}])"),
        kName, "an added file stands in its group's folder after Developer, with the icon of a file");
  rig.systems.booted = "openstep-4.2";
  Check(FoldersOf(rig.routes).starts_with("[" + software + tools_folder + emacs_head), kName, "and is offered to every system it names, alone where it is alone");
  rig.store.Put("{ not json");
  rig.systems.booted = kBooted;
  Check(FoldersOf(rig.routes) == "[" + software + developer_folder + developer + "]}]}]", kName, "a file that cannot be read offers the shipped list");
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
  return prvsly::test::Finish();
}
