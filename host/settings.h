/**
 * @file settings.h
 * @brief The settings, as the emulator reads and changes them.
 *
 * A setting comes from `cmdline.txt` or from the settings file
 * `previously.cfg` (`PRVSLY_SETTINGS_FILE`), which wins.
 * `core/settings/settings.h` names the keys, their values and defaults, and
 * when each is read; `core/settings/settings_store.hpp` decides which text
 * is a setting and which one wins. The Pi keeps them in
 * `prvsly::CardSettings` (`boards/raspberry-pi/settings/card_settings.hpp`),
 * the desktop simulator in `DesktopSettings`
 * (`boards/desktop/settings/desktop_settings.hpp`). The emulator reads them
 * on core 1 and the Control Board changes them there, so the admin on core 0
 * calls none of these; what it needs the board took before core 1 started
 * (`CardSettings`' header says what). Nothing here waits for anything but
 * the card, and only `prvsly_settings_save()` goes to the card.
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_SETTINGS_H_
#define PRVSLY_HOST_SETTINGS_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief A setting as text.
 * @param name Its key, any; `core/settings/settings.h` names those read.
 * @param fallback What it is without the setting, any text or `NULL`.
 * @return Its value, up to `127` characters and possibly empty
 *         (`SettingsTable::kValueLengthMax`), valid until the setting
 *         changes; or @p fallback without the setting.
 */
const char *prvsly_setting_text(const char *name, const char *fallback);

/**
 * @brief A setting as a whole number.
 * @param name Its key, any; `core/settings/settings.h` names those read.
 * @param fallback What it is without the setting, or with one that isn't a
 *        whole number or doesn't fit an `int`; any number.
 * @return The number, from the smallest to the largest `int`, or
 *         @p fallback. A whole number is an optional `'-'` and decimal
 *         digits, nothing else (`prvsly::ParseSettingInteger()`).
 */
int prvsly_setting_int(const char *name, int fallback);

/**
 * @brief A setting as a number with a fraction.
 * @param name Its key, any; `core/settings/settings.h` names those read.
 * @param fallback What it is without the setting, or with one that isn't a
 *        finite number; any number.
 * @return The number, all of the value as `strtod()` reads it, or
 *         @p fallback (`prvsly::ParseSettingReal()`).
 */
double prvsly_setting_real(const char *name, double fallback);

/**
 * @brief Changes a setting among the settings file's, which then wins over
 *        `cmdline.txt`; `prvsly_settings_save()` writes it to the card.
 *
 * The next read of the setting gives the new value; when each reader reads
 * it, and so when a change takes effect, is in `core/settings/settings.h`.
 * The Control Board changes settings through it and saves them once as it closes
 * (`interface/f12/front/menu_front.cpp`), and the emulator's volume
 * (`prvsly_next_set_volume` in `emulator/previous/sound/sound_calls.cpp`)
 * changes and saves it at once.
 *
 * @param name Its key: not empty, at most `39` characters
 *        (`SettingsTable::kKeyLengthMax`).
 * @param value Its value: empty, or at most `127` characters.
 * @return `1` once the setting has the value; `0` if either doesn't fit, or
 *         the key is new and the file's `64` settings are taken
 *         (`SettingsTable::kCapacity`). Nothing changes then.
 */
int prvsly_setting_set(const char *name, const char *value);

/**
 * @brief Writes the settings file's settings, those read and those changed,
 *        to the card; waits for the card.
 *
 * The file is written as `previously.cfg.new` first, which then takes the
 * old file's place, so a Pi that loses its power in between reads the new
 * one as it starts (`CardSettings::Save`). The desktop simulator writes it
 * the same way in its working folder (`DesktopSettings::Save`).
 *
 * @return `1` once the file is in place; `0` if the card refused a step,
 *         which the Control Board and the emulator's volume log.
 */
int prvsly_settings_save(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_SETTINGS_H_ */
