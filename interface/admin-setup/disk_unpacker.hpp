/**
 * @file disk_unpacker.hpp
 * @brief A system's disk unpacked from its block's packed stream, piece by piece, and checked against its CRC.
 *
 * `FindDisk()` (`seven_zip.hpp`) says where the disk lies. The packed
 * stream is then handed over in pieces of any size, in order, and each call
 * of `Unpack()` decodes at most `kUnpackBytesPerStep` bytes, so the Pi's
 * admin unpacks two gigabytes between its other work rather than in one go.
 * The block's files ahead of the disk are decoded and dropped, the disk's
 * bytes go to a `DiskWriter`, and once the last of them is written their
 * CRC-32 is compared with the one the archive names. What the block holds
 * after the disk is never decoded.
 *
 * The LZMA SDK's decoder keeps its dictionary in a buffer of its own here,
 * as large as the block's properties ask, at most `kDictionaryBytesMax`.
 * Pure apart from the writer, so `disk_unpacker_test.cpp` tests it on the
 * host with a small archive p7zip made.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_DISK_UNPACKER_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_DISK_UNPACKER_HPP_

#include "core/memory/heap_array.hpp"
#include "interface/admin-setup/seven_zip.hpp"

#include <LzmaDec.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::admin {

/// The largest dictionary a block may ask for: `67108864` bytes, 64 MiB, which NeXTSTEP 3.3's archive asks for; the others ask for 16 MiB.
inline constexpr std::uint32_t kDictionaryBytesMax = std::uint32_t{64} * 1024 * 1024;

/// The most bytes one call of `DiskUnpacker::Unpack()` decodes: `131072`, 128 KiB, a write of the card (`kDiskWriteBytes`), so a step of the fetch writes at most once. The fetch lets the admin's other tasks run between two calls (`SystemFetch`), and decoding 128 KiB of a disk takes a Pi well under a millisecond, as 2 GB take a Pi 4 some 12 s.
inline constexpr std::size_t kUnpackBytesPerStep = std::size_t{128} * 1024;

/** @brief Where the disk's bytes go as they are unpacked. */
class DiskWriter {
public:
  DiskWriter() = default;
  DiskWriter(const DiskWriter &) = delete;
  DiskWriter &operator=(const DiskWriter &) = delete;
  DiskWriter(DiskWriter &&) = delete;
  DiskWriter &operator=(DiskWriter &&) = delete;
  virtual ~DiskWriter() = default;

  /**
   * @brief Writes the disk's next bytes.
   * @param bytes They, at least `1`.
   * @return `true` once they are written; `false` if they could not be, which ends the unpacking.
   */
  [[nodiscard]] virtual bool Write(std::span<const std::uint8_t> bytes) = 0;
};

/** @brief How the unpacking stands after a call of `DiskUnpacker::Unpack()`. */
enum class UnpackStep : std::uint8_t {
  kMore,        ///< More of the packed stream is wanted, or the same again; the default.
  kDone,        ///< Every byte of the disk is written and its CRC is the archive's.
  kBroken,      ///< The packed stream does not decode, ends before the disk does, or the disk's CRC is not the archive's.
  kWriteFailed, ///< The writer refused bytes.
};

/** @brief What one call of `DiskUnpacker::Unpack()` did. */
struct UnpackProgress {
  UnpackStep step = UnpackStep::kMore; ///< How the unpacking stands; `kMore` by default.
  std::size_t taken = 0;               ///< How many of the packed bytes it was given it used, from the first; `0` by default. The rest is given again.
};

/**
 * @brief Unpacks one disk from its block's packed stream.
 *
 * `Begin()` once, then `Unpack()` until it answers anything but
 * `UnpackStep::kMore`. The memory is freed by `End()` or with the unpacker.
 */
class DiskUnpacker {
public:
  DiskUnpacker() = default;
  DiskUnpacker(const DiskUnpacker &) = delete;
  DiskUnpacker &operator=(const DiskUnpacker &) = delete;
  DiskUnpacker(DiskUnpacker &&) = delete;
  DiskUnpacker &operator=(DiskUnpacker &&) = delete;
  ~DiskUnpacker();

  /**
   * @brief Starts on a disk; one begun before is ended.
   * @param disk Where the disk lies, as `FindDisk()` found it.
   * @param step_bytes The most bytes one call of `Unpack()` decodes, from `1`; `kUnpackBytesPerStep` by default, and smaller in the tests, whose disk is small.
   * @return `true` once the decoder and its dictionary are ready; `false` if
   *         @p step_bytes is `0`, the properties are not LZMA's, the
   *         dictionary is larger than `kDictionaryBytesMax`, or there is not
   *         the memory.
   */
  [[nodiscard]] bool Begin(const DiskInArchive &disk, std::size_t step_bytes = kUnpackBytesPerStep);

  /**
   * @brief Decodes the next piece of the packed stream, at most the step `Begin()` was given of output, and writes what of it is the disk.
   * @param packed The packed stream's next bytes, any number, the first
   *        after those taken before; bytes past the stream's end are not
   *        taken. Empty once the whole stream is given, so the decoder
   *        finishes what it holds.
   * @param writer Where the disk's bytes go.
   * @return How the unpacking stands, and how many of @p packed were taken.
   *         After anything but `UnpackStep::kMore`, every further call
   *         answers the same and takes nothing; before `Begin()`,
   *         `UnpackStep::kBroken`.
   */
  [[nodiscard]] UnpackProgress Unpack(std::span<const std::uint8_t> packed, DiskWriter &writer);

  /**
   * @brief The disk's bytes written so far.
   * @return From `0` to `DiskInArchive::disk_bytes`.
   */
  [[nodiscard]] std::uint64_t WrittenBytes() const { return m_nWritten; }

  /** @brief Frees the decoder and its dictionary; `Unpack()` answers `UnpackStep::kBroken` until the next `Begin()`. */
  void End();

private:
  /**
   * @brief Drops what is decoded ahead of the disk, writes what is the disk, and keeps its CRC.
   * @param decoded Bytes just decoded, in order.
   * @param writer Where the disk's bytes go.
   * @return `false` if the writer refused them.
   */
  bool TakeDecoded(std::span<const std::uint8_t> decoded, DiskWriter &writer);

  CLzmaDec m_Decoder{};                 ///< The LZMA SDK's decoder; its probabilities and dictionary unset at the start.
  HeapArray<std::uint8_t> m_Dictionary; ///< The decoder's dictionary, which it writes its output into; empty at the start.
  DiskInArchive m_Disk{};               ///< The disk being unpacked; all `0` at the start.
  std::size_t m_nStepBytes = kUnpackBytesPerStep; ///< The most bytes one call decodes, as `Begin()` was given it; `kUnpackBytesPerStep` at the start.
  std::uint64_t m_nTaken = 0;           ///< The packed bytes the decoder has taken, to `m_Disk.pack_bytes`; `0` at the start.
  std::uint64_t m_nSkipped = 0;         ///< The decoded bytes dropped ahead of the disk, to `m_Disk.skip_bytes`; `0` at the start.
  std::uint64_t m_nWritten = 0;         ///< The disk's bytes written, to `m_Disk.disk_bytes`; `0` at the start.
  std::uint32_t m_nCrc = 0;             ///< The CRC-32 of the bytes written; `0`, that of none, at the start.
  UnpackStep m_Step = UnpackStep::kBroken; ///< How the unpacking stands; `kBroken`, nothing begun, at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_DISK_UNPACKER_HPP_
