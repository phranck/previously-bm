//
// zone_map_test.cpp
//
// Tests the Network panel's map of the world (interface/f12/zone_map.hpp):
// the zone a click picks, the nearest city with the map's ends meeting at the
// date line and UTC never picked; each zone's band as the mockup lays it;
// an older fixed offset's band, centered on its hour and coming round at the
// ends; and the map drawn with its band lit as WebKit lays the mockup's
// `rgb(255 255 255 / 50%)` over it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/zone_map.hpp"

#include "core/network/time_zone.hpp"
#include "core/network/time_zone_table.hpp"
#include "core/testing/check.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_tokens.hpp"
#include "prvsly_world_map.hpp"

#include <cstddef>
#include <cstdint>

namespace {

namespace f12 = prvsly::f12;
namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::test::Check;

constexpr const char *kName = "f12 zone map";
/// The zones' places in `prvsly::kNamedZones` the checks name.
constexpr std::size_t kBerlin = 13;
constexpr std::size_t kAuckland = 26;  ///< As `kBerlin`.
constexpr std::size_t kAnchorage = 2;  ///< As `kBerlin`.
/// A pixel two columns from the map's left end, three rows above Auckland,
/// which stands nine columns from its right end: nearer across the date line
/// than any city on its own side.
constexpr prvsly::nextstep::Point kPastDateLine{.column = 2, .row = 183};
/// The map's top left pixel, nearest to Anchorage.
constexpr prvsly::nextstep::Point kTopLeft{.column = 0, .row = 0};
/// The hours the map's width spans: `24`.
constexpr int kHoursAround = 24;
/// The minutes it spans.
constexpr int kMinutesAround = kHoursAround * static_cast<int>(prvsly::kMinutesPerHour);
/// An hour's band: a twenty-fourth of the map's width, `24` columns.
constexpr int kHourBand = kit::kWorldMapWidth / kHoursAround;
/// Minutes east of UTC of the fixed offsets checked: India's `330`, and
/// twelve hours west, `-720`, whose band comes round at the map's ends.
constexpr int kIndia = 330;
constexpr int kTwelveWest = -720;  ///< As `kIndia`.
/// The land lit as WebKit blends the mockup's band over `#004400`:
/// `#80A280`.
constexpr std::uint32_t kLitLand = 0x80A280;
/// A row of the map that is sea across Berlin's band, the columns on either
/// side of it, and both of the map's ends: its second, `1`.
constexpr int kSeaRow = 1;
/// The screen the map is drawn on, a pixel larger on each side so its edges
/// show nothing is drawn past it.
constexpr int kScreenWidth = kit::kWorldMapWidth + 2;
constexpr int kScreenHeight = kit::kWorldMapHeight + 2;  ///< As `kScreenWidth`.

void TestNearest() {
  const kit::MapZone &berlin = kit::kWorldMapZones.at(kBerlin);
  Check(prvsly::kNamedZones.at(kBerlin).name == "Europe/Berlin" &&
            f12::NearestZone({.column = berlin.column, .row = berlin.row}) == kBerlin,
        kName, "a click on Berlin picks Berlin");
  Check(prvsly::kNamedZones.at(kAuckland).name == "Pacific/Auckland" && f12::NearestZone(kPastDateLine) == kAuckland, kName,
        "one at the map's left end picks a city at its right end, nearer across the date line");
  Check(prvsly::kNamedZones.at(kAnchorage).name == "America/Anchorage" && f12::NearestZone(kTopLeft) == kAnchorage, kName,
        "one far from every city picks the nearest");
  bool never_utc = true;
  for (int row = 0; row < kit::kWorldMapHeight; row += kHourBand) {
    for (int column = 0; column < kit::kWorldMapWidth; column += kHourBand) {
      never_utc = never_utc && f12::NearestZone({.column = column, .row = row}) != prvsly::kUtcZone;
    }
  }
  Check(!kit::kWorldMapZones.at(prvsly::kUtcZone).placed && never_utc, kName, "UTC has no city on the map, so no click picks it");
}

void TestBands() {
  const f12::MapBand berlin = f12::ZoneBand(kBerlin);
  Check(berlin.width == kHourBand && berlin.left == kit::kWorldMapZones.at(kBerlin).band_left, kName, "Berlin's band is the mockup's, an hour wide");
  Check(f12::ZoneBand(prvsly::kNamedZones.size()).width == 0, kName, "a place past the last zone has no band");
  const f12::MapBand utc = f12::OffsetBand(0);
  Check(utc.left == (kit::kWorldMapWidth - kHourBand) / 2 && utc.width == kHourBand &&
            utc.left == f12::ZoneBand(prvsly::kUtcZone).left,
        kName, "an offset of none lights the map's middle hour, UTC's band");
  const f12::MapBand india = f12::OffsetBand(kIndia);
  Check(india.left + (india.width / 2) == (kit::kWorldMapWidth / 2) + (kIndia * kit::kWorldMapWidth / kMinutesAround), kName,
        "India's five and a half hours light the hour centered on them");
  const f12::MapBand west = f12::OffsetBand(kTwelveWest);
  Check(west.left == kit::kWorldMapWidth - (kHourBand / 2) && west.width == kHourBand, kName,
        "twelve hours west starts half an hour before the map's right end and comes round at its left");
}

void TestDrawn() {
  prvsly::nextstep::testing::TestScreen<kScreenWidth, kScreenHeight> screen(kit::kWhite);
  const f12::MapBand berlin = f12::ZoneBand(kBerlin);
  f12::DrawZoneMap(screen.canvas, {.column = 1, .row = 1}, berlin);
  const kit::MapZone &city = kit::kWorldMapZones.at(kBerlin);
  Check(screen.At(1 + city.column, 1 + city.row) == Color565(kLitLand), kName, "Berlin's land in its band is lit as WebKit blends it");
  constexpr int kSea = 1 + kSeaRow;
  Check(screen.At(1 + berlin.left - 1, kSea) == Color565(kit::kWorldMapSea) && screen.At(1, kSea) == Color565(kit::kWorldMapSea), kName,
        "the sea outside the band is the map's own");
  Check(screen.At(1 + berlin.left, kSea) != Color565(kit::kWorldMapSea) &&
            screen.At(1 + berlin.left + berlin.width - 1, kSea) != Color565(kit::kWorldMapSea) &&
            screen.At(1 + berlin.left + berlin.width, kSea) == Color565(kit::kWorldMapSea),
        kName, "the band's first and last columns are lit, the one after it is not");
  Check(screen.At(0, 0) == Color565(kit::kWhite) && screen.At(kScreenWidth - 1, kScreenHeight - 1) == Color565(kit::kWhite), kName,
        "nothing is drawn round the map");
  prvsly::nextstep::testing::TestScreen<kScreenWidth, kScreenHeight> wrapped(kit::kWhite);
  f12::DrawZoneMap(wrapped.canvas, {.column = 1, .row = 1}, f12::OffsetBand(kTwelveWest));
  Check(wrapped.At(1, kSea) != Color565(kit::kWorldMapSea) && wrapped.At(kit::kWorldMapWidth, kSea) != Color565(kit::kWorldMapSea) &&
            wrapped.At(1 + (kHourBand / 2), kSea) == Color565(kit::kWorldMapSea),
        kName, "a band past the right end is lit at the left end too, and no further");
}

}  // namespace

int main() {
  TestNearest();
  TestBands();
  TestDrawn();
  return prvsly::test::Finish();
}
