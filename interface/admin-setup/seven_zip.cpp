/**
 * @file seven_zip.cpp
 * @brief Where a system's disk and the NeXT's ROMs lie in its 7z archive: see `seven_zip.hpp`.
 *
 * The format is the one `DOC/7zFormat.txt` of the LZMA SDK describes. Its
 * numbers are 7z's variable-length encoding (`HeaderReader::Number()`), and
 * its headers are lists of properties, each named by an identifier.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/seven_zip.hpp"

#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-setup/lzma_allocator.hpp"

#include <LzmaDec.h>
#include <zlib.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <new>
#include <optional>

namespace prvsly::admin {

namespace {

/// How every 7z archive begins.
constexpr std::array<std::uint8_t, 6> kSignature{'7', 'z', 0xBC, 0xAF, 0x27, 0x1C};
/// The bytes of the signature header: `32`, the signature, the version, the start header's CRC and the start header.
constexpr std::size_t kSignatureHeaderBytes = 32;
/// Where the signature header holds the format's major version: byte `6`.
constexpr std::size_t kVersionMajorAt = 6;
/// The only major version there is: `0`.
constexpr std::uint8_t kVersionMajor = 0;
/// Where the start header's CRC lies: byte `8`. It covers the start header, which runs from `kNextOffsetAt` to the signature header's end.
constexpr std::size_t kStartCrcAt = 8;
/// Where the next header's offset lies, counted from the signature header's end: byte `12`.
constexpr std::size_t kNextOffsetAt = 12;
/// Where the next header's size lies: byte `20`.
constexpr std::size_t kNextBytesAt = 20;
/// Where the next header's CRC lies: byte `28`.
constexpr std::size_t kNextCrcAt = 28;
/// The bytes of a CRC and of the other 32-bit words: `4`.
constexpr std::size_t kWordBytes = 4;
/// The bytes of a 64-bit word: `8`.
constexpr std::size_t kLongBytes = 8;
/// The bits of a byte: `8`.
constexpr unsigned kBitsPerByte = 8;
/// The highest bit of a byte, where a number's first byte and a bit field start: `0x80`.
constexpr std::uint8_t kHighBit = 0x80;
/// The bytes of one character of a file's name, which 7z keeps in UTF-16 little-endian: `2`.
constexpr std::size_t kNameUnitBytes = 2;
/// The byte that says a header's data follows inline rather than in another stream: `0`. The other value is not taken.
constexpr std::uint8_t kInline = 0;

/// The identifier that ends a list of properties.
constexpr std::uint64_t kIdEnd = 0x00;
/// The plain header.
constexpr std::uint64_t kIdHeader = 0x01;
/// The archive's own properties, which no archive here has.
constexpr std::uint64_t kIdArchiveProperties = 0x02;
/// Streams besides the main ones, which no archive here has.
constexpr std::uint64_t kIdAdditionalStreams = 0x03;
/// The main streams: where the files' bytes lie and how they are packed.
constexpr std::uint64_t kIdMainStreams = 0x04;
/// The files: their names and which of them are empty.
constexpr std::uint64_t kIdFilesInfo = 0x05;
/// Where the packed streams lie and how large each is.
constexpr std::uint64_t kIdPackInfo = 0x06;
/// The blocks and their coders.
constexpr std::uint64_t kIdUnpackInfo = 0x07;
/// How each block's output divides into its files.
constexpr std::uint64_t kIdSubStreamsInfo = 0x08;
/// A list of sizes.
constexpr std::uint64_t kIdSize = 0x09;
/// A list of CRCs.
constexpr std::uint64_t kIdCrc = 0x0A;
/// The list of blocks.
constexpr std::uint64_t kIdFolder = 0x0B;
/// The sizes of the blocks' outputs.
constexpr std::uint64_t kIdCodersUnpackSize = 0x0C;
/// How many files each block holds.
constexpr std::uint64_t kIdNumUnpackStream = 0x0D;
/// Which files have no bytes: folders and empty files.
constexpr std::uint64_t kIdEmptyStream = 0x0E;
/// The files' names.
constexpr std::uint64_t kIdName = 0x11;
/// A header packed into a stream of its own, which the next header then describes.
constexpr std::uint64_t kIdEncodedHeader = 0x17;

/// A coder's flags: the bytes of its identifier in the low four bits.
constexpr std::uint8_t kCoderIdBytesMask = 0x0F;
/// A coder's flags: it has more than one input or output.
constexpr std::uint8_t kCoderComplex = 0x10;
/// A coder's flags: its properties follow.
constexpr std::uint8_t kCoderHasProps = 0x20;
/// A coder's flags that this reader does not take: alternative methods and the reserved bit.
constexpr std::uint8_t kCoderUnknownBits = 0xC0;
/// The identifier of the LZMA coder.
constexpr std::array<std::uint8_t, 3> kLzmaCoder{0x03, 0x01, 0x01};
/// The characters a file's name separates its folders with: `'/'`, and `'\\'` as Windows writes them.
constexpr std::array<std::uint16_t, 2> kNameSeparators{'/', '\\'};
/// The most characters of a file's name without its folders that are kept to compare with `kArchiveRomNames`: `32`.
constexpr std::size_t kBaseNameUnitsMax = 32;
/// What marks a file that is none of the ROMs in `Files::rom`: `0`; a ROM's mark is its place in `kArchiveRomNames` plus one.
constexpr std::size_t kNoRom = 0;
/// The packed bytes read beyond the ROMs' end, as LZMA packs incompressible bytes a little larger: `4096`, and a sixteenth of the bytes decoded.
constexpr std::uint64_t kRomPackedMargin = 4096;
/// The share of the decoded bytes added to the margin: one in `16`.
constexpr std::uint64_t kRomPackedShare = 16;

/** @brief A CRC a header may name. */
struct Digest {
  bool defined = false;    ///< Whether the header names one; `false` by default.
  std::uint32_t value = 0; ///< The CRC, once `defined`; `0` by default.
};

/** @brief One block ("folder"): coders that unpack packed streams into one output. */
struct Folder {
  bool plain_lzma = false; ///< Whether its one coder is LZMA, one stream in and one out; `false` by default.
  /// The LZMA coder's properties, once `plain_lzma`; all `0` by default.
  std::array<std::uint8_t, kLzmaPropsBytes> props{};
  std::size_t packed_streams = 0;  ///< The packed streams it reads, from `1`; `0` by default.
  std::size_t outputs = 0;         ///< Its coders' outputs, from `1` to `kCoderStreamsMax`; `0` by default.
  std::size_t main_output = 0;     ///< Which output is the block's, the one no other coder reads; `0` by default.
  std::uint64_t unpack_bytes = 0;  ///< What that output has; `0` by default.
  Digest crc{};                    ///< That output's CRC, where the header names it; none by default.
  std::size_t streams = 1;         ///< The files it holds, from `0`; `1`, as 7z has it without substream information, by default.
};

/** @brief A header's streams: the packed streams, the blocks, and the files' streams in them. */
struct Streams {
  std::uint64_t pack_position = 0;  ///< Where the first packed stream starts, after the signature header; `0` by default.
  std::size_t pack_count = 0;       ///< The packed streams, to `kPackStreamsMax`; `0` by default.
  std::array<std::uint64_t, kPackStreamsMax> pack_bytes{}; ///< Each packed stream's bytes; all `0` by default.
  std::size_t folder_count = 0;     ///< The blocks, to `kFoldersMax`; `0` by default.
  std::array<Folder, kFoldersMax> folders{}; ///< The blocks; all as `Folder` starts by default.
  std::size_t stream_count = 0;     ///< The files' streams in all blocks, to `kFilesMax`; `0` by default.
  std::array<std::uint64_t, kFilesMax> stream_bytes{}; ///< Each file stream's bytes, in order; all `0` by default.
  std::array<Digest, kFilesMax> stream_crcs{};        ///< Each file stream's CRC; none by default.
};

/** @brief The files of an archive, as far as finding the disk needs them. */
struct Files {
  std::size_t count = 0;                  ///< The files, folders counted, to `kFilesMax`; `0` by default.
  std::array<bool, kFilesMax> empty{};    ///< Which have no stream, folders among them; none by default.
  std::array<bool, kFilesMax> disk_name{}; ///< Which have a name that ends in `kDiskSuffix`; none by default.
  std::array<std::size_t, kFilesMax> rom{}; ///< Which are a ROM: its place in `kArchiveRomNames` plus one, `kNoRom` for none; none by default.
};

/** @brief Everything read of an archive's headers, kept on the heap, as it is a few kilobytes. */
struct Parsed {
  Streams header{}; ///< The streams the packed header lies in.
  Streams main{};   ///< The files' streams.
  Files files{};    ///< The files.
};

/**
 * @brief Reads a header's bytes one value after another, and notes the first thing wrong.
 *
 * Every read past the end, or of a value a caller refuses, marks the reader
 * as failed and gives `0` or nothing from then on, so each list of
 * properties ends at the next `kIdEnd` and the caller checks `Failed()` once.
 */
class HeaderReader {
public:
  /**
   * @brief Reads bytes from their start.
   * @param bytes The bytes; they outlive the reader.
   */
  explicit HeaderReader(std::span<const std::uint8_t> bytes) : m_Bytes(bytes) {}

  /**
   * @brief The next byte.
   * @return It; `0` past the end or once failed.
   */
  std::uint8_t Byte() {
    if (Failed() || m_nAt >= m_Bytes.size()) {
      Fail(ArchiveReason::kBroken);
      return 0;
    }
    return At(m_Bytes, m_nAt++);
  }

  /**
   * @brief The next number in 7z's encoding: as many bytes follow the first as it has high bits set, least significant first, and the first's remaining bits are the highest.
   * @return The number; `0` past the end or once failed.
   */
  std::uint64_t Number() {
    const std::uint8_t first = Byte();
    std::uint8_t mask = kHighBit;
    std::uint64_t value = 0;
    for (unsigned index = 0; index < kLongBytes; ++index) {
      if ((first & mask) == 0) {
        const std::uint64_t high = first & (mask - 1U);
        return value | (high << (kBitsPerByte * index));
      }
      value |= std::uint64_t{Byte()} << (kBitsPerByte * index);
      mask >>= 1U;
    }
    return value;
  }

  /**
   * @brief The next 32-bit word, little-endian.
   * @return It; `0` past the end or once failed.
   */
  std::uint32_t Word() {
    std::uint32_t value = 0;
    for (unsigned index = 0; index < kWordBytes; ++index) {
      value |= std::uint32_t{Byte()} << (kBitsPerByte * index);
    }
    return value;
  }

  /**
   * @brief The next bytes.
   * @param count How many, any number.
   * @return They; empty if fewer are left, which fails the reader, or once failed.
   */
  std::span<const std::uint8_t> Take(std::uint64_t count) {
    if (Failed() || count > m_Bytes.size() - m_nAt) {
      Fail(ArchiveReason::kBroken);
      return {};
    }
    const std::span<const std::uint8_t> part = m_Bytes.subspan(m_nAt, static_cast<std::size_t>(count));
    m_nAt += part.size();
    return part;
  }

  /**
   * @brief Marks the reader as failed, unless it already is.
   * @param reason Why: `ArchiveReason::kBroken` or `ArchiveReason::kUnsupported`.
   */
  void Fail(ArchiveReason reason) {
    if (!Failed()) {
      m_Failure = reason;
    }
  }

  /**
   * @brief Whether a read failed or a value was refused.
   * @return `true` once `Fail()` was called.
   */
  [[nodiscard]] bool Failed() const { return m_Failure != ArchiveReason::kFound; }

  /**
   * @brief Why the reader failed.
   * @return The first reason `Fail()` was given; `ArchiveReason::kFound` while nothing failed.
   */
  [[nodiscard]] ArchiveReason Failure() const { return m_Failure; }

private:
  std::span<const std::uint8_t> m_Bytes; ///< What is read.
  std::size_t m_nAt = 0;                 ///< The next byte's index, from `0` to `m_Bytes.size()`; `0` at the start.
  /// The first reason the reader failed; `ArchiveReason::kFound`, nothing failed, at the start.
  ArchiveReason m_Failure = ArchiveReason::kFound;
};

/**
 * @brief Reads a little-endian word: one of the signature header, or a unit of a file's name.
 * @param bytes What holds the word: the signature header, or the unit's bytes.
 * @param at Where the word starts.
 * @param width Its bytes: `kWordBytes` or `kLongBytes` in the signature header, `kNameUnitBytes` in a name.
 * @return The word.
 */
std::uint64_t LittleEndian(std::span<const std::uint8_t> bytes, std::size_t at, std::size_t width) {  // NOLINT(bugprone-easily-swappable-parameters): an offset, then a width, as the format lists a field
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < width; ++index) {
    value |= std::uint64_t{At(bytes, at + index)} << (kBitsPerByte * index);
  }
  return value;
}

/**
 * @brief Adds to a total that must stay within a limit.
 * @param total The total, raised by @p more where it stays within @p limit.
 * @param more What is added.
 * @param limit What the total may reach.
 * @return `true` if the sum is at most @p limit; `false`, @p total unchanged, if not.
 */
bool AddWithin(std::uint64_t &total, std::uint64_t more, std::uint64_t limit) {
  if (total > limit || more > limit - total) {
    return false;
  }
  total += more;
  return true;
}

/**
 * @brief Reads a bit field: the highest bit of each byte first.
 * @param reader Where it is read.
 * @param into One value a bit, as many as it holds.
 */
void ReadBits(HeaderReader &reader, std::span<bool> into) {
  std::uint8_t byte = 0;
  std::uint8_t mask = 0;
  for (bool &bit : into) {
    if (mask == 0) {
      byte = reader.Byte();
      mask = kHighBit;
    }
    bit = (byte & mask) != 0;
    mask >>= 1U;
  }
}

/**
 * @brief Reads a list of CRCs: whether all are defined, which are where not, and the defined ones.
 * @param reader Where it is read.
 * @param into One digest a stream, as many as the list has.
 */
void ReadDigests(HeaderReader &reader, std::span<Digest> into) {
  std::array<bool, kFilesMax> defined{};
  const std::span<bool> which = std::span{defined}.first(into.size());
  if (reader.Byte() != 0) {
    std::ranges::fill(which, true);
  } else {
    ReadBits(reader, which);
  }
  for (std::size_t index = 0; index < into.size(); ++index) {
    At(into, index) = {.defined = At(which, index), .value = At(which, index) ? reader.Word() : 0};
  }
}

/**
 * @brief Reads where the packed streams lie and how large each is.
 * @param reader Where it is read, after `kIdPackInfo`.
 * @param streams Where it goes.
 */
void ReadPackInfo(HeaderReader &reader, Streams &streams) {
  streams.pack_position = reader.Number();
  const std::uint64_t count = reader.Number();
  if (count > kPackStreamsMax) {
    reader.Fail(ArchiveReason::kUnsupported);
    return;
  }
  streams.pack_count = static_cast<std::size_t>(count);
  for (std::uint64_t id = reader.Number(); id != kIdEnd; id = reader.Number()) {
    if (id == kIdSize) {
      for (std::uint64_t &bytes : std::span{streams.pack_bytes}.first(streams.pack_count)) {
        bytes = reader.Number();
      }
    } else if (id == kIdCrc) {
      std::array<Digest, kPackStreamsMax> ignored{};
      ReadDigests(reader, std::span{ignored}.first(streams.pack_count));
    } else {
      reader.Fail(ArchiveReason::kBroken);
    }
  }
}

/**
 * @brief Reads one block's coders and how their streams connect.
 * @param reader Where it is read.
 * @param folder Where it goes.
 */
void ReadFolder(HeaderReader &reader, Folder &folder) {
  const std::uint64_t coders = reader.Number();
  if (coders == 0 || coders > kCodersMax) {
    reader.Fail(ArchiveReason::kUnsupported);
    return;
  }
  std::uint64_t inputs = 0;
  std::uint64_t outputs = 0;
  for (std::uint64_t coder = 0; coder < coders && !reader.Failed(); ++coder) {
    const std::uint8_t flags = reader.Byte();
    if ((flags & kCoderUnknownBits) != 0) {
      reader.Fail(ArchiveReason::kUnsupported);
      return;
    }
    const std::span<const std::uint8_t> id = reader.Take(flags & kCoderIdBytesMask);
    const bool complex = (flags & kCoderComplex) != 0;
    const std::uint64_t coder_inputs = complex ? reader.Number() : 1;
    const std::uint64_t coder_outputs = complex ? reader.Number() : 1;
    if (!AddWithin(inputs, coder_inputs, kCoderStreamsMax) || !AddWithin(outputs, coder_outputs, kCoderStreamsMax)) {
      reader.Fail(ArchiveReason::kUnsupported);
      return;
    }
    const std::span<const std::uint8_t> props = (flags & kCoderHasProps) != 0 ? reader.Take(reader.Number()) : std::span<const std::uint8_t>{};
    if (coders == 1 && std::ranges::equal(id, kLzmaCoder) && coder_inputs == 1 && coder_outputs == 1 && props.size() == kLzmaPropsBytes) {
      folder.plain_lzma = true;
      std::ranges::copy(props, folder.props.begin());
    }
  }
  // Every output but the block's own feeds one input, and at least one input is left for a packed stream.
  if (outputs == 0 || outputs - 1 >= inputs) {
    reader.Fail(ArchiveReason::kBroken);
    return;
  }
  const std::uint64_t binds = outputs - 1;
  std::array<bool, kCoderStreamsMax> bound{};
  for (std::uint64_t bind = 0; bind < binds; ++bind) {
    const std::uint64_t input = reader.Number();
    const std::uint64_t output = reader.Number();
    if (input >= inputs || output >= outputs) {
      reader.Fail(ArchiveReason::kBroken);
      return;
    }
    At(std::span{bound}, static_cast<std::size_t>(output)) = true;
  }
  folder.packed_streams = static_cast<std::size_t>(inputs - binds);
  if (folder.packed_streams > 1) {
    for (std::size_t packed = 0; packed < folder.packed_streams; ++packed) {
      if (reader.Number() >= inputs) {
        reader.Fail(ArchiveReason::kBroken);
      }
    }
  }
  folder.outputs = static_cast<std::size_t>(outputs);
  // Fewer binds than outputs leave one output unbound at least.
  const std::span<const bool> outputs_bound = std::span{bound}.first(folder.outputs);
  folder.main_output = static_cast<std::size_t>(std::ranges::find(outputs_bound, false) - outputs_bound.begin());
}

/**
 * @brief Reads the blocks, their outputs' sizes and their CRCs.
 * @param reader Where it is read, after `kIdUnpackInfo`.
 * @param streams Where it goes.
 */
void ReadUnpackInfo(HeaderReader &reader, Streams &streams) {
  if (reader.Number() != kIdFolder) {
    reader.Fail(ArchiveReason::kBroken);
    return;
  }
  const std::uint64_t count = reader.Number();
  if (count > kFoldersMax || reader.Byte() != kInline) {
    reader.Fail(ArchiveReason::kUnsupported);
    return;
  }
  streams.folder_count = static_cast<std::size_t>(count);
  const std::span<Folder> folders = std::span{streams.folders}.first(streams.folder_count);
  for (Folder &folder : folders) {
    ReadFolder(reader, folder);
  }
  if (reader.Number() != kIdCodersUnpackSize) {
    reader.Fail(ArchiveReason::kBroken);
    return;
  }
  for (Folder &folder : folders) {
    for (std::size_t output = 0; output < folder.outputs; ++output) {
      const std::uint64_t bytes = reader.Number();
      if (output == folder.main_output) {
        folder.unpack_bytes = bytes;
      }
    }
  }
  for (std::uint64_t id = reader.Number(); id != kIdEnd; id = reader.Number()) {
    if (id == kIdCrc) {
      std::array<Digest, kFoldersMax> crcs{};
      ReadDigests(reader, std::span{crcs}.first(streams.folder_count));
      for (std::size_t index = 0; index < folders.size(); ++index) {
        At(folders, index).crc = At(std::span{crcs}, index);
      }
    } else {
      reader.Fail(ArchiveReason::kBroken);
    }
  }
}

/**
 * @brief Gives each block's files their sizes where the header lists none: one file a block, of the block's size and CRC.
 * @param reader Where a block of more than one file without sizes is noted as broken.
 * @param streams The blocks, and where the files' streams go.
 */
void SizeFilesByFolders(HeaderReader &reader, Streams &streams) {
  streams.stream_count = 0;
  for (const Folder &folder : std::span{streams.folders}.first(streams.folder_count)) {
    if (folder.streams > 1) {
      reader.Fail(ArchiveReason::kBroken);
      return;
    }
    if (folder.streams == 1) {
      At(std::span{streams.stream_bytes}, streams.stream_count) = folder.unpack_bytes;
      At(std::span{streams.stream_crcs}, streams.stream_count) = folder.crc;
      ++streams.stream_count;
    }
  }
}

/**
 * @brief Reads how many files each block holds, their sizes and their CRCs.
 * @param reader Where it is read, after `kIdSubStreamsInfo`.
 * @param streams The blocks, and where the files' streams go.
 */
void ReadSubStreams(HeaderReader &reader, Streams &streams) {
  const std::span<Folder> folders = std::span{streams.folders}.first(streams.folder_count);
  std::uint64_t id = reader.Number();
  if (id == kIdNumUnpackStream) {
    std::uint64_t total = 0;
    for (Folder &folder : folders) {
      const std::uint64_t count = reader.Number();
      if (!AddWithin(total, count, kFilesMax)) {
        reader.Fail(ArchiveReason::kUnsupported);
        return;
      }
      folder.streams = static_cast<std::size_t>(count);
    }
    id = reader.Number();
  }
  if (id == kIdSize) {
    streams.stream_count = 0;
    for (const Folder &folder : folders) {
      if (folder.streams == 0) {
        continue;
      }
      std::uint64_t sum = 0;
      for (std::size_t index = 0; index + 1 < folder.streams; ++index) {
        const std::uint64_t bytes = reader.Number();
        if (!AddWithin(sum, bytes, folder.unpack_bytes)) {
          reader.Fail(ArchiveReason::kBroken);
          return;
        }
        At(std::span{streams.stream_bytes}, streams.stream_count++) = bytes;
      }
      At(std::span{streams.stream_bytes}, streams.stream_count++) = folder.unpack_bytes - sum;
    }
    id = reader.Number();
  } else {
    SizeFilesByFolders(reader, streams);
  }
  std::size_t stream = 0;
  std::size_t unnamed = 0;
  for (const Folder &folder : folders) {
    if (folder.streams == 1 && folder.crc.defined) {
      At(std::span{streams.stream_crcs}, stream) = folder.crc;
    } else {
      unnamed += folder.streams;
    }
    stream += folder.streams;
  }
  for (; id != kIdEnd; id = reader.Number()) {
    if (id != kIdCrc) {
      reader.Fail(ArchiveReason::kBroken);
      return;
    }
    std::array<Digest, kFilesMax> crcs{};
    ReadDigests(reader, std::span{crcs}.first(unnamed));
    std::size_t next = 0;
    stream = 0;
    for (const Folder &folder : folders) {
      for (std::size_t index = 0; index < folder.streams && !(folder.streams == 1 && folder.crc.defined); ++index) {
        At(std::span{streams.stream_crcs}, stream + index) = At(std::span{crcs}, next++);
      }
      stream += folder.streams;
    }
  }
}

/**
 * @brief Reads a header's streams: their packed streams, blocks and files' streams, each list where it has one.
 * @param reader Where it is read, after `kIdMainStreams` or `kIdEncodedHeader`.
 * @param streams Where it goes.
 */
void ReadStreams(HeaderReader &reader, Streams &streams) {
  bool sized = false;
  for (std::uint64_t id = reader.Number(); id != kIdEnd; id = reader.Number()) {
    if (id == kIdPackInfo) {
      ReadPackInfo(reader, streams);
    } else if (id == kIdUnpackInfo) {
      ReadUnpackInfo(reader, streams);
    } else if (id == kIdSubStreamsInfo) {
      ReadSubStreams(reader, streams);
      sized = true;
    } else {
      reader.Fail(ArchiveReason::kBroken);
    }
  }
  if (!sized) {
    SizeFilesByFolders(reader, streams);
  }
  std::size_t packed = 0;
  for (const Folder &folder : std::span{streams.folders}.first(streams.folder_count)) {
    packed += folder.packed_streams;
  }
  if (packed != streams.pack_count) {
    reader.Fail(ArchiveReason::kBroken);
  }
}

/**
 * @brief Whether characters of a name are a text's, letter for letter.
 * @param units The characters, UTF-16.
 * @param text The text, ASCII.
 * @return `true` where both have the same characters.
 */
bool SameName(std::span<const std::uint16_t> units, std::string_view text) {
  return std::ranges::equal(units, text, [](std::uint16_t unit, char letter) { return unit == static_cast<std::uint8_t>(letter); });
}

/**
 * @brief Which ROM a file's name without its folders is.
 * @param base The name's characters after its last separator.
 * @return Its place in `kArchiveRomNames` plus one; `kNoRom` for none.
 */
std::size_t RomMarkOf(std::span<const std::uint16_t> base) {
  const auto found = std::ranges::find_if(kArchiveRomNames, [base](std::string_view name) { return SameName(base, name); });
  return found == kArchiveRomNames.end() ? kNoRom : static_cast<std::size_t>(found - kArchiveRomNames.begin()) + 1;
}

/**
 * @brief Reads the files' names, and notes which end in `kDiskSuffix` and which are one of `kArchiveRomNames` without their folders.
 * @param reader Where they are read: each in UTF-16 little-endian, ended by a `0`.
 * @param files Where it goes, `count` set.
 */
void ReadNames(HeaderReader &reader, Files &files) {
  if (reader.Byte() != kInline) {
    reader.Fail(ArchiveReason::kUnsupported);
    return;
  }
  for (std::size_t file = 0; file < files.count; ++file) {
    std::array<std::uint16_t, kDiskSuffix.size()> last{};
    std::array<std::uint16_t, kBaseNameUnitsMax> base{};
    std::size_t length = 0;
    std::size_t base_length = 0;
    bool base_long = false;
    while (true) {
      const std::span<const std::uint8_t> bytes = reader.Take(kNameUnitBytes);
      if (bytes.empty()) {
        return;
      }
      const auto unit = static_cast<std::uint16_t>(LittleEndian(bytes, 0, kNameUnitBytes));
      if (unit == 0) {
        break;
      }
      std::ranges::copy(std::span{last}.subspan(1), last.begin());
      last.back() = unit;
      ++length;
      if (std::ranges::find(kNameSeparators, unit) != kNameSeparators.end()) {
        base_length = 0;
        base_long = false;
      } else if (base_length < base.size()) {
        At(std::span{base}, base_length++) = unit;
      } else {
        base_long = true;
      }
    }
    At(std::span{files.disk_name}, file) = length >= kDiskSuffix.size() && SameName(last, kDiskSuffix);
    At(std::span{files.rom}, file) = base_long ? kNoRom : RomMarkOf(std::span{base}.first(base_length));
  }
}

/**
 * @brief Reads the files: their count, which are empty, and their names.
 * @param reader Where it is read, after `kIdFilesInfo`.
 * @param files Where it goes.
 */
void ReadFiles(HeaderReader &reader, Files &files) {
  const std::uint64_t count = reader.Number();
  if (count > kFilesMax) {
    reader.Fail(ArchiveReason::kUnsupported);
    return;
  }
  files.count = static_cast<std::size_t>(count);
  for (std::uint64_t id = reader.Number(); id != kIdEnd && !reader.Failed(); id = reader.Number()) {
    HeaderReader property{reader.Take(reader.Number())};
    if (id == kIdEmptyStream) {
      ReadBits(property, std::span{files.empty}.first(files.count));
    } else if (id == kIdName) {
      ReadNames(property, files);
    }
    if (property.Failed()) {
      reader.Fail(property.Failure());
    }
  }
}

/**
 * @brief Reads the plain header: the main streams and the files.
 * @param reader Where it is read, after `kIdHeader`.
 * @param parsed Where it goes.
 */
void ReadHeader(HeaderReader &reader, Parsed &parsed) {
  for (std::uint64_t id = reader.Number(); id != kIdEnd; id = reader.Number()) {
    if (id == kIdMainStreams) {
      ReadStreams(reader, parsed.main);
    } else if (id == kIdFilesInfo) {
      ReadFiles(reader, parsed.files);
    } else if (id == kIdArchiveProperties || id == kIdAdditionalStreams) {
      reader.Fail(ArchiveReason::kUnsupported);
    } else {
      reader.Fail(ArchiveReason::kBroken);
    }
  }
}

/**
 * @brief Where a block's packed stream starts and ends in the archive.
 * @param streams The streams the block is one of.
 * @param folder The block's index.
 * @param archive_bytes The archive's size.
 * @param disk Where the offset and size go.
 * @return `true` if the packed stream lies inside the archive.
 */
bool PlacePackedStream(const Streams &streams, std::size_t folder, std::uint64_t archive_bytes, DiskInArchive &disk) {  // NOLINT(bugprone-easily-swappable-parameters): an index into the streams, then a size of the archive
  std::size_t first = 0;
  for (const Folder &before : std::span{streams.folders}.first(folder)) {
    first += before.packed_streams;
  }
  std::uint64_t offset = kSignatureHeaderBytes;
  if (!AddWithin(offset, streams.pack_position, archive_bytes)) {
    return false;
  }
  for (const std::uint64_t bytes : std::span{streams.pack_bytes}.first(first)) {
    if (!AddWithin(offset, bytes, archive_bytes)) {
      return false;
    }
  }
  disk.pack_offset = offset;
  disk.pack_bytes = At(std::span{streams.pack_bytes}, first);
  return AddWithin(offset, disk.pack_bytes, archive_bytes);
}

/** @brief Where each file's bytes lie: its stream, the stream's block, and what the block unpacks to before it. */
struct StreamMap {
  std::array<std::size_t, kFilesMax> file_stream{};    ///< Each file's stream, by file; only a file with bytes has one. All `0` by default.
  std::array<std::size_t, kFilesMax> stream_folder{};  ///< Each stream's block, by stream; all `0` by default.
  std::array<std::uint64_t, kFilesMax> stream_skip{};  ///< What each stream's block unpacks to before it, by stream; all `0` by default.
};

/**
 * @brief Where each file's bytes lie.
 * @param parsed The headers, read without a failure.
 * @param map Where it goes.
 * @return `true` where the files with bytes and the streams are as many; `false`, a broken archive, where not.
 */
bool MapStreams(const Parsed &parsed, StreamMap &map) {
  const Streams &main = parsed.main;
  std::size_t stream = 0;
  for (std::size_t folder = 0; folder < main.folder_count; ++folder) {
    std::uint64_t skip = 0;
    for (std::size_t index = 0; index < At(std::span{main.folders}, folder).streams; ++index, ++stream) {
      At(std::span{map.stream_folder}, stream) = folder;
      At(std::span{map.stream_skip}, stream) = skip;
      skip += At(std::span{main.stream_bytes}, stream);
    }
  }
  std::size_t next = 0;
  for (std::size_t file = 0; file < parsed.files.count; ++file) {
    if (At(std::span{parsed.files.empty}, file)) {
      continue;
    }
    if (next >= main.stream_count) {
      return false;
    }
    At(std::span{map.file_stream}, file) = next++;
  }
  return next == main.stream_count;
}

/**
 * @brief Whether a block can be unpacked by the LZMA SDK's decoder on its own: plain LZMA from one packed stream.
 * @param folder The block.
 * @return `true` where it can.
 */
bool PlainLzmaFolder(const Folder &folder) { return folder.plain_lzma && folder.packed_streams == 1; }

/**
 * @brief Finds the disk among the files the headers list.
 * @param parsed The headers, read without a failure.
 * @param archive_bytes The archive's size.
 * @param smallest_bytes The least a disk has.
 * @return The disk, or why there is none.
 */
ArchiveDisk LocateDisk(const Parsed &parsed, std::uint64_t archive_bytes, std::uint64_t smallest_bytes) {  // NOLINT(bugprone-easily-swappable-parameters): the archive's size, then the least a disk has, of different meaning
  const Streams &main = parsed.main;
  const std::unique_ptr<StreamMap> map{new (std::nothrow) StreamMap{}};
  if (map == nullptr) {
    return {.reason = ArchiveReason::kUnreadable};
  }
  if (!MapStreams(parsed, *map)) {
    return {.reason = ArchiveReason::kBroken};
  }
  std::size_t found = 0;
  std::size_t disk_stream = 0;
  for (std::size_t file = 0; file < parsed.files.count; ++file) {
    const std::size_t stream = At(std::span{map->file_stream}, file);
    if (!At(std::span{parsed.files.empty}, file) && At(std::span{parsed.files.disk_name}, file) &&
        At(std::span{main.stream_bytes}, stream) >= smallest_bytes) {
      ++found;
      disk_stream = stream;
    }
  }
  if (found != 1) {
    return {.reason = found == 0 ? ArchiveReason::kNoDisk : ArchiveReason::kSeveralDisks};
  }
  const std::size_t folder_index = At(std::span{map->stream_folder}, disk_stream);
  const Folder &folder = At(std::span{main.folders}, folder_index);
  const Digest crc = At(std::span{main.stream_crcs}, disk_stream);
  if (!PlainLzmaFolder(folder) || !crc.defined) {
    return {.reason = ArchiveReason::kUnsupported};
  }
  ArchiveDisk result{.reason = ArchiveReason::kFound};
  result.disk.skip_bytes = At(std::span{map->stream_skip}, disk_stream);
  result.disk.disk_bytes = At(std::span{main.stream_bytes}, disk_stream);
  result.disk.disk_crc = crc.value;
  result.disk.props = folder.props;
  if (!PlacePackedStream(main, folder_index, archive_bytes, result.disk)) {
    return {.reason = ArchiveReason::kBroken};
  }
  return result;
}

/**
 * @brief Finds the ROMs among the files the headers list.
 * @param parsed The headers, read without a failure.
 * @param archive_bytes The archive's size.
 * @return The ROMs, none where there are none, or why they cannot be unpacked.
 */
ArchiveRoms LocateRoms(const Parsed &parsed, std::uint64_t archive_bytes) {
  const Streams &main = parsed.main;
  const std::unique_ptr<StreamMap> map{new (std::nothrow) StreamMap{}};
  if (map == nullptr) {
    return {.reason = ArchiveReason::kUnreadable};
  }
  if (!MapStreams(parsed, *map)) {
    return {.reason = ArchiveReason::kBroken};
  }
  ArchiveRoms found{.reason = ArchiveReason::kFound};
  std::optional<std::size_t> folder_index;
  for (std::size_t file = 0; file < parsed.files.count; ++file) {
    const std::size_t mark = At(std::span{parsed.files.rom}, file);
    if (At(std::span{parsed.files.empty}, file) || mark == kNoRom) {
      continue;
    }
    const std::size_t stream = At(std::span{map->file_stream}, file);
    const std::size_t folder = At(std::span{map->stream_folder}, stream);
    const Digest crc = At(std::span{main.stream_crcs}, stream);
    // Each ROM once, all in one block whose output up to them is decoded in one go.
    if (found.count == kArchiveRoms || (folder_index && *folder_index != folder) || !crc.defined) {
      return {.reason = ArchiveReason::kUnsupported};
    }
    folder_index = folder;
    const RomInArchive rom{.name = At(std::span{kArchiveRomNames}, mark - 1),
                           .skip_bytes = At(std::span{map->stream_skip}, stream),
                           .bytes = At(std::span{main.stream_bytes}, stream),
                           .crc = crc.value};
    At(std::span{found.roms}, found.count++) = rom;
    found.unpack_bytes = std::max(found.unpack_bytes, rom.skip_bytes + rom.bytes);
  }
  if (!folder_index) {
    return found;
  }
  const Folder &folder = At(std::span{main.folders}, *folder_index);
  if (!PlainLzmaFolder(folder) || found.unpack_bytes > kRomBlockBytesMax) {
    return {.reason = ArchiveReason::kUnsupported};
  }
  DiskInArchive place{};
  if (!PlacePackedStream(main, *folder_index, archive_bytes, place)) {
    return {.reason = ArchiveReason::kBroken};
  }
  found.pack_offset = place.pack_offset;
  found.pack_bytes = place.pack_bytes;
  found.props = folder.props;
  return found;
}

/**
 * @brief Unpacks the header an encoded header describes: one block of plain LZMA from one packed stream.
 * @param archive The archive.
 * @param header The encoded header's streams, read without a failure.
 * @param plain Where the unpacked header goes; allocated here.
 * @return `ArchiveReason::kFound` once @p plain holds the header, its CRC checked where named; or why not.
 */
ArchiveReason UnpackHeader(ArchiveSource &archive, const Streams &header, HeapArray<std::uint8_t> &plain) {
  const Folder &folder = header.folders.front();
  if (header.folder_count != 1 || !folder.plain_lzma || folder.packed_streams != 1) {
    return ArchiveReason::kUnsupported;
  }
  DiskInArchive packed_place{};
  if (!PlacePackedStream(header, 0, archive.Bytes(), packed_place)) {
    return ArchiveReason::kBroken;
  }
  if (packed_place.pack_bytes > kHeaderBytesMax || folder.unpack_bytes > kHeaderBytesMax || folder.unpack_bytes == 0) {
    return ArchiveReason::kUnsupported;
  }
  HeapArray<std::uint8_t> packed;
  if (!packed.Allocate(static_cast<std::size_t>(packed_place.pack_bytes)) || !plain.Allocate(static_cast<std::size_t>(folder.unpack_bytes))) {
    return ArchiveReason::kUnreadable;
  }
  if (!archive.ReadAt(packed_place.pack_offset, packed.Span())) {
    return ArchiveReason::kUnreadable;
  }
  SizeT plain_bytes = plain.Span().size();
  SizeT packed_bytes = packed.Span().size();
  ELzmaStatus status = LZMA_STATUS_NOT_SPECIFIED;
  const SRes result = LzmaDecode(plain.Span().data(), &plain_bytes, packed.Span().data(), &packed_bytes, folder.props.data(), kLzmaPropsBytes,
                                 LZMA_FINISH_ANY, &status, &kLzmaAllocator);
  if (result == SZ_ERROR_MEM) {
    return ArchiveReason::kUnreadable;
  }
  if (result != SZ_OK || plain_bytes != plain.Span().size() || (folder.crc.defined && SevenZipCrc(0, plain.Span()) != folder.crc.value)) {
    return ArchiveReason::kBroken;
  }
  return ArchiveReason::kFound;
}

/**
 * @brief Reads the signature header and the next header it points to.
 * @param archive The archive.
 * @param next Where the next header goes; allocated here.
 * @return `ArchiveReason::kFound` once @p next holds the next header, its CRC checked; or why not.
 */
ArchiveReason ReadNextHeader(ArchiveSource &archive, HeapArray<std::uint8_t> &next) {
  std::array<std::uint8_t, kSignatureHeaderBytes> start{};
  if (archive.Bytes() < kSignatureHeaderBytes || !archive.ReadAt(0, start)) {
    return archive.Bytes() < kSignatureHeaderBytes ? ArchiveReason::kNotSevenZip : ArchiveReason::kUnreadable;
  }
  const std::span<const std::uint8_t> bytes{start};
  if (!std::ranges::equal(bytes.first(kSignature.size()), kSignature) || At(bytes, kVersionMajorAt) != kVersionMajor) {
    return ArchiveReason::kNotSevenZip;
  }
  if (SevenZipCrc(0, bytes.subspan(kNextOffsetAt)) != LittleEndian(bytes, kStartCrcAt, kWordBytes)) {
    return ArchiveReason::kBroken;
  }
  const std::uint64_t offset = LittleEndian(bytes, kNextOffsetAt, kLongBytes);
  const std::uint64_t size = LittleEndian(bytes, kNextBytesAt, kLongBytes);
  if (size == 0) {
    return ArchiveReason::kNoDisk;
  }
  if (size > kHeaderBytesMax) {
    return ArchiveReason::kUnsupported;
  }
  std::uint64_t end = kSignatureHeaderBytes;
  if (!AddWithin(end, offset, archive.Bytes()) || !AddWithin(end, size, archive.Bytes())) {
    return ArchiveReason::kBroken;
  }
  if (!next.Allocate(static_cast<std::size_t>(size))) {
    return ArchiveReason::kUnreadable;
  }
  if (!archive.ReadAt(kSignatureHeaderBytes + offset, next.Span())) {
    return ArchiveReason::kUnreadable;
  }
  return SevenZipCrc(0, next.Span()) == LittleEndian(bytes, kNextCrcAt, kWordBytes) ? ArchiveReason::kFound : ArchiveReason::kBroken;
}

}  // namespace

std::uint32_t SevenZipCrc(std::uint32_t crc, std::span<const std::uint8_t> bytes) {
  uLong value = crc;
  constexpr std::size_t kPieceMax = std::numeric_limits<uInt>::max();
  for (std::size_t at = 0; at < bytes.size(); at += kPieceMax) {
    const std::span<const std::uint8_t> piece = bytes.subspan(at, std::min(kPieceMax, bytes.size() - at));
    value = crc32(value, piece.data(), static_cast<uInt>(piece.size()));
  }
  return static_cast<std::uint32_t>(value);
}

namespace {

/**
 * @brief Reads an archive's headers: the signature header, the next header, and the plain header it is or packs.
 * @param archive The archive.
 * @param parsed Where the headers go.
 * @return `ArchiveReason::kFound` once @p parsed holds them; or why not.
 */
ArchiveReason ReadArchive(ArchiveSource &archive, Parsed &parsed) {
  HeapArray<std::uint8_t> next;
  if (const ArchiveReason reason = ReadNextHeader(archive, next); reason != ArchiveReason::kFound) {
    return reason;
  }
  HeaderReader reader{next.Span()};
  HeapArray<std::uint8_t> plain;
  std::uint64_t id = reader.Number();
  if (id == kIdEncodedHeader) {
    ReadStreams(reader, parsed.header);
    if (reader.Failed()) {
      return reader.Failure();
    }
    if (const ArchiveReason reason = UnpackHeader(archive, parsed.header, plain); reason != ArchiveReason::kFound) {
      return reason;
    }
    reader = HeaderReader{plain.Span()};
    id = reader.Number();
  }
  if (id != kIdHeader) {
    return reader.Failed() ? reader.Failure() : ArchiveReason::kUnsupported;
  }
  ReadHeader(reader, parsed);
  return reader.Failed() ? reader.Failure() : ArchiveReason::kFound;
}

}  // namespace

ArchiveDisk FindDisk(ArchiveSource &archive, std::uint64_t smallest_bytes) {
  const std::unique_ptr<Parsed> parsed{new (std::nothrow) Parsed{}};
  if (parsed == nullptr) {
    return {.reason = ArchiveReason::kUnreadable};
  }
  if (const ArchiveReason reason = ReadArchive(archive, *parsed); reason != ArchiveReason::kFound) {
    return {.reason = reason};
  }
  return LocateDisk(*parsed, archive.Bytes(), smallest_bytes);
}

ArchiveRoms FindRoms(ArchiveSource &archive) {
  const std::unique_ptr<Parsed> parsed{new (std::nothrow) Parsed{}};
  if (parsed == nullptr) {
    return {.reason = ArchiveReason::kUnreadable};
  }
  if (const ArchiveReason reason = ReadArchive(archive, *parsed); reason != ArchiveReason::kFound) {
    return {.reason = reason};
  }
  return LocateRoms(*parsed, archive.Bytes());
}

ArchiveReason UnpackRoms(ArchiveSource &archive, const ArchiveRoms &roms, HeapArray<std::uint8_t> &block) {
  if (roms.count == 0 || roms.unpack_bytes == 0 || roms.unpack_bytes > kRomBlockBytesMax) {
    return ArchiveReason::kUnsupported;
  }
  const std::uint64_t wanted = roms.unpack_bytes + (roms.unpack_bytes / kRomPackedShare) + kRomPackedMargin;
  HeapArray<std::uint8_t> packed;
  if (!packed.Allocate(static_cast<std::size_t>(std::min(roms.pack_bytes, wanted))) || !block.Allocate(static_cast<std::size_t>(roms.unpack_bytes))) {
    return ArchiveReason::kUnreadable;
  }
  if (!archive.ReadAt(roms.pack_offset, packed.Span())) {
    return ArchiveReason::kUnreadable;
  }
  SizeT block_bytes = block.Span().size();
  SizeT packed_bytes = packed.Span().size();
  ELzmaStatus status = LZMA_STATUS_NOT_SPECIFIED;
  const SRes result = LzmaDecode(block.Span().data(), &block_bytes, packed.Span().data(), &packed_bytes, roms.props.data(), kLzmaPropsBytes,
                                 LZMA_FINISH_ANY, &status, &kLzmaAllocator);
  if (result == SZ_ERROR_MEM) {
    return ArchiveReason::kUnreadable;
  }
  if (result != SZ_OK || block_bytes != block.Span().size()) {
    return ArchiveReason::kBroken;
  }
  const std::span<const std::uint8_t> decoded = block.Span();
  const bool whole = std::ranges::all_of(std::span{roms.roms}.first(roms.count), [decoded](const RomInArchive &rom) {
    return SevenZipCrc(0, decoded.subspan(static_cast<std::size_t>(rom.skip_bytes), static_cast<std::size_t>(rom.bytes))) == rom.crc;
  });
  return whole ? ArchiveReason::kFound : ArchiveReason::kBroken;
}

}  // namespace prvsly::admin
