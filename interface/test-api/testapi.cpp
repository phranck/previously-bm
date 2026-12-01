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
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "core/screenshot/screen_capture.hpp"
#include "core/concurrency/spsc_queue.hpp"
#include "core/input/mouse_sums.hpp"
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
/// frame buffer is there, without a frame in time or without buffer memory,
/// to a key request the queue has no room for, and to a mouse request that
/// would leave too much movement waiting.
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
/// release already waits when the emulator takes the press, and the key is
/// never left down while a second request would be on its way.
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

/** @brief The change between the test card and the NeXT's picture that waits for the next frame. */
enum class CardChange : std::uint8_t {
  None,  ///< Nothing waits: the start, and what each `TestApiCardChange()` leaves.
  Show,  ///< The test card is to be shown in place of the NeXT's picture.
  Hide,  ///< The NeXT's picture is to be shown again.
};

/**
 * @brief Everything the endpoints keep between calls.
 *
 * The admin's test routes write it, and the emulator reads it as it looks at
 * the keyboards, the mouse and the picture
 * (`boards/raspberry-pi/kernel/host_entry.cpp`, `host_av.cpp`). Every part
 * the two share is atomic, so none relies on the admin taking turns with the
 * emulator (SEI CERT CON02-C). The keys go through a queue with one producer
 * and one consumer (`core/concurrency/spsc_queue.hpp`) and are held in
 * atomics (`core/input/held_keys.hpp`), the mouse adds up in
 * `input::MouseSums`, and the test card's pixels are drawn before its change
 * is stored with release. The ids of the last requests are the admin's
 * alone. The USB keyboards' and mouse's state is different: their interrupts
 * run on core 0, which is why the kernel keeps it apart and nothing here
 * writes it. A screenshot is the display's capture's (`TheScreenCapture()`),
 * which keeps its own state.
 */
struct State {
  // Keys from the admin's test route, queued until the emulator reads them, and which
  // of them are held once it has.
  /// The queue, empty at the start, `63` changes at most.
  input::SpscQueue<input::KeyChange, kKeyQueuePlaces> keys;
  input::HeldKeys held;   ///< The keys held; none at the start.

  /// The movement the mouse requests asked for since the emulator last took
  /// it, each way from `-65536` to `65536`, and the buttons the last request
  /// held, from `0` to `7`; none at the start.
  input::MouseSums mouse;

  /// The test card's pixels, `kTestCardWidth` by `kTestCardHeight`; none at
  /// the start. The first `show=1` draws them before it stores its change,
  /// and nothing writes them again, so the emulator reads them while it shows
  /// the card.
  std::vector<std::uint16_t> card;
  /// The change the next frame makes, stored with release by the admin and
  /// taken by the emulator (`TestApiCardChange()`); `CardChange::None` at the
  /// start.
  std::atomic<CardChange> card_change{CardChange::None};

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

input::MouseMotion TestApiMouseTake() { return TheState().mouse.Take(); }

TestApiScreenshot TestApiTakeScreen(ScreenCapture &capture, CaptureWait wait) {
  const Capture taken = capture.Take(wait);
  switch (taken.result) {
    case CaptureResult::kTaken:
      return {.reply = {}, .ppm = taken.ppm};
    case CaptureResult::kNoFrameBuffer:
      return {.reply = {.status = kHttpUnavailable, .text = "no picture yet\n"}, .ppm = {}};
    case CaptureResult::kNoSize:
      return {.reply = {.status = kHttpInternalError, .text = "no picture of a size to send\n"}, .ppm = {}};
    case CaptureResult::kNoMemory:
      return {.reply = {.status = kHttpUnavailable, .text = "no memory for a screenshot\n"}, .ppm = {}};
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
  // The admin is the route's one adder, and a take only brings the sums back to `0`, so they never pass
  // `kMousePendingMax` either way.
  const input::MouseMotion waiting = state.mouse.Waiting();
  const long pending_dx = waiting.dx + *dx;
  const long pending_dy = waiting.dy + *dy;
  if (labs(pending_dx) > kMousePendingMax || labs(pending_dy) > kMousePendingMax) {
    return {.status = kHttpUnavailable, .text = "the emulator is not reading the mouse\n"};
  }
  state.mouse.Add({.dx = static_cast<int>(*dx), .dy = static_cast<int>(*dy), .buttons = static_cast<unsigned>(*buttons)});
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
  state.card_change.store(*show == kCardShown ? CardChange::Show : CardChange::Hide, std::memory_order_release);
  return {};
}

std::optional<prvsly_replacement> TestApiCardChange() {
  State &state = TheState();
  switch (state.card_change.exchange(CardChange::None, std::memory_order_acq_rel)) {
    case CardChange::None:
      return std::nullopt;
    case CardChange::Hide:
      return prvsly_replacement{};
    case CardChange::Show:
      break;
  }
  return prvsly_replacement{.pixels = state.card.data(), .width = kTestCardWidth, .height = kTestCardHeight, .border = 0};
}

}  // namespace prvsly

#endif  // PRVSLY_TEST_API
