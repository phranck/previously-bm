/**
 * @file card_files.cpp
 * @brief The files a card image holds for a system and a machine: see `card_files.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/card-system/card_files.hpp"

#include "core/memory/heap_array.hpp"
#include "core/settings/settings.h"
#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-machine/previous_config.hpp"
#include "interface/admin-setup/disk_unpacker.hpp"
#include "interface/admin-setup/memory_archive.hpp"
#include "interface/admin-setup/seven_zip.hpp"

#include <algorithm>
#include <fstream>
#include <span>
#include <string>
#include <system_error>
#include <utility>

namespace prvsly::card_system {

namespace {

/// The text `CardConfig()` writes the machine into: the header of its first section, `[System]`, so the file begins with
/// it. Written into an empty text, `ApplySettings()` puts a blank line before every section it adds, the first included.
constexpr std::string_view kFirstSectionHeader = "[System]\n";

/**
 * @brief Bytes as the characters a file stream writes.
 * @param bytes Any bytes.
 * @return The same memory.
 */
std::span<const char> AsChars(std::span<const std::uint8_t> bytes) {
  return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): a file stream takes the bytes as characters
}

/**
 * @brief A path of the card, such as `/disks/nextstep-3.3.dd`, in the card's folder.
 * @param card The folder that becomes the card's root.
 * @param path The path from the card's root, beginning with `/`.
 * @return The path in the folder.
 */
std::filesystem::path InCard(const std::filesystem::path &card, std::string_view path) {
  return card / std::filesystem::path{std::string{path}}.relative_path();
}

/**
 * @brief Whether bytes are the archive the table names for the mirror.
 * @param archive The bytes.
 * @param system The system whose archive they should be.
 * @return `true` where their size and SHA-1 are those of `KnownSystem::mirror_bytes` and `mirror_digest`.
 */
bool IsMirrorArchive(std::span<const std::uint8_t> archive, const admin::KnownSystem &system) {
  crypto::Sha1Digest named{};
  if (archive.size() != system.mirror_bytes || !ReadHex(system.mirror_digest, named)) {
    return false;
  }
  crypto::Sha1 digest;
  digest.Update(archive);
  return digest.Finish() == named;
}

/**
 * @brief Writes a file whole.
 * @param path Where.
 * @param bytes What it holds.
 * @return `true` once every byte is written and the file is closed.
 */
bool WriteFile(const std::filesystem::path &path, std::span<const std::uint8_t> bytes) {
  std::ofstream file{path, std::ios::binary | std::ios::trunc};
  const std::span<const char> chars = AsChars(bytes);
  file.write(chars.data(), static_cast<std::streamsize>(chars.size()));
  file.close();
  return !file.fail();
}

/**
 * @brief Writes the archive's ROMs into the card's ROM folder.
 * @param archive The archive.
 * @param roms_folder The card's `kRomsPath`, made here.
 * @return `UnpackEnd::kDone` once all `kArchiveRoms` are written under their names.
 */
UnpackEnd WriteRoms(admin::ArchiveSource &archive, const std::filesystem::path &roms_folder) {
  const admin::ArchiveRoms roms = admin::FindRoms(archive);
  HeapArray<std::uint8_t> block;
  if (roms.reason != admin::ArchiveReason::kFound || roms.count != admin::kArchiveRoms || admin::UnpackRoms(archive, roms, block) != admin::ArchiveReason::kFound) {
    return UnpackEnd::kRomsBroken;
  }
  std::error_code error;
  std::filesystem::create_directories(roms_folder, error);
  for (const admin::RomInArchive &rom : roms.roms) {
    const std::span<const std::uint8_t> bytes = block.Span().subspan(static_cast<std::size_t>(rom.skip_bytes), static_cast<std::size_t>(rom.bytes));
    if (error || !WriteFile(roms_folder / std::string{rom.name}, bytes)) {
      return UnpackEnd::kNotWritten;
    }
  }
  return UnpackEnd::kDone;
}

/** @brief Where the disk's bytes go as they are unpacked: a file in the card's folder. */
class FileDisk final : public admin::DiskWriter {
public:
  /**
   * @brief A writer into a file, made empty.
   * @param path The file.
   */
  explicit FileDisk(const std::filesystem::path &path) : m_File(path, std::ios::binary | std::ios::trunc) {}

  /**
   * @brief Writes the disk's next bytes to the file.
   * @param bytes They, at least `1`.
   * @return `true` once the stream took them.
   */
  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override {
    const std::span<const char> chars = AsChars(bytes);
    m_File.write(chars.data(), static_cast<std::streamsize>(chars.size()));
    return !m_File.fail();
  }

  /**
   * @brief Closes the file.
   * @return `true` where every byte written reached it.
   */
  [[nodiscard]] bool Close() {
    m_File.close();
    return !m_File.fail();
  }

private:
  std::ofstream m_File;  ///< The file; opened by the constructor.
};

/**
 * @brief Unpacks the archive's disk into a file.
 * @param archive The archive's bytes.
 * @param disk Where the disk lies in them.
 * @param path The file.
 * @return `UnpackEnd::kDone` once the disk is whole and has its CRC.
 */
UnpackEnd WriteDisk(std::span<const std::uint8_t> archive, const admin::DiskInArchive &disk, const std::filesystem::path &path) {
  if (disk.pack_offset > archive.size() || disk.pack_bytes > archive.size() - disk.pack_offset) {
    return UnpackEnd::kDiskBroken;
  }
  std::span<const std::uint8_t> packed = archive.subspan(static_cast<std::size_t>(disk.pack_offset), static_cast<std::size_t>(disk.pack_bytes));
  admin::DiskUnpacker unpacker;
  if (!unpacker.Begin(disk)) {
    return UnpackEnd::kDiskBroken;
  }
  FileDisk file{path};
  admin::UnpackProgress progress{};
  while (progress.step == admin::UnpackStep::kMore) {
    progress = unpacker.Unpack(packed, file);
    packed = packed.subspan(progress.taken);
  }
  const bool closed = file.Close();
  if (progress.step == admin::UnpackStep::kWriteFailed || !closed) {
    return UnpackEnd::kNotWritten;
  }
  return progress.step == admin::UnpackStep::kDone ? UnpackEnd::kDone : UnpackEnd::kDiskBroken;
}

}  // namespace

std::string_view UnpackEndText(UnpackEnd end) {
  switch (end) {
    case UnpackEnd::kDone:
      return "the disk and the ROMs are on the card";
    case UnpackEnd::kNotTheArchive:
      return "the archive is not the one the mirror serves for this system";
    case UnpackEnd::kNoDisk:
      return "the archive holds no disk that can be unpacked";
    case UnpackEnd::kRomsBroken:
      return "the archive holds no three ROMs that unpack";
    case UnpackEnd::kDiskBroken:
      return "the disk does not unpack to its size and CRC";
    case UnpackEnd::kNotWritten:
      return "a file could not be written to the card's folder";
  }
  return "the archive could not be unpacked";
}

UnpackEnd UnpackSystem(std::vector<std::uint8_t> archive, const admin::KnownSystem &system, const std::filesystem::path &card, std::uint64_t smallest_disk_bytes) {
  const std::optional<TextLine> disk_path = admin::NamedDiskPath(system);
  if (!disk_path || !IsMirrorArchive(archive, system)) {
    return UnpackEnd::kNotTheArchive;
  }
  admin::MemoryArchive source{std::move(archive)};
  const admin::ArchiveDisk found = admin::FindDisk(source, smallest_disk_bytes);
  if (found.reason != admin::ArchiveReason::kFound) {
    return UnpackEnd::kNoDisk;
  }
  if (const UnpackEnd roms = WriteRoms(source, InCard(card, admin::kRomsPath)); roms != UnpackEnd::kDone) {
    return roms;
  }
  const std::filesystem::path disk = InCard(card, disk_path->View());
  std::error_code error;
  std::filesystem::create_directories(disk.parent_path(), error);
  const UnpackEnd written = error ? UnpackEnd::kNotWritten : WriteDisk(source.Content(), found.disk, disk);
  if (written != UnpackEnd::kDone) {
    std::filesystem::remove(disk, error);
  }
  return written;
}

std::optional<std::string> CardConfig(const admin::KnownSystem &system, const admin::CatalogueMachine &machine) {
  const std::optional<TextLine> disk = admin::NamedDiskPath(system);
  if (!disk) {
    return std::nullopt;
  }
  return admin::ApplyStartDisk(admin::ApplySettled(kFirstSectionHeader, admin::Settle(machine.machine)).text, disk->View()).text;
}

bool WriteCardConfig(const admin::KnownSystem &system, const std::filesystem::path &card) {
  const admin::CatalogueMachine *machine = admin::FindMachine(kCardMachine);
  const std::optional<std::string> text = machine != nullptr ? CardConfig(system, *machine) : std::nullopt;
  if (!text) {
    return false;
  }
  std::error_code error;
  std::filesystem::create_directories(card, error);
  const std::span<const std::uint8_t> bytes{reinterpret_cast<const std::uint8_t *>(text->data()), text->size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the text's characters are written as its bytes
  return !error && WriteFile(card / PRVSLY_NEXT_CONFIG_FILE, bytes);
}

}  // namespace prvsly::card_system
