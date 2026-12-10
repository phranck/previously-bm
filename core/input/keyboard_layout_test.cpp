//
// keyboard_layout_test.cpp
//
// Tests typing through the keyboard layouts (core/input/keyboard_layout.hpp):
// in every layout the keys whose characters differ from a U.S. keyboard's,
// with Shift and AltGr, its dead keys alone, twice, before a space, before a
// character they compose with and before one they don't, the layout a name
// gives and the U.S. fallback, and that the U.S. layout types what the
// desktop simulator's `UsKey()` presses for every printable character.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/input/keyboard_layout.hpp"

#include "core/input/keyboard_layout_table.hpp"
#include "core/input/us_layout.hpp"
#include "core/input/usages.h"
#include "core/testing/check.hpp"

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::input::KeyboardTyping;
using prvsly::input::kLayoutNames;
using prvsly::input::kUsLayout;
using prvsly::input::LayoutNamed;
using prvsly::input::TypedCharacters;
using prvsly::input::TypedKey;
using prvsly::input::UsKey;
using prvsly::test::Check;

constexpr const char *kName = "keyboard layout";
/// No modifier held.
constexpr unsigned kNone = 0;
/// The left Shift.
constexpr unsigned kShift = PRVSLY_MODIFIER_LEFT_SHIFT;
/// AltGr, the right Alt.
constexpr unsigned kAltGr = PRVSLY_MODIFIER_RIGHT_ALT;
/// AltGr and the right Shift.
constexpr unsigned kAltGrShift = PRVSLY_MODIFIER_RIGHT_ALT | PRVSLY_MODIFIER_RIGHT_SHIFT;
/// The left Control.
constexpr unsigned kControl = PRVSLY_MODIFIER_LEFT_CONTROL;
/// The printable ASCII characters, from the space to the tilde.
constexpr char kFirstPrintable = ' ';
constexpr char kLastPrintable = '~';  ///< As `kFirstPrintable`.

/** @brief A key pressed with the modifiers held. */
struct Press {
  unsigned usage = 0;     ///< The key's USB HID usage; `0`, none, by default.
  unsigned modifiers = 0; ///< The modifier byte; `0`, none held, by default.
};

/**
 * @brief What a layout types for a run of key presses, from a fresh start.
 * @param xkb The layout's XKB name, one of `kLayoutNames`.
 * @param presses The presses, in order.
 * @return Every character they type, in order.
 */
std::u32string Typed(std::string_view xkb, std::initializer_list<Press> presses) {
  KeyboardTyping typing(LayoutNamed(xkb).value_or(kUsLayout));
  std::u32string text;
  for (const Press &press : presses) {
    const TypedCharacters typed = typing.Type(press.usage, press.modifiers);
    text.append(typed.code_points.data(), typed.count);
  }
  return text;
}

/**
 * @brief Checks that one key press types a text in a layout.
 * @param xkb The layout's XKB name.
 * @param usage The key's usage.
 * @param modifiers The modifiers held.
 * @param expected What it types.
 * @param what What the check is about.
 */
void Key(std::string_view xkb, unsigned usage, unsigned modifiers, std::u32string_view expected, const char *what) {
  Check(Typed(xkb, {{usage, modifiers}}) == expected, kName, what);
}

void TestNames() {
  Check(LayoutNamed("us") == kUsLayout && LayoutNamed("de") && kLayoutNames[*LayoutNamed("de")].shown == "German" &&
            kLayoutNames[*LayoutNamed("ch")].shown == "Swiss German",
        kName, "XKB's names give their layouts");
  Check(!LayoutNamed("") && !LayoutNamed("dvorak") && !LayoutNamed("DE"), kName, "an empty, an unknown or a capitalized name gives none");
  KeyboardTyping typing(kLayoutNames.size());
  Check(typing.Layout() == kUsLayout, kName, "an index past the layouts types as U.S.");
}

void TestUs() {
  Key("us", 0x1C, kNone, U"y", "us: y where a German keyboard has z");
  Key("us", 0x32, kNone, U"\\", "us: the ISO key beside Return types the backslash");
  Key("us", 0x04, kAltGr, U"a", "us: the right Alt is no AltGr");
  Key("us", PRVSLY_USAGE_SPACE, kShift, U" ", "us: Shift and the space bar type a space");
  Key("us", PRVSLY_USAGE_RETURN, kNone, U"", "us: Return types no character");
  Key("us", 0x04, kControl, U"", "us: Control and a letter type nothing");
}

void TestUk() {
  Key("gb", 0x1F, kShift, U"\"", "gb: Shift 2 types the quotation mark");
  Key("gb", 0x20, kShift, U"£", "gb: Shift 3 types the pound sign");
  Key("gb", 0x32, kNone, U"#", "gb: the key beside Return types #");
  Key("gb", 0x32, kShift, U"~", "gb: and ~ with Shift");
  Key("gb", 0x34, kShift, U"@", "gb: Shift and the quote key type @");
  Key("gb", 0x35, kShift, U"¬", "gb: Shift and the key left of 1 type ¬");
  Key("gb", 0x64, kNone, U"\\", "gb: the key beside the left Shift types the backslash");
  Key("gb", 0x21, kAltGr, U"€", "gb: AltGr 4 types the euro sign");
}

void TestGerman() {
  Key("de", 0x1C, kNone, U"z", "de: z and y trade places");
  Key("de", 0x1D, kShift, U"Y", "de: Shift and the key at US z type Y");
  Key("de", 0x2D, kNone, U"ß", "de: the key right of 0 types ß");
  Key("de", 0x2D, kAltGr, U"\\", "de: AltGr and it type the backslash");
  Key("de", 0x2F, kShift, U"Ü", "de: Ü");
  Key("de", 0x33, kNone, U"ö", "de: ö");
  Key("de", 0x34, kNone, U"ä", "de: ä");
  Key("de", 0x32, kNone, U"#", "de: the key beside Return types #");
  Key("de", 0x32, kShift, U"'", "de: and the apostrophe with Shift");
  Key("de", 0x38, kShift, U"_", "de: Shift and the key at US slash type _");
  Key("de", 0x20, kShift, U"§", "de: Shift 3 types §");
  Key("de", 0x24, kShift, U"/", "de: Shift 7 types the slash");
  Key("de", 0x24, kAltGr, U"{", "de: AltGr 7 types {");
  Key("de", 0x14, kAltGr, U"@", "de: AltGr q types @");
  Key("de", 0x08, kAltGr, U"€", "de: AltGr e types the euro sign");
  Key("de", 0x64, kAltGr, U"|", "de: AltGr and the key beside the left Shift type |");
  Key("de", 0x2E, kNone, U"", "de: the acute accent's dead key types nothing alone");
  Check(Typed("de", {{0x2E, kNone}, {0x08, kNone}}) == U"é", kName, "de: acute, then e, types é");
  Check(Typed("de", {{0x35, kNone}, {0x04, kNone}}) == U"â", kName, "de: circumflex, then a, types â");
  Check(Typed("de", {{0x35, kNone}, {0x35, kNone}}) == U"^", kName, "de: circumflex twice types ^");
  Check(Typed("de", {{0x35, kNone}, {PRVSLY_USAGE_SPACE, kNone}}) == U"^", kName, "de: circumflex, then space, types ^");
  Check(Typed("de", {{0x35, kNone}, {0x1B, kNone}}) == U"^x", kName,
        "de: circumflex, then x, which composes with nothing, types ^x");
  Check(Typed("de", {{0x2E, kShift}, {0x2E, kNone}, {0x08, kNone}}) == U"`é", kName,
        "de: grave, then acute, types ` and waits with the acute");
  Check(Typed("de", {{0x35, kNone}, {PRVSLY_USAGE_RETURN, kNone}, {0x04, kNone}}) == U"a", kName,
        "de: Return drops a waiting dead key");
  Check(Typed("de", {{0x2E, kNone}, {PRVSLY_USAGE_LEFT_SHIFT, kShift}, {0x08, kShift}}) == U"É", kName,
        "de: pressing Shift leaves the dead key waiting, acute then Shift e types É");
  Check(Typed("de", {{0x35, kNone}, {0x04, kControl}, {0x04, kNone}}) == U"a", kName,
        "de: Control drops a waiting dead key");
}

void TestSwissGerman() {
  Key("ch", 0x1C, kNone, U"z", "ch: z and y trade places");
  Key("ch", 0x2F, kShift, U"è", "ch: Shift ü types è");
  Key("ch", 0x33, kShift, U"é", "ch: Shift ö types é");
  Key("ch", 0x34, kShift, U"à", "ch: Shift ä types à");
  Key("ch", 0x1E, kShift, U"+", "ch: Shift 1 types +");
  Key("ch", 0x1F, kAltGr, U"@", "ch: AltGr 2 types @");
  Key("ch", 0x21, kShift, U"ç", "ch: Shift 4 types ç");
  Key("ch", 0x32, kNone, U"$", "ch: the key beside Return types $");
  Key("ch", 0x2D, kNone, U"'", "ch: the key right of 0 types the apostrophe");
  Key("ch", 0x30, kShift, U"!", "ch: Shift and the key right of ü type !");
  Check(Typed("ch", {{0x30, kNone}, {0x18, kNone}}) == U"ü", kName, "ch: diaeresis, then u, types ü");
  Check(Typed("ch", {{0x2E, kNone}, {0x12, kNone}}) == U"ô", kName, "ch: circumflex, then o, types ô");
}

void TestFrench() {
  Key("fr", 0x14, kNone, U"a", "fr: a at US q");
  Key("fr", 0x04, kNone, U"q", "fr: q at US a");
  Key("fr", 0x1A, kNone, U"z", "fr: z at US w");
  Key("fr", 0x1D, kNone, U"w", "fr: w at US z");
  Key("fr", 0x33, kNone, U"m", "fr: m at US semicolon");
  Key("fr", 0x10, kNone, U",", "fr: the comma at US m");
  Key("fr", 0x1E, kNone, U"&", "fr: the 1 key types & alone");
  Key("fr", 0x1E, kShift, U"1", "fr: and 1 with Shift");
  Key("fr", 0x1F, kNone, U"é", "fr: the 2 key types é");
  Key("fr", 0x27, kAltGr, U"@", "fr: AltGr 0 types @");
  Key("fr", 0x34, kNone, U"ù", "fr: ù");
  Check(Typed("fr", {{0x2F, kNone}, {0x08, kNone}}) == U"ê", kName, "fr: circumflex, then e, types ê");
  Check(Typed("fr", {{0x2F, kShift}, {0x0C, kNone}}) == U"ï", kName, "fr: diaeresis, then i, types ï");
}

void TestItalian() {
  Key("it", 0x2F, kNone, U"è", "it: è");
  Key("it", 0x2F, kShift, U"é", "it: é with Shift");
  Key("it", 0x33, kNone, U"ò", "it: ò");
  Key("it", 0x34, kNone, U"à", "it: à");
  Key("it", 0x32, kNone, U"ù", "it: ù beside Return");
  Key("it", 0x2E, kNone, U"ì", "it: ì");
  Key("it", 0x2E, kShift, U"^", "it: Shift and the ì key type ^, no dead key");
  Key("it", 0x33, kAltGr, U"@", "it: AltGr ò types @");
  Key("it", 0x34, kAltGr, U"#", "it: AltGr à types #");
  Key("it", 0x20, kShift, U"£", "it: Shift 3 types the pound sign");
}

void TestSpanish() {
  Key("es", 0x33, kNone, U"ñ", "es: ñ");
  Key("es", 0x2E, kNone, U"¡", "es: the key right of the apostrophe types ¡");
  Key("es", 0x1F, kAltGr, U"@", "es: AltGr 2 types @");
  Key("es", 0x20, kAltGr, U"#", "es: AltGr 3 types #");
  Key("es", 0x2D, kNone, U"'", "es: the key right of 0 types the apostrophe");
  Key("es", 0x31, kNone, U"ç", "es: ç beside Return");
  Check(Typed("es", {{0x34, kNone}, {0x04, kNone}}) == U"á", kName, "es: acute, then a, types á");
  Check(Typed("es", {{0x34, kShift}, {0x18, kNone}}) == U"ü", kName, "es: diaeresis, then u, types ü");
  Check(Typed("es", {{0x2F, kNone}, {0x08, kNone}}) == U"è", kName, "es: grave, then e, types è");
}

void TestSwedish() {
  Key("se", 0x2F, kNone, U"å", "se: å");
  Key("se", 0x33, kShift, U"Ö", "se: Ö");
  Key("se", 0x34, kNone, U"ä", "se: ä");
  Key("se", 0x2D, kNone, U"+", "se: the key right of 0 types +");
  Key("se", 0x2D, kAltGr, U"\\", "se: AltGr and it type the backslash");
  Key("se", 0x1F, kAltGr, U"@", "se: AltGr 2 types @");
  Key("se", 0x21, kAltGr, U"$", "se: AltGr 4 types the dollar sign");
  Key("se", 0x32, kShift, U"*", "se: Shift and the key beside Return type *");
  Key("se", 0x33, kAltGrShift, U"Ø", "se: AltGr Shift ö types Ø");
  Check(Typed("se", {{0x2E, kNone}, {0x08, kNone}}) == U"é", kName, "se: acute, then e, types é");
  Check(Typed("se", {{0x30, kShift}, {0x12, kNone}}) == U"ô", kName, "se: circumflex, then o, types ô");
}

void TestUsAgreesWithUsKey() {
  bool agree = true;
  for (char character = kFirstPrintable; character <= kLastPrintable; ++character) {
    const std::optional<TypedKey> key = UsKey(character);
    agree = agree && key && Typed("us", {{key->usage, key->shift ? kShift : kNone}}) == std::u32string(1, static_cast<char32_t>(character));
  }
  Check(agree, kName, "the U.S. layout types every printable character with the key UsKey() gives for it");
}

}  // namespace

int main() {
  TestNames();
  TestUs();
  TestUk();
  TestGerman();
  TestSwissGerman();
  TestFrench();
  TestItalian();
  TestSpanish();
  TestSwedish();
  TestUsAgreesWithUsKey();
  return prvsly::test::Finish();
}
