/**
 * @file testapi.hpp
 * @brief Endpoints that only test builds have (`make PRVSLY_TEST_API=1`).
 *
 * A screenshot of the NeXT's screen, keyboard and mouse input, and a test
 * card shown in place of the NeXT's picture as the Control Board's is, over
 * the admin's test routes (`interface/admin-test/test_routes.hpp`), for
 * `tests/pi/testloop.py` on a Mac. They let anyone on the network operate
 * NeXTSTEP, so a release never has them (`docs/adr/0007`).
 *
 * The routes only ask; the emulator answers from its own loop.
 * A screenshot is the display's capture (`core/screenshot/screen_capture.hpp`),
 * copied in `HostAv::Present()` between two frames, and keys have a queue
 * and a state of their own beside the USB keyboards', which their
 * interrupts write on the other core.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_TEST_API_TESTAPI_HPP_
#define PRVSLY_INTERFACE_TEST_API_TESTAPI_HPP_

// `PRVSLY_TEST_API`, which `scripts/build/kernel.mk` writes into
// `build/<board>/prvsly_test_api.h` from make's command line. `1` builds
// the endpoints below, which the admin's test routes
// (`interface/admin-test/test_routes.cpp`) and the kernel's picture and input (`host_av.cpp` and `host_entry.cpp` in
// `boards/raspberry-pi/kernel/`) then call. `0`, the
// default and what `make card` always builds, leaves all of them out. A
// host test gives it on its compiler's command line instead.
#ifndef PRVSLY_TEST_API
#include "prvsly_test_api.h"
#endif

#if PRVSLY_TEST_API

#include "core/input/held_keys.hpp"
#include "core/input/mouse_motion.hpp"
#include "core/picture/replacement.h"
#include "core/screenshot/screen_capture.hpp"
#include "interface/test-api/test_reply.hpp"

#include <stdint.h>

#include <optional>
#include <string_view>

namespace prvsly {

/**
 * @brief The next key from the admin's test route, for the emulator.
 *
 * On the Pi the emulator asks for it once the USB keyboards have no change
 * left (`prvsly_key_event` in `boards/raspberry-pi/kernel/host_entry.cpp`).
 * A key taken counts as held or let go from then on.
 *
 * @return The key, its usage from `4` to `255` and whether it was pressed,
 *         or `std::nullopt` while none is queued.
 */
std::optional<input::KeyChange> TestApiKeyEvent();

/**
 * @brief Whether the test route holds a key, as `prvsly_key_down()`.
 * @param usage The key's USB HID usage, any; below `0` or above `255` no
 *        key is held.
 * @return `true` if the last change of it the emulator took was a press,
 *         `false` otherwise.
 */
bool TestApiKeyDown(int usage);

/**
 * @brief The modifier keys the test route holds, as `prvsly_key_modifiers()`.
 * @return The modifier byte, from `0x00` to `0xFF`, one bit a modifier,
 *         left Control in bit `0`, as `core/input/usages.h` names them.
 */
unsigned TestApiKeyModifiers();

/**
 * @brief The test route's mouse movement since the last call, and its buttons.
 *
 * On the Pi every read of the mouse takes it and adds it to the USB mice's
 * (`prvsly_mouse_read` in `boards/raspberry-pi/kernel/host_entry.cpp`).
 *
 * @return The movement the mouse requests asked for since the last call,
 *         each of `dx` and `dy` from `-65536` to `65536`, and the buttons
 *         the last request held, from `0` to `7`. The movement starts again
 *         at `0`; the buttons stay held.
 */
input::MouseMotion TestApiMouseTake();

/**
 * @brief A NeXT screen as a binary PPM; the answer to `GET /api/test/screen`
 *        without the socket.
 *
 * The picture is one of the machine's captures
 * (`core/screenshot/screen_capture.hpp`), which
 * waits up to 2 s for the emulator to copy the next frame
 * (`kCaptureWaitMs`), looking every 10 ms, while the caller's wait lets
 * Circle's other tasks and the emulator run. The reply is `200` with the PPM
 * (`core/screenshot/screenshot.h`), `503` with `"no picture yet"` before
 * the frame buffer is there, `500` with `"no picture of a size to send"`
 * for a shown part whose side is outside `1` to `8192`, or `503` with
 * `"the emulator showed no frame"` when no frame came in time, or the shown
 * part has a negative edge or runs past the end of the frame buffer's rows.
 * The PPM lives in the capture's buffer, which the next picture taken
 * writes over, so the admin's route sends a copy of its own (`TestRoutes` in
 * `interface/admin-test/test_routes.hpp`).
 *
 * @param capture The capture: `TheScreenCapture()` for what the console's display shows, `TheCubeCapture()` for the cube's own display beside a NeXTdimension's picture, which answers `"no picture yet"` until the emulator copies it.
 * @param wait How the caller waits `kCapturePollMs` at a time while the emulator runs; on the Pi a sleep as a Circle
 *        task (`SleepAsATask()` in `boards/raspberry-pi/circle/task_sleep.hpp`). No default.
 * @return The reply, and the PPM with a `200`.
 */
TestApiScreenshot TestApiTakeScreen(ScreenCapture &capture, CaptureWait wait);

/**
 * @brief `POST /api/test/key?usage=<USB HID usage>&pressed=<0|1|2>[&id=<n>]`
 *        without the socket.
 *
 * `usage` takes `4` to `255`. `pressed=1` presses the key and `pressed=0`
 * lets it go; `pressed=2` does both in one request, so the key can't stay
 * down while a second request is on its way, which the menu would repeat.
 * With an `id` from `0` to `2147483647`, sending the same request again,
 * after its answer got lost, is answered without carrying it out twice.
 * The reply is `200` once the key is queued, and for a repeated `id`; `400`
 * for a value missing, longer than `15` characters, not a decimal number or
 * a hexadecimal one after `0x`, or outside its range, the `id` included; or
 * `503` with `"the emulator is not reading keys"` when the queue has no room.
 *
 * @param query The request's query, the text after its `?`; empty without one.
 * @return The reply.
 */
TestApiReply TestApiKey(std::string_view query);

/**
 * @brief `POST /api/test/mouse?dx=<n>&dy=<n>&buttons=<bits>[&id=<n>]` without
 *        the socket.
 *
 * Moves the mouse by `dx` and `dy`, each from `-4096` to `4096`, and holds
 * `buttons`, from `0` to `7`, bit `0` left, `1` right and `2` middle, until
 * the next request. With an `id`, as for `TestApiKey()`. The reply is `200`,
 * `400` for a value as for `TestApiKey()`, or `503` with
 * `"the emulator is not reading the mouse"` when the movement the emulator
 * hasn't taken yet would pass `65536` either way.
 *
 * @param query The request's query, the text after its `?`; empty without one.
 * @return The reply.
 */
TestApiReply TestApiMouse(std::string_view query);

/**
 * @brief `POST /api/test/card?show=<0|1>` without the socket: the test card in
 *        place of the NeXT's picture, or the NeXT's picture again.
 *
 * `show=1` shows the test card (`test_card.hpp`) the way the Control Board shows
 * its picture, through `prvsly_picture_replace()`'s path from the next frame
 * on, and `show=0` shows the NeXT's picture again. The reply is `200` once
 * the change is queued, or `400` for a `show` missing or other than `0` or
 * `1`. Sending it again does no harm.
 *
 * @param query The request's query, the text after its `?`; empty without one.
 * @return The reply.
 */
TestApiReply TestApiCard(std::string_view query);

/**
 * @brief The change between the test card and the NeXT's picture the admin's
 *        test route asked for since the last call.
 *
 * `HostAv::Present()` asks before every frame and passes a change on to
 * `HostAv::SetReplacement()`.
 *
 * @return The test card, `800` by `600`, to show; a zeroed picture to show
 *         the NeXT's again; or `std::nullopt` while nothing was asked.
 */
std::optional<prvsly_replacement> TestApiCardChange();

}  // namespace prvsly

#endif  // PRVSLY_TEST_API

#endif  // PRVSLY_INTERFACE_TEST_API_TESTAPI_HPP_
