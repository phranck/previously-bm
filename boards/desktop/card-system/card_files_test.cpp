/**
 * @file card_files_test.cpp
 * @brief Tests the files a card image holds for a system and a machine
 *        (`card_files.hpp`): a small archive unpacked into a folder as the Pi
 *        unpacks it, refused where it is not the archive the table names or
 *        does not unpack, and `previous.cfg` for a machine of the catalogue
 *        starting the system's disk, written into the card's root for the
 *        NeXTcube Turbo.
 *
 *     make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/card-system/card_files.hpp"

#include "core/settings/config_text.hpp"
#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-machine/previous_config.hpp"
#include "interface/admin-setup/archive_files_test.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <unistd.h>

namespace {

namespace admin = prvsly::admin;
namespace fs = std::filesystem;
using prvsly::card_system::UnpackEnd;
using prvsly::test::Check;

/// The name each check is reported under.
constexpr const char *kName = "card files";
/// The archive with three stand-in ROMs and a small disk (`testdata/README.md`).
constexpr const char *kSmallRoms = "small-roms.7z";
/// The stand-in ROMs' names and sizes in it, in `kArchiveRomNames`' order.
constexpr std::array<std::uintmax_t, admin::kArchiveRoms> kRomBytes{65536, 131072, 131072};
/// The identifier the tests give the archive's system.
constexpr std::string_view kTestSystem = "nextstep-test";
/// The least a disk has in the small archives: their disk's size, `kSmallDiskBytes`.
constexpr std::uint64_t kTestDiskBytes = admin::test::kSmallDiskBytes;
/// Which part of the packed stream from its end the test that breaks the disk changes a byte at: the last eighth, `8`, past the ROMs, which come first.
constexpr std::uint64_t kBrokenPartFromEnd = 8;
/// The bits that byte is changed by.
constexpr std::uint8_t kFlippedBits = 0xFF;
/// Every end an unpacking has.
constexpr std::array kEnds{UnpackEnd::kDone, UnpackEnd::kNotTheArchive, UnpackEnd::kNoDisk, UnpackEnd::kRomsBroken, UnpackEnd::kDiskBroken, UnpackEnd::kNotWritten};
/// A value of `UnpackEnd` that is none of its ends: `99`.
constexpr int kNoEnd = 99;
/// An identifier's length whose disk has no path on the card: `300` characters, longer than a path the card takes.
constexpr std::size_t kTooLongIdentifier = 300;
/// The template of the folder each test writes its card into.
constexpr const char *kFolderTemplate = "/tmp/prvsly-card-files.XXXXXX";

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

/** @brief A folder of its own for a test's card, removed with it. */
class CardFolder {
public:
  CardFolder() {
    std::string name{kFolderTemplate};
    if (mkdtemp(name.data()) != nullptr) {
      m_Path = name;
    }
  }
  CardFolder(const CardFolder &) = delete;
  CardFolder &operator=(const CardFolder &) = delete;
  CardFolder(CardFolder &&) = delete;
  CardFolder &operator=(CardFolder &&) = delete;
  ~CardFolder() {
    std::error_code ignored;
    fs::remove_all(m_Path, ignored);
  }

  /**
   * @brief Where it is.
   * @return Its path; empty where it could not be made.
   */
  [[nodiscard]] const fs::path &Path() const { return m_Path; }

private:
  fs::path m_Path;  ///< The folder; empty where it could not be made.
};

/**
 * @brief Reads a file whole.
 * @param path Its path.
 * @return Its bytes; none if it cannot be read.
 */
std::vector<std::uint8_t> ReadFile(const fs::path &path) {
  std::ifstream file{path, std::ios::binary};
  return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/**
 * @brief Whether a file holds the small archives' disk.
 * @param path Its path.
 * @return `true` where it has the disk's every byte.
 */
bool HoldsSmallDisk(const fs::path &path) {
  const std::vector<std::uint8_t> disk = ReadFile(path);
  if (disk.size() != kTestDiskBytes) {
    return false;
  }
  for (std::size_t offset = 0; offset < disk.size(); ++offset) {
    if (std::span{disk}[offset] != admin::test::SmallDiskByte(offset)) {
      return false;
    }
  }
  return true;
}

void TestUnpacking() {
  const std::vector<std::uint8_t> archive = admin::test::ReadTestFile(kSmallRoms);
  const std::string digest = HexDigest(archive);
  const admin::KnownSystem system{.identifier = kTestSystem, .mirror_bytes = archive.size(), .mirror_digest = digest};
  const CardFolder card;
  Check(prvsly::card_system::UnpackSystem(archive, system, card.Path(), kTestDiskBytes) == UnpackEnd::kDone, kName, "the mirror's archive unpacks");
  Check(HoldsSmallDisk(card.Path() / "disks" / "nextstep-test.dd"), kName, "the disk lies under the system's name in the disks folder, whole");
  bool roms = true;
  for (std::size_t rom = 0; rom < admin::kArchiveRoms; ++rom) {
    std::error_code error;
    roms = roms && fs::file_size(card.Path() / "roms" / std::string{admin::kArchiveRomNames.at(rom)}, error) == kRomBytes.at(rom) && !error;
  }
  Check(roms, kName, "the three ROMs lie in the roms folder under their names");
}

void TestRefusals() {
  const std::vector<std::uint8_t> archive = admin::test::ReadTestFile(kSmallRoms);
  const std::string digest = HexDigest(archive);
  const std::string other_digest = HexDigest(std::span{archive}.first(1));
  const admin::KnownSystem other{.identifier = kTestSystem, .mirror_bytes = archive.size(), .mirror_digest = other_digest};
  const CardFolder refused;
  Check(prvsly::card_system::UnpackSystem(archive, other, refused.Path(), kTestDiskBytes) == UnpackEnd::kNotTheArchive &&
            !fs::exists(refused.Path() / "disks") && !fs::exists(refused.Path() / "roms"),
        kName, "an archive of another SHA-1 is refused before anything is written");
  const admin::KnownSystem longer{.identifier = kTestSystem, .mirror_bytes = archive.size() + 1, .mirror_digest = digest};
  Check(prvsly::card_system::UnpackSystem(archive, longer, refused.Path(), kTestDiskBytes) == UnpackEnd::kNotTheArchive, kName,
        "an archive of another size is refused");

  const std::vector<std::uint8_t> without_roms = admin::test::ReadTestFile(admin::test::kSmallSystem);
  const std::string without_digest = HexDigest(without_roms);
  const admin::KnownSystem bare{.identifier = kTestSystem, .mirror_bytes = without_roms.size(), .mirror_digest = without_digest};
  const CardFolder no_roms;
  Check(prvsly::card_system::UnpackSystem(without_roms, bare, no_roms.Path(), kTestDiskBytes) == UnpackEnd::kRomsBroken, kName,
        "an archive without the three ROMs is refused, as the NeXT would not start");
  const CardFolder too_large;
  const admin::KnownSystem small{.identifier = kTestSystem, .mirror_bytes = archive.size(), .mirror_digest = digest};
  Check(prvsly::card_system::UnpackSystem(archive, small, too_large.Path(), kTestDiskBytes + 1) == UnpackEnd::kNoDisk, kName,
        "an archive whose files are all smaller than a disk holds none");

  admin::MemoryArchive found{archive};
  const admin::ArchiveDisk disk = admin::FindDisk(found, kTestDiskBytes);
  std::vector<std::uint8_t> broken = archive;
  std::span{broken}[static_cast<std::size_t>(disk.disk.pack_offset + disk.disk.pack_bytes - disk.disk.pack_bytes / kBrokenPartFromEnd)] ^= kFlippedBits;
  const std::string broken_digest = HexDigest(broken);
  const admin::KnownSystem damaged{.identifier = kTestSystem, .mirror_bytes = broken.size(), .mirror_digest = broken_digest};
  const CardFolder half;
  Check(prvsly::card_system::UnpackSystem(broken, damaged, half.Path(), kTestDiskBytes) == UnpackEnd::kDiskBroken &&
            !fs::exists(half.Path() / "disks" / "nextstep-test.dd"),
        kName, "a disk that does not unpack to its CRC leaves no file behind");
  std::set<std::string_view> texts;
  for (const UnpackEnd end : kEnds) {
    texts.insert(prvsly::card_system::UnpackEndText(end));
  }
  Check(texts.size() == kEnds.size() && !texts.contains(""), kName, "each end has words of its own for people");
  Check(!prvsly::card_system::UnpackEndText(static_cast<UnpackEnd>(kNoEnd)).empty(), kName, "a value that is no end still has words");
}

void TestNotWritten() {
  const std::vector<std::uint8_t> archive = admin::test::ReadTestFile(kSmallRoms);
  const std::string digest = HexDigest(archive);
  const admin::KnownSystem system{.identifier = kTestSystem, .mirror_bytes = archive.size(), .mirror_digest = digest};
  const CardFolder roms_file;
  std::ofstream{roms_file.Path() / "roms"} << "a file where the folder belongs";
  Check(prvsly::card_system::UnpackSystem(archive, system, roms_file.Path(), kTestDiskBytes) == UnpackEnd::kNotWritten, kName,
        "a card whose roms folder cannot be made is not written");
  const CardFolder disks_file;
  std::ofstream{disks_file.Path() / "disks"} << "a file where the folder belongs";
  Check(prvsly::card_system::UnpackSystem(archive, system, disks_file.Path(), kTestDiskBytes) == UnpackEnd::kNotWritten, kName,
        "a card whose disks folder cannot be made is not written");
  const CardFolder disk_folder;
  std::error_code error;
  fs::create_directories(disk_folder.Path() / "disks" / "nextstep-test.dd", error);
  Check(!error && prvsly::card_system::UnpackSystem(archive, system, disk_folder.Path(), kTestDiskBytes) == UnpackEnd::kNotWritten, kName,
        "a disk whose file cannot be written is not written");
}

void TestNoDiskPath() {
  const std::string too_long(kTooLongIdentifier, 'x');
  const admin::KnownSystem nameless{.identifier = too_long};
  const CardFolder card;
  Check(!prvsly::card_system::CardConfig(nameless, *admin::FindMachine(prvsly::card_system::kCardMachine)) &&
            !prvsly::card_system::WriteCardConfig(nameless, card.Path()) && !fs::exists(card.Path() / "previous.cfg"),
        kName, "a system whose disk has no path on the card gets no previous.cfg");
  Check(prvsly::card_system::UnpackSystem({}, nameless, card.Path(), kTestDiskBytes) == UnpackEnd::kNotTheArchive, kName,
        "nor a disk");
}

void TestMemoryArchive() {
  admin::MemoryArchive archive{std::vector<std::uint8_t>(kTestDiskBytes)};
  std::array<std::uint8_t, 2> into{};
  Check(archive.ReadAt(kTestDiskBytes - into.size(), into) && !archive.ReadAt(kTestDiskBytes - 1, into) && !archive.ReadAt(kTestDiskBytes + 1, into),
        kName, "an archive in memory reads to its end and no further");
}

void TestConfig() {
  const admin::KnownSystem *system = admin::FindSystem("nextstep-3.3");
  const admin::CatalogueMachine *machine = admin::FindMachine("nextcube-turbo-dimension");
  const std::optional<std::string> text = prvsly::card_system::CardConfig(*system, *machine);
  const std::optional<prvsly::Settings> read = text ? prvsly::ParseConfig(*text).settings : std::nullopt;
  Check(read && admin::DiskBooted(*read) == "nextstep-3.3.dd" && prvsly::ValueOf(*read, admin::kHardDiskSection, "szImageName0") == "/disks/nextstep-3.3.dd",
        kName, "the machine starts the system's disk where the card holds it");
  Check(text && text->starts_with("[System]\n"), kName, "the file begins with its first section's header, not with a blank line");
  const std::array<admin::SettledMachine, 1> wanted{admin::Settle(machine->machine)};
  Check(read && admin::MatchFile(*read, wanted) == 0 && admin::DescribeFile(*read).machine.dimension, kName, "the file holds the catalogue's machine");
}

void TestCardConfig() {
  const admin::KnownSystem *system = admin::FindSystem("openstep-4.2");
  const CardFolder card;
  const bool written = prvsly::card_system::WriteCardConfig(*system, card.Path());
  const std::vector<std::uint8_t> bytes = ReadFile(card.Path() / "previous.cfg");
  const std::string text{bytes.begin(), bytes.end()};
  const std::optional<prvsly::Settings> read = prvsly::ParseConfig(text).settings;
  const std::array<admin::SettledMachine, 1> turbo{admin::Settle(admin::FindMachine("nextcube-turbo")->machine)};
  Check(written && read && admin::MatchFile(*read, turbo) == 0 && admin::DiskBooted(*read) == "openstep-4.2.dd", kName,
        "the card's previous.cfg in its root starts the system's disk on a NeXTcube Turbo");
}

}  // namespace

int main() {
  TestUnpacking();
  TestRefusals();
  TestNotWritten();
  TestNoDiskPath();
  TestMemoryArchive();
  TestConfig();
  TestCardConfig();
  return prvsly::test::Finish();
}
