/**
 * @file disk_unpacker.cpp
 * @brief A system's disk unpacked piece by piece: see `disk_unpacker.hpp`.
 *
 * The decoder runs with its dictionary as the output buffer, the second of
 * the interfaces `LzmaDec.h` offers: each call decodes into the dictionary
 * up to a limit, and once the dictionary is full its position is set back to
 * the start, where the oldest bytes are written over.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/disk_unpacker.hpp"

#include "interface/admin-setup/lzma_allocator.hpp"

#include <algorithm>

namespace prvsly::admin {

DiskUnpacker::~DiskUnpacker() { End(); }

bool DiskUnpacker::Begin(const DiskInArchive &disk, std::size_t step_bytes) {
  End();
  if (step_bytes == 0) {
    return false;
  }
  CLzmaProps props{};
  if (LzmaProps_Decode(&props, disk.props.data(), kLzmaPropsBytes) != SZ_OK || props.dicSize > kDictionaryBytesMax) {
    return false;
  }
  if (LzmaDec_AllocateProbs(&m_Decoder, disk.props.data(), kLzmaPropsBytes, &kLzmaAllocator) != SZ_OK || !m_Dictionary.Allocate(props.dicSize)) {
    End();
    return false;
  }
  m_Decoder.dic = m_Dictionary.Span().data();
  m_Decoder.dicBufSize = m_Dictionary.Span().size();
  LzmaDec_Init(&m_Decoder);
  m_Disk = disk;
  m_nStepBytes = step_bytes;
  m_nTaken = 0;
  m_nSkipped = 0;
  m_nWritten = 0;
  m_nCrc = 0;
  m_Step = UnpackStep::kMore;
  return true;
}

void DiskUnpacker::End() {
  LzmaDec_FreeProbs(&m_Decoder, &kLzmaAllocator);
  m_Decoder.dic = nullptr;
  m_Decoder.dicBufSize = 0;
  m_Dictionary.Reset();
  m_Step = UnpackStep::kBroken;
}

bool DiskUnpacker::TakeDecoded(std::span<const std::uint8_t> decoded, DiskWriter &writer) {
  const std::size_t dropped = static_cast<std::size_t>(std::min<std::uint64_t>(decoded.size(), m_Disk.skip_bytes - m_nSkipped));
  m_nSkipped += dropped;
  const std::span<const std::uint8_t> rest = decoded.subspan(dropped);
  const std::span<const std::uint8_t> disk = rest.first(static_cast<std::size_t>(std::min<std::uint64_t>(rest.size(), m_Disk.disk_bytes - m_nWritten)));
  if (disk.empty()) {
    return true;
  }
  if (!writer.Write(disk)) {
    return false;
  }
  m_nCrc = SevenZipCrc(m_nCrc, disk);
  m_nWritten += disk.size();
  return true;
}

UnpackProgress DiskUnpacker::Unpack(std::span<const std::uint8_t> packed, DiskWriter &writer) {
  if (m_Step != UnpackStep::kMore) {
    return {.step = m_Step};
  }
  if (m_Decoder.dicPos == m_Decoder.dicBufSize) {
    m_Decoder.dicPos = 0;
  }
  const std::size_t start = m_Decoder.dicPos;
  const std::size_t limit = start + std::min(m_nStepBytes, m_Decoder.dicBufSize - start);
  const std::span<const std::uint8_t> input = packed.first(static_cast<std::size_t>(std::min<std::uint64_t>(packed.size(), m_Disk.pack_bytes - m_nTaken)));
  SizeT taken = input.size();
  ELzmaStatus status = LZMA_STATUS_NOT_SPECIFIED;
  const SRes result = LzmaDec_DecodeToDic(&m_Decoder, limit, input.data(), &taken, LZMA_FINISH_ANY, &status);
  m_nTaken += taken;
  const std::span<const std::uint8_t> decoded = m_Dictionary.Span().subspan(start, m_Decoder.dicPos - start);
  const bool decoded_ok = result == SZ_OK;  // Whether the decoder read its input without an error.
  // The stream ended, or the whole of it is taken and nothing more comes out; before the disk is complete, it is broken.
  const bool stream_spent = status == LZMA_STATUS_FINISHED_WITH_MARK || (decoded.empty() && taken == 0 && m_nTaken == m_Disk.pack_bytes);
  if (decoded_ok && !TakeDecoded(decoded, writer)) {
    m_Step = UnpackStep::kWriteFailed;
  } else if (decoded_ok && m_nWritten == m_Disk.disk_bytes) {
    m_Step = m_nCrc == m_Disk.disk_crc ? UnpackStep::kDone : UnpackStep::kBroken;
  } else if (!decoded_ok || stream_spent) {
    m_Step = UnpackStep::kBroken;
  }
  return {.step = m_Step, .taken = taken};
}

}  // namespace prvsly::admin
