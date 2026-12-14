/**
 * @file emmc.cpp
 * @brief Verify release geometry and commit a new eMMC data volume.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "core/storage/emmc.hpp"
#include "core/storage/little_endian.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <vector>

namespace prvsly::emmc {
namespace {
/// One physical sector.
using Sector = std::array<std::uint8_t, kCardSectorBytes>;
constexpr unsigned boot = 8192;                ///< First sector of the start partition.
constexpr unsigned release = 3584 * unit;      ///< First sector after the release image.
constexpr unsigned signature = 0x50525653;     ///< Release disk ID and boot volume serial.
constexpr unsigned fat = 0x0c;                 ///< FAT32 LBA partition type.
constexpr unsigned native = 0xda;              ///< Non-file-system data partition.
constexpr unsigned reserved = 32;              ///< Sectors before the first FAT on the new volume.
constexpr unsigned cluster = 8;                ///< Sectors per cluster on the new volume.
constexpr unsigned targetCount = 7;            ///< SCSI IDs below the initiator.
constexpr unsigned entryBytes = 16;            ///< Bytes per partition record.
constexpr unsigned chs = 0xffffff00;           ///< Unused CHS bytes with a clear low byte.
constexpr unsigned diskId = 440;               ///< MBR disk signature.
constexpr unsigned entryOne = 446;             ///< First partition status byte.
constexpr unsigned firstType = 450;            ///< First partition type.
constexpr unsigned firstLba = 454;             ///< Start volume LBA.
constexpr unsigned firstLength = 458;          ///< Start volume length.
constexpr unsigned entryTwo = 462;             ///< Second partition status byte.
constexpr unsigned secondType = 466;           ///< Second partition type.
constexpr unsigned secondLba = 470;            ///< Data volume LBA.
constexpr unsigned secondLength = 474;         ///< Data volume length.
constexpr unsigned entryThree = 478;           ///< First byte of unused records.
constexpr unsigned endLow = 510;               ///< First signature byte.
constexpr unsigned endHigh = 511;              ///< Second signature byte.
constexpr unsigned markLow = 0x55;             ///< Low byte of a valid boot signature.
constexpr unsigned markHigh = 0xaa;            ///< High byte of a valid boot signature.
constexpr unsigned sectorLow = 11;             ///< Low byte of BPB sector length.
constexpr unsigned sectorHigh = 12;            ///< High byte of BPB sector length.
constexpr unsigned clusterSize = 13;           ///< BPB sectors per cluster.
constexpr unsigned reservedLow = 14;           ///< Low byte of reserved count.
constexpr unsigned reservedHigh = 15;          ///< High byte of reserved count.
constexpr unsigned copies = 16;                ///< FAT copy count.
constexpr unsigned media = 21;                 ///< FAT media descriptor.
constexpr unsigned track = 24;                 ///< Sectors per track.
constexpr unsigned heads = 26;                 ///< Heads per cylinder.
constexpr unsigned hidden = 28;                ///< BPB hidden sector count.
constexpr unsigned total = 32;                 ///< BPB total sectors.
constexpr unsigned fatSize = 36;               ///< FAT length field.
constexpr unsigned rootCluster = 44;           ///< Root directory cluster.
constexpr unsigned info = 48;                  ///< FSInfo sector field.
constexpr unsigned backup = 50;                ///< Backup sector field.
constexpr unsigned driveNumber = 64;           ///< BIOS drive number field.
constexpr unsigned extended = 66;              ///< Extended boot signature field.
constexpr unsigned serial = 67;                ///< Volume serial field.
constexpr unsigned label = 71;                 ///< First byte of volume label.
constexpr unsigned fixedDisk = 0xf8;           ///< Fixed media code.
constexpr unsigned trackLength = 63;           ///< Conventional sectors per track.
constexpr unsigned headCount = 255;            ///< Conventional heads per cylinder.
constexpr unsigned hardDrive = 0x80;           ///< BIOS hard disk code.
constexpr unsigned bootRecord = 0x29;          ///< Extended boot signature.
constexpr unsigned backupBoot = 6;             ///< Backup boot sector.
constexpr unsigned startFat = 524288;          ///< FAT length of the release volume.
constexpr unsigned startCluster = 64;          ///< Sectors in each start cluster.
constexpr unsigned infoLead = 0x41615252;      ///< FSInfo lead signature.
constexpr unsigned infoStructure = 484;        ///< FSInfo structure offset.
constexpr unsigned structureMark = 0x61417272; ///< FSInfo structure signature.
constexpr unsigned freeCount = 488;            ///< FSInfo free count offset.
constexpr unsigned unknown = 0xffffffff;       ///< Unknown free count.
constexpr unsigned nextFree = 492;             ///< FSInfo next cluster offset.
constexpr unsigned trailer = 508;              ///< FSInfo trailing mark offset.
constexpr unsigned trailerMark = 0xaa550000;   ///< FSInfo trailing signature.
constexpr unsigned mediaEntry = 0x0ffffff8;    ///< First FAT entry.
constexpr unsigned endOfChain = 0x0fffffff;    ///< Last cluster marker.
constexpr unsigned rootEntry = 8;              ///< FAT offset for the root cluster.
constexpr unsigned diskField = 24;             ///< Disk size in the native descriptor.
constexpr unsigned targetField = 32;           ///< Target mask in the descriptor.
constexpr unsigned formatBatch = 64;           ///< Sectors per progress check during formatting.
constexpr unsigned complete = 100;             ///< Percent on completion.
constexpr unsigned erasedByte = 255;           ///< Erased eMMC byte.

/// Decode a 32-bit field.
/// @param s Sector being decoded or populated.
/// @param index Byte offset of the field.
/// @return The unsigned field value.
unsigned Word(const Sector &s, unsigned index) { return GetLittleEndian<unsigned>(s, index); }
/// Encode a 32-bit field.
/// @param s Sector being decoded or populated.
/// @param index Byte offset of the field.
/// @param value Little-endian word to store.
void Set(Sector &s, unsigned index, unsigned value) { PutLittleEndian(s, index, value); }
/// Check for a cleared sector.
/// @param s Sector being decoded or populated.
/// @return Whether all bytes are zero.
bool Empty(const Sector &s) { return s == Sector{}; }
/// Count assigned disks.
/// @param bits Mask of assigned targets.
/// @return Number of set bits.
unsigned Count(unsigned bits) { return static_cast<unsigned>(std::popcount(bits)); }

/// Check the geometry and guest limits.
/// @param p Proposed allocation.
/// @return Whether the plan fits.
bool Valid(const Plan &p) {
  if (p.start < release || p.start % unit || p.start > p.capacity || p.targets >= (1U << targetCount)) {
    return false;
  }
  const unsigned available = (p.capacity - p.start) / unit;
  if (!p.targets) {
    return !p.disk && available >= sizes.front();
  }
  return std::ranges::find(sizes, p.disk) != sizes.end() && 1 + p.disk * Count(p.targets) <= available;
}

/// Fill only the second MBR record.
/// @param s Sector being decoded or populated.
/// @param p Proposed allocation.
void Publish(Sector &s, const Plan &p) {
  const auto r = p.Partition();
  Set(s, entryTwo, chs);
  Set(s, secondType, chs | (p.targets ? native : fat));
  Set(s, secondLba, r.first);
  Set(s, secondLength, r.length);
}

// Two matching copies in reserved sectors, each including the complement of
// every field. Neither the FAT nor guest sector zero can address them.
/// Encode a versioned layout with complemented fields.
/// @param p Proposed allocation.
/// @return The immutable sector stored twice.
Sector Descriptor(const Plan &p) {
  Sector s{};
  const std::array<unsigned, 5> fields{0x314d4550, p.capacity, p.start, p.disk, p.targets};
  unsigned offset = 0;
  for (unsigned value : fields) {
    Set(s, offset, value);
    Set(s, offset + 4, ~value);
    offset += 2 * sizeof(unsigned);
  }
  return s;
}

/// Size each FAT conservatively.
/// @param p Proposed allocation.
/// @return Sector count including room for reserved entries.
unsigned FatLength(const Plan &p) {
  // 128 entries per sector, including the two reserved FAT entries.
  constexpr unsigned entries = kCardSectorBytes / sizeof(unsigned);
  return (p.Partition().length / cluster + entries + 1) / entries;
}
/// Build a FAT32 boot sector.
/// @param p Proposed allocation.
/// @return The primary and backup boot sector contents.
Sector Volume(const Plan &p) {
  Sector s{};
  std::memcpy(s.data(),
              "\xeb\x58\x90"
              "PRVSLY  ",
              sectorLow);
  s.at(sectorHigh) = 2;
  s.at(clusterSize) = cluster;
  s.at(reservedLow) = reserved;
  s.at(copies) = 2;
  s.at(media) = fixedDisk;
  s.at(track) = trackLength;
  s.at(heads) = headCount;
  Set(s, hidden, p.start);
  Set(s, total, p.Partition().length);
  Set(s, fatSize, FatLength(p));
  Set(s, rootCluster, 2);
  s.at(info) = 1;
  s.at(backup) = backupBoot;
  s.at(driveNumber) = hardDrive;
  s.at(extended) = bootRecord;
  Set(s, serial, signature + 1);
  std::memcpy(&s.at(label), "NO NAME    FAT32   ", sizeof("NO NAME    FAT32   ") - 1);
  s.at(endLow) = markLow;
  s.at(endHigh) = markHigh;
  return s;
}
/// Construct one FAT or metadata sector.
/// @param p Proposed allocation.
/// @param index Sector relative to the data partition.
/// @return Bytes expected at this position.
Sector Initial(const Plan &p, unsigned index) {
  if (index == 2 || index == 3) {
    return Descriptor(p);
  }
  Sector s{};
  if (p.targets) {
    return s;
  }
  if (index == 0 || index == backupBoot) {
    return Volume(p);
  }
  if (index == 1 || index == backupBoot + 1) {
    Set(s, 0, infoLead);
    Set(s, infoStructure, structureMark);
    Set(s, freeCount, unknown);
    Set(s, nextFree, 3);
    Set(s, trailer, trailerMark);
  } else if (index == reserved || index == reserved + FatLength(p)) {
    Set(s, 0, mediaEntry);
    Set(s, 4, endOfChain);
    Set(s, rootEntry, endOfChain);
  }
  return s;
}
/// Write and read back a sector.
/// @param d Physical disk.
/// @param at Absolute sector number.
/// @param s Sector being decoded or populated.
/// @return Whether both operations succeeded and the bytes match.
bool Store(CardDisk &d, unsigned at, const Sector &s) {
  Sector verify{};
  return d.Write(at, s) && d.Read(at, verify) && verify == s;
}
// An erased eMMC can read as FF. Refuse any other bytes, except exact
// formatting sectors belonging to an explicitly confirmed interrupted job.
/// Scan the entire region before the first write.
/// @param d Physical disk.
/// @param p Proposed allocation.
/// @param resume Accept exact initialization sectors of this layout.
/// @param progress Optional cancellation and display callback.
/// @return False on cancellation, unexpected data or read failure.
bool Blank(CardDisk &d, const Plan &p, bool resume, Progress progress) {
  constexpr unsigned batch = 256;
  std::vector<std::uint8_t> buffer(batch * kCardSectorBytes);
  const auto length = p.Partition().length;
  Sector erased{};
  erased.fill(erasedByte);
  for (unsigned pos = 0; pos < length;) {
    if (progress && pos % (4 * unit) == 0 && !progress(false, static_cast<unsigned>(std::uint64_t{pos} * complete / length))) {
      return false;
    }
    const unsigned count = std::min(batch, length - pos);
    auto bytes = std::span{buffer}.first(count * kCardSectorBytes);
    if (!d.Read(p.start + pos, bytes)) {
      return false;
    }
    for (unsigned i = 0; i < count; ++i) {
      const auto *data = bytes.subspan(i * kCardSectorBytes, kCardSectorBytes).data();
      if (std::memcmp(data, Sector{}.data(), kCardSectorBytes) == 0 || std::memcmp(data, erased.data(), kCardSectorBytes) == 0) {
        continue;
      }
      if (!resume || std::memcmp(data, Initial(p, pos + i).data(), kCardSectorBytes) != 0) {
        return false;
      }
    }
    pos += count;
  }
  return true;
}
} // namespace

Region Plan::Partition() const {
  if (!Valid(*this)) {
    return {};
  }
  return {start, targets ? (1 + Count(targets) * disk) * unit : (capacity - start) / unit * unit};
}
Region Plan::Guest(unsigned id) const {
  if (id >= targetCount || !(targets & (1U << id)) || !Valid(*this)) {
    return {};
  }
  const auto before = Count(targets & ((1U << id) - 1));
  return {start + (1 + disk * before) * unit, disk * unit};
}
std::optional<Plan> Layout::Offer(unsigned occupied, unsigned mib, unsigned count) const {
  if ((state != State::Available && state != State::Interrupted) || (!mib) != (count == 0)) {
    return {};
  }
  if (state == State::Interrupted) {
    if (plan.disk != mib || Count(plan.targets) != count || (plan.targets & occupied) || !Valid(plan)) {
      return {};
    }
    return plan;
  }
  Plan p{plan.capacity, plan.start, mib, 0};
  for (unsigned id = 0; id < targetCount && count; ++id) {
    if (!(occupied & (1U << id))) {
      p.targets |= 1U << id;
      --count;
    }
  }
  if (count || !Valid(p)) {
    return {};
  }
  return p;
}

Layout Inspect(CardDisk &d) {
  Sector m{}, b{}, copy{};
  const auto capacity = d.Sectors();
  if (capacity > std::numeric_limits<unsigned>::max() || !d.Read(0, m) || Word(m, diskId) != signature || Word(m, entryOne) != chs ||
      Word(m, firstType) != (chs | fat) || Word(m, firstLba) != boot || m.at(endLow) != markLow || m.at(endHigh) != markHigh ||
      !std::ranges::all_of(std::span{m}.subspan(entryThree, endLow - entryThree), [](auto x) { return x == 0; })) {
    return {};
  }
  const auto length = Word(m, firstLength);
  if (length < release - boot || length > capacity - boot || capacity < release || !d.Read(boot, b) ||
      !d.Read(boot + backupBoot, copy) || copy != b || Word(b, hidden) != boot || Word(b, total) != length ||
      Word(b, fatSize) != startFat || Word(b, rootCluster) != 2 || b.at(sectorLow) != 0 || b.at(sectorHigh) != 2 ||
      b.at(clusterSize) != startCluster || b.at(reservedLow) != 0 || b.at(reservedHigh) != reserved || b.at(copies) != 2 ||
      b.at(info) != 1 || b.at(backup) != backupBoot || Word(b, serial) != signature || b.at(endLow) != markLow ||
      b.at(endHigh) != markHigh) {
    return {};
  }
  Plan p{static_cast<unsigned>(capacity), boot + length};
  Sector empty = m;
  std::fill_n(std::span{empty}.subspan(entryTwo, entryBytes).begin(), entryBytes, 0);
  if (p.start == capacity && empty == m) {
    return {State::Full, p};
  }
  if (p.start % unit || capacity - p.start < 4) {
    return {};
  }
  Sector first{}, second{};
  if (!d.Read(p.start + 2, first) || !d.Read(p.start + 3, second)) {
    return {};
  }
  Sector erased{};
  erased.fill(erasedByte);
  if ((Empty(first) || first == erased) && empty == m && (Empty(second) || second == erased)) {
    return {State::Available, p};
  }
  p.disk = Word(first, diskField);
  p.targets = Word(first, targetField);
  if (!Valid(p) || first != Descriptor(p)) {
    return {};
  }
  if (m == empty && (second == first || Empty(second) || second == erased)) {
    return {State::Interrupted, p};
  }
  Publish(empty, p);
  if (second != first || m != empty || (!p.targets && (!d.Read(p.start, copy) || copy != Volume(p)))) {
    return {};
  }
  return {State::Ready, p};
}

bool Apply(CardDisk &d, const Plan &p, unsigned occupied, Progress progress) {
  const auto l = Inspect(d);
  if (l.Offer(occupied, p.disk, Count(p.targets)) != p || !Blank(d, p, l.state == State::Interrupted, progress)) {
    return false;
  }
  Sector m{};
  if (!d.Read(0, m) || Inspect(d).Offer(occupied, p.disk, Count(p.targets)) != p) {
    return false;
  }
  for (unsigned i : {2U, 3U}) {
    if (!Store(d, p.start + i, Descriptor(p))) {
      return false;
    }
  }
  if (!p.targets) {
    const unsigned end = reserved + 2 * FatLength(p) + cluster;
    for (unsigned i = 0; i < end; ++i) {
      if (progress && i % formatBatch == 0 && !progress(true, i * complete / end)) {
        return false;
      }
      if (i == 2 || i == 3) {
        continue;
      }
      Sector current{};
      const auto wanted = Initial(p, i);
      if (!d.Read(p.start + i, current) || (current != wanted && !Store(d, p.start + i, wanted))) {
        return false;
      }
    }
  }
  if (progress && !progress(true, complete)) {
    return false;
  }
  Publish(m, p);
  return Store(d, 0, m) && Inspect(d).state == State::Ready;
}
} // namespace prvsly::emmc
