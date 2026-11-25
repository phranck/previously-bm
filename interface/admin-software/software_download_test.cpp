/**
 * @file software_download_test.cpp
 * @brief Tests downloading a catalog entry's CD image (`software_download.hpp`), ported from the Python admin's `test_downloads.py`.
 *
 * Nothing here reaches the network: a `MemoryTransport` answers, and the
 * images land in a `MemoryDiscStore`. The download runs where the test calls
 * `Run()`, so what is tested is what is kept and what is refused.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_text.hpp"
#include "interface/admin-software/memory_disc_store.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_download.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::DownloadState;
using prvsly::admin::DownloadTold;
using prvsly::admin::MemoryDiscStore;
using prvsly::admin::SoftwareDownloads;
using prvsly::admin::SoftwareEntry;
using prvsly::fetch::MemoryTransport;
using prvsly::fetch::OkResponse;
using prvsly::fetch::StatusResponse;
using prvsly::test::Check;

constexpr const char *kName = "software download";

constexpr std::string_view kBodyWord = "NeXT";  ///< What the image is made of, as the Python test's `b"NeXT" * 4096`.
constexpr std::size_t kBodyWords = 4096;        ///< How often.
constexpr std::string_view kIdentifier = "nextstep-3.3-developer";                                                  ///< The entry's identifier.
constexpr std::string_view kImageName = "nextstep-3.3-developer.iso";                                               ///< What its image is kept as.
constexpr std::string_view kEntryName = "NeXTSTEP 3.3 Developer";                                                   ///< The entry's name.
constexpr std::string_view kAddress = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso";     ///< Where it is downloaded from.
constexpr std::string_view kOtherAddress = "https://downloads.example.org/x.iso";                                   ///< An address that is not on archive.org.
constexpr std::string_view kArchiveNode = "https://ia800.us.archive.org/1/items/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso";  ///< An archive.org node.
constexpr std::string_view kOtherNode = "https://cdn.downloads.example.org/x.iso";                                  ///< A host under `kOtherAddress`'s.
constexpr std::size_t kTooMuch = 5000;           ///< How far an endless answer runs past the entry.
constexpr std::size_t kAnswerRoom = 1024;        ///< The first room an answer is written into.
constexpr std::size_t kAnswerRoomMost = 1 << 16;  ///< The most room an answer is written into.

/** @return The image these tests download. */
std::string Body() {
  std::string body{};
  for (std::size_t word = 0; word < kBodyWords; ++word) {
    body += kBodyWord;
  }
  return body;
}

/**
 * @brief Text as bytes.
 * @param text Any text.
 * @return Its bytes.
 */
std::span<const std::uint8_t> BytesOf(std::string_view text) {
  return {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): a text's bytes
}

/**
 * @brief A digest in lowercase hexadecimal.
 * @param digest Its bytes.
 * @return Its digits.
 */
std::string Hex(std::span<const std::uint8_t> digest) {
  std::string digits(digest.size() * prvsly::kHexDigitsPerByte, '\0');
  static_cast<void>(prvsly::WriteHex(digest, digits));
  return digits;
}

/**
 * @brief The SHA-1 of a text.
 * @param text Any text.
 * @return Its digest's digits.
 */
std::string Sha1Of(std::string_view text) {
  prvsly::crypto::Sha1 hash;
  hash.Update(BytesOf(text));
  return Hex(hash.Finish());
}

/**
 * @brief The SHA-256 of a text.
 * @param text Any text.
 * @return Its digest's digits.
 */
std::string Sha256Of(std::string_view text) {
  prvsly::crypto::Sha256 hash;
  hash.Update(BytesOf(text));
  return Hex(hash.Finish());
}

/** @return The entry these tests download, a CD image on archive.org that `Body()` is, as the Python test's `an_entry()`. */
SoftwareEntry AnEntry() {
  const std::string body = Body();
  return SoftwareEntry{.identifier = std::string{kIdentifier},
                       .name = std::string{kEntryName},
                       .description = {},
                       .group = "developer",
                       .version = "3.3",
                       .systems = {"nextstep-3.3"},
                       .address = std::string{kAddress},
                       .size = static_cast<std::int64_t>(body.size()),
                       .algorithm = "sha1",
                       .digest = Sha1Of(body),
                       .kind = std::string{prvsly::admin::kKindDisc},
                       .cover = {}};
}

/// The room a store is given where room does not matter: `1000000000` bytes, more than any entry weighs.
constexpr std::uint64_t kRoomEnough = 1'000'000'000;

/**
 * @brief Gives a store room enough for any entry.
 * @param store The store.
 * @return @p store.
 */
MemoryDiscStore *RoomyStore(MemoryDiscStore &store) {
  store.room = kRoomEnough;
  return &store;
}

/**
 * @brief The text of a kept file.
 * @param store The store.
 * @param name The file's name.
 * @return Its bytes; empty where it is not kept.
 */
std::string KeptText(const MemoryDiscStore &store, std::string_view name) {
  const auto found = store.files.find(name);
  return found == store.files.end() ? std::string{} : std::string{found->second.begin(), found->second.end()};
}

/**
 * @brief A told answer as an object, as the routes write it.
 * @param told The answer.
 * @return The JSON.
 */
std::string ToldText(const DownloadTold &told) {
  std::string text;
  static_cast<void>(prvsly::json::WriteGrowingText(text, prvsly::json::TextRoom{.start = kAnswerRoom, .most = kAnswerRoomMost}, [&told](prvsly::json::Writer &writer) {
    writer.BeginObject();
    prvsly::admin::WriteDownloadTold(writer, told);
    writer.EndObject();
  }));
  return text;
}

/**
 * @brief A download's state as `GET /api/software` writes it.
 * @param state The state.
 * @return The JSON.
 */
std::string StateText(const std::optional<DownloadState> &state) {
  std::string text;
  static_cast<void>(prvsly::json::WriteGrowingText(text, prvsly::json::TextRoom{.start = kAnswerRoom, .most = kAnswerRoomMost},
                                                   [&state](prvsly::json::Writer &writer) { prvsly::admin::WriteDownloadState(writer, state); }));
  return text;
}

/**
 * @brief Downloads an entry, the download run at once, with a transport answering.
 * @param store Where the image lands.
 * @param transport What answers.
 * @param entry The entry.
 * @return How it ended; none where it did not start.
 */
std::optional<DownloadTold> Downloaded(MemoryDiscStore &store, MemoryTransport &transport, const SoftwareEntry &entry) {
  SoftwareDownloads downloads(store);
  const DownloadTold said = downloads.Start(entry);
  if (said.reason != prvsly::admin::kReasonDownloadStarted) {
    return std::nullopt;
  }
  static_cast<void>(downloads.Run(transport));
  downloads.Finish();
  return downloads.State() ? downloads.State()->outcome : std::nullopt;
}

/**
 * @brief The reason a download ended with.
 * @param outcome How it ended.
 * @return Its reason; empty where it did not start.
 */
std::string_view ReasonOf(const std::optional<DownloadTold> &outcome) { return outcome ? outcome->reason : std::string_view{}; }

/** @brief `test_a_disc_lands_in_the_software_folder_under_its_identifier`, in the Discs folder. */
void TestADiscLandsUnderItsIdentifier() {
  MemoryDiscStore store;
  MemoryTransport transport;
  transport.answers[std::string{kAddress}] = OkResponse(Body());
  SoftwareDownloads downloads(*RoomyStore(store));
  const DownloadTold said = downloads.Start(AnEntry());
  Check(ToldText(said) == R"({"reason":"download.started","name":"NeXTSTEP 3.3 Developer"})", kName, "a disc's download starts");
  const prvsly::admin::DownloadReport report = downloads.Run(transport);
  SoftwareEntry another = AnEntry();
  another.identifier = "another-disc";
  Check(downloads.State() && downloads.State()->running && !downloads.State()->outcome &&
            downloads.Start(another).reason == prvsly::admin::kReasonDownloadBusy,
        kName, "until it is finished, the download still runs and a second one is busy");
  downloads.Finish();
  Check(store.Names() == std::vector<std::string>{std::string{kImageName}} && KeptText(store, kImageName) == Body(), kName,
        "the image lands under its entry's identifier, whole");
  Check(StateText(downloads.State()) == R"({"entry":"nextstep-3.3-developer","done":16384,"of":16384,"running":false,)"
                                        R"("outcome":{"reason":"download.finished","name":"NeXTSTEP 3.3 Developer"}})",
        kName, "the state says it finished");
  Check(downloads.Downloaded(AnEntry()), kName, "the entry counts as downloaded");
  Check(report.host == "archive.org" && report.status == prvsly::http::kStatusOk && report.outcome == prvsly::admin::kReasonDownloadFinished, kName,
        "the report holds the host, the status and the outcome");
}

/** @brief `test_the_name_is_the_entry_s_whatever_the_address_says`. */
void TestTheNameIsTheEntrys() {
  MemoryDiscStore store;
  MemoryTransport transport;
  SoftwareEntry entry = AnEntry();
  entry.address = "https://archive.org/download/x/..%2F..%2Fevil.cdr";
  transport.answers[entry.address] = OkResponse(Body());
  Check(ReasonOf(Downloaded(*RoomyStore(store), transport, entry)) == prvsly::admin::kReasonDownloadFinished &&
            store.Names() == std::vector<std::string>{std::string{kImageName}},
        kName, "the image is named after the entry, whatever the address says");
}

/** @brief `test_an_answer_of_the_wrong_size_is_not_kept`. */
void TestTheWrongSize() {
  MemoryDiscStore store;
  MemoryTransport transport;
  const std::string body = Body();
  transport.answers[std::string{kAddress}] = OkResponse(std::string_view{body}.substr(0, body.size() - 1));
  const std::optional<DownloadTold> outcome = Downloaded(*RoomyStore(store), transport, AnEntry());
  Check(store.Names().empty(), kName, "an answer of the wrong size is not kept");
  Check(outcome && ToldText(*outcome) == R"({"reason":"download.wrong-size","name":"NeXTSTEP 3.3 Developer","size":16384,"got":16383})", kName,
        "it says the size and what arrived");
}

/** @brief `test_an_answer_that_never_ends_stops_one_byte_past_the_entry`, with and without a `Content-Length`. */
void TestAnAnswerThatRunsOn() {
  const std::string longer = Body() + std::string(kTooMuch, 'x');
  for (const std::string &response : {std::string{"HTTP/1.1 200 OK\r\n\r\n"} + longer, OkResponse(longer)}) {
    MemoryDiscStore store;
    MemoryTransport transport;
    transport.answers[std::string{kAddress}] = response;
    SoftwareDownloads downloads(*RoomyStore(store));
    static_cast<void>(downloads.Start(AnEntry()));
    static_cast<void>(downloads.Run(transport));
    downloads.Finish();
    const std::optional<DownloadState> &state = downloads.State();
    Check(store.Names().empty(), kName, "an answer that runs on is not kept");
    Check(state && state->outcome && state->outcome->got == Body().size() + 1 && state->done <= Body().size(), kName,
          "it is read no further than the entry, and counts as one byte more");
  }
}

/** @brief `test_an_answer_with_the_wrong_digest_is_not_kept`. */
void TestTheWrongDigest() {
  MemoryDiscStore store;
  MemoryTransport transport;
  transport.answers[std::string{kAddress}] = OkResponse(std::string(Body().size(), 'x'));
  Check(ReasonOf(Downloaded(*RoomyStore(store), transport, AnEntry())) == prvsly::admin::kReasonDownloadWrongDigest && store.Names().empty(), kName,
        "an answer with the wrong digest is not kept");
}

/** @brief An entry with a SHA-256 digest is checked against it. */
void TestASha256Entry() {
  MemoryDiscStore store;
  MemoryTransport transport;
  transport.answers[std::string{kAddress}] = OkResponse(Body());
  SoftwareEntry entry = AnEntry();
  entry.algorithm = "sha256";
  entry.digest = Sha256Of(Body());
  Check(ReasonOf(Downloaded(*RoomyStore(store), transport, entry)) == prvsly::admin::kReasonDownloadFinished, kName, "a SHA-256 digest is checked");
  MemoryDiscStore other;
  entry.digest = Sha256Of("x");
  Check(ReasonOf(Downloaded(*RoomyStore(other), transport, entry)) == prvsly::admin::kReasonDownloadWrongDigest && other.Names().empty(), kName,
        "a wrong SHA-256 digest is refused");
}

/** @brief `test_a_failed_request_says_so_and_keeps_nothing`, and a card that will not write. */
void TestAFailure() {
  const auto failed = [](MemoryDiscStore &store, MemoryTransport &transport) {
    return ReasonOf(Downloaded(*RoomyStore(store), transport, AnEntry())) == prvsly::admin::kReasonDownloadFailed && store.Names().empty();
  };
  MemoryDiscStore silent_store;
  MemoryTransport silent;
  Check(failed(silent_store, silent), kName, "a host that stays silent fails the download");
  MemoryDiscStore error_store;
  MemoryTransport error;
  error.answers[std::string{kAddress}] = StatusResponse(prvsly::http::kStatusUnavailable);
  Check(failed(error_store, error), kName, "an error status fails it");
  MemoryDiscStore unready_store;
  MemoryTransport unready;
  unready.ready = false;
  unready.answers[std::string{kAddress}] = OkResponse(Body());
  Check(failed(unready_store, unready) && unready.asked.empty(), kName, "a network that is not ready fails it, and asks nothing");
  MemoryDiscStore unwritable;
  unwritable.fail_write = true;
  MemoryTransport answering;
  answering.answers[std::string{kAddress}] = OkResponse(Body());
  Check(failed(unwritable, answering), kName, "a card that will not write fails it, and keeps nothing");
  MemoryDiscStore unopened;
  unopened.fail_begin = true;
  MemoryTransport unasked;
  Check(failed(unopened, unasked) && unasked.asked.empty(), kName, "a file that cannot be made fails it before anything is asked");
}

/** @brief `test_a_download_may_reach_its_own_host` and `test_an_address_this_may_not_ask_is_said_as_such`, through redirects. */
void TestTheHostsItMayReach() {
  const std::string redirect_to_node = "HTTP/1.1 302 Found\r\nLocation: " + std::string{kArchiveNode} + "\r\nContent-Length: 0\r\n\r\n";
  MemoryDiscStore archive_store;
  MemoryTransport archive;
  archive.answers[std::string{kAddress}] = redirect_to_node;
  archive.answers[std::string{kArchiveNode}] = OkResponse(Body());
  Check(ReasonOf(Downloaded(*RoomyStore(archive_store), archive, AnEntry())) == prvsly::admin::kReasonDownloadFinished, kName,
        "a download from archive.org may reach its nodes");

  SoftwareEntry other = AnEntry();
  other.address = std::string{kOtherAddress};
  MemoryDiscStore own_store;
  MemoryTransport own;
  own.answers[std::string{kOtherAddress}] = OkResponse(Body());
  Check(ReasonOf(Downloaded(*RoomyStore(own_store), own, other)) == prvsly::admin::kReasonDownloadFinished, kName, "any other download reaches its own host");

  MemoryDiscStore beside_store;
  MemoryTransport beside;
  beside.answers[std::string{kOtherAddress}] = "HTTP/1.1 302 Found\r\nLocation: " + std::string{kOtherNode} + "\r\nContent-Length: 0\r\n\r\n";
  beside.answers[std::string{kOtherNode}] = OkResponse(Body());
  Check(ReasonOf(Downloaded(*RoomyStore(beside_store), beside, other)) == prvsly::admin::kReasonDownloadNotAllowed && beside_store.Names().empty() &&
            beside.asked == std::vector<std::string>{std::string{kOtherAddress}},
        kName, "it reaches nothing under its own host, and says so");
}

/** @brief `test_what_cannot_be_downloaded_is_refused_before_anything_is_asked`. */
void TestRefusedBeforeAsking() {
  SoftwareEntry file = AnEntry();
  file.kind = std::string{prvsly::admin::kKindFile};
  SoftwareEntry plain = AnEntry();
  plain.address = "http://archive.org/download/x/x.iso";
  const std::vector<std::pair<SoftwareEntry, std::string_view>> cases{{file, prvsly::admin::kReasonDownloadNotADisc},
                                                                      {plain, prvsly::admin::kReasonDownloadNotAllowed}};
  for (const auto &[entry, reason] : cases) {
    MemoryDiscStore store;
    SoftwareDownloads downloads(*RoomyStore(store));
    const DownloadTold said = downloads.Start(entry);
    Check(said.reason == reason && said.name == entry.name && !downloads.State() && store.Names().empty(), kName,
          "what cannot be downloaded is refused before anything is asked");
  }
}

/** @brief `test_an_image_already_there_is_not_downloaded_again`. */
void TestAlreadyThere() {
  MemoryDiscStore store;
  MemoryTransport transport;
  transport.answers[std::string{kAddress}] = OkResponse(Body());
  static_cast<void>(Downloaded(*RoomyStore(store), transport, AnEntry()));
  SoftwareDownloads again(store);
  Check(again.Start(AnEntry()).reason == prvsly::admin::kReasonDownloadAlreadyThere, kName, "an image already there is not downloaded again");
}

/** @brief An image removed from the store no longer counts as downloaded, so it can be downloaded again, as a test build's `POST /api/test/remove-disc` relies on. */
void TestARemovedImageCanComeAgain() {
  MemoryDiscStore store;
  MemoryTransport transport;
  transport.answers[std::string{kAddress}] = OkResponse(Body());
  static_cast<void>(Downloaded(*RoomyStore(store), transport, AnEntry()));
  Check(store.Remove(kImageName) == prvsly::admin::DiscRemoval::kRemoved && store.Names().empty(), kName, "a kept image is removed");
  Check(store.Remove(kImageName) == prvsly::admin::DiscRemoval::kAbsent, kName, "an image that is not there is absent");
  SoftwareDownloads again(store);
  Check(!again.Downloaded(AnEntry()) && again.Start(AnEntry()).reason == prvsly::admin::kReasonDownloadStarted, kName, "a removed image can be downloaded again");
}

/** @brief `test_one_download_runs_at_a_time`. */
void TestOneAtATime() {
  MemoryDiscStore store;
  SoftwareDownloads downloads(*RoomyStore(store));
  static_cast<void>(downloads.Start(AnEntry()));
  SoftwareEntry another = AnEntry();
  another.identifier = "another-one";
  another.name = "Another One";
  Check(ToldText(downloads.Start(another)) == R"({"reason":"download.busy","name":"NeXTSTEP 3.3 Developer"})", kName,
        "a second download is refused with the name of the one that runs");
  Check(downloads.State() && downloads.State()->running && downloads.State()->entry == kIdentifier, kName, "the first one still runs");
}

/** @brief `test_a_card_without_room_for_it_is_refused`. */
void TestNoRoom() {
  MemoryDiscStore store;
  store.room = Body().size() - 1;
  SoftwareDownloads downloads(store);
  Check(ToldText(downloads.Start(AnEntry())) == R"({"reason":"download.no-room","name":"NeXTSTEP 3.3 Developer","size":16384,"free":16383})", kName,
        "a card without room is refused, with the size and the free bytes");
  MemoryDiscStore untold;
  SoftwareDownloads unknown(untold);
  Check(unknown.Start(AnEntry()).reason == prvsly::admin::kReasonDownloadStarted, kName, "room that cannot be told refuses nothing");
}

/** @brief `test_what_an_interrupted_download_left_is_cleared_when_the_service_starts`. */
void TestLeftoversAreCleared() {
  MemoryDiscStore store;
  store.files["nextstep-3.3-developer.iso.part"] = {'h', 'a', 'l', 'f'};
  store.files["kept.iso"] = {'w', 'h', 'o', 'l', 'e'};
  const SoftwareDownloads downloads(store);
  Check(store.Names() == std::vector<std::string>{"kept.iso"}, kName, "what an interrupted download left is cleared");
}

/** @brief `test_nothing_downloaded_has_no_state`. */
void TestNoState() {
  MemoryDiscStore store;
  SoftwareDownloads downloads(store);
  MemoryTransport transport;
  Check(!downloads.State() && StateText(downloads.State()) == "null", kName, "nothing downloaded has no state");
  Check(downloads.Run(transport).outcome.empty() && transport.asked.empty(), kName, "running with nothing started does nothing");
}

}  // namespace

int main() {
  TestADiscLandsUnderItsIdentifier();
  TestTheNameIsTheEntrys();
  TestTheWrongSize();
  TestAnAnswerThatRunsOn();
  TestTheWrongDigest();
  TestASha256Entry();
  TestAFailure();
  TestTheHostsItMayReach();
  TestRefusedBeforeAsking();
  TestAlreadyThere();
  TestARemovedImageCanComeAgain();
  TestOneAtATime();
  TestNoRoom();
  TestLeftoversAreCleared();
  TestNoState();
  return prvsly::test::Finish();
}
