/**
 * @file zone_map.hpp
 * @brief The Network panel's map of the world: the band of a time zone on
 *        it, the zone a click on it chooses, and the map drawn with its band
 *        lit.
 *
 * The map and every zone's place on it are the mockup's
 * (`interface/f12/map/`, which `tools/time-zones/generate.py` writes), made
 * into `build/generated/prvsly_world_map.hpp` by `scripts/build/world_map.py`.
 * Its zones stand in the order of `kNamedZones`
 * (`core/network/time_zone_table.hpp`), which `zone_map.cpp` holds them to as
 * it compiles. A zone's band is the column of the map its standard offset
 * covers, an hour wide, and the part past the map's right end stands at its
 * left end, as the mockup draws it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_ZONE_MAP_HPP_
#define PRVSLY_INTERFACE_F12_ZONE_MAP_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstddef>

namespace prvsly::f12 {

/** @brief The columns of the map a zone's band covers. */
struct MapBand {
  int left = 0;   ///< Its first column, from the map's left, from `0` to the map's width less one; `0` by default.
  int width = 0;  ///< Its columns, the part past the map's right end at its left end; `0`, none, by default.
};

/**
 * @brief The band of one of the zones the menu offers.
 * @param zone Its place in `kNamedZones`, any.
 * @return Its band as the mockup draws it; none for a place past the last.
 */
[[nodiscard]] MapBand ZoneBand(std::size_t zone);

/**
 * @brief The band of a fixed offset an older setting names.
 * @param minutes_east The offset, minutes east of UTC, any.
 * @return The hour of the map centered where the offset lies, as the
 *         generator lays each zone's band: the map's middle for UTC, a
 *         twenty-fourth of its width east for each hour.
 */
[[nodiscard]] MapBand OffsetBand(int minutes_east);

/**
 * @brief The zone a click on the map chooses: the one whose city stands
 *        nearest to it, the map's ends meeting at the date line.
 * @param pixel The pixel clicked, in the map's columns and rows from its top
 *        left.
 * @return Its place in `kNamedZones`; the first by that order among cities
 *         equally near. UTC, which has no city on the map, is never chosen.
 */
[[nodiscard]] std::size_t NearestZone(nextstep::Point pixel);

/**
 * @brief Draws the map, its band lit as the mockup lays white at half its
 *        strength over it.
 * @param canvas Where; what falls outside it is left out.
 * @param top_left Where the map's top left pixel goes.
 * @param band The band lit; none lights nothing.
 */
void DrawZoneMap(nextstep::Canvas &canvas, nextstep::Point top_left, MapBand band);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_ZONE_MAP_HPP_
