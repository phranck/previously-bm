/**
 * @file mirror_archives_test.cpp
 * @brief Checks the own mirror's archives whole on the host: each has the size and SHA-1 the table of systems names, its ROMs and its disk unpack to their CRCs.
 *
 * The archives are tens of megabytes each and not in the tree, so the test
 * reads them from the folder `PRVSLY_SYSTEM_ARCHIVES` names, as the mirror
 * serves them, `<identifier>.7z`. Without it the test checks nothing and says
 * so. With it, every system's archive has to be there. The disk is unpacked
 * as the Pi unpacks it (`DiskUnpacker`), the packed stream handed over a
 * piece at a time, and its bytes are counted and dropped.
 *
 *     PRVSLY_SYSTEM_ARCHIVES=/path/to/the/archives make test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-setup/archive_files_test.hpp"
#include "interface/admin-setup/disk_unpacker.hpp"
#include "interface/admin-setup/seven_zip.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace {

using prvsly::admin::ArchiveReason;
using prvsly::admin::DiskUnpacker;
using prvsly::admin::DiskWriter;
using prvsly::admin::KnownSystem;
using prvsly::admin::UnpackProgress;
using prvsly::admin::UnpackStep;
using prvsly::test::Check;

/// The variable that names the folder of the mirror's archives.
constexpr const char *kArchivesVariable = "PRVSLY_SYSTEM_ARCHIVES";

/// The packed bytes the decoder is handed at a time: `65536`, 64 KiB, about what a piece read from the card is.
constexpr std::size_t kPieceBytes = std::size_t{64} * 1024;

/** @brief Counts the disk's bytes and drops them. */
class CountingWriter final : public DiskWriter {
public:
  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override {
    written += bytes.size();
    return true;
  }

  std::uint64_t written = 0;  ///< The bytes written; `0` at the start.
};

/**
 * @brief Reads a file whole.
 * @param path Its path.
 * @return Its bytes; none if it cannot be read.
 */
std::vector<std::uint8_t> ReadWhole(const std::string &path) {
  std::ifstream file{path, std::ios::binary};
  return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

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

/**
 * @brief Checks one system's archive on the mirror.
 * @param folder The folder of the archives, ending in `/`.
 * @param system The system.
 */
void CheckArchive(const std::string &folder, const KnownSystem &system) {
  const std::string name{system.identifier};
  const std::vector<std::uint8_t> bytes = ReadWhole(folder + name + std::string{prvsly::admin::kArchiveSuffix});
  Check(bytes.size() == system.mirror_bytes, name.c_str(), "the archive has the size the table names");
  Check(HexDigest(bytes) == system.mirror_digest, name.c_str(), "the archive has the SHA-1 the table names");
  prvsly::admin::test::WholeArchive archive{bytes};
  const prvsly::admin::ArchiveRoms roms = prvsly::admin::FindRoms(archive);
  prvsly::HeapArray<std::uint8_t> block;
  Check(roms.reason == ArchiveReason::kFound && roms.count == prvsly::admin::kArchiveRoms && prvsly::admin::UnpackRoms(archive, roms, block) == ArchiveReason::kFound,
        name.c_str(), "the three ROMs unpack, each to the CRC the archive names");
  const prvsly::admin::ArchiveDisk found = prvsly::admin::FindDisk(archive, prvsly::admin::kSmallestDiskBytes);
  Check(found.reason == ArchiveReason::kFound && found.disk.disk_bytes == prvsly::admin::kUnpackedBytes, name.c_str(), "the disk is found, of the unpacked size");
  if (found.reason != ArchiveReason::kFound) {
    return;
  }
  DiskUnpacker unpacker;
  Check(unpacker.Begin(found.disk), name.c_str(), "the decoder takes the block's properties");
  CountingWriter writer;
  const std::span<const std::uint8_t> packed = std::span{bytes}.subspan(static_cast<std::size_t>(found.disk.pack_offset));
  std::size_t at = 0;
  UnpackProgress progress{};
  do {
    progress = unpacker.Unpack(packed.subspan(at, std::min(kPieceBytes, packed.size() - at)), writer);
    at += progress.taken;
  } while (progress.step == UnpackStep::kMore);
  Check(progress.step == UnpackStep::kDone && writer.written == prvsly::admin::kUnpackedBytes, name.c_str(), "the disk unpacks whole, to the CRC the archive names");
}

}  // namespace

int main() {
  const char *folder = std::getenv(kArchivesVariable);  // NOLINT(concurrency-mt-unsafe): read once, before anything else runs
  if (folder == nullptr || *folder == '\0') {
    std::printf("%s is not set: the mirror's archives are not checked.\n", kArchivesVariable);
    return prvsly::test::Finish();
  }
  for (const KnownSystem &system : prvsly::admin::kKnownSystems) {
    CheckArchive(std::string{folder} + "/", system);
  }
  return prvsly::test::Finish();
}
