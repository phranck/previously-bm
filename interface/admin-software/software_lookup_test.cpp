/**
 * @file software_lookup_test.cpp
 * @brief Tests filling in a software entry from an archive.org address (`software_lookup.hpp`), ported from the Python admin's `test_lookup.py`.
 *
 * Every test reads the answers archive.org gave for `NeXTSTEP33CISC` and
 * `nebula-se` on 27 and 28 October 2026, kept whole in `testdata/`, through a
 * `MemoryTransport`, so nothing here reaches the network and what is read is
 * what archive.org actually says.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/testing/file_text.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-json/json_text.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_covers.hpp"
#include "interface/admin-software/software_lookup.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::EntryNameOf;
using prvsly::admin::kDescriptionCodePointsMax;
using prvsly::admin::kKindDisc;
using prvsly::admin::kKindFile;
using prvsly::admin::LookupFound;
using prvsly::admin::LookupResult;
using prvsly::admin::LookUpSoftware;
using prvsly::admin::SoftwareEntry;
using prvsly::admin::SoftwareProblems;
using prvsly::admin::WriteLookupAnswer;
using prvsly::fetch::MemoryTransport;
using prvsly::fetch::OkResponse;
using prvsly::fetch::StatusResponse;
using prvsly::test::Check;
using prvsly::test::FileText;

constexpr const char *kName = "software lookup";

/// archive.org's answer about `NeXTSTEP33CISC`.
constexpr const char *kNextstepPath = "interface/admin-software/testdata/archive-NeXTSTEP33CISC.json";
/// archive.org's answer about `nebula-se`.
constexpr const char *kNebulaPath = "interface/admin-software/testdata/archive-nebula-se.json";
/// The thumbnail of `NeXTSTEP33CISC`'s folio.
constexpr const char *kFolioPath = "interface/admin-software/testdata/archive-NeXTSTEP33CISC-folio_thumb.jpg";
/// The thumbnail of `nebula-se`'s front.
constexpr const char *kNebulaFrontPath = "interface/admin-software/testdata/archive-nebula-se-front_thumb.jpg";

constexpr std::string_view kNextstepMetadata = "https://archive.org/metadata/NeXTSTEP33CISC";  ///< Where the lookup asks about `NeXTSTEP33CISC`.
constexpr std::string_view kNebulaMetadata = "https://archive.org/metadata/nebula-se";        ///< Where the lookup asks about `nebula-se`.
constexpr std::string_view kDeveloper = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso";  ///< The Developer disc.
constexpr std::string_view kFolio = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg";  ///< Its folio's thumbnail.
constexpr std::string_view kNebulaFront = "https://archive.org/download/nebula-se/1neb%20%20front_thumb.jpg";      ///< Nebula's front's thumbnail.
constexpr std::string_view kNebulaDisc = "https://archive.org/download/nebula-se/NEBULA_SE.ISO";                    ///< Nebula's disc.
constexpr std::int64_t kDeveloperBytes = 403111936;                                                                 ///< What the Developer disc weighs.
constexpr std::string_view kDeveloperSha1 = "268c66059c3c48df3bb4d2498785f2459bfa73cd";                             ///< Its SHA-1.
constexpr std::size_t kAnswerRoom = 1024;          ///< The first room an answer is written into.
constexpr std::size_t kAnswerRoomMost = 1 << 20;   ///< The most room an answer is written into.

/**
 * @brief A text with its first occurrence of a part put another way.
 * @param text The text.
 * @param part What to replace; it is in @p text.
 * @param other What replaces it.
 * @return The text.
 */
std::string Replaced(std::string text, std::string_view part, std::string_view other) {
  const std::size_t at = text.find(part);
  Check(at != std::string::npos, kName, "a recorded answer holds what a test changes");
  return at == std::string::npos ? text : text.replace(at, part.size(), other);
}

/**
 * @brief A transport that answers as archive.org did: the metadata of both items and the two thumbnails.
 * @param transport The transport to fill.
 */
void AnswerAsArchive(MemoryTransport &transport) {
  transport.answers[std::string{kNextstepMetadata}] = OkResponse(FileText(kNextstepPath));
  transport.answers[std::string{kNebulaMetadata}] = OkResponse(FileText(kNebulaPath));
  transport.answers[std::string{kFolio}] = OkResponse(FileText(kFolioPath));
  transport.answers[std::string{kNebulaFront}] = OkResponse(FileText(kNebulaFrontPath));
}

/**
 * @brief Looks up an address with archive.org answering.
 * @param address The address.
 * @return The result.
 */
LookupResult LookedUp(std::string_view address) {
  MemoryTransport transport;
  AnswerAsArchive(transport);
  return LookUpSoftware(transport, std::string{address});
}

/**
 * @brief A lookup's answer as the route writes it.
 * @param result The result.
 * @return The JSON.
 */
std::string AnswerText(const LookupResult &result) {
  std::string text;
  static_cast<void>(prvsly::json::WriteGrowingText(text, prvsly::json::TextRoom{.start = kAnswerRoom, .most = kAnswerRoomMost},
                                                   [&result](prvsly::json::Writer &writer) { WriteLookupAnswer(writer, result); }));
  return text;
}

/** @brief `test_an_address_naming_a_file_fills_in_what_archive_org_says_about_it`. */
void TestAFileIsFilledIn() {
  MemoryTransport transport;
  AnswerAsArchive(transport);
  const LookupResult result = LookUpSoftware(transport, std::string{kDeveloper});
  Check(LookupFound(result) && result.reason == prvsly::admin::kReasonLookupFound, kName, "an address naming a file is found");
  Check(result.fields.name == "NeXTSTEP 3.3 Developer" && result.fields.address == kDeveloper && result.fields.size == kDeveloperBytes &&
            result.fields.algorithm == "sha1" && result.fields.digest == std::string{kDeveloperSha1} && result.fields.kind == kKindDisc,
        kName, "its fields are what archive.org says");
  Check(transport.asked == std::vector<std::string>{std::string{kNextstepMetadata}, std::string{kFolio}}, kName,
        "it asks for the item's metadata and its cover's thumbnail and nothing else");
}

/** @brief `test_the_description_is_plain_text`. */
void TestTheDescriptionIsPlainText() {
  const LookupResult result = LookedUp(kDeveloper);
  const std::string description = result.fields.description.value_or("");
  Check(description.starts_with("This is the CD-ROM images of NeXTSTEP 3.3") && description.find('<') == std::string::npos &&
            description.find("\xC2\xA0") == std::string::npos && description.size() <= kDescriptionCodePointsMax,
        kName, "the description is plain text within its limit");
}

/** @brief `test_what_is_filled_in_passes_the_catalog_s_own_rules`. */
void TestTheFieldsPassTheCatalogsRules() {
  const LookupResult result = LookedUp(kDeveloper);
  const SoftwareEntry entry{.identifier = "x",
                            .name = result.fields.name,
                            .description = result.fields.description.value_or(""),
                            .group = "developer",
                            .version = "3.3",
                            .systems = {"nextstep-3.3"},
                            .address = result.fields.address,
                            .size = result.fields.size.value_or(0),
                            .algorithm = std::string{result.fields.algorithm},
                            .digest = result.fields.digest.value_or(""),
                            .kind = std::string{result.fields.kind},
                            .cover = result.fields.cover.value_or("")};
  Check(SoftwareProblems(entry).none(), kName, "what is filled in passes the catalog's own rules");
}

/** @brief `test_an_address_naming_an_item_offers_the_files_worth_having`. */
void TestAnItemOffersItsFiles() {
  const LookupResult result = LookedUp("https://archive.org/details/NeXTSTEP33CISC");
  Check(LookupFound(result) && result.reason == prvsly::admin::kReasonLookupChoose, kName, "an item of several files offers them");
  bool developer = false;
  bool boot_disk = false;
  bool archives_own = false;
  for (const auto &file : result.files) {
    developer = developer || (file.name == "NeXTSTEP_3.3_Developer.iso" && file.size == kDeveloperBytes && file.kind == kKindDisc && file.address == kDeveloper);
    boot_disk = boot_disk || file.name == "3.3_Boot_Disk.img";
    archives_own = archives_own || file.name.ends_with(".xml") || file.name.ends_with(".torrent") || file.name.ends_with(".sqlite") ||
                   file.name.find("thumb") != std::string::npos;
  }
  Check(developer && boot_disk && !archives_own, kName, "the files worth having, and none of archive.org's own");
  const std::string text = AnswerText(result);
  Check(text.find(R"({"name":"NeXTSTEP_3.3_Developer.iso","size":403111936,"kind":"disc","address":")") != std::string::npos, kName,
        "a file offered is written with its name, size, kind and address");
}

/** @brief `test_a_floppy_image_is_not_taken_for_a_cd`. */
void TestAFloppyIsNoDisc() {
  Check(LookedUp("https://archive.org/download/NeXTSTEP33CISC/3.3_Boot_Disk.img").fields.kind == kKindFile, kName, "a floppy image is not taken for a CD");
}

/** @brief `test_a_file_name_with_spaces_and_brackets_is_found_and_written_as_an_address`. */
void TestANameWithBrackets() {
  constexpr std::string_view kUser = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_User_%28i386_m68k%29.iso";
  const LookupResult result = LookedUp(kUser);
  Check(result.fields.name == "NeXTSTEP 3.3 User (i386 m68k)" && result.fields.address == kUser, kName,
        "a name with brackets is found and written as an address");
}

/** @brief `test_an_address_this_cannot_read_is_refused_by_name` and `test_a_refused_address_asks_nobody`. */
void TestRefusedAddresses() {
  struct Refusal {
    std::string address;
    std::string_view reason;
  };
  const std::array<Refusal, 10> refusals{{
      {.address = "http://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso", .reason = prvsly::admin::kReasonLookupNotAnAddress},
      {.address = "archive.org/download/NeXTSTEP33CISC", .reason = prvsly::admin::kReasonLookupNotAnAddress},
      {.address = "https://archive.org/" + std::string(prvsly::admin::kAddressBytesMax, 'x'), .reason = prvsly::admin::kReasonLookupNotAnAddress},
      {.address = "https://example.org/download/NeXTSTEP33CISC/x.iso", .reason = prvsly::admin::kReasonLookupNoAdapter},
      {.address = "https://archive.org.example.com/download/NeXTSTEP33CISC/x.iso", .reason = prvsly::admin::kReasonLookupNoAdapter},
      {.address = "https://archive.org/about", .reason = prvsly::admin::kReasonLookupNotAnItem},
      {.address = "https://archive.org/download/../etc/passwd", .reason = prvsly::admin::kReasonLookupNotAnItem},
      {.address = "https://archive.org", .reason = prvsly::admin::kReasonLookupNotAnItem},
      {.address = "https://archive.org/download/NeXTSTEP33CISC/nothing.iso", .reason = prvsly::admin::kReasonLookupNoSuchFile},
      {.address = "  https://ARCHIVE.org/details/x\x01y  ", .reason = prvsly::admin::kReasonLookupNotAnAddress},
  }};
  for (const Refusal &refusal : refusals) {
    const LookupResult result = LookedUp(refusal.address);
    Check(!LookupFound(result) && result.reason == refusal.reason, kName, "an address this cannot read is refused by name");
  }
  MemoryTransport transport;
  AnswerAsArchive(transport);
  Check(LookUpSoftware(transport, std::nullopt).reason == prvsly::admin::kReasonLookupNotAnAddress, kName, "an address that is no string is refused");
  const LookupResult elsewhere = LookUpSoftware(transport, std::string{"https://example.org/download/NeXTSTEP33CISC/x.iso"});
  Check(transport.asked.empty(), kName, "a refused address asks nobody");
  Check(AnswerText(elsewhere) == R"({"ok":false,"reason":"lookup.no-adapter","host":"example.org"})", kName, "a refusal names the host");
  Check(LookedUp("  https://www.archive.org/details/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso\n").fields.address == kDeveloper, kName,
        "white space around the address and the www host are taken");
  Check(AnswerText(LookedUp("https://archive.org/download/NeXTSTEP33CISC/no%20such.iso")) ==
            R"({"ok":false,"reason":"lookup.no-such-file","file":"no such.iso"})",
        kName, "a file the item does not hold is named as it was decoded");
}

/** @brief `test_an_item_archive_org_does_not_have_is_said_as_such`. */
void TestNoSuchItem() {
  MemoryTransport transport;
  transport.answers["https://archive.org/metadata/nothing-here"] = OkResponse("{}");
  const LookupResult result = LookUpSoftware(transport, std::string{"https://archive.org/details/nothing-here"});
  Check(AnswerText(result) == R"({"ok":false,"reason":"lookup.no-such-item","item":"nothing-here"})", kName, "an item archive.org does not have is said as such");
}

/** @brief `test_archive_org_out_of_reach_is_said_as_such`, and each way out of reach. */
void TestOutOfReach() {
  MemoryTransport silent;
  Check(LookUpSoftware(silent, std::string{kDeveloper}).reason == prvsly::admin::kReasonLookupUnreachable, kName, "archive.org out of reach is said as such");
  MemoryTransport failing;
  failing.answers[std::string{kNextstepMetadata}] = StatusResponse(503);
  Check(AnswerText(LookUpSoftware(failing, std::string{kDeveloper})) == R"({"ok":false,"reason":"lookup.unreachable","detail":"HTTP Error 503"})", kName,
        "an error status is said with its status");
  MemoryTransport unready;
  unready.ready = false;
  const LookupResult result = LookUpSoftware(unready, std::string{kDeveloper});
  Check(result.reason == prvsly::admin::kReasonLookupUnreachable && result.value == "the network is not ready" && unready.asked.empty(), kName,
        "a network that is not ready is said as such, and nothing is asked");
}

/** @brief `test_an_answer_that_is_not_what_archive_org_sends_is_said_as_such`. */
void TestUnreadable() {
  const std::array<std::string_view, 3> bodies{"<html>not json</html>", "[]", R"({"files":{}})"};
  for (const std::string_view body : bodies) {
    MemoryTransport transport;
    transport.answers[std::string{kNextstepMetadata}] = OkResponse(body);
    Check(AnswerText(LookUpSoftware(transport, std::string{kDeveloper})) == R"({"ok":false,"reason":"lookup.unreadable"})", kName,
          "an answer that is not what archive.org sends is said as such");
  }
  MemoryTransport long_answer;
  long_answer.answers[std::string{kNextstepMetadata}] = OkResponse(std::string(prvsly::admin::kLookupAnswerBytesMax + 1, ' '));
  Check(LookUpSoftware(long_answer, std::string{kDeveloper}).reason == prvsly::admin::kReasonLookupUnreadable, kName, "an answer longer than its limit is unreadable");
}

/** @brief `test_a_value_that_breaks_its_rule_is_left_out_rather_than_filled_in`. */
void TestABrokenValueIsLeftOut() {
  std::string metadata = Replaced(FileText(kNextstepPath), R"("size":"403111936")", "\"size\":\"\xC2\xB2\"");
  metadata = Replaced(metadata, std::string{R"("sha1":")"} + std::string{kDeveloperSha1} + "\"", R"("sha1":"<script>")");
  MemoryTransport transport;
  transport.answers[std::string{kNextstepMetadata}] = OkResponse(metadata);
  const LookupResult result = LookUpSoftware(transport, std::string{kDeveloper});
  Check(LookupFound(result) && !result.fields.size && !result.fields.digest && result.fields.name == "NeXTSTEP 3.3 Developer", kName,
        "a value that breaks its rule is left out rather than filled in");
}

/** @brief `test_the_cover_is_the_thumbnail_of_the_item_s_folio_where_it_has_no_front`. */
void TestTheFolioIsTheCover() {
  const LookupResult result = LookedUp(kDeveloper);
  Check(result.fields.cover == std::string{kFolio} && result.picture.starts_with("data:image/jpeg;base64,/9j/"), kName,
        "the cover is the thumbnail of the folio, and the picture rides along");
  const std::string text = AnswerText(result);
  Check(text.starts_with(R"({"ok":true,"reason":"lookup.found","fields":{"name":"NeXTSTEP 3.3 Developer","address":")") &&
            text.find(R"(,"picture":"data:image/jpeg;base64,/9j/)") != std::string::npos &&
            text.ends_with(R"(,"page":"https://archive.org/details/NeXTSTEP33CISC"})"),
        kName, "a found answer is written as the Python admin writes it");
}

/** @brief `test_the_front_wins_over_the_back_and_the_disc`. */
void TestTheFrontWins() { Check(LookedUp(kNebulaDisc).fields.cover == std::string{kNebulaFront}, kName, "the front wins over the back and the disc"); }

/** @brief `test_a_thumbnail_that_is_no_picture_is_no_cover` and `test_a_thumbnail_out_of_reach_leaves_the_entry_without_a_cover`. */
void TestNoCover() {
  MemoryTransport moved;
  AnswerAsArchive(moved);
  moved.answers[std::string{kFolio}] = OkResponse("<html>moved</html>");
  const LookupResult result = LookUpSoftware(moved, std::string{kDeveloper});
  Check(LookupFound(result) && !result.fields.cover && result.picture.empty() && AnswerText(result).find("picture") == std::string::npos, kName,
        "a thumbnail that is no picture is no cover");
  MemoryTransport unreachable;
  AnswerAsArchive(unreachable);
  unreachable.answers.erase(std::string{kFolio});
  const LookupResult without = LookUpSoftware(unreachable, std::string{kDeveloper});
  Check(LookupFound(without) && !without.fields.cover, kName, "a thumbnail out of reach leaves the entry without a cover");
  MemoryTransport large;
  AnswerAsArchive(large);
  large.answers[std::string{kFolio}] = OkResponse(std::string(prvsly::admin::kLargestCoverBytes + 1, '\xFF'));
  Check(!LookUpSoftware(large, std::string{kDeveloper}).fields.cover, kName, "a thumbnail larger than a cover is no cover");
}

/** @brief `test_an_item_without_pictures_has_no_cover`. */
void TestNoPictures() {
  std::string metadata = Replaced(FileText(kNextstepPath), R"("format":"JPEG")", R"("format":"Text")");
  metadata = Replaced(metadata, R"("format":"JPEG Thumb")", R"("format":"Text")");
  MemoryTransport transport;
  transport.answers[std::string{kNextstepMetadata}] = OkResponse(metadata);
  const LookupResult result = LookUpSoftware(transport, std::string{kDeveloper});
  Check(LookupFound(result) && !result.fields.cover && transport.asked.size() == 1, kName, "an item without pictures has no cover");
}

/** @brief `test_the_page_is_the_item_s_whichever_address_was_dropped`. */
void TestThePage() {
  Check(LookedUp(kDeveloper).page == "https://archive.org/details/NeXTSTEP33CISC" && LookedUp(kNebulaDisc).page == "https://archive.org/details/nebula-se", kName,
        "the page is the item's whichever address was dropped");
}

/** @brief An entry's name from a file's, as the Python admin's `_name_of()`. */
void TestEntryNames() {
  Check(EntryNameOf("NeXTSTEP_3.3_Developer.iso") == "NeXTSTEP 3.3 Developer" && EntryNameOf("dir/sub/a__b  c") == "a b c" && EntryNameOf("noext") == "noext" &&
            EntryNameOf(std::string(100, 'n') + ".iso").size() == prvsly::admin::kNameCodePointsMax,
        kName, "a name is the last step without its suffix, spaced and cut");
}

}  // namespace

int main() {
  TestAFileIsFilledIn();
  TestTheDescriptionIsPlainText();
  TestTheFieldsPassTheCatalogsRules();
  TestAnItemOffersItsFiles();
  TestAFloppyIsNoDisc();
  TestANameWithBrackets();
  TestRefusedAddresses();
  TestNoSuchItem();
  TestOutOfReach();
  TestUnreadable();
  TestABrokenValueIsLeftOut();
  TestTheFolioIsTheCover();
  TestTheFrontWins();
  TestNoCover();
  TestNoPictures();
  TestThePage();
  TestEntryNames();
  return prvsly::test::Finish();
}
