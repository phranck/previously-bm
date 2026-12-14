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
using Sector = std::array<std::uint8_t, kCardSectorBytes>;
constexpr unsigned boot = 8192, release = 3584 * unit, signature = 0x50525653,
                   fat = 0x0c, native = 0xda;
constexpr unsigned reserved = 32, cluster = 8;
unsigned Word(const Sector &s, unsigned index) {
  return GetLittleEndian<unsigned>(s, index);
}
void Set(Sector &s, unsigned index, unsigned value) {
  PutLittleEndian(s, index, value);
}
bool Empty(const Sector &s) { return s == Sector{}; }
unsigned Count(unsigned bits) {
  return static_cast<unsigned>(std::popcount(bits));
}

bool Valid(const Plan &p) {
  if (p.start < release || p.start % unit || p.start > p.capacity ||
      p.targets >= 128)
    return false;
  const unsigned available = (p.capacity - p.start) / unit;
  if (!p.targets)
    return !p.disk && available >= sizes.front();
  return std::ranges::find(sizes, p.disk) != sizes.end() &&
         1 + p.disk * Count(p.targets) <= available;
}

void Publish(Sector &s, const Plan &p) {
  const auto r = p.Partition();
  Set(s, 462, 0xffffff00);
  Set(s, 466, 0xffffff00 | (p.targets ? native : fat));
  Set(s, 470, r.first);
  Set(s, 474, r.length);
}

// Two matching copies in reserved sectors, each including the complement of
// every field. Neither the FAT nor guest sector zero can address them.
Sector Descriptor(const Plan &p) {
  Sector s{};
  const std::array<unsigned, 5> fields{0x314d4550, p.capacity, p.start, p.disk,
                                       p.targets};
  unsigned offset = 0;
  for (unsigned value : fields) {
    Set(s, offset, value);
    Set(s, offset + 4, ~value);
    offset += 8;
  }
  return s;
}

unsigned FatLength(const Plan &p) {
  // 128 entries per sector, including the two reserved FAT entries.
  return (p.Partition().length / cluster + 129) / 128;
}
Sector Volume(const Plan &p) {
  Sector s{};
  std::memcpy(s.data(),
              "\xeb\x58\x90"
              "PRVSLY  ",
              11);
  s[12] = 2;
  s[13] = cluster;
  s[14] = reserved;
  s[16] = 2;
  s[21] = 0xf8;
  s[24] = 63;
  s[26] = 255;
  Set(s, 28, p.start);
  Set(s, 32, p.Partition().length);
  Set(s, 36, FatLength(p));
  Set(s, 44, 2);
  s[48] = 1;
  s[50] = 6;
  s[64] = 0x80;
  s[66] = 0x29;
  Set(s, 67, signature + 1);
  std::memcpy(&s[71], "NO NAME    FAT32   ", 19);
  s[510] = 0x55;
  s[511] = 0xaa;
  return s;
}
Sector Initial(const Plan &p, unsigned index) {
  if (index == 2 || index == 3)
    return Descriptor(p);
  Sector s{};
  if (p.targets)
    return s;
  if (index == 0 || index == 6)
    return Volume(p);
  if (index == 1 || index == 7) {
    Set(s, 0, 0x41615252);
    Set(s, 484, 0x61417272);
    Set(s, 488, 0xffffffff);
    Set(s, 492, 3);
    Set(s, 508, 0xaa550000);
  } else if (index == reserved || index == reserved + FatLength(p)) {
    Set(s, 0, 0x0ffffff8);
    Set(s, 4, 0x0fffffff);
    Set(s, 8, 0x0fffffff);
  }
  return s;
}
bool Store(CardDisk &d, unsigned at, const Sector &s) {
  Sector verify{};
  return d.Write(at, s) && d.Read(at, verify) && verify == s;
}
// An erased eMMC can read as FF. Refuse any other bytes, except exact
// formatting sectors belonging to an explicitly confirmed interrupted job.
bool Blank(CardDisk &d, const Plan &p, bool resume, Progress progress) {
  constexpr unsigned batch = 256;
  std::vector<std::uint8_t> buffer(batch * kCardSectorBytes);
  const auto length = p.Partition().length;
  Sector erased{};
  erased.fill(255);
  for (unsigned pos = 0; pos < length;) {
    if (progress && pos % (4 * unit) == 0 &&
        !progress(false, static_cast<unsigned>(std::uint64_t{pos} * 100 / length))) return false;
    const unsigned count = std::min(batch, length - pos);
    auto bytes = std::span{buffer}.first(count * kCardSectorBytes);
    if (!d.Read(p.start + pos, bytes))
      return false;
    for (unsigned i = 0; i < count; ++i) {
      const auto *data = &bytes[i * kCardSectorBytes];
      if (std::memcmp(data, Sector{}.data(), kCardSectorBytes) == 0 ||
          std::memcmp(data, erased.data(), kCardSectorBytes) == 0)
        continue;
      if (!resume ||
          std::memcmp(data, Initial(p, pos + i).data(), kCardSectorBytes) != 0)
        return false;
    }
    pos += count;
  }
  return true;
}
} // namespace

Region Plan::Partition() const {
  if (!Valid(*this))
    return {};
  return {start, targets ? (1 + Count(targets) * disk) * unit
                         : (capacity - start) / unit * unit};
}
Region Plan::Guest(unsigned id) const {
  if (id >= 7 || !(targets & (1U << id)) || !Valid(*this))
    return {};
  const auto before = Count(targets & ((1U << id) - 1));
  return {start + (1 + disk * before) * unit, disk * unit};
}
std::optional<Plan> Layout::Offer(unsigned occupied, unsigned mib,
                                  unsigned count) const {
  if ((state != State::Available && state != State::Interrupted) ||
      (!mib) != (count == 0))
    return {};
  if (state == State::Interrupted) {
    if (plan.disk != mib || Count(plan.targets) != count || (plan.targets & occupied) || !Valid(plan)) {
      return {};
    }
    return plan;
  }
  Plan p{plan.capacity, plan.start, mib, 0};
  for (unsigned id = 0; id < 7 && count; ++id) {
    if (!(occupied & (1U << id))) {
      p.targets |= 1U << id;
      --count;
    }
  }
  if (count || !Valid(p))
    return {};
  return p;
}

Layout Inspect(CardDisk &d) {
  Sector m{}, b{}, copy{};
  const auto capacity = d.Sectors();
  if (capacity > std::numeric_limits<unsigned>::max() || !d.Read(0, m) ||
      Word(m, 440) != signature || Word(m, 446) != 0xffffff00 ||
      Word(m, 450) != 0xffffff0c || Word(m, 454) != boot || m[510] != 0x55 ||
      m[511] != 0xaa ||
      !std::all_of(m.begin() + 478, m.begin() + 510,
                   [](auto x) { return x == 0; }))
    return {};
  const auto length = Word(m, 458);
  if (length < release - boot || length > capacity - boot ||
      capacity < release || !d.Read(boot, b) || !d.Read(boot + 6, copy) ||
      copy != b || Word(b, 28) != boot || Word(b, 32) != length ||
      Word(b, 36) != 524288 || Word(b, 44) != 2 || b[11] != 0 || b[12] != 2 ||
      b[13] != 64 || b[14] != 0 || b[15] != 32 || b[16] != 2 || b[48] != 1 ||
      b[50] != 6 || Word(b, 67) != signature || b[510] != 0x55 ||
      b[511] != 0xaa)
    return {};
  Plan p{static_cast<unsigned>(capacity), boot + length};
  Sector empty = m;
  std::fill_n(empty.begin() + 462, 16, 0);
  if (p.start == capacity && empty == m)
    return {State::Full, p};
  if (p.start % unit || capacity - p.start < 4)
    return {};
  Sector first{}, second{};
  if (!d.Read(p.start + 2, first) || !d.Read(p.start + 3, second))
    return {};
  Sector erased{};
  erased.fill(255);
  if ((Empty(first) || first == erased) && empty == m &&
      (Empty(second) || second == erased))
    return {State::Available, p};
  p.disk = Word(first, 24);
  p.targets = Word(first, 32);
  if (!Valid(p) || first != Descriptor(p))
    return {};
  if (m == empty && (second == first || Empty(second) || second == erased))
    return {State::Interrupted, p};
  Publish(empty, p);
  if (second != first || m != empty ||
      (!p.targets && (!d.Read(p.start, copy) || copy != Volume(p))))
    return {};
  return {State::Ready, p};
}

bool Apply(CardDisk &d, const Plan &p, unsigned occupied, Progress progress) {
  const auto l = Inspect(d);
  if (l.Offer(occupied, p.disk, Count(p.targets)) != p ||
      !Blank(d, p, l.state == State::Interrupted, progress))
    return false;
  Sector m{};
  if (!d.Read(0, m) ||
      Inspect(d).Offer(occupied, p.disk, Count(p.targets)) != p)
    return false;
  for (unsigned i : {2U, 3U})
    if (!Store(d, p.start + i, Descriptor(p)))
      return false;
  if (!p.targets) {
    const unsigned end = reserved + 2 * FatLength(p) + cluster;
    for (unsigned i = 0; i < end; ++i) {
      if (progress && i % 64 == 0 && !progress(true, i * 100 / end)) return false;
      if (i == 2 || i == 3)
        continue;
      Sector current{};
      const auto wanted = Initial(p, i);
      if (!d.Read(p.start + i, current) ||
          (current != wanted && !Store(d, p.start + i, wanted)))
        return false;
    }
  }
  if (progress && !progress(true, 100)) return false;
  Publish(m, p);
  return Store(d, 0, m) && Inspect(d).state == State::Ready;
}
} // namespace prvsly::emmc
