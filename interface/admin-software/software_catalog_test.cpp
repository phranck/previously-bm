/**
 * @file software_catalog_test.cpp
 * @brief Tests the software catalog (`software_catalog.hpp`) and the covers kept for it (`software_covers.hpp`): the rules of an entry's fields, the shipped list, the file of changes, and what saving, removing and bringing back an entry make of it.
 *
 * The cases are those of the Python admin's `tests/test_software.py`, and
 * those of `tests/test_covers.py` that are about what a kept cover is, read
 * against the C++ functions. An entry is written as the JSON a file or a
 * request holds, so a field of the wrong kind is read as the routes read it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_values.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_covers.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::IdentifierFrom;
using prvsly::admin::ListedSoftware;
using prvsly::admin::MergedSoftware;
using prvsly::admin::ParsedOverlay;
using prvsly::admin::ParseOverlay;
using prvsly::admin::SoftwareChange;
using prvsly::admin::SoftwareEntry;
using prvsly::admin::SoftwareField;
using prvsly::admin::SoftwareFields;
using prvsly::admin::SoftwareOrigin;
using prvsly::admin::SoftwareOverlay;
using prvsly::test::Check;

constexpr const char *kName = "software catalog";

/// The identifier of the one shipped entry: `"nextstep-3.3-developer"`.
constexpr std::string_view kDeveloper = "nextstep-3.3-developer";

/// The name of the one shipped entry: `"NeXTSTEP 3.3 Developer"`.
constexpr std::string_view kDeveloperName = "NeXTSTEP 3.3 Developer";

/// The size the shipped entry says its CD weighs: `403111936` bytes.
constexpr std::int64_t kDeveloperBytes = 403111936;

/// The identifier `a_package()` of the Python tests is saved under: `"emacs"`.
constexpr std::string_view kEmacs = "emacs";

/** @brief One member of a JSON object: its name, and its value as JSON text. */
using Member = std::pair<std::string_view, std::string>;

/**
 * @brief A text as a JSON string, for the texts of these tests, which hold no quote, backslash or control character.
 * @param text The text.
 * @return It in quotes.
 */
std::string Quoted(std::string_view text) { return "\"" + std::string(text) + "\""; }

/**
 * @brief A text of a repeated character, as JSON.
 * @param count How many.
 * @return `count` times `x`, in quotes.
 */
std::string Repeated(std::size_t count) { return Quoted(std::string(count, 'x')); }

/**
 * @brief The members of a well formed entry as a file holds it, as the Python tests' `an_entry()`.
 * @return Every field, in the order of `kSoftwareFieldNames`.
 */
std::vector<Member> AnEntry() {
  return {
      {"identifier", Quoted(kDeveloper)},
      {"name", Quoted(kDeveloperName)},
      {"description", Quoted("Compiler, Interface Builder, Project Builder and the documentation.")},
      {"group", Quoted("developer")},
      {"version", Quoted("3.3")},
      {"systems", R"(["nextstep-3.3"])"},
      {"address", Quoted("https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso")},
      {"size", std::to_string(kDeveloperBytes)},
      {"algorithm", Quoted("sha1")},
      {"digest", Quoted("268c66059c3c48df3bb4d2498785f2459bfa73cd")},
      {"kind", Quoted("disc")},
      {"cover", Quoted("https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg")},
  };
}

/**
 * @brief The fields of a well formed entry as the browser sends them, as the Python tests' `a_package()`: no identifier, which follows from the name.
 * @return Every field but the identifier.
 */
std::vector<Member> APackage() {
  return {
      {"name", Quoted("Emacs")},
      {"description", Quoted("The editor.")},
      {"group", Quoted("tools")},
      {"version", Quoted("21.4")},
      {"systems", R"(["nextstep-3.3","openstep-4.2"])"},
      {"address", Quoted("https://example.org/emacs.tar.gz")},
      {"size", "4000000"},
      {"algorithm", Quoted("sha256")},
      {"digest", Quoted(std::string(64 / 2, 'a') + std::string(64 / 2, 'b'))},
      {"kind", Quoted("file")},
      {"cover", Quoted("")},
  };
}

/**
 * @brief The fields of an entry as the browser sends them, all but the identifier.
 * @param entry The entry.
 * @return Its fields.
 */
std::vector<Member> SentOf(const SoftwareEntry &entry) {
  std::string systems = "[";
  for (const std::string &system : entry.systems) {
    systems += (systems.size() > 1 ? "," : "") + Quoted(system);
  }
  systems += "]";
  return {
      {"name", Quoted(entry.name)},          {"description", Quoted(entry.description)}, {"group", Quoted(entry.group)},
      {"version", Quoted(entry.version)},    {"systems", systems},                       {"address", Quoted(entry.address)},
      {"size", std::to_string(entry.size)},  {"algorithm", Quoted(entry.algorithm)},     {"digest", Quoted(entry.digest)},
      {"kind", Quoted(entry.kind)},          {"cover", Quoted(entry.cover)},
  };
}

/**
 * @brief Members with one value changed, or added at the end where it is not there.
 * @param members The members.
 * @param name Which.
 * @param value Its new value, as JSON.
 * @return The members changed.
 */
std::vector<Member> With(std::vector<Member> members, std::string_view name, std::string value) {
  const auto found = std::ranges::find(members, name, &Member::first);
  if (found != members.end()) {
    found->second = std::move(value);
  } else {
    members.emplace_back(name, std::move(value));
  }
  return members;
}

/**
 * @brief Members without one.
 * @param members The members.
 * @param name Which.
 * @return The others.
 */
std::vector<Member> Without(std::vector<Member> members, std::string_view name) {
  std::erase_if(members, [name](const Member &member) { return member.first == name; });
  return members;
}

/**
 * @brief Members as one JSON object.
 * @param members The members.
 * @return The object's text.
 */
std::string ObjectOf(const std::vector<Member> &members) {
  std::string text = "{";
  for (const auto &[name, value] : members) {
    text += (text.size() > 1 ? "," : "") + Quoted(name) + ":" + value;
  }
  return text + "}";
}

/** @brief A JSON text read, which keeps the text and the document its values point into. */
struct Parsed {
  std::string text;                                                                       ///< The text read; empty by default.
  std::unique_ptr<prvsly::json::Document> document = std::make_unique<prvsly::json::Document>();  ///< The document, on the heap as the routes keep theirs.

  /**
   * @brief Reads a text.
   * @param json The text.
   * @return Its root.
   */
  prvsly::json::Value Of(std::string json) {
    text = std::move(json);
    Check(document->Parse(text), kName, "the test's own JSON reads");
    return document->Root();
  }
};

/**
 * @brief Which fields of an entry, written as JSON, break their rule, as a file of changes is read.
 * @param members The entry's members.
 * @return The fields.
 */
SoftwareFields ProblemsOf(const std::vector<Member> &members) {
  Parsed parsed;
  const prvsly::json::Value root = parsed.Of(ObjectOf(members));
  const std::optional<std::string> identifier = prvsly::json::TextOf(root.Member("identifier"));
  prvsly::admin::ReadSoftware read = prvsly::admin::ReadSoftwareFields(root, identifier.value_or(std::string{}));
  if (!identifier) {
    read.unread.set(static_cast<std::size_t>(SoftwareField::kIdentifier));
  }
  return prvsly::admin::SoftwareProblems(read.entry, read.unread);
}

/**
 * @brief One field, as the set of fields a rule finds wrong.
 * @param field The field.
 * @return The set holding it alone.
 */
SoftwareFields Only(SoftwareField field) { return SoftwareFields{}.set(static_cast<std::size_t>(field)); }

/**
 * @brief Saves fields, as `POST /api/software` does.
 * @param overlay What is changed now.
 * @param fields The fields sent as `entry`.
 * @param replacing The identifier sent as `replacing`, as JSON; empty to send none.
 * @return What the save makes of it.
 */
SoftwareChange Save(const SoftwareOverlay &overlay, const std::vector<Member> &fields, std::string_view replacing = {}) {
  Parsed parsed;
  std::vector<Member> body{{"entry", ObjectOf(fields)}};
  if (!replacing.empty()) {
    body.emplace_back("replacing", std::string(replacing));
  }
  const prvsly::json::Value root = parsed.Of(ObjectOf(body));
  return prvsly::admin::SaveSoftware(overlay, root.Member("entry"), root.Member("replacing"));
}

/**
 * @brief Removes an entry, as `POST /api/software/remove` does.
 * @param overlay What is changed now.
 * @param identifier The identifier sent as `entry`.
 * @return What the removal makes of it.
 */
SoftwareChange Remove(const SoftwareOverlay &overlay, std::string_view identifier) {
  Parsed parsed;
  return prvsly::admin::RemoveSoftware(overlay, parsed.Of(ObjectOf({{"entry", Quoted(identifier)}})).Member("entry"));
}

/**
 * @brief Brings a shipped entry back, as `POST /api/software/restore` does.
 * @param overlay What is changed now.
 * @param identifier The identifier sent as `entry`.
 * @return What it makes of it.
 */
SoftwareChange Restore(const SoftwareOverlay &overlay, std::string_view identifier) {
  Parsed parsed;
  return prvsly::admin::RestoreSoftware(overlay, parsed.Of(ObjectOf({{"entry", Quoted(identifier)}})).Member("entry"));
}

/**
 * @brief The identifiers of the catalog as the machine lists it.
 * @param overlay What is changed.
 * @return Them, in the order listed.
 */
std::vector<std::string> Listed(const SoftwareOverlay &overlay) {
  std::vector<std::string> identifiers;
  for (const ListedSoftware &listed : MergedSoftware(overlay)) {
    identifiers.push_back(listed.entry.identifier);
  }
  return identifiers;
}

/**
 * @brief The entries of the catalog as the machine lists it, without how each came there.
 * @param overlay What is changed.
 * @return Them.
 */
std::vector<SoftwareEntry> EntriesOf(const SoftwareOverlay &overlay) {
  std::vector<SoftwareEntry> entries;
  for (ListedSoftware &listed : MergedSoftware(overlay)) {
    entries.push_back(std::move(listed.entry));
  }
  return entries;
}

/**
 * @brief The listed entry of an identifier.
 * @param overlay What is changed.
 * @param identifier The identifier.
 * @return It; none where nothing listed has it.
 */
std::optional<ListedSoftware> Find(const SoftwareOverlay &overlay, std::string_view identifier) {
  for (ListedSoftware &listed : MergedSoftware(overlay)) {
    if (listed.entry.identifier == identifier) {
      return std::move(listed);
    }
  }
  return std::nullopt;
}

/**
 * @brief The file of changes a change leaves, read back through its text, as the next request reads it.
 * @param change A change that went through.
 * @return What the file says.
 */
SoftwareOverlay Written(const SoftwareChange &change) {
  Check(change.done && change.overlay.has_value(), kName, "the change went through");
  const std::optional<std::string> text = prvsly::admin::SerializeOverlay(change.overlay.value_or(SoftwareOverlay{}));
  Check(text.has_value(), kName, "and its file is written");
  const ParsedOverlay read = ParseOverlay(text.value_or(std::string{}));
  Check(read.overlay.has_value(), kName, "and read back");
  return read.overlay.value_or(SoftwareOverlay{});
}

/**
 * @brief The text of a file of changes holding one entry.
 * @param entry The entry's members.
 * @return The file's text.
 */
std::string FileOf(const std::vector<Member> &entry) { return R"({"version":1,"removed":[],"entries":[)" + ObjectOf(entry) + "]}"; }

void TestAWellFormedEntryHasNoProblems() {
  Check(ProblemsOf(AnEntry()).none(), kName, "a well formed entry has no problems");
  Check(ProblemsOf(With(AnEntry(), "version", Quoted(""))).none(), kName, "an entry without a version is well formed");
  Check(ProblemsOf(With(AnEntry(), "version", "null")) == Only(SoftwareField::kVersion), kName, "while a version of null is none");
  for (const std::string_view version : {"3.3", "Second Edition, June 1994", "2.0 (m68k/i386)", "v1.0\xce\xb2"}) {
    Check(ProblemsOf(With(AnEntry(), "version", Quoted(version))).none(), kName, "a version is whatever the software calls it");
  }
  Check(ProblemsOf(With(AnEntry(), "cover", Quoted(""))).none(), kName, "an entry without a cover has none");
  std::string every = "[";
  for (const prvsly::admin::KnownSystem &system : prvsly::admin::kKnownSystems) {
    every += (every.size() > 1 ? "," : "") + Quoted(system.identifier);
  }
  Check(ProblemsOf(With(AnEntry(), "systems", every + "]")).none(), kName, "the systems named are the Installer's, every one of them");
}

void TestTheShippedList() {
  const std::vector<SoftwareEntry> shipped = prvsly::admin::ShippedSoftware();
  for (const SoftwareEntry &entry : shipped) {
    Check(prvsly::admin::SoftwareProblems(entry).none(), kName, "every shipped entry is held to the rules of an entry somebody adds");
  }
  Check(!shipped.empty() && shipped.front().identifier == kDeveloper && shipped.front().kind == prvsly::admin::kKindDisc &&
            shipped.front().systems == std::vector<std::string>{"nextstep-3.3"} && shipped.front().size == kDeveloperBytes,
        kName, "the shipped list starts with the Developer CD");
  for (std::size_t position = 0; position < shipped.size(); ++position) {
    Check(std::ranges::count(shipped, shipped.at(position).identifier, &SoftwareEntry::identifier) == 1, kName, "no two shipped entries share an identifier");
  }
  Check(shipped.front().cover == "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg" &&
            prvsly::admin::PageOf(shipped.front().address) == "https://archive.org/details/NeXTSTEP33CISC",
        kName, "the Developer CD wears its folio and knows its page");
}

void TestEveryGroupHasAFolder() {
  for (const prvsly::admin::SoftwareGroup &group : prvsly::admin::kSoftwareGroups) {
    Check(!group.folder.empty() && group.folder.front() >= 'A' && group.folder.front() <= 'Z', kName, "a group's folder is named in English, with a capital");
    Check(std::ranges::count(prvsly::admin::kSoftwareGroups, group.identifier, &prvsly::admin::SoftwareGroup::identifier) == 1, kName, "and named once");
  }
}

void TestAFieldThatBreaksItsRuleIsNamed() {
  /** @brief One field changed, and the field that is then wrong. */
  struct Broken {
    std::string_view field;  ///< The member changed.
    std::string value;       ///< Its value, as JSON.
    SoftwareField wrong;     ///< The field named.
  };
  const std::array<Broken, 34> cases{{
      {"identifier", Quoted("Has Spaces"), SoftwareField::kIdentifier},
      {"identifier", Quoted(""), SoftwareField::kIdentifier},
      {"name", Quoted(""), SoftwareField::kName},
      {"name", Repeated(prvsly::admin::kNameCodePointsMax + 1), SoftwareField::kName},
      {"name", R"("two\nlines")", SoftwareField::kName},
      {"description", Repeated(prvsly::admin::kDescriptionCodePointsMax + 1), SoftwareField::kDescription},
      {"group", Quoted("music"), SoftwareField::kGroup},
      {"version", Repeated(prvsly::admin::kVersionCodePointsMax + 1), SoftwareField::kVersion},
      {"version", R"("two\nlines")", SoftwareField::kVersion},
      {"systems", "[]", SoftwareField::kSystems},
      {"systems", R"(["nextstep-9.9"])", SoftwareField::kSystems},
      {"address", Quoted("http://archive.org/download/x/y.iso"), SoftwareField::kAddress},
      {"address", Quoted("https://user:secret@archive.org/download/x/y.iso"), SoftwareField::kAddress},
      {"address", Quoted("https://192.168.1.10/y.iso"), SoftwareField::kAddress},
      {"address", Quoted("https://[::1]/y.iso"), SoftwareField::kAddress},
      {"address", Quoted("https://archive.org/" + std::string(prvsly::admin::kAddressBytesMax, 'x')), SoftwareField::kAddress},
      {"size", "0", SoftwareField::kSize},
      {"size", "true", SoftwareField::kSize},
      {"size", std::to_string(prvsly::admin::kSoftwareBytesMax + 1), SoftwareField::kSize},
      {"algorithm", Quoted("md5"), SoftwareField::kAlgorithm},
      {"digest", Quoted("268c6605"), SoftwareField::kDigest},
      {"digest", Quoted(std::string(40, 'Z')), SoftwareField::kDigest},
      {"algorithm", Quoted("sha256"), SoftwareField::kDigest},
      {"kind", Quoted("floppy"), SoftwareField::kKind},
      {"identifier", "5", SoftwareField::kIdentifier},
      {"group", R"(["tools"])", SoftwareField::kGroup},
      {"systems", R"([["nextstep-3.3"]])", SoftwareField::kSystems},
      {"algorithm", R"(["sha1"])", SoftwareField::kAlgorithm},
      {"digest", "5", SoftwareField::kDigest},
      {"kind", R"(["disc"])", SoftwareField::kKind},
      {"cover", Quoted("https://example.org/front.jpg"), SoftwareField::kCover},
      {"cover", Quoted("http://archive.org/download/x/front_thumb.jpg"), SoftwareField::kCover},
      {"cover", Quoted("https://archive.org.example.com/x.jpg"), SoftwareField::kCover},
      {"cover", "null", SoftwareField::kCover},
  }};
  for (const Broken &broken : cases) {
    Check(ProblemsOf(With(AnEntry(), broken.field, broken.value)) == Only(broken.wrong), kName, "a field that breaks its rule is named, and it alone");
  }
}

void TestIdentifiersFromNames() {
  Check(IdentifierFrom("OmniWeb 3.1 Pro") == "omniweb-3.1-pro", kName, "the identifier is the name written as one");
  Check(IdentifierFrom("  --Hello, World!--  ") == "hello-world", kName, "a run of anything else is one hyphen, and none is left at either end");
  Check(IdentifierFrom("!!!").empty(), kName, "a name of nothing but signs makes none");
  Check(IdentifierFrom(std::string(prvsly::admin::kIdentifierCharactersMax + 1, 'a')).size() == prvsly::admin::kIdentifierCharactersMax, kName,
        "a long name is cut to an identifier's length");
}

void TestWithNothingChangedTheCatalogIsTheShippedList() {
  const std::vector<ListedSoftware> listed = MergedSoftware({});
  Check(EntriesOf({}) == prvsly::admin::ShippedSoftware() && std::ranges::all_of(listed, [](const ListedSoftware &item) { return item.origin == SoftwareOrigin::kShipped; }),
        kName, "with nothing changed the catalog is the shipped list, each as shipped");
  Check(prvsly::admin::RemovedSoftware({}).empty(), kName, "and nothing is removed");
}

void TestAnAddedEntryFollowsTheShippedOnes() {
  const SoftwareChange saved = Save({}, APackage());
  Check(saved.done && saved.reason == prvsly::admin::kReasonSoftwareKept && saved.name == "Emacs", kName, "an entry is added, by its name");
  const SoftwareOverlay overlay = Written(saved);
  Check(Listed(overlay) == std::vector<std::string>{std::string(kDeveloper), std::string(kEmacs)}, kName, "after the shipped ones");
  const std::optional<ListedSoftware> emacs = Find(overlay, kEmacs);
  Check(emacs && emacs->origin == SoftwareOrigin::kAdded && emacs->entry.systems == std::vector<std::string>{"nextstep-3.3", "openstep-4.2"}, kName,
        "as added, with the systems it names");
  Check(Listed(Written(Save({}, With(APackage(), "name", Quoted("OmniWeb 3.1 Pro"))))).back() == "omniweb-3.1-pro", kName, "under the identifier its name makes");
  Check(Save({}, With(APackage(), "name", Quoted("  Emacs  "))).name == "Emacs", kName, "the name without the blanks around it");
}

void TestAnEditedShippedEntryKeepsItsPlace() {
  const SoftwareEntry developer = prvsly::admin::ShippedSoftware().front();
  const SoftwareOverlay overlay = Written(Save({}, With(SentOf(developer), "description", Quoted("Changed.")), Quoted(kDeveloper)));
  const std::optional<ListedSoftware> changed = Find(overlay, kDeveloper);
  Check(Listed(overlay) == std::vector<std::string>{std::string(kDeveloper)} && changed && changed->entry.description == "Changed." &&
            changed->origin == SoftwareOrigin::kChanged,
        kName, "an edited shipped entry keeps its place and says it was changed");
  const SoftwareChange unchanged = Save({}, SentOf(developer), Quoted(kDeveloper));
  Check(unchanged.done && unchanged.overlay && unchanged.overlay->entries.empty(), kName, "one saved as it was shipped needs nothing in the file");

  const SoftwareOverlay patched = Written(Save({}, With(SentOf(developer), "version", Quoted("3.3-patched")), Quoted(kDeveloper)));
  Check(EntriesOf(Written(Restore(patched, kDeveloper))) == prvsly::admin::ShippedSoftware(), kName, "an edited shipped entry is brought back as shipped");
}

void TestARemovedShippedEntryCanBeBroughtBack() {
  const SoftwareChange removal = Remove({}, kDeveloper);
  Check(removal.reason == prvsly::admin::kReasonSoftwareRemoved && removal.name == kDeveloperName, kName, "a shipped entry is removed, by its name");
  const SoftwareOverlay removed = Written(removal);
  Check(Listed(removed).empty() && prvsly::admin::RemovedSoftware(removed) == std::vector<SoftwareEntry>{prvsly::admin::ShippedSoftware().front()}, kName,
        "and is gone, kept among the removed");
  const SoftwareChange restoral = Restore(removed, kDeveloper);
  Check(restoral.reason == prvsly::admin::kReasonSoftwareRestored && restoral.name == kDeveloperName, kName, "it is brought back, by its name");
  const SoftwareOverlay restored = Written(restoral);
  Check(EntriesOf(restored) == prvsly::admin::ShippedSoftware() && prvsly::admin::RemovedSoftware(restored).empty(), kName, "as shipped, and no longer removed");
}

void TestAnAddedEntryIsRemovedForGood() {
  const SoftwareOverlay removed = Written(Remove(Written(Save({}, APackage())), kEmacs));
  Check(Listed(removed) == std::vector<std::string>{std::string(kDeveloper)} && removed.removed.empty(), kName, "an added entry is removed for good");
  const SoftwareChange restoral = Restore(removed, kEmacs);
  Check(!restoral.done && restoral.reason == prvsly::admin::kReasonSoftwareNotShipped && !restoral.overlay, kName, "and cannot be brought back");
  const SoftwareChange nobody = Remove({}, "nothing");
  Check(!nobody.done && nobody.reason == prvsly::admin::kReasonSoftwareNoSuch, kName, "what is not listed cannot be removed");
}

void TestWhatIsWrongIsSaidFieldByField() {
  const SoftwareChange refused = Save({}, With(With(APackage(), "address", Quoted("http://example.org/x")), "size", "0"));
  SoftwareFields expected = Only(SoftwareField::kAddress);
  expected.set(static_cast<std::size_t>(SoftwareField::kSize));
  Check(!refused.done && refused.reason == prvsly::admin::kReasonSoftwareRefused && refused.fields == expected && !refused.overlay, kName,
        "what is wrong with an entry is said field by field, and nothing is written");
  const SoftwareChange nameless = Save({}, With(APackage(), "name", Quoted("!!!")));
  Check(nameless.reason == prvsly::admin::kReasonSoftwareRefused && nameless.fields == Only(SoftwareField::kName), kName, "a name that makes no identifier is the name's fault");

  const SoftwareChange extra = Save({}, With(APackage(), "identifier", Quoted("../../etc")));
  Check(!extra.done && extra.reason == prvsly::admin::kReasonSoftwareNotAnEntry && !extra.overlay, kName, "a field nobody asked for is refused");
  const SoftwareChange missing = Save({}, Without(APackage(), "cover"));
  Check(missing.reason == prvsly::admin::kReasonSoftwareNotAnEntry, kName, "and so is a field left out");
  Parsed parsed;
  const prvsly::json::Value text = parsed.Of(R"({"entry":"emacs"})");
  Check(prvsly::admin::SaveSoftware({}, text.Member("entry"), std::nullopt).reason == prvsly::admin::kReasonSoftwareNotAnEntry &&
            prvsly::admin::SaveSoftware({}, std::nullopt, std::nullopt).reason == prvsly::admin::kReasonSoftwareNotAnEntry,
        kName, "as is anything that is no object, or nothing");
}

void TestANameThatIsTakenIsRefused() {
  const SoftwareChange taken = Save(Written(Remove({}, kDeveloper)), With(APackage(), "name", Quoted("NeXTSTEP 3.3 developer")));
  Check(!taken.done && taken.reason == prvsly::admin::kReasonSoftwareNameTaken && taken.name == "NeXTSTEP 3.3 developer", kName,
        "a name is taken as the identifier it becomes, by a removed shipped entry too");
  const SoftwareChange twice = Save(Written(Save({}, APackage())), APackage());
  Check(twice.reason == prvsly::admin::kReasonSoftwareNameTaken, kName, "and by an added one");
}

void TestRenamingKeepsTheIdentifier() {
  const SoftwareOverlay renamed = Written(Save(Written(Save({}, APackage())), With(APackage(), "name", Quoted("GNU Emacs")), Quoted(kEmacs)));
  const std::optional<ListedSoftware> emacs = Find(renamed, kEmacs);
  Check(Listed(renamed) == std::vector<std::string>{std::string(kDeveloper), std::string(kEmacs)} && emacs && emacs->entry.name == "GNU Emacs", kName,
        "an entry keeps its identifier when it is renamed");
  const SoftwareChange nothing = Save({}, APackage(), Quoted("nothing"));
  Check(!nothing.done && nothing.reason == prvsly::admin::kReasonSoftwareNoSuch, kName, "replacing what is not there is refused");
  Check(Save({}, APackage(), "5").reason == prvsly::admin::kReasonSoftwareNoSuch && Save({}, APackage(), "null").reason == prvsly::admin::kReasonSoftwareKept, kName,
        "a replacing of no text names nothing, and null adds");
}

void TestTheFileOfChanges() {
  const ParsedOverlay broken = ParseOverlay("{ not json");
  Check(!broken.overlay && broken.detail == prvsly::admin::kDetailNotACatalog, kName, "a file that is no JSON cannot be read");
  for (const std::string_view text : {"[]", R"({"entries":[]})", R"({"entries":[],"removed":[5]})", R"({"entries":{},"removed":[]})"}) {
    Check(ParseOverlay(text).detail == prvsly::admin::kDetailNotACatalog, kName, "nor one that is no catalog");
  }
  const std::vector<Member> by_hand{
      {"identifier", Quoted("x")},       {"name", Quoted("X")},           {"description", Quoted("")},
      {"group", Quoted("tools")},        {"version", Quoted("1")},        {"systems", R"(["nextstep-3.3"])"},
      {"address", Quoted("https://10.0.0.1/x")}, {"size", "1"},           {"algorithm", Quoted("sha1")},
      {"digest", Quoted(std::string(40, 'a'))}, {"kind", Quoted("file")},
  };
  const ParsedOverlay hand = ParseOverlay(FileOf(by_hand));
  Check(!hand.overlay && hand.detail == prvsly::admin::kDetailEntryBroken, kName, "an entry written into the file by hand is held to the same rules");
  Check(ParseOverlay(FileOf(With(by_hand, "other", "1"))).detail == prvsly::admin::kDetailNotACatalog, kName, "and to an entry's members");
  const std::vector<Member> fine = With(by_hand, "address", Quoted("https://example.org/x"));
  Check(ParseOverlay(R"({"version":1,"removed":[],"entries":[)" + ObjectOf(fine) + "," + ObjectOf(fine) + "]}").detail == prvsly::admin::kDetailEntryBroken, kName,
        "two entries of one identifier break it");

  const ParsedOverlay old = ParseOverlay(FileOf(fine));
  Check(old.overlay && old.overlay->entries.size() == 1 && old.overlay->entries.front().cover.empty(), kName, "an entry written before covers is read as one without");
  const std::vector<Member> nebula = With(With(With(fine, "address", Quoted("https://archive.org/download/nebula-se/NEBULA_SE.ISO")), "cover", Quoted("")), "page",
                                          Quoted("https://archive.org/details/nebula-se"));
  const ParsedOverlay paged = ParseOverlay(FileOf(nebula));
  Check(paged.overlay && paged.overlay->entries.size() == 1, kName, "an entry kept with a page of its own is still read");

  const SoftwareOverlay both = Written(Remove(Written(Save({}, APackage())), kDeveloper));
  const std::optional<std::string> text = prvsly::admin::SerializeOverlay(both);
  Check(text && ParseOverlay(*text).overlay.has_value() && Listed(both) == std::vector<std::string>{std::string(kEmacs)}, kName, "what is written reads back whole");
  Check(text && text->starts_with("{\n  \"version\": 1,\n  \"entries\": [\n    {\n      \"identifier\": \"emacs\",\n      \"name\": \"Emacs\",\n") &&
            text->ends_with("      \"cover\": \"\"\n    }\n  ],\n  \"removed\": [\n    \"nextstep-3.3-developer\"\n  ]\n}\n"),
        kName, "as the Python admin writes it, indented by two, with a line break at the end");

  SoftwareOverlay crowded;
  crowded.removed.assign(prvsly::admin::kSoftwareRemovedMax + 1, std::string(kDeveloper));
  Check(!prvsly::admin::SerializeOverlay(crowded), kName, "a file holding more than the admin keeps is not written");
}

void TestPagesAndPictures() {
  Check(prvsly::admin::PageOf("https://archive.org/download/nebula-se/NEBULA_SE.ISO") == "https://archive.org/details/nebula-se", kName,
        "the page follows from an archive.org download address");
  Check(prvsly::admin::PageOf("https://example.org/x.iso").empty() && prvsly::admin::PageOf("https://archive.org/download/-x/y").empty(), kName, "and from no other");

  SoftwareEntry entry = prvsly::admin::ShippedSoftware().front();
  const std::optional<std::string> picture = prvsly::admin::PictureOf(entry);
  Check(picture && picture->starts_with("/api/software/cover?entry=nextstep-3.3-developer&v=") &&
            picture->size() == std::string_view("/api/software/cover?entry=nextstep-3.3-developer&v=").size() + prvsly::admin::kCoverStampDigits,
        kName, "an entry with a cover says where the page gets it, with a stamp of its address");
  SoftwareEntry other = entry;
  other.cover = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Back_thumb.jpg";
  Check(prvsly::admin::PictureOf(other) != picture, kName, "a cover that changes is a new address");
  entry.cover.clear();
  Check(!prvsly::admin::PictureOf(entry), kName, "an entry without a cover has no picture");
}

void TestKeptCovers() {
  const std::array<std::uint8_t, 4> jpeg{0xff, 0xd8, 0xff, 0xe0};
  const std::array<std::uint8_t, 9> png{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0};
  const std::array<std::uint8_t, 7> gif89{'G', 'I', 'F', '8', '9', 'a', 0};
  const std::array<std::uint8_t, 6> gif87{'G', 'I', 'F', '8', '7', 'a'};
  const std::array<std::uint8_t, 6> html{'<', 'h', 't', 'm', 'l', '>'};
  Check(prvsly::admin::CoverKind(jpeg) == prvsly::admin::kCoverTypeJpeg && prvsly::admin::CoverKind(png) == prvsly::admin::kCoverTypePng &&
            prvsly::admin::CoverKind(gif89) == prvsly::admin::kCoverTypeGif && prvsly::admin::CoverKind(gif87) == prvsly::admin::kCoverTypeGif,
        kName, "a picture is known by its first bytes");
  Check(!prvsly::admin::CoverKind(html) && !prvsly::admin::CoverKind({}) && !prvsly::admin::CoverKind(std::span<const std::uint8_t>{jpeg}.first(2)), kName,
        "and what is no picture by them");

  const SoftwareEntry developer = prvsly::admin::ShippedSoftware().front();
  const std::string kept = prvsly::admin::KeptCoverName(developer);
  Check(kept == std::string(kDeveloper) + "." + prvsly::admin::CoverStamp(developer.cover), kName, "a cover is kept under its entry and its stamp");
  Check(prvsly::admin::IsKeptCoverOf(kDeveloper, kept) && prvsly::admin::IsKeptCoverOf(kDeveloper, std::string(kDeveloper) + ".0123456789ab"), kName,
        "any cover the entry had is its own");
  for (const std::string_view name : {"nextstep-3.3-developer.0123456789AB", "nextstep-3.3-developer.0123456789a", "nextstep-3.3-developer-0123456789ab",
                                      "nextstep-3.3-developer.x.0123456789ab", "nextstep-3.3.0123456789ab"}) {
    Check(!prvsly::admin::IsKeptCoverOf(kDeveloper, name), kName, "nothing else is");
  }
  Check(!prvsly::admin::IsKeptCoverOf("doom", "doom.2.0123456789ab"), kName, "an identifier that starts another's matches none of the other's");
}

}  // namespace

int main() {
  TestAWellFormedEntryHasNoProblems();
  TestTheShippedList();
  TestEveryGroupHasAFolder();
  TestAFieldThatBreaksItsRuleIsNamed();
  TestIdentifiersFromNames();
  TestWithNothingChangedTheCatalogIsTheShippedList();
  TestAnAddedEntryFollowsTheShippedOnes();
  TestAnEditedShippedEntryKeepsItsPlace();
  TestARemovedShippedEntryCanBeBroughtBack();
  TestAnAddedEntryIsRemovedForGood();
  TestWhatIsWrongIsSaidFieldByField();
  TestANameThatIsTakenIsRefused();
  TestRenamingKeepsTheIdentifier();
  TestTheFileOfChanges();
  TestPagesAndPictures();
  TestKeptCovers();
  return prvsly::test::Finish();
}
