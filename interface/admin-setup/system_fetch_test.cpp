/**
 * @file system_fetch_test.cpp
 * @brief Tests the fetch of a system (`system_fetch.hpp`) with the small archives of `testdata/`, a card in memory and archive.org answered from memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/copy_job.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-setup/archive_files_test.hpp"
#include "interface/admin-setup/system_fetch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::JobRecord;
using prvsly::admin::KnownSystem;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::SystemFetch;
using prvsly::admin::SystemFetching;
using prvsly::fetch::MemoryTransport;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "system fetch";

/// Where archive.org, the last source, is asked for the test system's archive: its item and its name, each a path segment.
constexpr std::string_view kAddress = "https://archive.org/download/test%20item/Test%20System.7z";

/// Where the own mirror, the first source, is asked for it: `nextfiles/systems/`, its identifier and `.7z`.
constexpr std::string_view kMirrorAddress = "https://previous.li/nextfiles/systems/test-system.7z";

/// Where WinWorld's first host is asked for it: its name as a path segment.
constexpr std::string_view kWinWorldAddress = "https://dl.winworldpc.com/Test%20System.7z";

/// Where WinWorld's second host is asked for it.
constexpr std::string_view kWinWorldOtherAddress = "https://dl-alt1.winworldpc.com/Test%20System.7z";

/// Where the test system's disk lies once whole.
constexpr std::string_view kDiskPath = "/disks/test-system.dd";

/// Where its archive lies while it is on the card.
constexpr std::string_view kArchivePath = "/disks/test-system.7z.new";

/// Where its disk lies while it is unpacked.
constexpr std::string_view kWritingPath = "/disks/test-system.dd.new";

/// The time the tests start a fetch at.
constexpr double kNow = 100.0;

/// When the record of each says it starts.
constexpr std::int64_t kStartedAt = 100;

/// More steps of the server than unpacking the small archive takes.
constexpr int kMostTicks = 10000;

/// The steps of the server after which a fetch of the small archive seeks its disk's packed stream: `1`, the step that reads the headers.
constexpr int kTicksToSeek = 1;

/// The steps after which it unpacks the disk: `2`, as one step reads the `32` bytes ahead of the packed stream.
constexpr int kTicksToUnpack = 2;

/// A byte of the small archive's packed stream, which a test changes so the disk unpacks wrong: past the signature header.
constexpr std::size_t kPackedByte = 100;

/**
 * @brief The SHA-1 of bytes in hexadecimal, as the table of systems names it.
 * @param bytes The bytes.
 * @return The 40 digits.
 */
std::string HexDigest(std::span<const std::uint8_t> bytes) {
  prvsly::crypto::Sha1 digest;
  digest.Update(bytes);
  const prvsly::crypto::Sha1Digest finished = digest.Finish();
  std::string digits(finished.size() * prvsly::kHexDigitsPerByte, '\0');
  static_cast<void>(prvsly::WriteHex(finished, digits));
  return digits;
}

/** @brief A system of the test's own whose archive is the bytes a test serves, its digest kept beside its row. It stays where it is made, since the row points into it. */
class TestSystem {
public:
  /**
   * @brief The system of an archive, which the mirror and the sources of the published archive all serve.
   * @param archive The archive's bytes, whose size and digest the row names for the published archive and the mirror's alike.
   */
  explicit TestSystem(const std::string &archive)
      : digest(HexDigest({reinterpret_cast<const std::uint8_t *>(archive.data()), archive.size()})),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the archive's bytes as bytes
        row{.identifier = "test-system", .name = "Test System", .archive = "Test System.7z", .item = "test item", .archive_bytes = archive.size(), .digest = digest,
            .mirror_bytes = archive.size(), .mirror_digest = digest} {}
  TestSystem(const TestSystem &) = delete;
  TestSystem &operator=(const TestSystem &) = delete;
  TestSystem(TestSystem &&) = delete;
  TestSystem &operator=(TestSystem &&) = delete;
  ~TestSystem() = default;

  std::string digest;  ///< The archive's SHA-1 in hexadecimal, which a test may change in place.
  KnownSystem row;     ///< The row, which names `digest`.
};

/**
 * @brief The small archive of `testdata/` as text, as the store and the transport hold it.
 * @return Its bytes.
 */
std::string SmallArchive() {
  const std::vector<std::uint8_t> bytes = prvsly::admin::test::ReadTestFile(prvsly::admin::test::kSmallSystem);
  return {bytes.begin(), bytes.end()};
}

/**
 * @brief The small archive with stand-ins of the NeXT's ROMs ahead of the same disk, as text.
 * @return Its bytes.
 */
std::string SmallRomsArchive() {
  const std::vector<std::uint8_t> bytes = prvsly::admin::test::ReadTestFile("small-roms.7z");
  return {bytes.begin(), bytes.end()};
}

/** @brief The lines a fetch logs. */
class TestLog final : public prvsly::admin::LogSink {
public:
  void Write(std::string_view line) override { lines.emplace_back(line); }

  std::vector<std::string> lines{};  ///< The lines, in order; none at the start.
};

/** @brief A runner that takes a job and runs it only when the test says. */
class LaterRunner final : public prvsly::admin::JobRunner {
public:
  bool Begin(prvsly::admin::Job &job) override {
    taken = &job;
    return true;
  }

  prvsly::admin::Job *taken = nullptr;  ///< The job taken; none at the start.
};

/** @brief A card with room, archive.org serving an archive, and the fetch between them. */
struct Bench {
  MemoryDiskStore store;          ///< The card, with room.
  MemoryTransport transport;      ///< archive.org.
  TestLog log;                    ///< The log.
  prvsly::next::CardFolder scratch;  ///< Where the card's folders are listed.
  SystemFetch fetch{store, SystemFetching{.transport = &transport, .runner = nullptr, .log = &log, .smallest_disk_bytes = 1}};  ///< The fetch.

  /** @brief A card with room for a system. */
  Bench() { store.free_bytes = prvsly::admin::kRoomBytes; }

  /**
   * @brief Starts a fetch and moves it on until it ends.
   * @param system The system.
   * @return Its record.
   */
  const JobRecord &Run(const KnownSystem *system) {
    fetch.Start(system, kStartedAt, kNow, scratch);
    for (int tick = 0; tick < kMostTicks && fetch.Running(); ++tick) {
      fetch.Tick(kNow);
    }
    return *fetch.Record();
  }

  /**
   * @brief Whether nothing of a fetch is on the card.
   * @return `true` without the archive, the disk being written and the disk.
   */
  [[nodiscard]] bool NothingLeft() const { return !store.files.contains(kArchivePath) && !store.files.contains(kWritingPath) && !store.files.contains(kDiskPath); }
};

/**
 * @brief Whether a disk is the small archive's, byte for byte.
 * @param disk The disk's bytes.
 * @return `true` if it is.
 */
bool IsSmallDisk(const std::string &disk) {
  if (disk.size() != prvsly::admin::test::kSmallDiskBytes) {
    return false;
  }
  for (std::size_t offset = 0; offset < disk.size(); ++offset) {
    if (static_cast<std::uint8_t>(disk[offset]) != prvsly::admin::test::SmallDiskByte(offset)) {
      return false;
    }
  }
  return true;
}

/** @brief Checks that a fetch asks the own mirror for the archive, unpacks its disk under the system's name, and leaves nothing else. */
void TestASystemIsFetchedAndUnpacked() {
  const std::string archive = SmallArchive();
  const TestSystem system(archive);
  Bench bench;
  bench.transport.answers[std::string{kMirrorAddress}] = prvsly::fetch::OkResponse(archive);
  bench.store.Put("/disks/nextstep-3.3.7z.new", "left behind");
  bench.store.Put("/disks/nextstep-3.3.dd.new", "left behind");
  const JobRecord &record = bench.Run(&system.row);
  Check(record.ok && !record.running && record.changed && !record.undone, kName, "the fetch goes through and wrote to the card");
  Check(bench.transport.asked == std::vector<std::string>{std::string{kMirrorAddress}}, kName, "the mirror is asked once, for the identifier's archive, and no other source");
  Check(bench.store.files.contains(kDiskPath) && IsSmallDisk(bench.store.files.at(std::string{kDiskPath})), kName, "the disk is the archive's, byte for byte, under the system's name");
  Check(!bench.store.files.contains(kArchivePath) && !bench.store.files.contains(kWritingPath), kName, "the archive and the unfinished disk are gone");
  Check(!bench.store.files.contains("/disks/nextstep-3.3.7z.new") && !bench.store.files.contains("/disks/nextstep-3.3.dd.new"), kName, "what earlier fetches left behind is removed");
  Check(record.part_done == prvsly::admin::test::kSmallDiskBytes && record.part_of == prvsly::admin::test::kSmallDiskBytes, kName, "the record counts the disk's bytes");
  const std::string bytes = std::to_string(archive.size());
  Check(bench.log.lines.size() == 2 && bench.log.lines.front() == "System fetch of test-system from previous.li: status 200, done after " + bytes + " of " + bytes + " bytes, on the card, fetched",
        kName, "the fetch logs the host, the status, how it ended, the bytes and that it was taken");
  Check(bench.log.lines.back().starts_with("System fetch of test-system: " + std::to_string(prvsly::admin::test::kSmallDiskBytes) + " bytes unpacked in 0.000 s; read 0.000 s,"), kName,
        "the unpacking logs the disk's bytes and, without a clock, no time");
}

/** @brief Checks that a fetch writes the archive's ROMs into a card's `/roms` that holds no NeXT ROM, as a release card's with its text and the NeXTdimension's ROM, and none beside a NeXT ROM there. */
void TestTheRomsAreCopied() {
  const std::string archive = SmallRomsArchive();
  const TestSystem system(archive);
  Bench bench;
  bench.transport.answers[std::string{kMirrorAddress}] = prvsly::fetch::OkResponse(archive);
  bench.store.Put("/roms/README.txt", "what the folder is for");
  bench.store.Put("/roms/ND_step1_v43.BIN", "the NeXTdimension's ROM, which starts no NeXT");
  const JobRecord &record = bench.Run(&system.row);
  Check(record.ok && bench.store.files.contains(kDiskPath) && IsSmallDisk(bench.store.files.at(std::string{kDiskPath})), kName,
        "the disk of an archive with ROMs is unpacked as any");
  const bool copied = std::ranges::all_of(prvsly::admin::kArchiveRomNames, [&bench](std::string_view name) {
    const std::string path = "/roms/" + std::string{name};
    return bench.store.files.contains(path) && !bench.store.files.contains(path + ".new");
  });
  Check(copied && bench.store.files.at("/roms/Rev_1.0_v41.BIN").size() == std::size_t{64} * 1024 &&
            static_cast<std::uint8_t>(bench.store.files.at("/roms/Rev_2.5_v66.BIN").front()) == 29,
        kName, "each ROM is written under its name, whole, beside the folder's text");
  Check(bench.log.lines.at(1) == "System fetch of test-system: 3 of 3 ROMs copied to /roms", kName, "the log says how many ROMs were copied");
  Bench owned;
  owned.transport.answers[std::string{kMirrorAddress}] = prvsly::fetch::OkResponse(archive);
  owned.store.Put("/roms/Own_2.5.bin", "a ROM of the card's owner");
  Check(owned.Run(&system.row).ok && !owned.store.files.contains("/roms/Rev_2.5_v66.BIN") && owned.log.lines.size() == 2, kName,
        "a card whose /roms holds a ROM gets none of the archive's");
}

/** @brief Checks that the sources are asked in their order, each after the one before did not answer or sent something else, and that the first whole archive as the table names it is taken. */
void TestTheSourcesAreAskedInTurn() {
  const std::string archive = SmallArchive();
  const TestSystem system(archive);
  Bench bench;
  bench.transport.answers[std::string{kWinWorldAddress}] = prvsly::fetch::StatusResponse(503);
  bench.transport.answers[std::string{kWinWorldOtherAddress}] = prvsly::fetch::OkResponse(archive + "x");
  bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
  const JobRecord &record = bench.Run(&system.row);
  Check(record.ok && bench.store.files.contains(kDiskPath) && IsSmallDisk(bench.store.files.at(std::string{kDiskPath})), kName, "the archive of the last source is taken and unpacked");
  Check(bench.transport.asked == std::vector<std::string>{std::string{kMirrorAddress}, std::string{kWinWorldAddress}, std::string{kWinWorldOtherAddress}, std::string{kAddress}}, kName,
        "the mirror, WinWorld's two hosts and archive.org are asked in that order");
  Check(bench.log.lines.size() == prvsly::admin::kSystemSources.size() + 1, kName, "each source asked has its line, and the unpacking one");
  Check(bench.log.lines.at(0).ends_with(", unreachable after 0 of " + std::to_string(archive.size()) + " bytes, on the card, setup.cannot-fetch") &&
            bench.log.lines.at(1).starts_with("System fetch of test-system from dl.winworldpc.com: status 503, ") &&
            bench.log.lines.at(2).ends_with(", setup.not-what-was-expected") && bench.log.lines.at(3).ends_with(", fetched"),
        kName, "the lines say why each source before the last was left");
}

/** @brief Checks the addresses of the systems in the table, at each source. */
void TestTheSourcesAddresses() {
  const KnownSystem &system = *prvsly::admin::FindSystem("nextstep-3.3");
  const std::vector<std::string> expected{"https://previous.li/nextfiles/systems/nextstep-3.3.7z", "https://dl.winworldpc.com/Nextstep%203.3%20HD%20Image%20With%20Previous.7z",
                                          "https://dl-alt1.winworldpc.com/Nextstep%203.3%20HD%20Image%20With%20Previous.7z",
                                          "https://archive.org/download/nextstep-3.3-hd-image-with-previous.-7z/Nextstep%203.3%20HD%20Image%20With%20Previous.7z"};
  for (std::size_t index = 0; index < prvsly::admin::kSystemSources.size(); ++index) {
    Check(prvsly::admin::ArchiveAt(prvsly::admin::kSystemSources.at(index), system).address == expected.at(index), kName, "each source's address names the archive as it files it");
  }
  const prvsly::admin::SourcedArchive mirror = prvsly::admin::ArchiveAt(prvsly::admin::kSystemSources.front(), system);
  const prvsly::admin::SourcedArchive published = prvsly::admin::ArchiveAt(prvsly::admin::kSystemSources.back(), system);
  Check(mirror.bytes == system.mirror_bytes && mirror.digest == system.mirror_digest && published.bytes == system.archive_bytes && published.digest == system.digest, kName,
        "the mirror's archive is checked against its own size and digest, the published one against its");
}

/** @brief Checks the fetches that end before archive.org is asked. */
void TestWhatEndsBeforeTheWebIsAsked() {
  const TestSystem system(SmallArchive());
  {
    Bench bench;
    bench.store.Put(kDiskPath, "a disk");
    const JobRecord &record = bench.Run(&system.row);
    Check(record.ok && !record.changed && bench.transport.asked.empty(), kName, "a system whose disk is here goes through with nothing asked or changed");
  }
  {
    Bench bench;
    const JobRecord &record = bench.Run(nullptr);
    Check(!record.ok && record.failure.reason == prvsly::admin::kReasonNoSystemNamed, kName, "a fetch without a system fails as naming none");
  }
  {
    Bench bench;
    bench.store.free_bytes = prvsly::admin::kRoomBytes - 1;
    const JobRecord &record = bench.Run(&system.row);
    Check(!record.ok && record.failure.reason == prvsly::admin::kReasonNoRoom && record.failure.needed == prvsly::admin::kRoomBytes && bench.transport.asked.empty(), kName,
          "a card with too little room is refused before archive.org is asked");
  }
}

/**
 * @brief Runs a fetch that fails and checks why, and that nothing of it stays.
 * @param bench The bench, set up to fail.
 * @param system The system.
 * @param reason The reason the record names.
 * @param what What the check says.
 */
void CheckFails(Bench &bench, const KnownSystem &system, std::string_view reason, const char *what) {
  const JobRecord &record = bench.Run(&system);
  Check(!record.ok && !record.running && record.failure.reason == reason && record.failure.with_name, kName, what);
  Check(bench.NothingLeft(), kName, "a fetch that failed leaves nothing on the card");
}

/** @brief Checks that a system whose paths on the card would be longer than a path holds is refused before archive.org is asked. */
void TestASystemWithTooLongPathsIsRefused() {
  TestSystem system(SmallArchive());
  const std::string identifier(prvsly::TextLine::kLengthMax, 'x');
  system.row.identifier = identifier;
  Bench bench;
  CheckFails(bench, system.row, prvsly::admin::kReasonCannotFetch, "a system whose paths do not fit a path cannot be fetched");
  Check(bench.transport.asked.empty(), kName, "archive.org is not asked for it");
}

/** @brief Checks the fetches that fail at archive.org or with what it sends. */
void TestWhatFailsAtTheWeb() {
  const std::string archive = SmallArchive();
  const TestSystem system(archive);
  {
    Bench bench;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::StatusResponse(404);
    CheckFails(bench, system.row, prvsly::admin::kReasonCannotFetch, "an archive no source has cannot be fetched");
    Check(!bench.log.lines.empty() &&
              bench.log.lines.back() == "System fetch of test-system from archive.org: status 404, status after 0 of " + std::to_string(archive.size()) + " bytes, on the card, setup.cannot-fetch",
          kName, "the log names the status, how it ended and the reason");
  }
  {
    Bench bench;
    bench.transport.ready = false;
    CheckFails(bench, system.row, prvsly::admin::kReasonCannotFetch, "a fetch without a network cannot fetch");
  }
  {
    MemoryDiskStore store;
    store.free_bytes = prvsly::admin::kRoomBytes;
    prvsly::next::CardFolder scratch;
    SystemFetch fetch{store};
    fetch.Start(&system.row, kStartedAt, kNow, scratch);
    fetch.Tick(kNow);
    Check(!fetch.Running() && fetch.Record()->failure.reason == prvsly::admin::kReasonCannotFetch, kName, "a fetch given no transport cannot fetch");
  }
  {
    Bench bench;
    TestSystem other(archive);
    other.digest.front() = other.digest.front() == '0' ? '1' : '0';
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    CheckFails(bench, other.row, prvsly::admin::kReasonNotWhatWasExpected, "an archive with another digest is refused");
  }
  {
    Bench bench;
    TestSystem shorter(archive);
    shorter.row.archive_bytes = archive.size() - 1;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    CheckFails(bench, shorter.row, prvsly::admin::kReasonNotWhatWasExpected, "an archive longer than the table names is refused");
  }
  {
    Bench bench;
    TestSystem longer(archive);
    longer.row.archive_bytes = archive.size() + 1;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    CheckFails(bench, longer.row, prvsly::admin::kReasonNotWhatWasExpected, "an archive shorter than the table names is refused");
  }
  {
    Bench bench;
    bench.store.write_fails_after = 1;
    bench.transport.answers[std::string{kMirrorAddress}] = prvsly::fetch::OkResponse(archive);
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    CheckFails(bench, system.row, prvsly::admin::kReasonCannotFetch, "an archive the card does not take cannot be fetched");
    Check(bench.log.lines.size() == 1 && bench.log.lines.front().ends_with(" bytes, not on the card, setup.cannot-fetch"), kName, "the log says the card did not take the archive");
    Check(bench.transport.asked == std::vector<std::string>{std::string{kMirrorAddress}}, kName, "no source is asked after the card refused the archive");
  }
  {
    // More than a write, so the card refuses a whole write while the archive still arrives.
    const std::string large(prvsly::admin::kDiskWriteBytes + 1, 'x');
    const TestSystem big(large);
    Bench bench;
    bench.store.write_fails_after = 1;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(large);
    CheckFails(bench, big.row, prvsly::admin::kReasonCannotFetch, "an archive the card refuses a write of while it arrives cannot be fetched");
  }
}

/** @brief Checks that the archive goes to the card in writes of `kDiskWriteBytes`, as large as the disk's, however small the pieces it arrives in. */
void TestTheArchiveGoesInLargeWrites() {
  // Two whole writes and a byte, so the archive needs writes of the full size and a last short one.
  const std::string large((prvsly::admin::kDiskWriteBytes * 2) + 1, 'x');
  const TestSystem big(large);
  Bench bench;
  bench.transport.answers[std::string{kMirrorAddress}] = prvsly::fetch::OkResponse(large);
  static_cast<void>(bench.Run(&big.row));
  Check(!bench.log.lines.empty() && bench.log.lines.front().ends_with(", on the card, fetched"), kName, "the large archive is fetched whole onto the card");
  Check(bench.store.largest_write == prvsly::admin::kDiskWriteBytes, kName, "the archive goes to the card kDiskWriteBytes at a time");
}

/**
 * @brief Runs a fetch some steps of the server into unpacking, takes the archive from the card, and checks that the next step fails and leaves nothing.
 * @param ticks The steps before the archive is taken: `1` leaves the fetch seeking the disk's packed stream, `2` unpacking it.
 * @param what What the check says.
 */
void CheckArchiveLostAfter(int ticks, const char *what) {
  const std::string archive = SmallArchive();
  const TestSystem system(archive);
  Bench bench;
  bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
  bench.fetch.Start(&system.row, kStartedAt, kNow, bench.scratch);
  for (int tick = 0; tick < ticks; ++tick) {
    bench.fetch.Tick(kNow);
  }
  static_cast<void>(bench.store.Remove(kArchivePath));
  bench.fetch.Tick(kNow);
  Check(!bench.fetch.Running() && bench.fetch.Record()->failure.reason == prvsly::admin::kReasonCannotUnpack, kName, what);
  Check(bench.NothingLeft(), kName, "a fetch that failed leaves nothing on the card");
}

/** @brief Checks the fetches that fail while the disk is unpacked. */
void TestWhatFailsWhileUnpacking() {
  const std::string archive = SmallArchive();
  {
    Bench bench;
    const TestSystem system(archive);
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    bench.store.write_fails_after = archive.size() + 1;
    CheckFails(bench, system.row, prvsly::admin::kReasonCannotUnpack, "a disk the card does not take cannot be unpacked");
  }
  {
    std::string broken = archive;
    broken[kPackedByte] = static_cast<char>(~broken[kPackedByte]);
    const TestSystem system(broken);
    Bench bench;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(broken);
    CheckFails(bench, system.row, prvsly::admin::kReasonCannotUnpack, "a disk that unpacks wrong is refused");
  }
  {
    const TestSystem system(archive);
    MemoryDiskStore store;
    store.free_bytes = prvsly::admin::kRoomBytes;
    MemoryTransport transport;
    transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    prvsly::next::CardFolder scratch;
    SystemFetch fetch{store, SystemFetching{.transport = &transport, .runner = nullptr, .log = nullptr, .smallest_disk_bytes = prvsly::admin::test::kSmallDiskBytes + 1}};
    fetch.Start(&system.row, kStartedAt, kNow, scratch);
    fetch.Tick(kNow);
    Check(!fetch.Running() && fetch.Record()->failure.reason == prvsly::admin::kReasonNoDiskInTheArchive && store.files.empty(), kName,
          "an archive without a file large enough to be the disk holds no disk, and nothing stays");
  }
  {
    const std::string text = "no 7z archive";
    const TestSystem system(text);
    Bench bench;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(text);
    CheckFails(bench, system.row, prvsly::admin::kReasonCannotUnpack, "an archive that is no 7z archive cannot be unpacked");
  }
  CheckArchiveLostAfter(kTicksToSeek, "an archive gone while the disk's packed stream is sought cannot be unpacked");
  CheckArchiveLostAfter(kTicksToUnpack, "an archive gone while the disk is unpacked cannot be unpacked");
  {
    const TestSystem system(archive);
    Bench bench;
    bench.transport.answers[std::string{kAddress}] = prvsly::fetch::OkResponse(archive);
    bench.fetch.Start(&system.row, kStartedAt, kNow, bench.scratch);
    bench.store.close_fails = true;
    for (int tick = 0; tick < kMostTicks && bench.fetch.Running(); ++tick) {
      bench.fetch.Tick(kNow);
    }
    Check(!bench.fetch.Running() && bench.fetch.Record()->failure.reason == prvsly::admin::kReasonCannotUnpack && bench.NothingLeft(), kName,
          "a disk the card does not close cannot be unpacked, and nothing stays");
  }
}

/// The seconds the test clock moves on at each reading: `0.25`, a power of two's fraction, so the sums the log line names are exact.
constexpr double kClockStep = 0.25;

/// The test clock's time, which each reading moves on by `kClockStep`; `0.0` at the start.
double g_ClockNow = 0.0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the clock a plain function pointer reads

/// How often the unpacking let the other tasks run; `0` at the start.
int g_Yields = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): what a plain function pointer counts

/**
 * @brief The test clock.
 * @return Its time, after moving it on by `kClockStep`.
 */
double TestClock() {
  g_ClockNow += kClockStep;
  return g_ClockNow;
}

/** @brief Counts a yield of the unpacking. */
void CountYield() { ++g_Yields; }

/** @brief Checks that a fetch in a runner is running until the runner has fetched and unpacked, and that the server's steps leave the unpacking to it. */
void TestAFetchRunsInTheRunner() {
  const std::string archive = SmallArchive();
  const TestSystem system(archive);
  MemoryDiskStore store;
  store.free_bytes = prvsly::admin::kRoomBytes;
  MemoryTransport transport;
  transport.answers[std::string{kMirrorAddress}] = prvsly::fetch::OkResponse(archive);
  LaterRunner runner;
  prvsly::next::CardFolder scratch;
  TestLog log;
  g_ClockNow = 0.0;
  g_Yields = 0;
  SystemFetch fetch{store, SystemFetching{.transport = &transport, .runner = &runner, .log = &log, .smallest_disk_bytes = 1, .clock = TestClock, .yield = CountYield}};
  fetch.Tick(kNow);
  Check(!fetch.Running() && fetch.Record() == nullptr, kName, "a step of the server before any fetch does nothing");
  fetch.Start(&system.row, kStartedAt, kNow, scratch);
  fetch.Tick(kNow);
  Check(runner.taken == &fetch && fetch.Running() && transport.asked.empty(), kName, "the runner takes the fetch, and a step of the server leaves it waiting");
  Check(fetch.Record()->doing == "fetching" && fetch.Record()->part_of == archive.size(), kName, "the record says it fetches the archive's bytes");
  runner.taken->Work();
  Check(fetch.Running() && transport.asked.size() == 1, kName, "the fetch runs on once the archive is here");
  runner.taken = nullptr;
  fetch.Tick(kNow);
  Check(runner.taken == &fetch && fetch.Running() && fetch.Record()->doing == "unpacking", kName, "a step of the server finds the disk and hands its unpacking to the runner");
  for (int tick = 0; tick < kTicksToUnpack; ++tick) {
    fetch.Tick(kNow);
  }
  Check(fetch.Running() && fetch.Record()->part_done == 0 && !store.files.contains(kDiskPath), kName, "the server's steps leave the unpacking to the runner");
  runner.taken->Work();
  Check(fetch.Record()->ok && !fetch.Running() && store.files.contains(kDiskPath) && IsSmallDisk(store.files.at(std::string{kDiskPath})), kName,
        "the runner unpacks the disk to its end, byte for byte");
  Check(g_Yields >= kTicksToUnpack, kName, "the runner lets the other tasks run between its steps");
  constexpr std::uint64_t kWriteBytes = prvsly::admin::kDiskWriteBytes;
  constexpr std::uint64_t kWrites = (prvsly::admin::test::kSmallDiskBytes + kWriteBytes - 1) / kWriteBytes;
  Check(store.largest_write == std::min(prvsly::admin::test::kSmallDiskBytes, kWriteBytes), kName, "the small disk goes to the card a buffer at a time");
  Check(!log.lines.empty() && log.lines.back().starts_with("System fetch of test-system: " + std::to_string(prvsly::admin::test::kSmallDiskBytes) + " bytes unpacked in ") &&
            log.lines.back().find(" in " + std::to_string(kWrites) + " writes (longest 0.250 s); ") != std::string::npos,
        kName, "the log line names the bytes, the writes and the longest one's time on the clock");
  runner.taken->Work();
  Check(fetch.Record()->ok && transport.asked.size() == 1, kName, "the runner's call once the fetch is over fetches nothing");
}

}  // namespace

int main() {
  TestASystemIsFetchedAndUnpacked();
  TestTheRomsAreCopied();
  TestTheSourcesAreAskedInTurn();
  TestTheSourcesAddresses();
  TestWhatEndsBeforeTheWebIsAsked();
  TestASystemWithTooLongPathsIsRefused();
  TestWhatFailsAtTheWeb();
  TestTheArchiveGoesInLargeWrites();
  TestWhatFailsWhileUnpacking();
  TestAFetchRunsInTheRunner();
  return prvsly::test::Finish();
}
