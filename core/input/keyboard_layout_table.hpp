/**
 * @file keyboard_layout_table.hpp
 * @brief The keys of the keyboard layouts the Control Board types through, as
 *        `tools/keyboard-layouts/generate.py` writes them; not edited by hand.
 *
 * From xkeyboard-config 2.48, Linux v6.12's `drivers/hid/hid-input.c`,
 * xorgproto 2026.1's `keysymdef.h` and libX11 1.8.14's `en_US.UTF-8/Compose`,
 * as the generator's description says. `keyboard_layout.hpp` reads it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_TABLE_HPP_
#define PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_TABLE_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly::input {

/** @brief A layout: the name XKB and Raspberry Pi Imager give it, and the Control Board's. */
struct LayoutName {
  std::string_view xkb{};   ///< XKB's name, as `"de"`, which the setting `keyboard` holds; empty by default.
  std::string_view shown{}; ///< The Control Board's name, as `"German"`; empty by default.
};

/// The layouts, in the order the Control Board offers them; the first, U.S., is the default.
inline constexpr std::array<LayoutName, 8> kLayoutNames{{
    {.xkb = "us", .shown = "U.S."},
    {.xkb = "gb", .shown = "U.K."},
    {.xkb = "de", .shown = "German"},
    {.xkb = "ch", .shown = "Swiss German"},
    {.xkb = "fr", .shown = "French"},
    {.xkb = "it", .shown = "Italian"},
    {.xkb = "es", .shown = "Spanish"},
    {.xkb = "se", .shown = "Swedish"},
}};

/** @brief What one level of a key types. */
struct KeySymbol {
  /// The character it types, or a dead key's own character; `0`, none, by default.
  char32_t code_point = 0;
  /// Whether it is a dead key, which types nothing until the next key; `false` by default.
  bool dead = false;
};

/// The first usage the table holds: `0x04`, the A key.
inline constexpr unsigned kLayoutFirstUsage = 0x04;
/// How many usages from it: `97`, to `0x64`, the key between the left Shift and Z on an ISO keyboard.
inline constexpr std::size_t kLayoutUsages = 97;
/// The levels of a key: `4`, alone, with Shift, with AltGr, and with AltGr and Shift.
inline constexpr std::size_t kLayoutLevels = 4;
/// One layout: each usage's four levels, from `kLayoutFirstUsage`.
using LayoutKeys = std::array<std::array<KeySymbol, kLayoutLevels>, kLayoutUsages>;

/// Every layout's keys, in `kLayoutNames`'s order.
inline constexpr std::array<LayoutKeys, 8> kLayoutKeys{{
    // us
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}}},  // 0x1B
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}}},  // 0x1C
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}, {.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000040'}, {.code_point = U'\U00000032'}, {.code_point = U'\U00000040'}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U00000023'}, {.code_point = U'\U00000033'}, {.code_point = U'\U00000023'}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U00000024'}, {.code_point = U'\U00000034'}, {.code_point = U'\U00000024'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U0000005E'}, {.code_point = U'\U00000036'}, {.code_point = U'\U0000005E'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U00000026'}, {.code_point = U'\U00000037'}, {.code_point = U'\U00000026'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U00000038'}, {.code_point = U'\U0000002A'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000028'}, {.code_point = U'\U00000039'}, {.code_point = U'\U00000028'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U00000029'}, {.code_point = U'\U00000030'}, {.code_point = U'\U00000029'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}}},  // 0x2D
        {{{.code_point = U'\U0000003D'}, {.code_point = U'\U0000002B'}, {.code_point = U'\U0000003D'}, {.code_point = U'\U0000002B'}}},  // 0x2E
        {{{.code_point = U'\U0000005B'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U0000007B'}}},  // 0x2F
        {{{.code_point = U'\U0000005D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U0000007D'}}},  // 0x30
        {{{.code_point = U'\U0000005C'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U0000007C'}}},  // 0x31
        {{{.code_point = U'\U0000005C'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U0000007C'}}},  // 0x32
        {{{.code_point = U'\U0000003B'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U0000003B'}, {.code_point = U'\U0000003A'}}},  // 0x33
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U00000022'}, {.code_point = U'\U00000027'}, {.code_point = U'\U00000022'}}},  // 0x34
        {{{.code_point = U'\U00000060'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U00000060'}, {.code_point = U'\U0000007E'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003C'}, {.code_point = U'\U0000002C'}, {.code_point = U'\U0000003C'}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000002E'}, {.code_point = U'\U0000003E'}}},  // 0x37
        {{{.code_point = U'\U0000002F'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U0000003F'}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}}},  // 0x64
    }},
    // gb
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U000000A9'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000309', .dead = true}, {.code_point = U'\U0000031B', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00000026'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U000000F8'}, {.code_point = U'\U000000D8'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000003A9'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000AE'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U000000DF'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000167'}, {.code_point = U'\U00000166'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201E'}, {.code_point = U'\U0000201A'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U0000017F'}, {.code_point = U'\U000000A7'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000003E'}}},  // 0x1B
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U0000003C'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}, {.code_point = U'\U000000B9'}, {.code_point = U'\U000000A1'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000022'}, {.code_point = U'\U000000B2'}, {.code_point = U'\U0000215B'}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U000000A3'}, {.code_point = U'\U000000B3'}, {.code_point = U'\U000000A3'}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U00000024'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U000000BC'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U000000BD'}, {.code_point = U'\U0000215C'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U0000005E'}, {.code_point = U'\U000000BE'}, {.code_point = U'\U0000215D'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U00000026'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U0000215E'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U00002122'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000028'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000B1'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U00000029'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000000B0'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U0000003D'}, {.code_point = U'\U0000002B'}, {.code_point = U'\U000000B8', .dead = true}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x2E
        {{{.code_point = U'\U0000005B'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x2F
        {{{.code_point = U'\U0000005D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U0000007E', .dead = true}, {.code_point = U'\U000000AF', .dead = true}}},  // 0x30
        {{{.code_point = U'\U00000023'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x31
        {{{.code_point = U'\U00000023'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x32
        {{{.code_point = U'\U0000003B'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U000002DD', .dead = true}}},  // 0x33
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U00000040'}, {.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U000002C7', .dead = true}}},  // 0x34
        {{{.code_point = U'\U00000060'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U0000007C'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003C'}, {.code_point = U'\U00002022'}, {.code_point = U'\U000000D7'}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U000000F7'}}},  // 0x37
        {{{.code_point = U'\U0000002F'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U00000323', .dead = true}, {.code_point = U'\U000002D9', .dead = true}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000005C'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000A6'}}},  // 0x64
    }},
    // de
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U000000A9'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U000020AC'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000323', .dead = true}, {.code_point = U'\U000002D9', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00000026'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U000000F8'}, {.code_point = U'\U000000D8'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000003A9'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000AE'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U0000017F'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000167'}, {.code_point = U'\U00000166'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201E'}, {.code_point = U'\U0000201A'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U0000017F'}, {.code_point = U'\U000000A7'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U00002039'}}},  // 0x1B
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000203A'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}, {.code_point = U'\U000000B9'}, {.code_point = U'\U000000A1'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000022'}, {.code_point = U'\U000000B2'}, {.code_point = U'\U0000215B'}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U000000A7'}, {.code_point = U'\U000000B3'}, {.code_point = U'\U000000A3'}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U00000024'}, {.code_point = U'\U000000BC'}, {.code_point = U'\U000000A4'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U000000BD'}, {.code_point = U'\U0000215C'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U00000026'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U0000215D'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U0000215E'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U00000028'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U00002122'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000029'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000B1'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U0000003D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000000B0'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U000000DF'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000000B8', .dead = true}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x2E
        {{{.code_point = U'\U000000FC'}, {.code_point = U'\U000000DC'}, {.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x2F
        {{{.code_point = U'\U0000002B'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U000000AF'}}},  // 0x30
        {{{.code_point = U'\U00000023'}, {.code_point = U'\U00000027'}, {.code_point = U'\U00002019'}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x31
        {{{.code_point = U'\U00000023'}, {.code_point = U'\U00000027'}, {.code_point = U'\U00002019'}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x32
        {{{.code_point = U'\U000000F6'}, {.code_point = U'\U000000D6'}, {.code_point = U'\U000002DD', .dead = true}, {.code_point = U'\U00000323', .dead = true}}},  // 0x33
        {{{.code_point = U'\U000000E4'}, {.code_point = U'\U000000C4'}, {.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U000002C7', .dead = true}}},  // 0x34
        {{{.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U000000B0'}, {.code_point = U'\U00002032'}, {.code_point = U'\U00002033'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003B'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U000000D7'}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U00002026'}, {.code_point = U'\U000000F7'}}},  // 0x37
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U00002013'}, {.code_point = U'\U00002014'}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000007C'}, {}}},  // 0x64
    }},
    // ch
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U000000A9'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U00000045'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000309', .dead = true}, {.code_point = U'\U0000031B', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00000026'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U00000153'}, {.code_point = U'\U00000152'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000003A9'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000AE'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U000000DF'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000167'}, {.code_point = U'\U00000166'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201E'}, {.code_point = U'\U0000201A'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U0000017F'}, {.code_point = U'\U000000A7'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000003E'}}},  // 0x1B
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U0000003C'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U0000002B'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000A1'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000022'}, {.code_point = U'\U00000040'}, {.code_point = U'\U0000215B'}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U00000023'}, {.code_point = U'\U000000A3'}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U000000E7'}, {.code_point = U'\U000000BC'}, {.code_point = U'\U00000024'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U000000BD'}, {.code_point = U'\U0000215C'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U00000026'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U0000215D'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U0000215E'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U00000028'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U00002122'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000029'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000B1'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U0000003D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000000B0'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U0000007E', .dead = true}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x2E
        {{{.code_point = U'\U000000FC'}, {.code_point = U'\U000000E8'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x2F
        {{{.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U00000021'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000AF', .dead = true}}},  // 0x30
        {{{.code_point = U'\U00000024'}, {.code_point = U'\U000000A3'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x31
        {{{.code_point = U'\U00000024'}, {.code_point = U'\U000000A3'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x32
        {{{.code_point = U'\U000000F6'}, {.code_point = U'\U000000E9'}, {.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U000002DD', .dead = true}}},  // 0x33
        {{{.code_point = U'\U000000E4'}, {.code_point = U'\U000000E0'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U000002C7', .dead = true}}},  // 0x34
        {{{.code_point = U'\U000000A7'}, {.code_point = U'\U000000B0'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U000000AC'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003B'}, {.code_point = U'\U00002022'}, {.code_point = U'\U000000D7'}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U000000F7'}}},  // 0x37
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U00000323', .dead = true}, {.code_point = U'\U000002D9', .dead = true}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U000000A6'}}},  // 0x64
    }},
    // fr
    {{
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000003A9'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U000000A9'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U000000A2'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000309', .dead = true}, {.code_point = U'\U0000031B', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00000026'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U000002DD', .dead = true}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U000000F8'}, {.code_point = U'\U000000D8'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x13
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000AE'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U000000DF'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000167'}, {.code_point = U'\U00000166'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201E'}, {.code_point = U'\U0000201A'}}},  // 0x19
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U0000003C'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000003E'}}},  // 0x1B
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x1D
        {{{.code_point = U'\U00000026'}, {.code_point = U'\U00000031'}, {.code_point = U'\U000000B9'}, {.code_point = U'\U000000A1'}}},  // 0x1E
        {{{.code_point = U'\U000000E9'}, {.code_point = U'\U00000032'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U0000215B'}}},  // 0x1F
        {{{.code_point = U'\U00000022'}, {.code_point = U'\U00000033'}, {.code_point = U'\U00000023'}, {.code_point = U'\U000000A3'}}},  // 0x20
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U00000034'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U00000024'}}},  // 0x21
        {{{.code_point = U'\U00000028'}, {.code_point = U'\U00000035'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U0000215C'}}},  // 0x22
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U00000036'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U0000215D'}}},  // 0x23
        {{{.code_point = U'\U000000E8'}, {.code_point = U'\U00000037'}, {.code_point = U'\U00000060'}, {.code_point = U'\U0000215E'}}},  // 0x24
        {{{.code_point = U'\U0000005F'}, {.code_point = U'\U00000038'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U00002122'}}},  // 0x25
        {{{.code_point = U'\U000000E7'}, {.code_point = U'\U00000039'}, {.code_point = U'\U0000005E'}, {.code_point = U'\U000000B1'}}},  // 0x26
        {{{.code_point = U'\U000000E0'}, {.code_point = U'\U00000030'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000000B0'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U00000029'}, {.code_point = U'\U000000B0'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U0000003D'}, {.code_point = U'\U0000002B'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x2E
        {{{.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x2F
        {{{.code_point = U'\U00000024'}, {.code_point = U'\U000000A3'}, {.code_point = U'\U000000A4'}, {.code_point = U'\U000000AF', .dead = true}}},  // 0x30
        {{{.code_point = U'\U0000002A'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x31
        {{{.code_point = U'\U0000002A'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x32
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x33
        {{{.code_point = U'\U000000F9'}, {.code_point = U'\U00000025'}, {.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U000002C7', .dead = true}}},  // 0x34
        {{{.code_point = U'\U000000B2'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U000000AC'}}},  // 0x35
        {{{.code_point = U'\U0000003B'}, {.code_point = U'\U0000002E'}, {.code_point = U'\U00002022'}, {.code_point = U'\U000000D7'}}},  // 0x36
        {{{.code_point = U'\U0000003A'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U000000F7'}}},  // 0x37
        {{{.code_point = U'\U00000021'}, {.code_point = U'\U000000A7'}, {.code_point = U'\U00000323', .dead = true}, {.code_point = U'\U000002D9', .dead = true}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000A6'}}},  // 0x64
    }},
    // it
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U000000A9'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U000000A2'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000309', .dead = true}, {.code_point = U'\U0000031B', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00000026'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U000000F1'}, {.code_point = U'\U000000D1'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U000000F8'}, {.code_point = U'\U000000D8'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000003A9'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000AE'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U000000DF'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000167'}, {.code_point = U'\U00000166'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U0000017F'}, {.code_point = U'\U000000A7'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000003E'}}},  // 0x1B
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U0000003C'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}, {.code_point = U'\U000000B9'}, {.code_point = U'\U000000A1'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000022'}, {.code_point = U'\U000000B2'}, {.code_point = U'\U000002DD', .dead = true}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U000000A3'}, {.code_point = U'\U000000B3'}, {.code_point = U'\U0000007E', .dead = true}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U00000024'}, {.code_point = U'\U000000BC'}, {.code_point = U'\U0000215B'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U000000BD'}, {.code_point = U'\U0000215C'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U00000026'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U0000215D'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U0000215E'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U00000028'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U00002122'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000029'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000B1'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U0000003D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U00000060'}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U000000EC'}, {.code_point = U'\U0000005E'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U0000005E', .dead = true}}},  // 0x2E
        {{{.code_point = U'\U000000E8'}, {.code_point = U'\U000000E9'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U0000007B'}}},  // 0x2F
        {{{.code_point = U'\U0000002B'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U0000007D'}}},  // 0x30
        {{{.code_point = U'\U000000F9'}, {.code_point = U'\U000000A7'}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x31
        {{{.code_point = U'\U000000F9'}, {.code_point = U'\U000000A7'}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x32
        {{{.code_point = U'\U000000F2'}, {.code_point = U'\U000000E7'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000000B8', .dead = true}}},  // 0x33
        {{{.code_point = U'\U000000E0'}, {.code_point = U'\U000000B0'}, {.code_point = U'\U00000023'}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x34
        {{{.code_point = U'\U0000005C'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U000000A6'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003B'}, {.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U000000D7'}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U000000A8', .dead = true}}},  // 0x37
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U000000AF', .dead = true}, {.code_point = U'\U000000F7'}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U000000BB'}}},  // 0x64
    }},
    // es
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A2'}, {.code_point = U'\U000000A9'}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U000000A2'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000309', .dead = true}, {.code_point = U'\U0000031B', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00000026'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U000000F8'}, {.code_point = U'\U000000D8'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000003A9'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000AE'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U000000DF'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U00000167'}, {.code_point = U'\U00000166'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201E'}, {.code_point = U'\U0000201A'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U0000017F'}, {.code_point = U'\U000000A7'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000003E'}}},  // 0x1B
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U0000003C'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000A1'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000022'}, {.code_point = U'\U00000040'}, {.code_point = U'\U0000215B'}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U00000023'}, {.code_point = U'\U000000A3'}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U00000024'}, {.code_point = U'\U0000007E'}, {.code_point = U'\U00000024'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U000000BD'}, {.code_point = U'\U0000215C'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U00000026'}, {.code_point = U'\U000000AC'}, {.code_point = U'\U0000215D'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U0000215E'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U00000028'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U00002122'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000029'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000B1'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U0000003D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000000B0'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}}},  // 0x2C
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U000000A1'}, {.code_point = U'\U000000BF'}, {.code_point = U'\U000000B8', .dead = true}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x2E
        {{{.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U0000005B'}, {.code_point = U'\U000002C7', .dead = true}}},  // 0x2F
        {{{.code_point = U'\U0000002B'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000AF', .dead = true}}},  // 0x30
        {{{.code_point = U'\U000000E7'}, {.code_point = U'\U000000C7'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x31
        {{{.code_point = U'\U000000E7'}, {.code_point = U'\U000000C7'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000002D8', .dead = true}}},  // 0x32
        {{{.code_point = U'\U000000F1'}, {.code_point = U'\U000000D1'}, {.code_point = U'\U0000007E', .dead = true}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x33
        {{{.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U0000007B'}, {.code_point = U'\U000002DD', .dead = true}}},  // 0x34
        {{{.code_point = U'\U000000BA'}, {.code_point = U'\U000000AA'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U0000005C'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003B'}, {.code_point = U'\U00002022'}, {.code_point = U'\U000000D7'}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U000000F7'}}},  // 0x37
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U00000323', .dead = true}, {.code_point = U'\U000002D9', .dead = true}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000A6'}}},  // 0x64
    }},
    // se
    {{
        {{{.code_point = U'\U00000061'}, {.code_point = U'\U00000041'}, {.code_point = U'\U000000AA'}, {.code_point = U'\U000000BA'}}},  // 0x04
        {{{.code_point = U'\U00000062'}, {.code_point = U'\U00000042'}, {.code_point = U'\U0000201C'}, {.code_point = U'\U00002018'}}},  // 0x05
        {{{.code_point = U'\U00000063'}, {.code_point = U'\U00000043'}, {.code_point = U'\U000000A9'}, {}}},  // 0x06
        {{{.code_point = U'\U00000064'}, {.code_point = U'\U00000044'}, {.code_point = U'\U000000F0'}, {.code_point = U'\U000000D0'}}},  // 0x07
        {{{.code_point = U'\U00000065'}, {.code_point = U'\U00000045'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U000000A2'}}},  // 0x08
        {{{.code_point = U'\U00000066'}, {.code_point = U'\U00000046'}, {.code_point = U'\U00000111'}, {.code_point = U'\U000000AA'}}},  // 0x09
        {{{.code_point = U'\U00000067'}, {.code_point = U'\U00000047'}, {.code_point = U'\U0000014B'}, {.code_point = U'\U0000014A'}}},  // 0x0A
        {{{.code_point = U'\U00000068'}, {.code_point = U'\U00000048'}, {.code_point = U'\U00000127'}, {.code_point = U'\U00000126'}}},  // 0x0B
        {{{.code_point = U'\U00000069'}, {.code_point = U'\U00000049'}, {.code_point = U'\U00002192'}, {.code_point = U'\U00000131'}}},  // 0x0C
        {{{.code_point = U'\U0000006A'}, {.code_point = U'\U0000004A'}, {.code_point = U'\U00000309', .dead = true}, {.code_point = U'\U0000031B', .dead = true}}},  // 0x0D
        {{{.code_point = U'\U0000006B'}, {.code_point = U'\U0000004B'}, {.code_point = U'\U00000138'}, {.code_point = U'\U00002020'}}},  // 0x0E
        {{{.code_point = U'\U0000006C'}, {.code_point = U'\U0000004C'}, {.code_point = U'\U00000142'}, {.code_point = U'\U00000141'}}},  // 0x0F
        {{{.code_point = U'\U0000006D'}, {.code_point = U'\U0000004D'}, {.code_point = U'\U000000B5'}, {.code_point = U'\U000000BA'}}},  // 0x10
        {{{.code_point = U'\U0000006E'}, {.code_point = U'\U0000004E'}, {.code_point = U'\U0000201D'}, {.code_point = U'\U00002019'}}},  // 0x11
        {{{.code_point = U'\U0000006F'}, {.code_point = U'\U0000004F'}, {.code_point = U'\U00000153'}, {.code_point = U'\U00000152'}}},  // 0x12
        {{{.code_point = U'\U00000070'}, {.code_point = U'\U00000050'}, {.code_point = U'\U000003C0'}, {.code_point = U'\U000003A0'}}},  // 0x13
        {{{.code_point = U'\U00000071'}, {.code_point = U'\U00000051'}, {.code_point = U'\U000003C9'}, {.code_point = U'\U000003A9'}}},  // 0x14
        {{{.code_point = U'\U00000072'}, {.code_point = U'\U00000052'}, {.code_point = U'\U000000AE'}, {.code_point = U'\U00002122'}}},  // 0x15
        {{{.code_point = U'\U00000073'}, {.code_point = U'\U00000053'}, {.code_point = U'\U000000DF'}, {.code_point = U'\U00001E9E'}}},  // 0x16
        {{{.code_point = U'\U00000074'}, {.code_point = U'\U00000054'}, {.code_point = U'\U000000FE'}, {.code_point = U'\U000000DE'}}},  // 0x17
        {{{.code_point = U'\U00000075'}, {.code_point = U'\U00000055'}, {.code_point = U'\U00002193'}, {.code_point = U'\U00002191'}}},  // 0x18
        {{{.code_point = U'\U00000076'}, {.code_point = U'\U00000056'}, {.code_point = U'\U0000201E'}, {.code_point = U'\U0000201A'}}},  // 0x19
        {{{.code_point = U'\U00000077'}, {.code_point = U'\U00000057'}, {.code_point = U'\U000003C3'}, {.code_point = U'\U000003A3'}}},  // 0x1A
        {{{.code_point = U'\U00000078'}, {.code_point = U'\U00000058'}, {.code_point = U'\U000000BB'}, {.code_point = U'\U0000003E'}}},  // 0x1B
        {{{.code_point = U'\U00000079'}, {.code_point = U'\U00000059'}, {.code_point = U'\U00002190'}, {.code_point = U'\U000000A5'}}},  // 0x1C
        {{{.code_point = U'\U0000007A'}, {.code_point = U'\U0000005A'}, {.code_point = U'\U000000AB'}, {.code_point = U'\U0000003C'}}},  // 0x1D
        {{{.code_point = U'\U00000031'}, {.code_point = U'\U00000021'}, {.code_point = U'\U000000A1'}, {.code_point = U'\U000000B9'}}},  // 0x1E
        {{{.code_point = U'\U00000032'}, {.code_point = U'\U00000022'}, {.code_point = U'\U00000040'}, {.code_point = U'\U000000B2'}}},  // 0x1F
        {{{.code_point = U'\U00000033'}, {.code_point = U'\U00000023'}, {.code_point = U'\U000000A3'}, {.code_point = U'\U000000B3'}}},  // 0x20
        {{{.code_point = U'\U00000034'}, {.code_point = U'\U000000A4'}, {.code_point = U'\U00000024'}, {.code_point = U'\U000000BC'}}},  // 0x21
        {{{.code_point = U'\U00000035'}, {.code_point = U'\U00000025'}, {.code_point = U'\U000020AC'}, {.code_point = U'\U00002030'}}},  // 0x22
        {{{.code_point = U'\U00000036'}, {.code_point = U'\U00000026'}, {.code_point = U'\U000000A5'}, {.code_point = U'\U0000221A'}}},  // 0x23
        {{{.code_point = U'\U00000037'}, {.code_point = U'\U0000002F'}, {.code_point = U'\U0000007B'}, {.code_point = U'\U000000F7'}}},  // 0x24
        {{{.code_point = U'\U00000038'}, {.code_point = U'\U00000028'}, {.code_point = U'\U0000005B'}, {.code_point = U'\U000000AB'}}},  // 0x25
        {{{.code_point = U'\U00000039'}, {.code_point = U'\U00000029'}, {.code_point = U'\U0000005D'}, {.code_point = U'\U000000BB'}}},  // 0x26
        {{{.code_point = U'\U00000030'}, {.code_point = U'\U0000003D'}, {.code_point = U'\U0000007D'}, {.code_point = U'\U000000B0'}}},  // 0x27
        {{{}, {}, {}, {}}},  // 0x28
        {{{}, {}, {}, {}}},  // 0x29
        {{{}, {}, {}, {}}},  // 0x2A
        {{{}, {}, {}, {}}},  // 0x2B
        {{{.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U00000020'}, {.code_point = U'\U000000A0'}}},  // 0x2C
        {{{.code_point = U'\U0000002B'}, {.code_point = U'\U0000003F'}, {.code_point = U'\U0000005C'}, {.code_point = U'\U000000BF'}}},  // 0x2D
        {{{.code_point = U'\U000000B4', .dead = true}, {.code_point = U'\U00000060', .dead = true}, {.code_point = U'\U000000B1'}, {.code_point = U'\U000000AC'}}},  // 0x2E
        {{{.code_point = U'\U000000E5'}, {.code_point = U'\U000000C5'}, {.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U000000B0', .dead = true}}},  // 0x2F
        {{{.code_point = U'\U000000A8', .dead = true}, {.code_point = U'\U0000005E', .dead = true}, {.code_point = U'\U0000007E', .dead = true}, {.code_point = U'\U000002C7', .dead = true}}},  // 0x30
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U000000B4'}, {.code_point = U'\U000000D7'}}},  // 0x31
        {{{.code_point = U'\U00000027'}, {.code_point = U'\U0000002A'}, {.code_point = U'\U000000B4'}, {.code_point = U'\U000000D7'}}},  // 0x32
        {{{.code_point = U'\U000000F6'}, {.code_point = U'\U000000D6'}, {.code_point = U'\U000000F8'}, {.code_point = U'\U000000D8'}}},  // 0x33
        {{{.code_point = U'\U000000E4'}, {.code_point = U'\U000000C4'}, {.code_point = U'\U000000E6'}, {.code_point = U'\U000000C6'}}},  // 0x34
        {{{.code_point = U'\U000000A7'}, {.code_point = U'\U000000BD'}, {.code_point = U'\U000000B6'}, {.code_point = U'\U000000BE'}}},  // 0x35
        {{{.code_point = U'\U0000002C'}, {.code_point = U'\U0000003B'}, {.code_point = U'\U000000B8', .dead = true}, {.code_point = U'\U000002DB', .dead = true}}},  // 0x36
        {{{.code_point = U'\U0000002E'}, {.code_point = U'\U0000003A'}, {.code_point = U'\U000000B7'}, {.code_point = U'\U00002026'}}},  // 0x37
        {{{.code_point = U'\U0000002D'}, {.code_point = U'\U0000005F'}, {.code_point = U'\U00000323', .dead = true}, {.code_point = U'\U000002D9', .dead = true}}},  // 0x38
        {{{}, {}, {}, {}}},  // 0x39
        {{{}, {}, {}, {}}},  // 0x3A
        {{{}, {}, {}, {}}},  // 0x3B
        {{{}, {}, {}, {}}},  // 0x3C
        {{{}, {}, {}, {}}},  // 0x3D
        {{{}, {}, {}, {}}},  // 0x3E
        {{{}, {}, {}, {}}},  // 0x3F
        {{{}, {}, {}, {}}},  // 0x40
        {{{}, {}, {}, {}}},  // 0x41
        {{{}, {}, {}, {}}},  // 0x42
        {{{}, {}, {}, {}}},  // 0x43
        {{{}, {}, {}, {}}},  // 0x44
        {{{}, {}, {}, {}}},  // 0x45
        {{{}, {}, {}, {}}},  // 0x46
        {{{}, {}, {}, {}}},  // 0x47
        {{{}, {}, {}, {}}},  // 0x48
        {{{}, {}, {}, {}}},  // 0x49
        {{{}, {}, {}, {}}},  // 0x4A
        {{{}, {}, {}, {}}},  // 0x4B
        {{{}, {}, {}, {}}},  // 0x4C
        {{{}, {}, {}, {}}},  // 0x4D
        {{{}, {}, {}, {}}},  // 0x4E
        {{{}, {}, {}, {}}},  // 0x4F
        {{{}, {}, {}, {}}},  // 0x50
        {{{}, {}, {}, {}}},  // 0x51
        {{{}, {}, {}, {}}},  // 0x52
        {{{}, {}, {}, {}}},  // 0x53
        {{{}, {}, {}, {}}},  // 0x54
        {{{}, {}, {}, {}}},  // 0x55
        {{{}, {}, {}, {}}},  // 0x56
        {{{}, {}, {}, {}}},  // 0x57
        {{{}, {}, {}, {}}},  // 0x58
        {{{}, {}, {}, {}}},  // 0x59
        {{{}, {}, {}, {}}},  // 0x5A
        {{{}, {}, {}, {}}},  // 0x5B
        {{{}, {}, {}, {}}},  // 0x5C
        {{{}, {}, {}, {}}},  // 0x5D
        {{{}, {}, {}, {}}},  // 0x5E
        {{{}, {}, {}, {}}},  // 0x5F
        {{{}, {}, {}, {}}},  // 0x60
        {{{}, {}, {}, {}}},  // 0x61
        {{{}, {}, {}, {}}},  // 0x62
        {{{}, {}, {}, {}}},  // 0x63
        {{{.code_point = U'\U0000003C'}, {.code_point = U'\U0000003E'}, {.code_point = U'\U0000007C'}, {.code_point = U'\U000000A6'}}},  // 0x64
    }},
}};

/** @brief What a dead key and the character after it type together. */
struct Composition {
  char32_t dead = 0;    ///< The dead key's own character (`KeySymbol::code_point`); `0` by default.
  char32_t base = 0;    ///< The character after it; `0` by default.
  char32_t typed = 0;   ///< What the two type; `0` by default.
};

/// Every composition of the layouts' dead keys, ordered by `dead`, then `base`.
inline constexpr std::array<Composition, 713> kCompositions{{
    {.dead = U'\U0000005E', .base = U'\U00000020', .typed = U'\U0000005E'},
    {.dead = U'\U0000005E', .base = U'\U00000028', .typed = U'\U0000207D'},
    {.dead = U'\U0000005E', .base = U'\U00000029', .typed = U'\U0000207E'},
    {.dead = U'\U0000005E', .base = U'\U0000002B', .typed = U'\U0000207A'},
    {.dead = U'\U0000005E', .base = U'\U0000002D', .typed = U'\U0000207B'},
    {.dead = U'\U0000005E', .base = U'\U0000002E', .typed = U'\U000000B7'},
    {.dead = U'\U0000005E', .base = U'\U00000030', .typed = U'\U00002070'},
    {.dead = U'\U0000005E', .base = U'\U00000031', .typed = U'\U000000B9'},
    {.dead = U'\U0000005E', .base = U'\U00000032', .typed = U'\U000000B2'},
    {.dead = U'\U0000005E', .base = U'\U00000033', .typed = U'\U000000B3'},
    {.dead = U'\U0000005E', .base = U'\U00000034', .typed = U'\U00002074'},
    {.dead = U'\U0000005E', .base = U'\U00000035', .typed = U'\U00002075'},
    {.dead = U'\U0000005E', .base = U'\U00000036', .typed = U'\U00002076'},
    {.dead = U'\U0000005E', .base = U'\U00000037', .typed = U'\U00002077'},
    {.dead = U'\U0000005E', .base = U'\U00000038', .typed = U'\U00002078'},
    {.dead = U'\U0000005E', .base = U'\U00000039', .typed = U'\U00002079'},
    {.dead = U'\U0000005E', .base = U'\U0000003D', .typed = U'\U0000207C'},
    {.dead = U'\U0000005E', .base = U'\U00000041', .typed = U'\U000000C2'},
    {.dead = U'\U0000005E', .base = U'\U00000043', .typed = U'\U00000108'},
    {.dead = U'\U0000005E', .base = U'\U00000045', .typed = U'\U000000CA'},
    {.dead = U'\U0000005E', .base = U'\U00000047', .typed = U'\U0000011C'},
    {.dead = U'\U0000005E', .base = U'\U00000048', .typed = U'\U00000124'},
    {.dead = U'\U0000005E', .base = U'\U00000049', .typed = U'\U000000CE'},
    {.dead = U'\U0000005E', .base = U'\U0000004A', .typed = U'\U00000134'},
    {.dead = U'\U0000005E', .base = U'\U0000004F', .typed = U'\U000000D4'},
    {.dead = U'\U0000005E', .base = U'\U00000053', .typed = U'\U0000015C'},
    {.dead = U'\U0000005E', .base = U'\U00000055', .typed = U'\U000000DB'},
    {.dead = U'\U0000005E', .base = U'\U00000057', .typed = U'\U00000174'},
    {.dead = U'\U0000005E', .base = U'\U00000059', .typed = U'\U00000176'},
    {.dead = U'\U0000005E', .base = U'\U0000005A', .typed = U'\U00001E90'},
    {.dead = U'\U0000005E', .base = U'\U00000061', .typed = U'\U000000E2'},
    {.dead = U'\U0000005E', .base = U'\U00000063', .typed = U'\U00000109'},
    {.dead = U'\U0000005E', .base = U'\U00000065', .typed = U'\U000000EA'},
    {.dead = U'\U0000005E', .base = U'\U00000067', .typed = U'\U0000011D'},
    {.dead = U'\U0000005E', .base = U'\U00000068', .typed = U'\U00000125'},
    {.dead = U'\U0000005E', .base = U'\U00000069', .typed = U'\U000000EE'},
    {.dead = U'\U0000005E', .base = U'\U0000006A', .typed = U'\U00000135'},
    {.dead = U'\U0000005E', .base = U'\U0000006F', .typed = U'\U000000F4'},
    {.dead = U'\U0000005E', .base = U'\U00000073', .typed = U'\U0000015D'},
    {.dead = U'\U0000005E', .base = U'\U00000075', .typed = U'\U000000FB'},
    {.dead = U'\U0000005E', .base = U'\U00000077', .typed = U'\U00000175'},
    {.dead = U'\U0000005E', .base = U'\U00000079', .typed = U'\U00000177'},
    {.dead = U'\U0000005E', .base = U'\U0000007A', .typed = U'\U00001E91'},
    {.dead = U'\U0000005E', .base = U'\U000000A0', .typed = U'\U00000302'},
    {.dead = U'\U0000005E', .base = U'\U000000C0', .typed = U'\U00001EA6'},
    {.dead = U'\U0000005E', .base = U'\U000000C1', .typed = U'\U00001EA4'},
    {.dead = U'\U0000005E', .base = U'\U000000C3', .typed = U'\U00001EAA'},
    {.dead = U'\U0000005E', .base = U'\U000000C8', .typed = U'\U00001EC0'},
    {.dead = U'\U0000005E', .base = U'\U000000C9', .typed = U'\U00001EBE'},
    {.dead = U'\U0000005E', .base = U'\U000000D2', .typed = U'\U00001ED2'},
    {.dead = U'\U0000005E', .base = U'\U000000D3', .typed = U'\U00001ED0'},
    {.dead = U'\U0000005E', .base = U'\U000000D5', .typed = U'\U00001ED6'},
    {.dead = U'\U0000005E', .base = U'\U000000E0', .typed = U'\U00001EA7'},
    {.dead = U'\U0000005E', .base = U'\U000000E1', .typed = U'\U00001EA5'},
    {.dead = U'\U0000005E', .base = U'\U000000E3', .typed = U'\U00001EAB'},
    {.dead = U'\U0000005E', .base = U'\U000000E8', .typed = U'\U00001EC1'},
    {.dead = U'\U0000005E', .base = U'\U000000E9', .typed = U'\U00001EBF'},
    {.dead = U'\U0000005E', .base = U'\U000000F2', .typed = U'\U00001ED3'},
    {.dead = U'\U0000005E', .base = U'\U000000F3', .typed = U'\U00001ED1'},
    {.dead = U'\U0000005E', .base = U'\U000000F5', .typed = U'\U00001ED7'},
    {.dead = U'\U0000005E', .base = U'\U00001EB8', .typed = U'\U00001EC6'},
    {.dead = U'\U0000005E', .base = U'\U00001EB9', .typed = U'\U00001EC7'},
    {.dead = U'\U0000005E', .base = U'\U00001EBC', .typed = U'\U00001EC4'},
    {.dead = U'\U0000005E', .base = U'\U00001EBD', .typed = U'\U00001EC5'},
    {.dead = U'\U0000005E', .base = U'\U00001ECC', .typed = U'\U00001ED8'},
    {.dead = U'\U0000005E', .base = U'\U00001ECD', .typed = U'\U00001ED9'},
    {.dead = U'\U0000005E', .base = U'\U00002212', .typed = U'\U0000207B'},
    {.dead = U'\U0000005E', .base = U'\U00004E00', .typed = U'\U00003192'},
    {.dead = U'\U0000005E', .base = U'\U00004E01', .typed = U'\U0000319C'},
    {.dead = U'\U0000005E', .base = U'\U00004E09', .typed = U'\U00003194'},
    {.dead = U'\U0000005E', .base = U'\U00004E0A', .typed = U'\U00003196'},
    {.dead = U'\U0000005E', .base = U'\U00004E0B', .typed = U'\U00003198'},
    {.dead = U'\U0000005E', .base = U'\U00004E19', .typed = U'\U0000319B'},
    {.dead = U'\U0000005E', .base = U'\U00004E2D', .typed = U'\U00003197'},
    {.dead = U'\U0000005E', .base = U'\U00004E59', .typed = U'\U0000319A'},
    {.dead = U'\U0000005E', .base = U'\U00004E8C', .typed = U'\U00003193'},
    {.dead = U'\U0000005E', .base = U'\U00004EBA', .typed = U'\U0000319F'},
    {.dead = U'\U0000005E', .base = U'\U000056DB', .typed = U'\U00003195'},
    {.dead = U'\U0000005E', .base = U'\U00005730', .typed = U'\U0000319E'},
    {.dead = U'\U0000005E', .base = U'\U00005929', .typed = U'\U0000319D'},
    {.dead = U'\U0000005E', .base = U'\U00007532', .typed = U'\U00003199'},
    {.dead = U'\U00000060', .base = U'\U00000020', .typed = U'\U00000060'},
    {.dead = U'\U00000060', .base = U'\U00000041', .typed = U'\U000000C0'},
    {.dead = U'\U00000060', .base = U'\U00000045', .typed = U'\U000000C8'},
    {.dead = U'\U00000060', .base = U'\U00000049', .typed = U'\U000000CC'},
    {.dead = U'\U00000060', .base = U'\U0000004E', .typed = U'\U000001F8'},
    {.dead = U'\U00000060', .base = U'\U0000004F', .typed = U'\U000000D2'},
    {.dead = U'\U00000060', .base = U'\U00000055', .typed = U'\U000000D9'},
    {.dead = U'\U00000060', .base = U'\U00000056', .typed = U'\U000001DB'},
    {.dead = U'\U00000060', .base = U'\U00000057', .typed = U'\U00001E80'},
    {.dead = U'\U00000060', .base = U'\U00000059', .typed = U'\U00001EF2'},
    {.dead = U'\U00000060', .base = U'\U00000061', .typed = U'\U000000E0'},
    {.dead = U'\U00000060', .base = U'\U00000065', .typed = U'\U000000E8'},
    {.dead = U'\U00000060', .base = U'\U00000069', .typed = U'\U000000EC'},
    {.dead = U'\U00000060', .base = U'\U0000006E', .typed = U'\U000001F9'},
    {.dead = U'\U00000060', .base = U'\U0000006F', .typed = U'\U000000F2'},
    {.dead = U'\U00000060', .base = U'\U00000075', .typed = U'\U000000F9'},
    {.dead = U'\U00000060', .base = U'\U00000076', .typed = U'\U000001DC'},
    {.dead = U'\U00000060', .base = U'\U00000077', .typed = U'\U00001E81'},
    {.dead = U'\U00000060', .base = U'\U00000079', .typed = U'\U00001EF3'},
    {.dead = U'\U00000060', .base = U'\U000000A0', .typed = U'\U00000300'},
    {.dead = U'\U00000060', .base = U'\U000000C2', .typed = U'\U00001EA6'},
    {.dead = U'\U00000060', .base = U'\U000000CA', .typed = U'\U00001EC0'},
    {.dead = U'\U00000060', .base = U'\U000000D4', .typed = U'\U00001ED2'},
    {.dead = U'\U00000060', .base = U'\U000000DC', .typed = U'\U000001DB'},
    {.dead = U'\U00000060', .base = U'\U000000E2', .typed = U'\U00001EA7'},
    {.dead = U'\U00000060', .base = U'\U000000EA', .typed = U'\U00001EC1'},
    {.dead = U'\U00000060', .base = U'\U000000F4', .typed = U'\U00001ED3'},
    {.dead = U'\U00000060', .base = U'\U000000FC', .typed = U'\U000001DC'},
    {.dead = U'\U00000060', .base = U'\U00000102', .typed = U'\U00001EB0'},
    {.dead = U'\U00000060', .base = U'\U00000103', .typed = U'\U00001EB1'},
    {.dead = U'\U00000060', .base = U'\U00000112', .typed = U'\U00001E14'},
    {.dead = U'\U00000060', .base = U'\U00000113', .typed = U'\U00001E15'},
    {.dead = U'\U00000060', .base = U'\U0000014C', .typed = U'\U00001E50'},
    {.dead = U'\U00000060', .base = U'\U0000014D', .typed = U'\U00001E51'},
    {.dead = U'\U00000060', .base = U'\U000001A0', .typed = U'\U00001EDC'},
    {.dead = U'\U00000060', .base = U'\U000001A1', .typed = U'\U00001EDD'},
    {.dead = U'\U00000060', .base = U'\U000001AF', .typed = U'\U00001EEA'},
    {.dead = U'\U00000060', .base = U'\U000001B0', .typed = U'\U00001EEB'},
    {.dead = U'\U00000060', .base = U'\U00000391', .typed = U'\U00001FBA'},
    {.dead = U'\U00000060', .base = U'\U00000395', .typed = U'\U00001FC8'},
    {.dead = U'\U00000060', .base = U'\U00000397', .typed = U'\U00001FCA'},
    {.dead = U'\U00000060', .base = U'\U00000399', .typed = U'\U00001FDA'},
    {.dead = U'\U00000060', .base = U'\U0000039F', .typed = U'\U00001FF8'},
    {.dead = U'\U00000060', .base = U'\U000003A5', .typed = U'\U00001FEA'},
    {.dead = U'\U00000060', .base = U'\U000003A9', .typed = U'\U00001FFA'},
    {.dead = U'\U00000060', .base = U'\U000003B1', .typed = U'\U00001F70'},
    {.dead = U'\U00000060', .base = U'\U000003B5', .typed = U'\U00001F72'},
    {.dead = U'\U00000060', .base = U'\U000003B7', .typed = U'\U00001F74'},
    {.dead = U'\U00000060', .base = U'\U000003B9', .typed = U'\U00001F76'},
    {.dead = U'\U00000060', .base = U'\U000003BF', .typed = U'\U00001F78'},
    {.dead = U'\U00000060', .base = U'\U000003C5', .typed = U'\U00001F7A'},
    {.dead = U'\U00000060', .base = U'\U000003C9', .typed = U'\U00001F7C'},
    {.dead = U'\U00000060', .base = U'\U00000415', .typed = U'\U00000400'},
    {.dead = U'\U00000060', .base = U'\U00000418', .typed = U'\U0000040D'},
    {.dead = U'\U00000060', .base = U'\U00000435', .typed = U'\U00000450'},
    {.dead = U'\U00000060', .base = U'\U00000438', .typed = U'\U0000045D'},
    {.dead = U'\U0000007E', .base = U'\U00000020', .typed = U'\U0000007E'},
    {.dead = U'\U0000007E', .base = U'\U0000003C', .typed = U'\U00002272'},
    {.dead = U'\U0000007E', .base = U'\U0000003D', .typed = U'\U00002243'},
    {.dead = U'\U0000007E', .base = U'\U0000003E', .typed = U'\U00002273'},
    {.dead = U'\U0000007E', .base = U'\U00000041', .typed = U'\U000000C3'},
    {.dead = U'\U0000007E', .base = U'\U00000045', .typed = U'\U00001EBC'},
    {.dead = U'\U0000007E', .base = U'\U00000049', .typed = U'\U00000128'},
    {.dead = U'\U0000007E', .base = U'\U0000004E', .typed = U'\U000000D1'},
    {.dead = U'\U0000007E', .base = U'\U0000004F', .typed = U'\U000000D5'},
    {.dead = U'\U0000007E', .base = U'\U00000055', .typed = U'\U00000168'},
    {.dead = U'\U0000007E', .base = U'\U00000056', .typed = U'\U00001E7C'},
    {.dead = U'\U0000007E', .base = U'\U00000059', .typed = U'\U00001EF8'},
    {.dead = U'\U0000007E', .base = U'\U00000061', .typed = U'\U000000E3'},
    {.dead = U'\U0000007E', .base = U'\U00000065', .typed = U'\U00001EBD'},
    {.dead = U'\U0000007E', .base = U'\U00000069', .typed = U'\U00000129'},
    {.dead = U'\U0000007E', .base = U'\U0000006E', .typed = U'\U000000F1'},
    {.dead = U'\U0000007E', .base = U'\U0000006F', .typed = U'\U000000F5'},
    {.dead = U'\U0000007E', .base = U'\U00000075', .typed = U'\U00000169'},
    {.dead = U'\U0000007E', .base = U'\U00000076', .typed = U'\U00001E7D'},
    {.dead = U'\U0000007E', .base = U'\U00000079', .typed = U'\U00001EF9'},
    {.dead = U'\U0000007E', .base = U'\U000000A0', .typed = U'\U00000303'},
    {.dead = U'\U0000007E', .base = U'\U000000C2', .typed = U'\U00001EAA'},
    {.dead = U'\U0000007E', .base = U'\U000000CA', .typed = U'\U00001EC4'},
    {.dead = U'\U0000007E', .base = U'\U000000D3', .typed = U'\U00001E4C'},
    {.dead = U'\U0000007E', .base = U'\U000000D4', .typed = U'\U00001ED6'},
    {.dead = U'\U0000007E', .base = U'\U000000D6', .typed = U'\U00001E4E'},
    {.dead = U'\U0000007E', .base = U'\U000000DA', .typed = U'\U00001E78'},
    {.dead = U'\U0000007E', .base = U'\U000000E2', .typed = U'\U00001EAB'},
    {.dead = U'\U0000007E', .base = U'\U000000EA', .typed = U'\U00001EC5'},
    {.dead = U'\U0000007E', .base = U'\U000000F3', .typed = U'\U00001E4D'},
    {.dead = U'\U0000007E', .base = U'\U000000F4', .typed = U'\U00001ED7'},
    {.dead = U'\U0000007E', .base = U'\U000000F6', .typed = U'\U00001E4F'},
    {.dead = U'\U0000007E', .base = U'\U000000FA', .typed = U'\U00001E79'},
    {.dead = U'\U0000007E', .base = U'\U00000102', .typed = U'\U00001EB4'},
    {.dead = U'\U0000007E', .base = U'\U00000103', .typed = U'\U00001EB5'},
    {.dead = U'\U0000007E', .base = U'\U000001A0', .typed = U'\U00001EE0'},
    {.dead = U'\U0000007E', .base = U'\U000001A1', .typed = U'\U00001EE1'},
    {.dead = U'\U0000007E', .base = U'\U000001AF', .typed = U'\U00001EEE'},
    {.dead = U'\U0000007E', .base = U'\U000001B0', .typed = U'\U00001EEF'},
    {.dead = U'\U0000007E', .base = U'\U000003B1', .typed = U'\U00001FB6'},
    {.dead = U'\U0000007E', .base = U'\U000003B7', .typed = U'\U00001FC6'},
    {.dead = U'\U0000007E', .base = U'\U000003B9', .typed = U'\U00001FD6'},
    {.dead = U'\U0000007E', .base = U'\U000003C5', .typed = U'\U00001FE6'},
    {.dead = U'\U0000007E', .base = U'\U000003C9', .typed = U'\U00001FF6'},
    {.dead = U'\U000000A8', .base = U'\U00000020', .typed = U'\U00000022'},
    {.dead = U'\U000000A8', .base = U'\U00000027', .typed = U'\U00000344'},
    {.dead = U'\U000000A8', .base = U'\U00000041', .typed = U'\U000000C4'},
    {.dead = U'\U000000A8', .base = U'\U00000045', .typed = U'\U000000CB'},
    {.dead = U'\U000000A8', .base = U'\U00000048', .typed = U'\U00001E26'},
    {.dead = U'\U000000A8', .base = U'\U00000049', .typed = U'\U000000CF'},
    {.dead = U'\U000000A8', .base = U'\U0000004F', .typed = U'\U000000D6'},
    {.dead = U'\U000000A8', .base = U'\U00000055', .typed = U'\U000000DC'},
    {.dead = U'\U000000A8', .base = U'\U00000057', .typed = U'\U00001E84'},
    {.dead = U'\U000000A8', .base = U'\U00000058', .typed = U'\U00001E8C'},
    {.dead = U'\U000000A8', .base = U'\U00000059', .typed = U'\U00000178'},
    {.dead = U'\U000000A8', .base = U'\U00000061', .typed = U'\U000000E4'},
    {.dead = U'\U000000A8', .base = U'\U00000065', .typed = U'\U000000EB'},
    {.dead = U'\U000000A8', .base = U'\U00000068', .typed = U'\U00001E27'},
    {.dead = U'\U000000A8', .base = U'\U00000069', .typed = U'\U000000EF'},
    {.dead = U'\U000000A8', .base = U'\U0000006F', .typed = U'\U000000F6'},
    {.dead = U'\U000000A8', .base = U'\U00000074', .typed = U'\U00001E97'},
    {.dead = U'\U000000A8', .base = U'\U00000075', .typed = U'\U000000FC'},
    {.dead = U'\U000000A8', .base = U'\U00000077', .typed = U'\U00001E85'},
    {.dead = U'\U000000A8', .base = U'\U00000078', .typed = U'\U00001E8D'},
    {.dead = U'\U000000A8', .base = U'\U00000079', .typed = U'\U000000FF'},
    {.dead = U'\U000000A8', .base = U'\U000000A0', .typed = U'\U00000308'},
    {.dead = U'\U000000A8', .base = U'\U000000B4', .typed = U'\U00000344'},
    {.dead = U'\U000000A8', .base = U'\U000000CD', .typed = U'\U00001E2E'},
    {.dead = U'\U000000A8', .base = U'\U000000D5', .typed = U'\U00001E4E'},
    {.dead = U'\U000000A8', .base = U'\U000000D9', .typed = U'\U000001DB'},
    {.dead = U'\U000000A8', .base = U'\U000000DA', .typed = U'\U000001D7'},
    {.dead = U'\U000000A8', .base = U'\U000000ED', .typed = U'\U00001E2F'},
    {.dead = U'\U000000A8', .base = U'\U000000F5', .typed = U'\U00001E4F'},
    {.dead = U'\U000000A8', .base = U'\U000000F9', .typed = U'\U000001DC'},
    {.dead = U'\U000000A8', .base = U'\U000000FA', .typed = U'\U000001D8'},
    {.dead = U'\U000000A8', .base = U'\U0000016A', .typed = U'\U00001E7A'},
    {.dead = U'\U000000A8', .base = U'\U0000016B', .typed = U'\U00001E7B'},
    {.dead = U'\U000000A8', .base = U'\U00000399', .typed = U'\U000003AA'},
    {.dead = U'\U000000A8', .base = U'\U000003A5', .typed = U'\U000003AB'},
    {.dead = U'\U000000A8', .base = U'\U000003B9', .typed = U'\U000003CA'},
    {.dead = U'\U000000A8', .base = U'\U000003C5', .typed = U'\U000003CB'},
    {.dead = U'\U000000A8', .base = U'\U00000406', .typed = U'\U00000407'},
    {.dead = U'\U000000A8', .base = U'\U00000410', .typed = U'\U000004D2'},
    {.dead = U'\U000000A8', .base = U'\U00000415', .typed = U'\U00000401'},
    {.dead = U'\U000000A8', .base = U'\U00000416', .typed = U'\U000004DC'},
    {.dead = U'\U000000A8', .base = U'\U00000417', .typed = U'\U000004DE'},
    {.dead = U'\U000000A8', .base = U'\U00000418', .typed = U'\U000004E4'},
    {.dead = U'\U000000A8', .base = U'\U0000041E', .typed = U'\U000004E6'},
    {.dead = U'\U000000A8', .base = U'\U00000423', .typed = U'\U000004F0'},
    {.dead = U'\U000000A8', .base = U'\U00000427', .typed = U'\U000004F4'},
    {.dead = U'\U000000A8', .base = U'\U0000042B', .typed = U'\U000004F8'},
    {.dead = U'\U000000A8', .base = U'\U0000042D', .typed = U'\U000004EC'},
    {.dead = U'\U000000A8', .base = U'\U00000430', .typed = U'\U000004D3'},
    {.dead = U'\U000000A8', .base = U'\U00000435', .typed = U'\U00000451'},
    {.dead = U'\U000000A8', .base = U'\U00000436', .typed = U'\U000004DD'},
    {.dead = U'\U000000A8', .base = U'\U00000437', .typed = U'\U000004DF'},
    {.dead = U'\U000000A8', .base = U'\U00000438', .typed = U'\U000004E5'},
    {.dead = U'\U000000A8', .base = U'\U0000043E', .typed = U'\U000004E7'},
    {.dead = U'\U000000A8', .base = U'\U00000443', .typed = U'\U000004F1'},
    {.dead = U'\U000000A8', .base = U'\U00000447', .typed = U'\U000004F5'},
    {.dead = U'\U000000A8', .base = U'\U0000044B', .typed = U'\U000004F9'},
    {.dead = U'\U000000A8', .base = U'\U0000044D', .typed = U'\U000004ED'},
    {.dead = U'\U000000A8', .base = U'\U00000456', .typed = U'\U00000457'},
    {.dead = U'\U000000A8', .base = U'\U000004D8', .typed = U'\U000004DA'},
    {.dead = U'\U000000A8', .base = U'\U000004D9', .typed = U'\U000004DB'},
    {.dead = U'\U000000A8', .base = U'\U000004E8', .typed = U'\U000004EA'},
    {.dead = U'\U000000A8', .base = U'\U000004E9', .typed = U'\U000004EB'},
    {.dead = U'\U000000AF', .base = U'\U00000020', .typed = U'\U000000AF'},
    {.dead = U'\U000000AF', .base = U'\U00000041', .typed = U'\U00000100'},
    {.dead = U'\U000000AF', .base = U'\U00000045', .typed = U'\U00000112'},
    {.dead = U'\U000000AF', .base = U'\U00000047', .typed = U'\U00001E20'},
    {.dead = U'\U000000AF', .base = U'\U00000049', .typed = U'\U0000012A'},
    {.dead = U'\U000000AF', .base = U'\U0000004F', .typed = U'\U0000014C'},
    {.dead = U'\U000000AF', .base = U'\U00000055', .typed = U'\U0000016A'},
    {.dead = U'\U000000AF', .base = U'\U00000056', .typed = U'\U000001D5'},
    {.dead = U'\U000000AF', .base = U'\U00000059', .typed = U'\U00000232'},
    {.dead = U'\U000000AF', .base = U'\U00000061', .typed = U'\U00000101'},
    {.dead = U'\U000000AF', .base = U'\U00000065', .typed = U'\U00000113'},
    {.dead = U'\U000000AF', .base = U'\U00000067', .typed = U'\U00001E21'},
    {.dead = U'\U000000AF', .base = U'\U00000069', .typed = U'\U0000012B'},
    {.dead = U'\U000000AF', .base = U'\U0000006F', .typed = U'\U0000014D'},
    {.dead = U'\U000000AF', .base = U'\U00000075', .typed = U'\U0000016B'},
    {.dead = U'\U000000AF', .base = U'\U00000076', .typed = U'\U000001D6'},
    {.dead = U'\U000000AF', .base = U'\U00000079', .typed = U'\U00000233'},
    {.dead = U'\U000000AF', .base = U'\U000000A0', .typed = U'\U00000304'},
    {.dead = U'\U000000AF', .base = U'\U000000C4', .typed = U'\U000001DE'},
    {.dead = U'\U000000AF', .base = U'\U000000C6', .typed = U'\U000001E2'},
    {.dead = U'\U000000AF', .base = U'\U000000C8', .typed = U'\U00001E14'},
    {.dead = U'\U000000AF', .base = U'\U000000C9', .typed = U'\U00001E16'},
    {.dead = U'\U000000AF', .base = U'\U000000D2', .typed = U'\U00001E50'},
    {.dead = U'\U000000AF', .base = U'\U000000D3', .typed = U'\U00001E52'},
    {.dead = U'\U000000AF', .base = U'\U000000D5', .typed = U'\U0000022C'},
    {.dead = U'\U000000AF', .base = U'\U000000D6', .typed = U'\U0000022A'},
    {.dead = U'\U000000AF', .base = U'\U000000DC', .typed = U'\U000001D5'},
    {.dead = U'\U000000AF', .base = U'\U000000E4', .typed = U'\U000001DF'},
    {.dead = U'\U000000AF', .base = U'\U000000E6', .typed = U'\U000001E3'},
    {.dead = U'\U000000AF', .base = U'\U000000E8', .typed = U'\U00001E15'},
    {.dead = U'\U000000AF', .base = U'\U000000E9', .typed = U'\U00001E17'},
    {.dead = U'\U000000AF', .base = U'\U000000F2', .typed = U'\U00001E51'},
    {.dead = U'\U000000AF', .base = U'\U000000F3', .typed = U'\U00001E53'},
    {.dead = U'\U000000AF', .base = U'\U000000F5', .typed = U'\U0000022D'},
    {.dead = U'\U000000AF', .base = U'\U000000F6', .typed = U'\U0000022B'},
    {.dead = U'\U000000AF', .base = U'\U000000FC', .typed = U'\U000001D6'},
    {.dead = U'\U000000AF', .base = U'\U00000226', .typed = U'\U000001E0'},
    {.dead = U'\U000000AF', .base = U'\U00000227', .typed = U'\U000001E1'},
    {.dead = U'\U000000AF', .base = U'\U00000391', .typed = U'\U00001FB9'},
    {.dead = U'\U000000AF', .base = U'\U00000399', .typed = U'\U00001FD9'},
    {.dead = U'\U000000AF', .base = U'\U000003A5', .typed = U'\U00001FE9'},
    {.dead = U'\U000000AF', .base = U'\U000003B1', .typed = U'\U00001FB1'},
    {.dead = U'\U000000AF', .base = U'\U000003B9', .typed = U'\U00001FD1'},
    {.dead = U'\U000000AF', .base = U'\U000003C5', .typed = U'\U00001FE1'},
    {.dead = U'\U000000AF', .base = U'\U00000418', .typed = U'\U000004E2'},
    {.dead = U'\U000000AF', .base = U'\U00000423', .typed = U'\U000004EE'},
    {.dead = U'\U000000AF', .base = U'\U00000438', .typed = U'\U000004E3'},
    {.dead = U'\U000000AF', .base = U'\U00000443', .typed = U'\U000004EF'},
    {.dead = U'\U000000AF', .base = U'\U00001E36', .typed = U'\U00001E38'},
    {.dead = U'\U000000AF', .base = U'\U00001E37', .typed = U'\U00001E39'},
    {.dead = U'\U000000AF', .base = U'\U00001E5A', .typed = U'\U00001E5C'},
    {.dead = U'\U000000AF', .base = U'\U00001E5B', .typed = U'\U00001E5D'},
    {.dead = U'\U000000B0', .base = U'\U00000020', .typed = U'\U000000B0'},
    {.dead = U'\U000000B0', .base = U'\U00000041', .typed = U'\U000000C5'},
    {.dead = U'\U000000B0', .base = U'\U00000055', .typed = U'\U0000016E'},
    {.dead = U'\U000000B0', .base = U'\U00000061', .typed = U'\U000000E5'},
    {.dead = U'\U000000B0', .base = U'\U00000075', .typed = U'\U0000016F'},
    {.dead = U'\U000000B0', .base = U'\U00000077', .typed = U'\U00001E98'},
    {.dead = U'\U000000B0', .base = U'\U00000079', .typed = U'\U00001E99'},
    {.dead = U'\U000000B0', .base = U'\U000000A0', .typed = U'\U0000030A'},
    {.dead = U'\U000000B0', .base = U'\U000000C1', .typed = U'\U000001FA'},
    {.dead = U'\U000000B0', .base = U'\U000000E1', .typed = U'\U000001FB'},
    {.dead = U'\U000000B4', .base = U'\U00000020', .typed = U'\U00000027'},
    {.dead = U'\U000000B4', .base = U'\U00000041', .typed = U'\U000000C1'},
    {.dead = U'\U000000B4', .base = U'\U00000043', .typed = U'\U00000106'},
    {.dead = U'\U000000B4', .base = U'\U00000045', .typed = U'\U000000C9'},
    {.dead = U'\U000000B4', .base = U'\U00000047', .typed = U'\U000001F4'},
    {.dead = U'\U000000B4', .base = U'\U00000049', .typed = U'\U000000CD'},
    {.dead = U'\U000000B4', .base = U'\U0000004B', .typed = U'\U00001E30'},
    {.dead = U'\U000000B4', .base = U'\U0000004C', .typed = U'\U00000139'},
    {.dead = U'\U000000B4', .base = U'\U0000004D', .typed = U'\U00001E3E'},
    {.dead = U'\U000000B4', .base = U'\U0000004E', .typed = U'\U00000143'},
    {.dead = U'\U000000B4', .base = U'\U0000004F', .typed = U'\U000000D3'},
    {.dead = U'\U000000B4', .base = U'\U00000050', .typed = U'\U00001E54'},
    {.dead = U'\U000000B4', .base = U'\U00000052', .typed = U'\U00000154'},
    {.dead = U'\U000000B4', .base = U'\U00000053', .typed = U'\U0000015A'},
    {.dead = U'\U000000B4', .base = U'\U00000055', .typed = U'\U000000DA'},
    {.dead = U'\U000000B4', .base = U'\U00000056', .typed = U'\U000001D7'},
    {.dead = U'\U000000B4', .base = U'\U00000057', .typed = U'\U00001E82'},
    {.dead = U'\U000000B4', .base = U'\U00000059', .typed = U'\U000000DD'},
    {.dead = U'\U000000B4', .base = U'\U0000005A', .typed = U'\U00000179'},
    {.dead = U'\U000000B4', .base = U'\U00000061', .typed = U'\U000000E1'},
    {.dead = U'\U000000B4', .base = U'\U00000063', .typed = U'\U00000107'},
    {.dead = U'\U000000B4', .base = U'\U00000065', .typed = U'\U000000E9'},
    {.dead = U'\U000000B4', .base = U'\U00000067', .typed = U'\U000001F5'},
    {.dead = U'\U000000B4', .base = U'\U00000069', .typed = U'\U000000ED'},
    {.dead = U'\U000000B4', .base = U'\U0000006B', .typed = U'\U00001E31'},
    {.dead = U'\U000000B4', .base = U'\U0000006C', .typed = U'\U0000013A'},
    {.dead = U'\U000000B4', .base = U'\U0000006D', .typed = U'\U00001E3F'},
    {.dead = U'\U000000B4', .base = U'\U0000006E', .typed = U'\U00000144'},
    {.dead = U'\U000000B4', .base = U'\U0000006F', .typed = U'\U000000F3'},
    {.dead = U'\U000000B4', .base = U'\U00000070', .typed = U'\U00001E55'},
    {.dead = U'\U000000B4', .base = U'\U00000072', .typed = U'\U00000155'},
    {.dead = U'\U000000B4', .base = U'\U00000073', .typed = U'\U0000015B'},
    {.dead = U'\U000000B4', .base = U'\U00000075', .typed = U'\U000000FA'},
    {.dead = U'\U000000B4', .base = U'\U00000076', .typed = U'\U000001D8'},
    {.dead = U'\U000000B4', .base = U'\U00000077', .typed = U'\U00001E83'},
    {.dead = U'\U000000B4', .base = U'\U00000079', .typed = U'\U000000FD'},
    {.dead = U'\U000000B4', .base = U'\U0000007A', .typed = U'\U0000017A'},
    {.dead = U'\U000000B4', .base = U'\U000000A0', .typed = U'\U00000301'},
    {.dead = U'\U000000B4', .base = U'\U000000C2', .typed = U'\U00001EA4'},
    {.dead = U'\U000000B4', .base = U'\U000000C5', .typed = U'\U000001FA'},
    {.dead = U'\U000000B4', .base = U'\U000000C6', .typed = U'\U000001FC'},
    {.dead = U'\U000000B4', .base = U'\U000000C7', .typed = U'\U00001E08'},
    {.dead = U'\U000000B4', .base = U'\U000000CA', .typed = U'\U00001EBE'},
    {.dead = U'\U000000B4', .base = U'\U000000CF', .typed = U'\U00001E2E'},
    {.dead = U'\U000000B4', .base = U'\U000000D4', .typed = U'\U00001ED0'},
    {.dead = U'\U000000B4', .base = U'\U000000D5', .typed = U'\U00001E4C'},
    {.dead = U'\U000000B4', .base = U'\U000000D8', .typed = U'\U000001FE'},
    {.dead = U'\U000000B4', .base = U'\U000000DC', .typed = U'\U000001D7'},
    {.dead = U'\U000000B4', .base = U'\U000000E2', .typed = U'\U00001EA5'},
    {.dead = U'\U000000B4', .base = U'\U000000E5', .typed = U'\U000001FB'},
    {.dead = U'\U000000B4', .base = U'\U000000E6', .typed = U'\U000001FD'},
    {.dead = U'\U000000B4', .base = U'\U000000E7', .typed = U'\U00001E09'},
    {.dead = U'\U000000B4', .base = U'\U000000EA', .typed = U'\U00001EBF'},
    {.dead = U'\U000000B4', .base = U'\U000000EF', .typed = U'\U00001E2F'},
    {.dead = U'\U000000B4', .base = U'\U000000F4', .typed = U'\U00001ED1'},
    {.dead = U'\U000000B4', .base = U'\U000000F5', .typed = U'\U00001E4D'},
    {.dead = U'\U000000B4', .base = U'\U000000F8', .typed = U'\U000001FF'},
    {.dead = U'\U000000B4', .base = U'\U000000FC', .typed = U'\U000001D8'},
    {.dead = U'\U000000B4', .base = U'\U00000102', .typed = U'\U00001EAE'},
    {.dead = U'\U000000B4', .base = U'\U00000103', .typed = U'\U00001EAF'},
    {.dead = U'\U000000B4', .base = U'\U00000112', .typed = U'\U00001E16'},
    {.dead = U'\U000000B4', .base = U'\U00000113', .typed = U'\U00001E17'},
    {.dead = U'\U000000B4', .base = U'\U0000014C', .typed = U'\U00001E52'},
    {.dead = U'\U000000B4', .base = U'\U0000014D', .typed = U'\U00001E53'},
    {.dead = U'\U000000B4', .base = U'\U00000168', .typed = U'\U00001E78'},
    {.dead = U'\U000000B4', .base = U'\U00000169', .typed = U'\U00001E79'},
    {.dead = U'\U000000B4', .base = U'\U000001A0', .typed = U'\U00001EDA'},
    {.dead = U'\U000000B4', .base = U'\U000001A1', .typed = U'\U00001EDB'},
    {.dead = U'\U000000B4', .base = U'\U000001AF', .typed = U'\U00001EE8'},
    {.dead = U'\U000000B4', .base = U'\U000001B0', .typed = U'\U00001EE9'},
    {.dead = U'\U000000B4', .base = U'\U00000391', .typed = U'\U00000386'},
    {.dead = U'\U000000B4', .base = U'\U00000395', .typed = U'\U00000388'},
    {.dead = U'\U000000B4', .base = U'\U00000397', .typed = U'\U00000389'},
    {.dead = U'\U000000B4', .base = U'\U00000399', .typed = U'\U0000038A'},
    {.dead = U'\U000000B4', .base = U'\U0000039F', .typed = U'\U0000038C'},
    {.dead = U'\U000000B4', .base = U'\U000003A5', .typed = U'\U0000038E'},
    {.dead = U'\U000000B4', .base = U'\U000003A9', .typed = U'\U0000038F'},
    {.dead = U'\U000000B4', .base = U'\U000003B1', .typed = U'\U000003AC'},
    {.dead = U'\U000000B4', .base = U'\U000003B5', .typed = U'\U000003AD'},
    {.dead = U'\U000000B4', .base = U'\U000003B7', .typed = U'\U000003AE'},
    {.dead = U'\U000000B4', .base = U'\U000003B9', .typed = U'\U000003AF'},
    {.dead = U'\U000000B4', .base = U'\U000003BF', .typed = U'\U000003CC'},
    {.dead = U'\U000000B4', .base = U'\U000003C5', .typed = U'\U000003CD'},
    {.dead = U'\U000000B4', .base = U'\U000003C9', .typed = U'\U000003CE'},
    {.dead = U'\U000000B4', .base = U'\U00000413', .typed = U'\U00000403'},
    {.dead = U'\U000000B4', .base = U'\U0000041A', .typed = U'\U0000040C'},
    {.dead = U'\U000000B4', .base = U'\U00000433', .typed = U'\U00000453'},
    {.dead = U'\U000000B4', .base = U'\U0000043A', .typed = U'\U0000045C'},
    {.dead = U'\U000000B8', .base = U'\U00000020', .typed = U'\U000000B8'},
    {.dead = U'\U000000B8', .base = U'\U00000043', .typed = U'\U000000C7'},
    {.dead = U'\U000000B8', .base = U'\U00000044', .typed = U'\U00001E10'},
    {.dead = U'\U000000B8', .base = U'\U00000045', .typed = U'\U00000228'},
    {.dead = U'\U000000B8', .base = U'\U00000047', .typed = U'\U00000122'},
    {.dead = U'\U000000B8', .base = U'\U00000048', .typed = U'\U00001E28'},
    {.dead = U'\U000000B8', .base = U'\U0000004B', .typed = U'\U00000136'},
    {.dead = U'\U000000B8', .base = U'\U0000004C', .typed = U'\U0000013B'},
    {.dead = U'\U000000B8', .base = U'\U0000004E', .typed = U'\U00000145'},
    {.dead = U'\U000000B8', .base = U'\U00000052', .typed = U'\U00000156'},
    {.dead = U'\U000000B8', .base = U'\U00000053', .typed = U'\U0000015E'},
    {.dead = U'\U000000B8', .base = U'\U00000054', .typed = U'\U00000162'},
    {.dead = U'\U000000B8', .base = U'\U00000063', .typed = U'\U000000E7'},
    {.dead = U'\U000000B8', .base = U'\U00000064', .typed = U'\U00001E11'},
    {.dead = U'\U000000B8', .base = U'\U00000065', .typed = U'\U00000229'},
    {.dead = U'\U000000B8', .base = U'\U00000067', .typed = U'\U00000123'},
    {.dead = U'\U000000B8', .base = U'\U00000068', .typed = U'\U00001E29'},
    {.dead = U'\U000000B8', .base = U'\U0000006B', .typed = U'\U00000137'},
    {.dead = U'\U000000B8', .base = U'\U0000006C', .typed = U'\U0000013C'},
    {.dead = U'\U000000B8', .base = U'\U0000006E', .typed = U'\U00000146'},
    {.dead = U'\U000000B8', .base = U'\U00000072', .typed = U'\U00000157'},
    {.dead = U'\U000000B8', .base = U'\U00000073', .typed = U'\U0000015F'},
    {.dead = U'\U000000B8', .base = U'\U00000074', .typed = U'\U00000163'},
    {.dead = U'\U000000B8', .base = U'\U000000A0', .typed = U'\U00000327'},
    {.dead = U'\U000000B8', .base = U'\U00000106', .typed = U'\U00001E08'},
    {.dead = U'\U000000B8', .base = U'\U00000107', .typed = U'\U00001E09'},
    {.dead = U'\U000000B8', .base = U'\U00000114', .typed = U'\U00001E1C'},
    {.dead = U'\U000000B8', .base = U'\U00000115', .typed = U'\U00001E1D'},
    {.dead = U'\U000002C7', .base = U'\U00000020', .typed = U'\U000002C7'},
    {.dead = U'\U000002C7', .base = U'\U00000028', .typed = U'\U0000208D'},
    {.dead = U'\U000002C7', .base = U'\U00000029', .typed = U'\U0000208E'},
    {.dead = U'\U000002C7', .base = U'\U0000002B', .typed = U'\U0000208A'},
    {.dead = U'\U000002C7', .base = U'\U0000002D', .typed = U'\U0000208B'},
    {.dead = U'\U000002C7', .base = U'\U00000030', .typed = U'\U00002080'},
    {.dead = U'\U000002C7', .base = U'\U00000031', .typed = U'\U00002081'},
    {.dead = U'\U000002C7', .base = U'\U00000032', .typed = U'\U00002082'},
    {.dead = U'\U000002C7', .base = U'\U00000033', .typed = U'\U00002083'},
    {.dead = U'\U000002C7', .base = U'\U00000034', .typed = U'\U00002084'},
    {.dead = U'\U000002C7', .base = U'\U00000035', .typed = U'\U00002085'},
    {.dead = U'\U000002C7', .base = U'\U00000036', .typed = U'\U00002086'},
    {.dead = U'\U000002C7', .base = U'\U00000037', .typed = U'\U00002087'},
    {.dead = U'\U000002C7', .base = U'\U00000038', .typed = U'\U00002088'},
    {.dead = U'\U000002C7', .base = U'\U00000039', .typed = U'\U00002089'},
    {.dead = U'\U000002C7', .base = U'\U0000003D', .typed = U'\U0000208C'},
    {.dead = U'\U000002C7', .base = U'\U00000041', .typed = U'\U000001CD'},
    {.dead = U'\U000002C7', .base = U'\U00000043', .typed = U'\U0000010C'},
    {.dead = U'\U000002C7', .base = U'\U00000044', .typed = U'\U0000010E'},
    {.dead = U'\U000002C7', .base = U'\U00000045', .typed = U'\U0000011A'},
    {.dead = U'\U000002C7', .base = U'\U00000047', .typed = U'\U000001E6'},
    {.dead = U'\U000002C7', .base = U'\U00000048', .typed = U'\U0000021E'},
    {.dead = U'\U000002C7', .base = U'\U00000049', .typed = U'\U000001CF'},
    {.dead = U'\U000002C7', .base = U'\U0000004B', .typed = U'\U000001E8'},
    {.dead = U'\U000002C7', .base = U'\U0000004C', .typed = U'\U0000013D'},
    {.dead = U'\U000002C7', .base = U'\U0000004E', .typed = U'\U00000147'},
    {.dead = U'\U000002C7', .base = U'\U0000004F', .typed = U'\U000001D1'},
    {.dead = U'\U000002C7', .base = U'\U00000052', .typed = U'\U00000158'},
    {.dead = U'\U000002C7', .base = U'\U00000053', .typed = U'\U00000160'},
    {.dead = U'\U000002C7', .base = U'\U00000054', .typed = U'\U00000164'},
    {.dead = U'\U000002C7', .base = U'\U00000055', .typed = U'\U000001D3'},
    {.dead = U'\U000002C7', .base = U'\U00000056', .typed = U'\U000001D9'},
    {.dead = U'\U000002C7', .base = U'\U0000005A', .typed = U'\U0000017D'},
    {.dead = U'\U000002C7', .base = U'\U00000061', .typed = U'\U000001CE'},
    {.dead = U'\U000002C7', .base = U'\U00000063', .typed = U'\U0000010D'},
    {.dead = U'\U000002C7', .base = U'\U00000064', .typed = U'\U0000010F'},
    {.dead = U'\U000002C7', .base = U'\U00000065', .typed = U'\U0000011B'},
    {.dead = U'\U000002C7', .base = U'\U00000067', .typed = U'\U000001E7'},
    {.dead = U'\U000002C7', .base = U'\U00000068', .typed = U'\U0000021F'},
    {.dead = U'\U000002C7', .base = U'\U00000069', .typed = U'\U000001D0'},
    {.dead = U'\U000002C7', .base = U'\U0000006A', .typed = U'\U000001F0'},
    {.dead = U'\U000002C7', .base = U'\U0000006B', .typed = U'\U000001E9'},
    {.dead = U'\U000002C7', .base = U'\U0000006C', .typed = U'\U0000013E'},
    {.dead = U'\U000002C7', .base = U'\U0000006E', .typed = U'\U00000148'},
    {.dead = U'\U000002C7', .base = U'\U0000006F', .typed = U'\U000001D2'},
    {.dead = U'\U000002C7', .base = U'\U00000072', .typed = U'\U00000159'},
    {.dead = U'\U000002C7', .base = U'\U00000073', .typed = U'\U00000161'},
    {.dead = U'\U000002C7', .base = U'\U00000074', .typed = U'\U00000165'},
    {.dead = U'\U000002C7', .base = U'\U00000075', .typed = U'\U000001D4'},
    {.dead = U'\U000002C7', .base = U'\U00000076', .typed = U'\U000001DA'},
    {.dead = U'\U000002C7', .base = U'\U0000007A', .typed = U'\U0000017E'},
    {.dead = U'\U000002C7', .base = U'\U000000A0', .typed = U'\U0000030C'},
    {.dead = U'\U000002C7', .base = U'\U000000DC', .typed = U'\U000001D9'},
    {.dead = U'\U000002C7', .base = U'\U000000FC', .typed = U'\U000001DA'},
    {.dead = U'\U000002C7', .base = U'\U000001B7', .typed = U'\U000001EE'},
    {.dead = U'\U000002C7', .base = U'\U000001F2', .typed = U'\U000001C5'},
    {.dead = U'\U000002C7', .base = U'\U00000292', .typed = U'\U000001EF'},
    {.dead = U'\U000002D8', .base = U'\U00000020', .typed = U'\U000002D8'},
    {.dead = U'\U000002D8', .base = U'\U00000041', .typed = U'\U00000102'},
    {.dead = U'\U000002D8', .base = U'\U00000045', .typed = U'\U00000114'},
    {.dead = U'\U000002D8', .base = U'\U00000047', .typed = U'\U0000011E'},
    {.dead = U'\U000002D8', .base = U'\U00000049', .typed = U'\U0000012C'},
    {.dead = U'\U000002D8', .base = U'\U0000004F', .typed = U'\U0000014E'},
    {.dead = U'\U000002D8', .base = U'\U00000055', .typed = U'\U0000016C'},
    {.dead = U'\U000002D8', .base = U'\U00000061', .typed = U'\U00000103'},
    {.dead = U'\U000002D8', .base = U'\U00000065', .typed = U'\U00000115'},
    {.dead = U'\U000002D8', .base = U'\U00000067', .typed = U'\U0000011F'},
    {.dead = U'\U000002D8', .base = U'\U00000069', .typed = U'\U0000012D'},
    {.dead = U'\U000002D8', .base = U'\U0000006F', .typed = U'\U0000014F'},
    {.dead = U'\U000002D8', .base = U'\U00000075', .typed = U'\U0000016D'},
    {.dead = U'\U000002D8', .base = U'\U000000A0', .typed = U'\U00000306'},
    {.dead = U'\U000002D8', .base = U'\U000000C0', .typed = U'\U00001EB0'},
    {.dead = U'\U000002D8', .base = U'\U000000C1', .typed = U'\U00001EAE'},
    {.dead = U'\U000002D8', .base = U'\U000000C3', .typed = U'\U00001EB4'},
    {.dead = U'\U000002D8', .base = U'\U000000E0', .typed = U'\U00001EB1'},
    {.dead = U'\U000002D8', .base = U'\U000000E1', .typed = U'\U00001EAF'},
    {.dead = U'\U000002D8', .base = U'\U000000E3', .typed = U'\U00001EB5'},
    {.dead = U'\U000002D8', .base = U'\U00000391', .typed = U'\U00001FB8'},
    {.dead = U'\U000002D8', .base = U'\U00000399', .typed = U'\U00001FD8'},
    {.dead = U'\U000002D8', .base = U'\U000003A5', .typed = U'\U00001FE8'},
    {.dead = U'\U000002D8', .base = U'\U000003B1', .typed = U'\U00001FB0'},
    {.dead = U'\U000002D8', .base = U'\U000003B9', .typed = U'\U00001FD0'},
    {.dead = U'\U000002D8', .base = U'\U000003C5', .typed = U'\U00001FE0'},
    {.dead = U'\U000002D8', .base = U'\U00000410', .typed = U'\U000004D0'},
    {.dead = U'\U000002D8', .base = U'\U00000415', .typed = U'\U000004D6'},
    {.dead = U'\U000002D8', .base = U'\U00000416', .typed = U'\U000004C1'},
    {.dead = U'\U000002D8', .base = U'\U00000418', .typed = U'\U00000419'},
    {.dead = U'\U000002D8', .base = U'\U00000423', .typed = U'\U0000040E'},
    {.dead = U'\U000002D8', .base = U'\U00000430', .typed = U'\U000004D1'},
    {.dead = U'\U000002D8', .base = U'\U00000435', .typed = U'\U000004D7'},
    {.dead = U'\U000002D8', .base = U'\U00000436', .typed = U'\U000004C2'},
    {.dead = U'\U000002D8', .base = U'\U00000438', .typed = U'\U00000439'},
    {.dead = U'\U000002D8', .base = U'\U00000443', .typed = U'\U0000045E'},
    {.dead = U'\U000002D9', .base = U'\U00000020', .typed = U'\U000002D9'},
    {.dead = U'\U000002D9', .base = U'\U00000041', .typed = U'\U00000226'},
    {.dead = U'\U000002D9', .base = U'\U00000042', .typed = U'\U00001E02'},
    {.dead = U'\U000002D9', .base = U'\U00000043', .typed = U'\U0000010A'},
    {.dead = U'\U000002D9', .base = U'\U00000044', .typed = U'\U00001E0A'},
    {.dead = U'\U000002D9', .base = U'\U00000045', .typed = U'\U00000116'},
    {.dead = U'\U000002D9', .base = U'\U00000046', .typed = U'\U00001E1E'},
    {.dead = U'\U000002D9', .base = U'\U00000047', .typed = U'\U00000120'},
    {.dead = U'\U000002D9', .base = U'\U00000048', .typed = U'\U00001E22'},
    {.dead = U'\U000002D9', .base = U'\U00000049', .typed = U'\U00000130'},
    {.dead = U'\U000002D9', .base = U'\U0000004C', .typed = U'\U0000013F'},
    {.dead = U'\U000002D9', .base = U'\U0000004D', .typed = U'\U00001E40'},
    {.dead = U'\U000002D9', .base = U'\U0000004E', .typed = U'\U00001E44'},
    {.dead = U'\U000002D9', .base = U'\U0000004F', .typed = U'\U0000022E'},
    {.dead = U'\U000002D9', .base = U'\U00000050', .typed = U'\U00001E56'},
    {.dead = U'\U000002D9', .base = U'\U00000052', .typed = U'\U00001E58'},
    {.dead = U'\U000002D9', .base = U'\U00000053', .typed = U'\U00001E60'},
    {.dead = U'\U000002D9', .base = U'\U00000054', .typed = U'\U00001E6A'},
    {.dead = U'\U000002D9', .base = U'\U00000057', .typed = U'\U00001E86'},
    {.dead = U'\U000002D9', .base = U'\U00000058', .typed = U'\U00001E8A'},
    {.dead = U'\U000002D9', .base = U'\U00000059', .typed = U'\U00001E8E'},
    {.dead = U'\U000002D9', .base = U'\U0000005A', .typed = U'\U0000017B'},
    {.dead = U'\U000002D9', .base = U'\U00000061', .typed = U'\U00000227'},
    {.dead = U'\U000002D9', .base = U'\U00000062', .typed = U'\U00001E03'},
    {.dead = U'\U000002D9', .base = U'\U00000063', .typed = U'\U0000010B'},
    {.dead = U'\U000002D9', .base = U'\U00000064', .typed = U'\U00001E0B'},
    {.dead = U'\U000002D9', .base = U'\U00000065', .typed = U'\U00000117'},
    {.dead = U'\U000002D9', .base = U'\U00000066', .typed = U'\U00001E1F'},
    {.dead = U'\U000002D9', .base = U'\U00000067', .typed = U'\U00000121'},
    {.dead = U'\U000002D9', .base = U'\U00000068', .typed = U'\U00001E23'},
    {.dead = U'\U000002D9', .base = U'\U00000069', .typed = U'\U00000131'},
    {.dead = U'\U000002D9', .base = U'\U0000006A', .typed = U'\U00000237'},
    {.dead = U'\U000002D9', .base = U'\U0000006C', .typed = U'\U00000140'},
    {.dead = U'\U000002D9', .base = U'\U0000006D', .typed = U'\U00001E41'},
    {.dead = U'\U000002D9', .base = U'\U0000006E', .typed = U'\U00001E45'},
    {.dead = U'\U000002D9', .base = U'\U0000006F', .typed = U'\U0000022F'},
    {.dead = U'\U000002D9', .base = U'\U00000070', .typed = U'\U00001E57'},
    {.dead = U'\U000002D9', .base = U'\U00000072', .typed = U'\U00001E59'},
    {.dead = U'\U000002D9', .base = U'\U00000073', .typed = U'\U00001E61'},
    {.dead = U'\U000002D9', .base = U'\U00000074', .typed = U'\U00001E6B'},
    {.dead = U'\U000002D9', .base = U'\U00000077', .typed = U'\U00001E87'},
    {.dead = U'\U000002D9', .base = U'\U00000078', .typed = U'\U00001E8B'},
    {.dead = U'\U000002D9', .base = U'\U00000079', .typed = U'\U00001E8F'},
    {.dead = U'\U000002D9', .base = U'\U0000007A', .typed = U'\U0000017C'},
    {.dead = U'\U000002D9', .base = U'\U000000A0', .typed = U'\U00000307'},
    {.dead = U'\U000002D9', .base = U'\U0000015A', .typed = U'\U00001E64'},
    {.dead = U'\U000002D9', .base = U'\U0000015B', .typed = U'\U00001E65'},
    {.dead = U'\U000002D9', .base = U'\U00000160', .typed = U'\U00001E66'},
    {.dead = U'\U000002D9', .base = U'\U00000161', .typed = U'\U00001E67'},
    {.dead = U'\U000002D9', .base = U'\U0000017F', .typed = U'\U00001E9B'},
    {.dead = U'\U000002D9', .base = U'\U00001E62', .typed = U'\U00001E68'},
    {.dead = U'\U000002D9', .base = U'\U00001E63', .typed = U'\U00001E69'},
    {.dead = U'\U000002DB', .base = U'\U00000020', .typed = U'\U000002DB'},
    {.dead = U'\U000002DB', .base = U'\U00000041', .typed = U'\U00000104'},
    {.dead = U'\U000002DB', .base = U'\U00000045', .typed = U'\U00000118'},
    {.dead = U'\U000002DB', .base = U'\U00000049', .typed = U'\U0000012E'},
    {.dead = U'\U000002DB', .base = U'\U0000004F', .typed = U'\U000001EA'},
    {.dead = U'\U000002DB', .base = U'\U00000055', .typed = U'\U00000172'},
    {.dead = U'\U000002DB', .base = U'\U00000061', .typed = U'\U00000105'},
    {.dead = U'\U000002DB', .base = U'\U00000065', .typed = U'\U00000119'},
    {.dead = U'\U000002DB', .base = U'\U00000069', .typed = U'\U0000012F'},
    {.dead = U'\U000002DB', .base = U'\U0000006F', .typed = U'\U000001EB'},
    {.dead = U'\U000002DB', .base = U'\U00000075', .typed = U'\U00000173'},
    {.dead = U'\U000002DB', .base = U'\U000000A0', .typed = U'\U00000328'},
    {.dead = U'\U000002DD', .base = U'\U00000020', .typed = U'\U000002DD'},
    {.dead = U'\U000002DD', .base = U'\U0000004F', .typed = U'\U00000150'},
    {.dead = U'\U000002DD', .base = U'\U00000055', .typed = U'\U00000170'},
    {.dead = U'\U000002DD', .base = U'\U0000006F', .typed = U'\U00000151'},
    {.dead = U'\U000002DD', .base = U'\U00000075', .typed = U'\U00000171'},
    {.dead = U'\U000002DD', .base = U'\U000000A0', .typed = U'\U0000030B'},
    {.dead = U'\U000002DD', .base = U'\U00000423', .typed = U'\U000004F2'},
    {.dead = U'\U000002DD', .base = U'\U00000443', .typed = U'\U000004F3'},
    {.dead = U'\U00000309', .base = U'\U00000020', .typed = U'\U00000309'},
    {.dead = U'\U00000309', .base = U'\U00000041', .typed = U'\U00001EA2'},
    {.dead = U'\U00000309', .base = U'\U00000042', .typed = U'\U00000181'},
    {.dead = U'\U00000309', .base = U'\U00000043', .typed = U'\U00000187'},
    {.dead = U'\U00000309', .base = U'\U00000044', .typed = U'\U0000018A'},
    {.dead = U'\U00000309', .base = U'\U00000045', .typed = U'\U00001EBA'},
    {.dead = U'\U00000309', .base = U'\U00000046', .typed = U'\U00000191'},
    {.dead = U'\U00000309', .base = U'\U00000047', .typed = U'\U00000193'},
    {.dead = U'\U00000309', .base = U'\U00000049', .typed = U'\U00001EC8'},
    {.dead = U'\U00000309', .base = U'\U0000004B', .typed = U'\U00000198'},
    {.dead = U'\U00000309', .base = U'\U0000004D', .typed = U'\U00002C6E'},
    {.dead = U'\U00000309', .base = U'\U0000004E', .typed = U'\U0000019D'},
    {.dead = U'\U00000309', .base = U'\U0000004F', .typed = U'\U00001ECE'},
    {.dead = U'\U00000309', .base = U'\U00000050', .typed = U'\U000001A4'},
    {.dead = U'\U00000309', .base = U'\U00000054', .typed = U'\U000001AC'},
    {.dead = U'\U00000309', .base = U'\U00000055', .typed = U'\U00001EE6'},
    {.dead = U'\U00000309', .base = U'\U00000056', .typed = U'\U000001B2'},
    {.dead = U'\U00000309', .base = U'\U00000057', .typed = U'\U00002C72'},
    {.dead = U'\U00000309', .base = U'\U00000059', .typed = U'\U00001EF6'},
    {.dead = U'\U00000309', .base = U'\U0000005A', .typed = U'\U00000224'},
    {.dead = U'\U00000309', .base = U'\U00000061', .typed = U'\U00001EA3'},
    {.dead = U'\U00000309', .base = U'\U00000062', .typed = U'\U00000253'},
    {.dead = U'\U00000309', .base = U'\U00000063', .typed = U'\U00000188'},
    {.dead = U'\U00000309', .base = U'\U00000064', .typed = U'\U00000257'},
    {.dead = U'\U00000309', .base = U'\U00000065', .typed = U'\U00001EBB'},
    {.dead = U'\U00000309', .base = U'\U00000066', .typed = U'\U00000192'},
    {.dead = U'\U00000309', .base = U'\U00000067', .typed = U'\U00000260'},
    {.dead = U'\U00000309', .base = U'\U00000068', .typed = U'\U00000266'},
    {.dead = U'\U00000309', .base = U'\U00000069', .typed = U'\U00001EC9'},
    {.dead = U'\U00000309', .base = U'\U0000006B', .typed = U'\U00000199'},
    {.dead = U'\U00000309', .base = U'\U0000006D', .typed = U'\U00000271'},
    {.dead = U'\U00000309', .base = U'\U0000006E', .typed = U'\U00000272'},
    {.dead = U'\U00000309', .base = U'\U0000006F', .typed = U'\U00001ECF'},
    {.dead = U'\U00000309', .base = U'\U00000070', .typed = U'\U000001A5'},
    {.dead = U'\U00000309', .base = U'\U00000071', .typed = U'\U000002A0'},
    {.dead = U'\U00000309', .base = U'\U00000072', .typed = U'\U0000027C'},
    {.dead = U'\U00000309', .base = U'\U00000073', .typed = U'\U00000282'},
    {.dead = U'\U00000309', .base = U'\U00000074', .typed = U'\U000001AD'},
    {.dead = U'\U00000309', .base = U'\U00000075', .typed = U'\U00001EE7'},
    {.dead = U'\U00000309', .base = U'\U00000076', .typed = U'\U0000028B'},
    {.dead = U'\U00000309', .base = U'\U00000077', .typed = U'\U00002C73'},
    {.dead = U'\U00000309', .base = U'\U00000079', .typed = U'\U00001EF7'},
    {.dead = U'\U00000309', .base = U'\U0000007A', .typed = U'\U00000225'},
    {.dead = U'\U00000309', .base = U'\U000000A0', .typed = U'\U00000309'},
    {.dead = U'\U00000309', .base = U'\U000000C2', .typed = U'\U00001EA8'},
    {.dead = U'\U00000309', .base = U'\U000000CA', .typed = U'\U00001EC2'},
    {.dead = U'\U00000309', .base = U'\U000000D4', .typed = U'\U00001ED4'},
    {.dead = U'\U00000309', .base = U'\U000000E2', .typed = U'\U00001EA9'},
    {.dead = U'\U00000309', .base = U'\U000000EA', .typed = U'\U00001EC3'},
    {.dead = U'\U00000309', .base = U'\U000000F4', .typed = U'\U00001ED5'},
    {.dead = U'\U00000309', .base = U'\U00000102', .typed = U'\U00001EB2'},
    {.dead = U'\U00000309', .base = U'\U00000103', .typed = U'\U00001EB3'},
    {.dead = U'\U00000309', .base = U'\U000001A0', .typed = U'\U00001EDE'},
    {.dead = U'\U00000309', .base = U'\U000001A1', .typed = U'\U00001EDF'},
    {.dead = U'\U00000309', .base = U'\U000001AF', .typed = U'\U00001EEC'},
    {.dead = U'\U00000309', .base = U'\U000001B0', .typed = U'\U00001EED'},
    {.dead = U'\U00000309', .base = U'\U00000259', .typed = U'\U0000025A'},
    {.dead = U'\U0000031B', .base = U'\U00000020', .typed = U'\U0000031B'},
    {.dead = U'\U0000031B', .base = U'\U0000004F', .typed = U'\U000001A0'},
    {.dead = U'\U0000031B', .base = U'\U00000055', .typed = U'\U000001AF'},
    {.dead = U'\U0000031B', .base = U'\U0000006F', .typed = U'\U000001A1'},
    {.dead = U'\U0000031B', .base = U'\U00000075', .typed = U'\U000001B0'},
    {.dead = U'\U0000031B', .base = U'\U000000A0', .typed = U'\U0000031B'},
    {.dead = U'\U0000031B', .base = U'\U000000D2', .typed = U'\U00001EDC'},
    {.dead = U'\U0000031B', .base = U'\U000000D3', .typed = U'\U00001EDA'},
    {.dead = U'\U0000031B', .base = U'\U000000D9', .typed = U'\U00001EEA'},
    {.dead = U'\U0000031B', .base = U'\U000000DA', .typed = U'\U00001EE8'},
    {.dead = U'\U0000031B', .base = U'\U000000F2', .typed = U'\U00001EDD'},
    {.dead = U'\U0000031B', .base = U'\U000000F3', .typed = U'\U00001EDB'},
    {.dead = U'\U0000031B', .base = U'\U000000F9', .typed = U'\U00001EEB'},
    {.dead = U'\U0000031B', .base = U'\U000000FA', .typed = U'\U00001EE9'},
    {.dead = U'\U00000323', .base = U'\U00000020', .typed = U'\U00000323'},
    {.dead = U'\U00000323', .base = U'\U0000002B', .typed = U'\U00002A25'},
    {.dead = U'\U00000323', .base = U'\U0000002D', .typed = U'\U00002A2A'},
    {.dead = U'\U00000323', .base = U'\U0000003D', .typed = U'\U00002A66'},
    {.dead = U'\U00000323', .base = U'\U00000041', .typed = U'\U00001EA0'},
    {.dead = U'\U00000323', .base = U'\U00000042', .typed = U'\U00001E04'},
    {.dead = U'\U00000323', .base = U'\U00000044', .typed = U'\U00001E0C'},
    {.dead = U'\U00000323', .base = U'\U00000045', .typed = U'\U00001EB8'},
    {.dead = U'\U00000323', .base = U'\U00000048', .typed = U'\U00001E24'},
    {.dead = U'\U00000323', .base = U'\U00000049', .typed = U'\U00001ECA'},
    {.dead = U'\U00000323', .base = U'\U0000004B', .typed = U'\U00001E32'},
    {.dead = U'\U00000323', .base = U'\U0000004C', .typed = U'\U00001E36'},
    {.dead = U'\U00000323', .base = U'\U0000004D', .typed = U'\U00001E42'},
    {.dead = U'\U00000323', .base = U'\U0000004E', .typed = U'\U00001E46'},
    {.dead = U'\U00000323', .base = U'\U0000004F', .typed = U'\U00001ECC'},
    {.dead = U'\U00000323', .base = U'\U00000052', .typed = U'\U00001E5A'},
    {.dead = U'\U00000323', .base = U'\U00000053', .typed = U'\U00001E62'},
    {.dead = U'\U00000323', .base = U'\U00000054', .typed = U'\U00001E6C'},
    {.dead = U'\U00000323', .base = U'\U00000055', .typed = U'\U00001EE4'},
    {.dead = U'\U00000323', .base = U'\U00000056', .typed = U'\U00001E7E'},
    {.dead = U'\U00000323', .base = U'\U00000057', .typed = U'\U00001E88'},
    {.dead = U'\U00000323', .base = U'\U00000059', .typed = U'\U00001EF4'},
    {.dead = U'\U00000323', .base = U'\U0000005A', .typed = U'\U00001E92'},
    {.dead = U'\U00000323', .base = U'\U00000061', .typed = U'\U00001EA1'},
    {.dead = U'\U00000323', .base = U'\U00000062', .typed = U'\U00001E05'},
    {.dead = U'\U00000323', .base = U'\U00000064', .typed = U'\U00001E0D'},
    {.dead = U'\U00000323', .base = U'\U00000065', .typed = U'\U00001EB9'},
    {.dead = U'\U00000323', .base = U'\U00000068', .typed = U'\U00001E25'},
    {.dead = U'\U00000323', .base = U'\U00000069', .typed = U'\U00001ECB'},
    {.dead = U'\U00000323', .base = U'\U0000006B', .typed = U'\U00001E33'},
    {.dead = U'\U00000323', .base = U'\U0000006C', .typed = U'\U00001E37'},
    {.dead = U'\U00000323', .base = U'\U0000006D', .typed = U'\U00001E43'},
    {.dead = U'\U00000323', .base = U'\U0000006E', .typed = U'\U00001E47'},
    {.dead = U'\U00000323', .base = U'\U0000006F', .typed = U'\U00001ECD'},
    {.dead = U'\U00000323', .base = U'\U00000072', .typed = U'\U00001E5B'},
    {.dead = U'\U00000323', .base = U'\U00000073', .typed = U'\U00001E63'},
    {.dead = U'\U00000323', .base = U'\U00000074', .typed = U'\U00001E6D'},
    {.dead = U'\U00000323', .base = U'\U00000075', .typed = U'\U00001EE5'},
    {.dead = U'\U00000323', .base = U'\U00000076', .typed = U'\U00001E7F'},
    {.dead = U'\U00000323', .base = U'\U00000077', .typed = U'\U00001E89'},
    {.dead = U'\U00000323', .base = U'\U00000079', .typed = U'\U00001EF5'},
    {.dead = U'\U00000323', .base = U'\U0000007A', .typed = U'\U00001E93'},
    {.dead = U'\U00000323', .base = U'\U000000A0', .typed = U'\U00000323'},
    {.dead = U'\U00000323', .base = U'\U000000C2', .typed = U'\U00001EAC'},
    {.dead = U'\U00000323', .base = U'\U000000CA', .typed = U'\U00001EC6'},
    {.dead = U'\U00000323', .base = U'\U000000D4', .typed = U'\U00001ED8'},
    {.dead = U'\U00000323', .base = U'\U000000E2', .typed = U'\U00001EAD'},
    {.dead = U'\U00000323', .base = U'\U000000EA', .typed = U'\U00001EC7'},
    {.dead = U'\U00000323', .base = U'\U000000F4', .typed = U'\U00001ED9'},
    {.dead = U'\U00000323', .base = U'\U00000102', .typed = U'\U00001EB6'},
    {.dead = U'\U00000323', .base = U'\U00000103', .typed = U'\U00001EB7'},
    {.dead = U'\U00000323', .base = U'\U000001A0', .typed = U'\U00001EE2'},
    {.dead = U'\U00000323', .base = U'\U000001A1', .typed = U'\U00001EE3'},
    {.dead = U'\U00000323', .base = U'\U000001AF', .typed = U'\U00001EF0'},
    {.dead = U'\U00000323', .base = U'\U000001B0', .typed = U'\U00001EF1'},
}};

}  // namespace prvsly::input

#endif  // PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_TABLE_HPP_
