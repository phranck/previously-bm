/**
 * @file zone_map.cpp
 * @brief The Network panel's map of the world: see `zone_map.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/zone_map.hpp"

#include "core/memory/span_at.hpp"
#include "core/network/time_zone.hpp"
#include "core/network/time_zone_table.hpp"

#include "prvsly_world_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::f12 {

namespace {

/// The hours the map's width spans: `24`, one band each.
constexpr int kHoursAround = 24;
/// The minutes the map's width spans.
constexpr int kMinutesAround = kHoursAround * static_cast<int>(kMinutesPerHour);
/// The columns of one hour's band: the map's width over `kHoursAround`.
constexpr int kBandWidth = kit::kWorldMapWidth / kHoursAround;
static_assert(kit::kWorldMapWidth % kHoursAround == 0, "a band is a whole number of columns");
/// The bits of a byte of the land's mask: `8`.
constexpr std::size_t kMaskBits = 8;
/// A channel's largest value: `255`, white's.
constexpr std::uint32_t kChannelMax = 0xFF;
/// The bits of a channel in `0xRRGGBB`: `8`.
constexpr std::uint32_t kChannelBits = 8;
/// The channels of a color: red, green and blue.
constexpr std::uint32_t kChannels = 3;

/**
 * @brief Whether the map's zones are `kNamedZones`, in their order.
 *
 * Only the compiler runs it, so a map made for other zones fails the build.
 *
 * @return `true` if both list the same names, place by place.
 */
consteval bool ZonesMatch() {
  if (kit::kWorldMapZones.size() != kNamedZones.size()) {
    return false;
  }
  for (std::size_t zone = 0; zone < kNamedZones.size(); ++zone) {
    if (At(std::span{kit::kWorldMapZones}, zone).name != At(std::span{kNamedZones}, zone).name) {
      return false;
    }
  }
  return true;
}
static_assert(ZonesMatch(), "interface/f12/map/zones.json lists kNamedZones, in their order");
static_assert(kUtcZone < kNamedZones.size(), "UTC is one of the zones");

/**
 * @brief A color with white laid over it at half its strength, as the
 *        mockup's band, `rgb(255 255 255 / 50%)`, lights it.
 * @param color The color, `0xRRGGBB`.
 * @return Each channel halfway to white, a half rounded up as WebKit
 *         blends it: `0x004400` becomes `0x80A280`.
 *
 * Only the compiler runs it, for `kLitSea` and `kLitLand`.
 */
consteval std::uint32_t Lit(std::uint32_t color) {
  std::uint32_t lit = 0;
  for (std::uint32_t channel = 0; channel < kChannels; ++channel) {
    const std::uint32_t shift = channel * kChannelBits;
    const std::uint32_t value = (color >> shift) & kChannelMax;
    lit |= ((value + kChannelMax + 1U) / 2U) << shift;
  }
  return lit;
}

/// The sea in the lit band: `kWorldMapSea` lit as the mockup's band lights it (`Lit()`).
constexpr std::uint32_t kLitSea = Lit(kit::kWorldMapSea);
/// The land in the lit band: `kWorldMapLand` lit as `kLitSea`, `0x80A280`.
constexpr std::uint32_t kLitLand = Lit(kit::kWorldMapLand);

/**
 * @brief Whether a column of the map lies in a band, the band's part past the
 *        map's right end standing at its left end.
 * @param column The column, from `0` to the map's width less one.
 * @param band The band.
 * @return `true` if it lies in it.
 */
constexpr bool InBand(int column, MapBand band) {
  const int from_left = (column - band.left + kit::kWorldMapWidth) % kit::kWorldMapWidth;
  return from_left < band.width;
}

/**
 * @brief Whether a pixel of the map is land.
 * @param column Its column.
 * @param row Its row.
 * @return `true` where the mask's bit for it is set.
 */
bool IsLand(int column, int row) {
  const std::size_t index = (static_cast<std::size_t>(row) * static_cast<std::size_t>(kit::kWorldMapWidth)) + static_cast<std::size_t>(column);
  const std::uint8_t byte = At(std::span{kit::kWorldMapMask}, index / kMaskBits);
  return ((static_cast<unsigned>(byte) >> (index % kMaskBits)) & 1U) != 0;
}

}  // namespace

MapBand ZoneBand(std::size_t zone) {
  if (zone >= kit::kWorldMapZones.size()) {
    return {};
  }
  const kit::MapZone &placed = At(std::span{kit::kWorldMapZones}, zone);
  return {.left = placed.band_left, .width = placed.band_width};
}

MapBand OffsetBand(int minutes_east) {
  const int middle = (kit::kWorldMapWidth / 2) + (minutes_east * kit::kWorldMapWidth / kMinutesAround);
  const int left = middle - (kBandWidth / 2);
  return {.left = ((left % kit::kWorldMapWidth) + kit::kWorldMapWidth) % kit::kWorldMapWidth, .width = kBandWidth};
}

std::size_t NearestZone(nextstep::Point pixel) {
  std::size_t nearest = kUtcZone;
  long best = -1;
  for (std::size_t zone = 0; zone < kit::kWorldMapZones.size(); ++zone) {
    const kit::MapZone &placed = At(std::span{kit::kWorldMapZones}, zone);
    if (!placed.placed) {
      continue;
    }
    const int apart = placed.column > pixel.column ? placed.column - pixel.column : pixel.column - placed.column;
    const long across = apart < kit::kWorldMapWidth - apart ? apart : kit::kWorldMapWidth - apart;
    const long down = placed.row - pixel.row;
    const long distance = (across * across) + (down * down);
    if (best < 0 || distance < best) {
      best = distance;
      nearest = zone;
    }
  }
  return nearest;
}

void DrawZoneMap(nextstep::Canvas &canvas, nextstep::Point top_left, MapBand band) {
  const std::array<std::uint16_t, 2> sea{nextstep::Color565(kit::kWorldMapSea), nextstep::Color565(kLitSea)};
  const std::array<std::uint16_t, 2> land{nextstep::Color565(kit::kWorldMapLand), nextstep::Color565(kLitLand)};
  for (int column = 0; column < kit::kWorldMapWidth; ++column) {
    const std::size_t lit = InBand(column, band) ? 1 : 0;
    for (int row = 0; row < kit::kWorldMapHeight; ++row) {
      canvas.Set({.column = top_left.column + column, .row = top_left.row + row},
                 At(std::span{IsLand(column, row) ? land : sea}, lit));
    }
  }
}

}  // namespace prvsly::f12
