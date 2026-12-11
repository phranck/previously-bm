#!/usr/bin/env python3
"""The time zones the Control Board offers, and the world map it chooses them on.

    python3 tools/time-zones/generate.py LAND NEXTSTEP

LAND is Natural Earth's land at 1:50m as GeoJSON, which is in the public
domain: ne_50m_land.geojson of github.com/nvkelso/natural-earth-vector at
commit LAND_COMMIT, whose SHA-256 must be LAND_SHA256. NEXTSTEP is a disk
image of NeXTSTEP 3.3 whose root partition starts NEXTSTEP_PARTITION bytes
in, as ~/.local/share/previously/disks/nextstep-3.3.dd does. The rules come
from the Mac's own tzdata in TZDATA, whose version goes into the table.

Writes, from the repository's root:

- core/network/time_zone_table.hpp: each city with its zone's name, its
  POSIX rule (the footer of its TZif file), its standard offset, and the file
  of NeXTSTEP 3.3 that matches it best with that file's size and CRC-32;
- interface/f12/map/world-map.png: the land on the sea, equirectangular,
  MAP_PIXELS_PER_DEGREE pixels a degree from MAP_TOP_LATITUDE down;
- interface/f12/map/zones.json: the map's size, and each city's point on the
  map and its zone's band, for the mockup and scripts/build/world_map.py.

NeXTSTEP's file for a city is the one of its zone files that shows the
city's offset wrongly for the fewest hours from COMPARE_FIRST_YEAR to
COMPARE_LAST_YEAR, the first by name among equals, where that is fewer than
NeXTSTEP's fixed file of the city's standard offset (GMT+1 and the like)
shows it wrongly; otherwise that fixed file, and none where NeXTSTEP has
none, as for a half hour.

Only Python's standard library is needed (docs/adr/0008).
"""

import bisect
import datetime
import hashlib
import json
import os
import struct
import sys
import zlib
import zoneinfo

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "previously-admin", "design"))
import ufs  # noqa: E402

# The commit of Natural Earth's land the map is drawn from.
LAND_COMMIT = "693f11422f4e08d2da4566b854dda53eb7c39fb3"
# Its SHA-256.
LAND_SHA256 = "e874b27a51d146452be360cafb3cc50c86001074a67d534113e6534682f9826b"
# Where NeXTSTEP 3.3's root partition starts in its disk image, in bytes.
NEXTSTEP_PARTITION = 163840
# The folder of NeXTSTEP's zone files.
NEXTSTEP_ZONES = "/private/etc/zoneinfo"
# Files in that folder that are not zones: the link NeXTSTEP reads its zone
# from, and the list Preferences shows.
NEXTSTEP_NOT_ZONES = ("localtime", "RegionsDictionary")
# The tzdata the rules come from.
TZDATA = "/usr/share/zoneinfo"
# The file in it that names its version.
TZDATA_VERSION = "+VERSION"
# The years NeXTSTEP's files are compared over, both included.
COMPARE_FIRST_YEAR = 2026
COMPARE_LAST_YEAR = 2030
# Seconds between two compared moments: an hour.
COMPARE_STEP = 3600
# Seconds in a minute.
SECONDS_PER_MINUTE = 60
# Minutes in an hour.
MINUTES_PER_HOUR = 60
# Where a zone file of NeXTSTEP's keeps its three counts, after its reserved
# bytes, and where its data starts after them.
NEXTSTEP_COUNTS = 32
NEXTSTEP_DATA = 44
# Bytes of one type in a NeXTSTEP zone file: the offset, the daylight flag
# and the abbreviation's index.
NEXTSTEP_TYPE_BYTES = 6
# The map: pixels a degree, the latitude of its top edge, and its rows.
MAP_PIXELS_PER_DEGREE = 1.6
MAP_TOP_LATITUDE = 80.0
MAP_ROWS = 218
# Degrees round the earth, and half of them, the westmost longitude.
DEGREES_AROUND = 360.0
HALF_AROUND = 180.0
# Degrees of longitude an hour of offset stands for, and the width of a band.
DEGREES_PER_HOUR = 15.0
# The map's colors: NeXTSTEP's Time preferences' sea and land, as its
# world.tiff has them.
SEA = (0x33, 0x77, 0xDD)
LAND = (0x00, 0x44, 0x00)
# What the generator writes, from the repository's root.
TABLE = "core/network/time_zone_table.hpp"
MAP = "interface/f12/map/world-map.png"
ZONES = "interface/f12/map/zones.json"
# The table's include guard.
HEADER_GUARD = "PRVSLY_CORE_NETWORK_TIME_ZONE_TABLE_HPP_"
# A PNG's signature, and its truecolor type at eight bits.
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
PNG_DEPTH = 8
PNG_TRUECOLOR = 2
# The zone the setting falls back on.
UTC_ZONE = "Etc/UTC"

# The cities, west to east by their standard offset: one for every whole hour
# from UTC-11 to UTC+14, UTC itself, and the two half hours most people live
# in. Each is (its name in the menu, its zone, its longitude and latitude,
# or None for UTC, which has no place on the map).
CITIES = [
    ("Pago Pago", "Pacific/Pago_Pago", (-170.70, -14.28)),
    ("Honolulu", "Pacific/Honolulu", (-157.86, 21.31)),
    ("Anchorage", "America/Anchorage", (-149.90, 61.22)),
    ("Los Angeles", "America/Los_Angeles", (-118.24, 34.05)),
    ("Denver", "America/Denver", (-104.99, 39.74)),
    ("Chicago", "America/Chicago", (-87.63, 41.88)),
    ("New York", "America/New_York", (-74.01, 40.71)),
    ("Santiago", "America/Santiago", (-70.67, -33.45)),
    ("São Paulo", "America/Sao_Paulo", (-46.63, -23.55)),
    ("South Georgia", "Atlantic/South_Georgia", (-36.49, -54.28)),
    ("Azores", "Atlantic/Azores", (-25.67, 37.74)),
    ("UTC", UTC_ZONE, None),
    ("London", "Europe/London", (-0.13, 51.51)),
    ("Berlin", "Europe/Berlin", (13.40, 52.52)),
    ("Cairo", "Africa/Cairo", (31.24, 30.04)),
    ("Moscow", "Europe/Moscow", (37.62, 55.76)),
    ("Tehran", "Asia/Tehran", (51.39, 35.69)),
    ("Dubai", "Asia/Dubai", (55.27, 25.20)),
    ("Karachi", "Asia/Karachi", (67.01, 24.86)),
    ("Kolkata", "Asia/Kolkata", (88.36, 22.57)),
    ("Dhaka", "Asia/Dhaka", (90.41, 23.81)),
    ("Bangkok", "Asia/Bangkok", (100.50, 13.76)),
    ("Beijing", "Asia/Shanghai", (116.41, 39.90)),
    ("Tokyo", "Asia/Tokyo", (139.69, 35.69)),
    ("Sydney", "Australia/Sydney", (151.21, -33.87)),
    ("Nouméa", "Pacific/Noumea", (166.46, -22.26)),
    ("Auckland", "Pacific/Auckland", (174.76, -36.85)),
    ("Tonga", "Pacific/Tongatapu", (-175.20, -21.14)),
    ("Kiritimati", "Pacific/Kiritimati", (-157.40, 1.87)),
]


class GenerateError(Exception):
    """Input the tables can't be made from, with a message for people."""


def compared_moments():
    """Every hour from the first compared year to the end of the last, in
    seconds since 1970."""
    first = datetime.datetime(COMPARE_FIRST_YEAR, 1, 1, tzinfo=datetime.timezone.utc)
    end = datetime.datetime(COMPARE_LAST_YEAR + 1, 1, 1, tzinfo=datetime.timezone.utc)
    return range(int(first.timestamp()), int(end.timestamp()), COMPARE_STEP)


def tz_zone(name):
    """The tzdata zone NAME from TZDATA itself, whatever Python's own path."""
    with open(os.path.join(TZDATA, name), "rb") as data:
        return zoneinfo.ZoneInfo.from_file(data, key=name)


def tz_rule(name):
    """The POSIX rule at the end of the TZif file of NAME, which says how the
    zone goes after its last transition."""
    with open(os.path.join(TZDATA, name), "rb") as data:
        lines = data.read().rstrip(b"\n").rsplit(b"\n", 1)
    rule = lines[-1].decode("ascii")
    if not rule or "/-" in rule:
        # newlib reads a rule's time as unsigned (tzset_r.c), so a negative
        # one would leave the zone at UTC.
        raise GenerateError("%s: no rule newlib can take: %r" % (name, rule))
    return rule


def tz_offsets(name, moments):
    """The offset of NAME in seconds east at each of MOMENTS."""
    zone = tz_zone(name)
    return [int(datetime.datetime.fromtimestamp(moment, zone).utcoffset().total_seconds()) for moment in moments]


def standard_minutes(name, moments):
    """The standard offset of NAME, in minutes east: its offset at the first
    of MOMENTS outside daylight saving time."""
    zone = tz_zone(name)
    for moment in moments:
        local = datetime.datetime.fromtimestamp(moment, zone)
        if not local.dst():
            return int(local.utcoffset().total_seconds()) // SECONDS_PER_MINUTE
    raise GenerateError("%s: always on daylight saving time" % name)


def nextstep_zone(data):
    """A NeXTSTEP zone file's transitions and offsets: (times, offsets after
    each, offset before the first)."""
    timecnt, typecnt, _ = struct.unpack_from(">3I", data, NEXTSTEP_COUNTS)
    place = NEXTSTEP_DATA
    times = list(struct.unpack_from(">%di" % timecnt, data, place))
    place += 4 * timecnt
    indices = data[place:place + timecnt]
    place += timecnt
    offsets = [struct.unpack_from(">ibB", data, place + NEXTSTEP_TYPE_BYTES * index)[0] for index in range(typecnt)]
    return times, [offsets[index] for index in indices], offsets[0]


def nextstep_offsets(zone, moments):
    """The offset a NeXTSTEP zone (nextstep_zone()) shows at each of MOMENTS."""
    times, after, before = zone
    shown = []
    for moment in moments:
        place = bisect.bisect_right(times, moment)
        shown.append(after[place - 1] if place else before)
    return shown


def nextstep_files(image):
    """Every zone file of NeXTSTEP's in IMAGE, by its name under
    NEXTSTEP_ZONES: its bytes."""
    found = {}
    volume = ufs.UFS(image, NEXTSTEP_PARTITION)
    root = volume.resolve(NEXTSTEP_ZONES)
    if root is None:
        raise GenerateError("%s: no %s" % (image, NEXTSTEP_ZONES))
    for path, inode, _ in volume.walk(root):
        name = path.lstrip("/")
        if path.endswith("/") or name in NEXTSTEP_NOT_ZONES:
            continue
        found[name] = volume.read(inode)
    return found


def fixed_name(minutes):
    """The name of NeXTSTEP's fixed file of a standard offset, as
    NextZoneName() in core/network/time_zone.cpp makes it; None for one with
    minutes past the hour."""
    if minutes % MINUTES_PER_HOUR:
        return None
    hours = minutes // MINUTES_PER_HOUR
    return "GMT" if hours == 0 else "GMT%+d" % hours


def nextstep_choice(name, minutes, files, moments):
    """NeXTSTEP's file for the zone NAME of standard offset MINUTES, out of
    FILES (nextstep_files()): (its name, its bytes, the hours it shows the
    offset wrongly), or (None, None, None)."""
    real = tz_offsets(name, moments)

    def wrong(file_name):
        shown = nextstep_offsets(nextstep_zone(files[file_name]), moments)
        return sum(1 for one, other in zip(shown, real) if one != other)

    fixed = fixed_name(minutes)
    best, best_wrong = None, None
    for file_name in sorted(files):
        if file_name == fixed or file_name.startswith("GMT"):
            continue
        try:
            shown = set(nextstep_offsets(nextstep_zone(files[file_name]), moments))
        except struct.error:
            continue
        if minutes * SECONDS_PER_MINUTE not in shown:
            continue
        count = wrong(file_name)
        if best_wrong is None or count < best_wrong:
            best, best_wrong = file_name, count
    fixed_wrong = wrong(fixed) if fixed in files else None
    if best is not None and (fixed_wrong is None or best_wrong < fixed_wrong):
        return best, files[best], best_wrong
    if fixed_wrong is not None:
        return fixed, files[fixed], fixed_wrong
    return None, None, None


def map_columns():
    """The map's columns: round the earth at MAP_PIXELS_PER_DEGREE."""
    return round(DEGREES_AROUND * MAP_PIXELS_PER_DEGREE)


def map_point(place):
    """A longitude and latitude as the map's column and row."""
    longitude, latitude = place
    return [int((longitude + HALF_AROUND) * MAP_PIXELS_PER_DEGREE), int((MAP_TOP_LATITUDE - latitude) * MAP_PIXELS_PER_DEGREE)]


def map_band(minutes):
    """The band of a standard offset on the map: its left column, round the
    earth from the west, and its width, as DEGREES_PER_HOUR centered on the
    offset's meridian."""
    middle = minutes / MINUTES_PER_HOUR * DEGREES_PER_HOUR
    west = (middle - DEGREES_PER_HOUR / 2 + HALF_AROUND) % DEGREES_AROUND
    return [round(west * MAP_PIXELS_PER_DEGREE), round(DEGREES_PER_HOUR * MAP_PIXELS_PER_DEGREE)]


def land_rings(land):
    """The rings of every polygon of LAND, as lists of (longitude, latitude)."""
    rings = []
    for feature in land["features"]:
        geometry = feature["geometry"]
        polygons = [geometry["coordinates"]] if geometry["type"] == "Polygon" else geometry["coordinates"]
        for polygon in polygons:
            rings.extend([(point[0], point[1]) for point in ring] for ring in polygon)
    return rings


def land_mask(rings):
    """The map's land: a row of booleans for each row, a pixel land where its
    middle lies inside an odd number of rings."""
    columns = map_columns()
    edges_by_row = [[] for _ in range(MAP_ROWS)]
    for ring in rings:
        for (west, south), (east, north) in zip(ring, ring[1:] + ring[:1]):
            if south == north:
                continue
            top = (MAP_TOP_LATITUDE - max(south, north)) * MAP_PIXELS_PER_DEGREE
            bottom = (MAP_TOP_LATITUDE - min(south, north)) * MAP_PIXELS_PER_DEGREE
            first = max(0, int(top))
            last = min(MAP_ROWS - 1, int(bottom))
            for row in range(first, last + 1):
                edges_by_row[row].append((west, south, east, north))
    mask = []
    for row in range(MAP_ROWS):
        latitude = MAP_TOP_LATITUDE - (row + 0.5) / MAP_PIXELS_PER_DEGREE
        crossings = []
        for west, south, east, north in edges_by_row[row]:
            if (south > latitude) != (north > latitude):
                longitude = west + (latitude - south) * (east - west) / (north - south)
                crossings.append((longitude + HALF_AROUND) * MAP_PIXELS_PER_DEGREE)
        crossings.sort()
        line = [False] * columns
        for start, end in zip(crossings[0::2], crossings[1::2]):
            for column in range(max(0, int(start + 0.5)), min(columns, int(end + 0.5))):
                line[column] = True
        mask.append(line)
    return mask


def png(mask):
    """MASK as a truecolor PNG, LAND on SEA."""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    rows = b"".join(b"\x00" + b"".join(bytes(LAND if land else SEA) for land in line) for line in mask)
    header = struct.pack(">IIBBBBB", len(mask[0]), len(mask), PNG_DEPTH, PNG_TRUECOLOR, 0, 0, 0)
    return PNG_SIGNATURE + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


def cpp_string(text):
    """TEXT as a C++ string literal, every byte past ASCII as a hexadecimal
    escape."""
    escaped = []
    for byte in text.encode("utf-8"):
        if 0x20 <= byte < 0x7F and chr(byte) not in '"\\':
            escaped.append(chr(byte))
        else:
            escaped.append('\\x%02X""' % byte)
    return '"%s"' % "".join(escaped)


def table(zones, version):
    """The C++ table of ZONES, from tzdata VERSION."""
    utc = next(index for index, zone in enumerate(zones) if zone["name"] == UTC_ZONE)
    lines = ["/**", " * @file time_zone_table.hpp",
             " * @brief The time zones the Control Board offers, each with a city, its POSIX",
             " *        rule from tzdata %s, and NeXTSTEP 3.3's file that matches it best." % version,
             " *",
             " * Generated by tools/time-zones/generate.py. Do not edit by hand: run it",
             " * again with the files its docstring names.",
             " *",
             " * This file is part of Previously. See LICENSE for licensing details.",
             " */", "",
             "#ifndef %s" % HEADER_GUARD, "#define %s" % HEADER_GUARD, "",
             '#include "core/network/named_zone.hpp"', "",
             "#include <array>", "#include <cstddef>", "#include <string_view>", "",
             "namespace prvsly {", "",
             "/// The tzdata the rules come from: `%s`." % cpp_string(version),
             "inline constexpr std::string_view kTzdataVersion = %s;" % cpp_string(version),
             "",
             "/// The zones, west to east by their standard offset.",
             "inline constexpr std::array<NamedZone, %d> kNamedZones{{" % len(zones)]
    entries = []
    for zone in zones:
        entries.append("    {.city = %s, .name = %s, .rule = %s, .standard_minutes = %d, .next_file = %s, .next_bytes = %d, .next_crc = 0x%08XU}"
                       % (cpp_string(zone["city"]), cpp_string(zone["name"]), cpp_string(zone["rule"]), zone["minutes"],
                          cpp_string(zone["next_file"] or ""), zone["next_bytes"], zone["next_crc"]))
    lines.append(",\n".join(entries))
    lines += ["}};", "",
              "/// The place of UTC among `kNamedZones`, which a setting naming no zone",
              "/// of them takes: `%d`." % utc,
              "inline constexpr std::size_t kUtcZone = %d;" % utc, "",
              "}  // namespace prvsly", "", "#endif  // %s" % HEADER_GUARD, ""]
    return "\n".join(lines)


def main(arguments):
    """Writes the table, the map and the zones (see the module's docstring)."""
    if len(arguments) != 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    land_path, image = arguments
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    try:
        with open(land_path, "rb") as land_file:
            land_bytes = land_file.read()
        if hashlib.sha256(land_bytes).hexdigest() != LAND_SHA256:
            raise GenerateError("%s is not Natural Earth's land of commit %s" % (land_path, LAND_COMMIT))
        with open(os.path.join(TZDATA, TZDATA_VERSION), encoding="ascii") as version_file:
            version = version_file.read().strip()
        moments = compared_moments()
        files = nextstep_files(image)
        zones = []
        for city, name, place in CITIES:
            minutes = standard_minutes(name, moments)
            next_file, next_bytes, next_wrong = nextstep_choice(name, minutes, files, moments)
            zones.append({"city": city, "name": name, "rule": tz_rule(name), "minutes": minutes,
                          "next_file": next_file, "next_bytes": len(next_bytes) if next_bytes else 0,
                          "next_crc": zlib.crc32(next_bytes) if next_bytes else 0, "next_wrong": next_wrong,
                          "point": map_point(place) if place else None, "band": map_band(minutes)})
        if [zone["minutes"] for zone in zones] != sorted(zone["minutes"] for zone in zones):
            raise GenerateError("the cities are not west to east")
        mask = land_mask(land_rings(json.loads(land_bytes)))
    except (OSError, ValueError, KeyError, GenerateError) as error:
        print("generate: %s" % error, file=sys.stderr)
        return 1
    with open(os.path.join(root, TABLE), "w", encoding="utf-8") as out:
        out.write(table(zones, version))
    with open(os.path.join(root, MAP), "wb") as out:
        out.write(png(mask))
    shown = {"width": len(mask[0]), "height": len(mask),
             "zones": [{"city": zone["city"], "name": zone["name"], "point": zone["point"], "band": zone["band"]} for zone in zones]}
    with open(os.path.join(root, ZONES), "w", encoding="utf-8") as out:
        out.write(json.dumps(shown, ensure_ascii=False, indent=1) + "\n")
    for zone in zones:
        print("%-14s %-22s %-36s %5d  %-16s %s" % (zone["city"], zone["name"], zone["rule"], zone["minutes"], zone["next_file"],
                                                  zone["next_wrong"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
