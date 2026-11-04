/**
 * @file testapi.cpp
 * @brief The endpoints only test builds have: see `testapi.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/test-api/testapi.hpp"

#if PRVSLY_TEST_API

#include <stdlib.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "core/screenshot/screen_capture.hpp"
#include "core/concurrency/spsc_queue.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-http/query_number.hpp"
#include "interface/test-api/test_card.hpp"

namespace prvsly {

namespace {

using http::NumberRange;
using http::QueryNumber;
using http::QueryValue;

/// HTTP's Bad Request: `400`, the answer to a key or mouse request with a
/// value missing or outside its range.
constexpr int kHttpBadRequest = 400;
/// HTTP's Internal Server Error: `500`, the answer to a screenshot of a
/// shown part whose side is outside `1` to `PRVSLY_PPM_SIDE_MAX`.
constexpr int kHttpInternalError = 500;
/// HTTP's Service Unavailable: `503`, the answer to a screenshot before the
/// frame buffer is there or without a frame in time, to a key request the
/// queue has no room for, and to a mouse request that would leave too much
/// movement waiting.
constexpr int kHttpUnavailable = 503;

/// The key queue's places: `64`. It holds `63` key changes, and a key
/// request that finds no room for its one or two is answered with `503`.
constexpr std::size_t kKeyQueuePlaces = 64;

/// The key request's `pressed=0`: the key is let go.
constexpr long kKeyReleased = 0;
/// `pressed=1`: the key is pressed, and stays down until a request lets it
/// go.
constexpr long kKeyPressed = 1;
/// `pressed=2`: the key is pressed and let go, both queued together, so the
/// emulator takes both in the same look and the key is never left down
/// while a second request would be on its way.
constexpr long kKeyTapped = 2;

/// The card request's `show=0`: the NeXT's picture is shown again.
constexpr long kCardHidden = 0;
/// `show=1`: the test card is shown in place of the NeXT's picture.
constexpr long kCardShown = 1;

/// The largest movement one mouse request may ask for, either way, in the
/// mouse's own units: `4096`, so `dx` and `dy` take `-4096` to `4096`.
constexpr long kMouseStepMax = 4096;
/// The most movement that may wait for the emulator, either way: `65536`,
/// sixteen requests' worth, which keeps the sums far from overflowing an
/// `int`. A mouse request that would pass it is answered with `503`.
constexpr long kMousePendingMax = 16 * kMouseStepMax;

/// A request without an id: `-1`. An id makes repeating a request harmless:
/// a client whose answer got lost sends the same request again, and the
/// same id is answered without being carried out a second time.
constexpr long kNoRequestId = -1;
/// The largest id: `2147483647`, the largest 32-bit `int`; ids take `0` to
/// it.
constexpr long kRequestIdMax = 2147483647;
/// The key of a request's id in its query: `"id"`.
constexpr std::string_view kRequestIdKey = "id";

/**
 * @brief Everything the endpoints keep between calls.
 *
 * Who touches it: the admin is a Circle scheduler task, and scheduler
 * tasks run only inside the emulator core's yields (`HostAv::Present()`,
 * and its waits; `boards/raspberry-pi/admin/admin_task.hpp`). So the admin's
 * test routes and the emulator never run at the same time. The key queue and the held keys are
 * the types the USB keyboards use (`core/concurrency/`, `core/input/`),
 * whose atomics this doesn't need. The USB keyboards' and mouse's state is
 * different: their interrupts run on core 0, which is why the kernel keeps
 * it apart and nothing here writes it. A screenshot is the display's
 * capture's (`TheScreenCapture()`), which keeps its own state.
 */
struct State {
  // Keys from the admin's test route, queued until the emulator reads them, and which
  // of them are held once it has.
  /// The queue, empty at the start, `63` changes at most.
  input::SpscQueue<input::KeyChange, kKeyQueuePlaces> keys;
  input::HeldKeys held;   ///< The keys held; none at the start.

  /// Rightwards since the emulator last read it, from `-65536` to `65536`;
  /// `0` at the start.
  int mouse_dx = 0;
  /// Downwards since then, likewise; `0` at the start.
  int mouse_dy = 0;
  /// The buttons the last request held, from `0` to `7`; `0` at the start.
  unsigned mouse_buttons = 0;

  /// The test card's pixels, `kTestCardWidth` by `kTestCardHeight`, drawn at
  /// the first `show=1`; none at the start.
  std::vector<std::uint16_t> card;
  /// The change the next frame makes: `true` to show the card in place of
  /// the NeXT's picture, `false` to show the NeXT's again; none at the start
  /// and once `TestApiCardChange()` took it.
  std::optional<bool> card_change;

  /// The id of the last key request carried out, from `0` to
  /// `kRequestIdMax`, or `kNoRequestId` for one without an id and at the
  /// start.
  long last_key_id = kNoRequestId;
  /// The same for the mouse requests.
  long last_mouse_id = kNoRequestId;
};

/**
 * @brief The one test API this kernel has.
 * @return Its state, made at the first call.
 */
State &TheState() {
  static State state;
  return state;
}

/// The key of the key request's usage in its query: `"usage"`.
constexpr std::string_view kKeyUsage = "usage";
/// The key of the key request's `pressed` in its query: `"pressed"`.
constexpr std::string_view kKeyPressedValue = "pressed";
/// The key of the mouse request's rightward movement: `"dx"`.
constexpr std::string_view kKeyDx = "dx";
/// The key of the mouse request's downward movement: `"dy"`.
constexpr std::string_view kKeyDy = "dy";
/// The key of the mouse request's buttons: `"buttons"`.
constexpr std::string_view kKeyButtons = "buttons";
/// The key of the card request's `show`: `"show"`.
constexpr std::string_view kKeyShow = "show";

/**
 * @brief A request's id.
 * @param query The request's query.
 * @param id Where the id goes, from `0` to `kRequestIdMax`; `kNoRequestId`
 *        if the request has none.
 * @return `false` if it has one that is empty, longer than `15` characters,
 *         not a number, or outside `0` to `kRequestIdMax`; `true` otherwise.
 */
bool RequestId(std::string_view query, long *id) {
  if (!http::QueryValue(query, kRequestIdKey)) {
    *id = kNoRequestId;
    return true;
  }
  const std::optional<long> number = QueryNumber(query, kRequestIdKey, {.minimum = 0, .maximum = kRequestIdMax});
  if (number) {
    *id = *number;
  }
  return number.has_value();
}

}  // namespace

std::optional<input::KeyChange> TestApiKeyEvent() {
  State &state = TheState();
  const std::optional<input::KeyChange> change = state.keys.Pop();
  if (change) {
    state.held.Apply(*change);
  }
  return change;
}

bool TestApiKeyDown(int usage) { return usage >= 0 && TheState().held.Down(static_cast<unsigned>(usage)); }

unsigned TestApiKeyModifiers() { return TheState().held.Modifiers(); }

input::MouseMotion TestApiMouseTake() {
  State &state = TheState();
  const input::MouseMotion motion{.dx = state.mouse_dx, .dy = state.mouse_dy, .buttons = state.mouse_buttons};
  state.mouse_dx = 0;
  state.mouse_dy = 0;
  return motion;
}

TestApiScreenshot TestApiTakeScreen(CaptureWait wait) {
  const Capture capture = TheScreenCapture().Take(wait);
  switch (capture.result) {
    case CaptureResult::kTaken:
      return {.reply = {}, .ppm = capture.ppm};
    case CaptureResult::kNoFrameBuffer:
      return {.reply = {.status = kHttpUnavailable, .text = "no picture yet\n"}, .ppm = {}};
    case CaptureResult::kNoSize:
      return {.reply = {.status = kHttpInternalError, .text = "no picture of a size to send\n"}, .ppm = {}};
    case CaptureResult::kNoFrame:
      break;
  }
  return {.reply = {.status = kHttpUnavailable, .text = "the emulator showed no frame\n"}, .ppm = {}};
}

TestApiReply TestApiKey(std::string_view query) {
  State &state = TheState();
  long id = kNoRequestId;
  constexpr NumberRange kUsages = {.minimum = static_cast<long>(input::kFirstKeyUsage),
                                   .maximum = static_cast<long>(input::kUsageCount) - 1};
  const std::optional<long> usage = QueryNumber(query, kKeyUsage, kUsages);
  const std::optional<long> pressed = QueryNumber(query, kKeyPressedValue, {.minimum = kKeyReleased, .maximum = kKeyTapped});
  if (!usage || !pressed || !RequestId(query, &id)) {
    return {.status = kHttpBadRequest,
            .text = "usage=4..255 and pressed=0|1|2 (2: pressed and let go) needed, id=0..2147483647 optional\n"};
  }
  if (id != kNoRequestId && id == state.last_key_id) {
    return {};
  }
  const auto key = static_cast<std::uint8_t>(*usage);
  const std::array<input::KeyChange, 2> tap = {input::KeyChange{.usage = key, .pressed = true},
                                               input::KeyChange{.usage = key, .pressed = false}};
  const bool queued = *pressed == kKeyTapped ? state.keys.PushAll(tap)
                                             : state.keys.Push({.usage = key, .pressed = *pressed == kKeyPressed});
  if (!queued) {
    return {.status = kHttpUnavailable, .text = "the emulator is not reading keys\n"};
  }
  state.last_key_id = id;
  return {};
}

TestApiReply TestApiMouse(std::string_view query) {
  State &state = TheState();
  long id = kNoRequestId;
  constexpr NumberRange kStep = {.minimum = -kMouseStepMax, .maximum = kMouseStepMax};
  const std::optional<long> dx = QueryNumber(query, kKeyDx, kStep);
  const std::optional<long> dy = QueryNumber(query, kKeyDy, kStep);
  const std::optional<long> buttons = QueryNumber(query, kKeyButtons, {.minimum = 0, .maximum = static_cast<long>(input::kMouseButtons)});
  if (!dx || !dy || !buttons || !RequestId(query, &id)) {
    return {.status = kHttpBadRequest, .text = "dx, dy (-4096..4096) and buttons (0..7) needed, id=0..2147483647 optional\n"};
  }
  if (id != kNoRequestId && id == state.last_mouse_id) {
    return {};
  }
  const long pending_dx = state.mouse_dx + *dx;
  const long pending_dy = state.mouse_dy + *dy;
  if (labs(pending_dx) > kMousePendingMax || labs(pending_dy) > kMousePendingMax) {
    return {.status = kHttpUnavailable, .text = "the emulator is not reading the mouse\n"};
  }
  state.mouse_dx = static_cast<int>(pending_dx);
  state.mouse_dy = static_cast<int>(pending_dy);
  state.mouse_buttons = static_cast<unsigned>(*buttons);
  state.last_mouse_id = id;
  return {};
}

TestApiReply TestApiCard(std::string_view query) {
  State &state = TheState();
  const std::optional<long> show = QueryNumber(query, kKeyShow, {.minimum = kCardHidden, .maximum = kCardShown});
  if (!show) {
    return {.status = kHttpBadRequest, .text = "show=0|1 needed\n"};
  }
  if (*show == kCardShown && state.card.empty()) {
    state.card.resize(static_cast<std::size_t>(kTestCardWidth) * kTestCardHeight);
    DrawTestCard(state.card);
  }
  state.card_change = *show == kCardShown;
  return {};
}

std::optional<prvsly_replacement> TestApiCardChange() {
  State &state = TheState();
  if (!state.card_change) {
    return std::nullopt;
  }
  const bool shown = *state.card_change;
  state.card_change.reset();
  if (!shown) {
    return prvsly_replacement{};
  }
  return prvsly_replacement{.pixels = state.card.data(), .width = kTestCardWidth, .height = kTestCardHeight, .border = 0};
}

}  // namespace prvsly

#endif  // PRVSLY_TEST_API
