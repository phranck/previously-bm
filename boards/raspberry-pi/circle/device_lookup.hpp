/**
 * @file device_lookup.hpp
 * @brief Finding a device of Circle's by its name.
 *
 * Circle's drivers register each device under a name prefix and a number
 * (`"ukbd1"`, `"mouse1"`, `"uaudio1-1"`), as a `CDevice`.
 *
 * Source: Circle, `include/circle/devicenameservice.h` (`GetDevice()` with a
 * prefix and an index, which it joins as `"%s%u"`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_DEVICE_LOOKUP_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_DEVICE_LOOKUP_HPP_

#include <circle/devicenameservice.h>

namespace prvsly {

/**
 * @brief A device of Circle's, by its name, among the character devices.
 *
 * The keyboards look up `"ukbd"` with `CUSBKeyboardDevice`
 * (`boards/raspberry-pi/input/keyboards.cpp`), the mouse `"mouse"` with
 * `CMouseDevice` (`boards/raspberry-pi/input/mouse.cpp`), and the sound a USB
 * audio device's streaming interfaces, `"uaudio1-"`, with
 * `CUSBAudioStreamingDevice` (`boards/raspberry-pi/sound/sound_output.cpp`).
 *
 * @tparam Device The class Circle registers under that prefix.
 * @param names Circle's device names.
 * @param prefix The name's prefix, as the driver registers it.
 * @param number The name's number, from `1`.
 * @return The device, or `nullptr` while it isn't there.
 */
template <typename Device>
Device *FindDevice(CDeviceNameService &names, const char *prefix, unsigned number) {
  // Circle registers only Device under the prefix, and builds without RTTI,
  // so there is no dynamic_cast to check it with.
  return static_cast<Device *>(names.GetDevice(prefix, number, FALSE));  // NOLINT(cppcoreguidelines-pro-type-static-cast-downcast): see above
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_DEVICE_LOOKUP_HPP_
