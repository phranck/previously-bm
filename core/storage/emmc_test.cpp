/**
 * @file emmc_test.cpp
 * @brief Disposable release media, including every interruption boundary.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "core/storage/emmc_runtime.hpp"
#include "core/storage/little_endian.hpp"
#include "core/storage/memory_card.hpp"
#include "core/testing/check.hpp"

namespace {
using namespace prvsly;
using namespace prvsly::emmc;
constexpr unsigned start = 3584 * unit;
void Check(bool ok, const char *what) { test::Check(ok, "eMMC", what); }
test::MemoryCard Card(unsigned extra) {
  test::MemoryCard d(start + extra);
  test::FormatMemoryCard(d, {8192, start - 8192, 64, 8192, 524288});
  auto m = d.At(0);
  PutLittleEndian(m, 440, 0x50525653U);
  PutLittleEndian(m, 446, 0xffffff00U);
  PutLittleEndian(m, 450, 0xffffff0cU);
  auto b = d.At(8192);
  PutLittleEndian(b, 67, 0x50525653U);
  Check(d.Write(0, m) && d.Write(8192, b) && d.Write(8198, b),
        "release signature");
  return d;
}
void Interrupt(bool raw) {
  const auto original = Card(513 * unit);
  for (unsigned allowed = 0; allowed <= (raw ? 3U : 9U); ++allowed) {
    auto d = original;
    const auto p = Inspect(d).Offer(1, raw ? 512 : 0, raw ? 1 : 0).value();
    d.StopAfter(allowed);
    const bool done = Apply(d, p, 1);
    d.StopAfter(std::nullopt);
    auto l = Inspect(d);
    Check(done == (l.state == State::Ready),
          "only the last write publishes the volume");
    if (!done) {
      Check(d.At(0) == original.At(0) &&
                l.state == (allowed ? State::Interrupted : State::Available),
            "original MBR until commit");
      Check(Apply(d, p, 1), "explicit retry after a cut");
    }
    const auto writes = d.Writes();
    Check(Inspect(d).plan == p && !Apply(d, p, 1) && d.Writes() == writes,
          "persistent and cannot replace");
    for (auto &[index, s] : original.Written()) {
      auto now = d.At(index);
      if (!index)
        std::fill_n(now.begin() + 462, 16, 0);
      Check(s == now, "start volume retained");
    }
  }
}
} // namespace
int main() {
  auto d = Card(26240 * unit + 1);
  auto l = Inspect(d);
  auto p = l.Offer(33, 2047, 4).value();
  Check(p.targets == 30 && p.Guest(1).first == start + unit &&
            p.Guest(4).first == start + (1 + 6141) * unit,
        "sparse free IDs and disjoint extents");
  Check(!p.Guest(0).length && !p.Guest(7).length &&
            !p.Guest(4).Contains(2047 * unit - 1, 1024) &&
            p.Guest(4).Contains(2047 * unit - 1, 512),
        "bounds");
  Check(!l.Offer(33, 2047, 6) && !l.Offer(0, 2048, 1) && !l.Offer(0, 0, 1) &&
            !Apply(d, p, 35),
        "refuse invalid or stale targets");
  const Layout retry{State::Interrupted, p};
  Check(retry.Offer(0, 2047, 4) == p && !retry.Offer(2, 2047, 4),
        "recovery retains IDs when a lower ID becomes free and rejects a new collision");
  Check(l.Offer(0, 0, 0)->Partition().length == 26240 * unit, "align down");
  auto large = Card(4096 * unit);
  const auto images = Inspect(large).Offer(0, 0, 0).value();
  static unsigned scans = 0;
  static unsigned formats = 0;
  const auto cancel = [](bool formatting, unsigned percent) {
    if (formatting) {
      ++formats;
      return percent < 50;
    }
    ++scans;
    return true;
  };
  Check(!Apply(large, images, 0, cancel) && scans == 1024 && formats > 100 &&
            Inspect(large).state == State::Interrupted && !Inspect(large).Offer(0, 512, 1),
        "4 GiB scan yields every 4 MiB, formatting can stop, no alternate layout");
  Check(Apply(large, images, 0) && Inspect(large).state == State::Ready,
        "explicit recovery after cancellation during FAT initialization");
  auto pair = Card(1025 * unit);
  auto pair_plan = Inspect(pair).Offer(1, 512, 2).value();
  Check(!Apply(pair, pair_plan, 1, [](bool, unsigned) { return false; }) &&
            Inspect(pair).state == State::Available,
        "scan cancellation");
  Check(Apply(pair, pair_plan, 1), "create two raw disks");
  medium.layout = Inspect(pair);
  auto a = Native(1, paths.at(1)), b = Native(2, paths.at(2));
  auto marker = pair.At(0);
  Check(!Native(1, paths.at(2)).length && Write(pair, a, 0, marker) &&
            Write(pair, a, a.length - 1, marker) &&
            !Write(pair, a, a.length, marker) &&
            pair.At(b.first) == decltype(marker){} &&
            Read(pair, a, 0, marker) && marker == pair.At(0),
        "guest LBA zero and last sector stay isolated");
  auto full = Card(0);
  Check(Inspect(full).state == State::Full, "no shrink");
  auto small = Card(512 * unit);
  Check(!Inspect(small).Offer(0, 512, 1), "metadata must fit");
  auto m = d.At(0);
  m[480] = 1;
  Check(d.Write(0, m) && Inspect(d).state == State::Unsafe,
        "foreign partition");
  auto used = Card(513 * unit);
  Check(used.Write(start + 100, m) &&
            !Apply(used, Inspect(used).Offer(0, 512, 1).value(), 0) &&
            used.At(start + 100) == m,
        "unknown bytes survive");
  used.FailReadsOf(8198);
  Check(Inspect(used).state == State::Unsafe, "failed backup read");
  Interrupt(true);
  Interrupt(false);
  return test::Finish();
}
