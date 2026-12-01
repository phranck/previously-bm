//
// testapi_test.cpp
//
// Tests the test build's endpoints without a device (interface/test-api/testapi.hpp): keys queued for the
// emulator and held once it took them, a repeated request id carried out once, a full queue refused; the mouse's
// movement added up and refused past its limit; the test card shown and the NeXT's picture shown again; and a
// screenshot refused without a frame buffer, without a size, without a frame, and taken where the emulator copies
// one while the request waits; and the cube's display refused while it has no buffer of its own.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/test-api/testapi.hpp"

#include "core/input/held_keys.hpp"
#include "core/input/usages.h"
#include "core/screenshot/screen_capture.hpp"
#include "core/testing/check.hpp"
#include "interface/test-api/test_card.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace {

using prvsly::test::Check;

constexpr const char *kKeys = "test API keys";
constexpr const char *kMouse = "test API mouse";
constexpr const char *kCard = "test API card";
constexpr const char *kScreen = "test API screen";

/// HTTP's statuses the endpoints answer: `200`, `400`, `500` and `503`.
constexpr int kOk = 200;
constexpr int kBadRequest = 400;
constexpr int kInternalError = 500;
constexpr int kUnavailable = 503;

/// A key's usage the tests press: `0x04`, A, the first key usage.
constexpr int kUsageA = 0x04;
/// The key changes the endpoints' queue holds: `63`, one place short of its `64`.
constexpr int kQueuedKeysMax = 63;
/// The largest movement one mouse request may ask for: `4096`; and the requests of it that fill what may wait,
/// `65536`: `16`.
constexpr int kMouseStepMax = 4096;
constexpr int kMouseStepsToLimit = 16;
/// Two movements the mouse test asks for, right and up, then right and down, whose sum the emulator takes.
constexpr input::MouseMotion kFirstMove = {.dx = 10, .dy = -5, .buttons = 0};
constexpr input::MouseMotion kSecondMove = {.dx = 2, .dy = 1, .buttons = 0};
/// The buttons the mouse test holds: the left one, bit `0`.
constexpr unsigned kLeftButton = 1U;

/// The fixture's frame buffer and the part of it shown: `4` by `3` pixels.
constexpr int kFrameColumns = 4;
constexpr int kFrameRows = 3;
/// A binary PPM's header for it: `"P6\n4 3\n255\n"`.
constexpr const char *kFramePpmHeader = "P6\n4 3\n255\n";
/// The bytes a pixel of the PPM takes: `3`.
constexpr std::size_t kPpmBytesPerPixel = 3;

/// The fixture's frame buffer, all black.
std::array<std::uint16_t, static_cast<std::size_t>(kFrameColumns) * kFrameRows> frame_pixels{};

/**
 * @brief Waits as the admin does, with the emulator copying a frame meanwhile.
 * @param milliseconds How long the caller waits, `kCapturePollMs`; not waited here.
 */
void WaitWithAFrame(unsigned milliseconds) {
  static_cast<void>(milliseconds);
  prvsly::TheScreenCapture().Present();
}

/**
 * @brief Waits as the admin does, with the emulator showing no frame.
 * @param milliseconds How long the caller waits, `kCapturePollMs`; not waited here.
 */
void WaitWithoutAFrame(unsigned milliseconds) { static_cast<void>(milliseconds); }

/**
 * @brief A mouse request's query.
 * @param move The movement asked for; its buttons are not read.
 * @param buttons The buttons held, from `0` to `7`.
 * @param rest What follows, such as `"&id=3"`; empty for nothing.
 * @return The query, `"dx=...&dy=...&buttons=..."` and REST.
 */
std::string MouseQuery(const input::MouseMotion &move, unsigned buttons, const char *rest) {
  return "dx=" + std::to_string(move.dx) + "&dy=" + std::to_string(move.dy) + "&buttons=" + std::to_string(buttons) +
         rest;
}

/**
 * @brief Takes every key change the emulator would take now.
 * @return How many there were.
 */
int TakeKeys() {
  int taken = 0;
  while (prvsly::TestApiKeyEvent()) {
    ++taken;
  }
  return taken;
}

void TestKeys() {
  Check(prvsly::TestApiKey("usage=4").status == kBadRequest && prvsly::TestApiKey("usage=3&pressed=1").status == kBadRequest &&
            prvsly::TestApiKey("usage=4&pressed=3").status == kBadRequest &&
            prvsly::TestApiKey("usage=4&pressed=1&id=x").status == kBadRequest,
        kKeys, "a usage or pressed missing or outside its range, or an id not a number, is refused");
  Check(!prvsly::TestApiKeyEvent(), kKeys, "a refused request queues nothing");

  Check(prvsly::TestApiKey("usage=4&pressed=1").status == kOk, kKeys, "a press is queued");
  Check(!prvsly::TestApiKeyDown(kUsageA), kKeys, "a key queued is not held before the emulator takes it");
  const std::optional<input::KeyChange> press = prvsly::TestApiKeyEvent();
  Check(press && press->usage == kUsageA && press->pressed && prvsly::TestApiKeyDown(kUsageA), kKeys,
        "the emulator takes the press, and the key is held");
  Check(prvsly::TestApiKey("usage=4&pressed=0").status == kOk && TakeKeys() == 1 && !prvsly::TestApiKeyDown(kUsageA),
        kKeys, "a release lets it go");
  Check(!prvsly::TestApiKeyDown(-1) && !prvsly::TestApiKeyDown(static_cast<int>(input::kUsageCount)), kKeys,
        "no usage outside 0 to 255 is held");

  Check(prvsly::TestApiKey("usage=4&pressed=2").status == kOk, kKeys, "a tap is queued");
  const std::optional<input::KeyChange> down = prvsly::TestApiKeyEvent();
  const std::optional<input::KeyChange> up = prvsly::TestApiKeyEvent();
  Check(down && down->pressed && up && !up->pressed && !prvsly::TestApiKeyEvent(), kKeys,
        "a tap is a press and its release, queued together");

  Check(prvsly::TestApiKey("usage=4&pressed=2&id=7").status == kOk &&
            prvsly::TestApiKey("usage=4&pressed=2&id=7").status == kOk && TakeKeys() == 2,
        kKeys, "a request sent again with the same id is answered and carried out once");
  Check(prvsly::TestApiKey("usage=4&pressed=2&id=8").status == kOk && TakeKeys() == 2, kKeys,
        "the next id is carried out");

  Check(prvsly::TestApiKey("usage=224&pressed=1").status == kOk && TakeKeys() == 1 &&
            (prvsly::TestApiKeyModifiers() & PRVSLY_MODIFIER_LEFT_CONTROL) != 0U,
        kKeys, "a modifier held shows in the modifier byte");
  Check(prvsly::TestApiKey("usage=224&pressed=0").status == kOk && TakeKeys() == 1 && prvsly::TestApiKeyModifiers() == 0U,
        kKeys, "and leaves it once let go");

  bool all_queued = true;
  for (int index = 0; index < kQueuedKeysMax; ++index) {
    all_queued = all_queued && prvsly::TestApiKey("usage=4&pressed=1").status == kOk;
  }
  const prvsly::TestApiReply full = prvsly::TestApiKey("usage=4&pressed=1");
  Check(all_queued && full.status == kUnavailable && std::string(full.Reason()) == "the emulator is not reading keys",
        kKeys, "a key the queue has no room for is refused with 503");
  Check(prvsly::TestApiKey("usage=4&pressed=2&id=9").status == kUnavailable, kKeys,
        "and so is a tap with only one place left");
  Check(TakeKeys() == kQueuedKeysMax, kKeys, "the queued keys are all taken");
  Check(prvsly::TestApiKey("usage=4&pressed=2&id=9").status == kOk && TakeKeys() == 2, kKeys,
        "a request refused for room is carried out when sent again with its id");
  Check(prvsly::TestApiKey("usage=4&pressed=0").status == kOk && TakeKeys() == 1, kKeys, "A is let go at the end");
}

void TestMouse() {
  Check(prvsly::TestApiMouse("dx=1&dy=1").status == kBadRequest &&
            prvsly::TestApiMouse("dx=4097&dy=0&buttons=0").status == kBadRequest &&
            prvsly::TestApiMouse("dx=0&dy=0&buttons=8").status == kBadRequest &&
            prvsly::TestApiMouse("dx=0&dy=0&buttons=0&id=-1").status == kBadRequest,
        kMouse, "a value missing or outside its range is refused");
  Check(prvsly::TestApiMouse(MouseQuery(kFirstMove, kLeftButton, "")).status == kOk &&
            prvsly::TestApiMouse(MouseQuery(kSecondMove, kLeftButton, "&id=3")).status == kOk &&
            prvsly::TestApiMouse(MouseQuery(kSecondMove, kLeftButton, "&id=3")).status == kOk,
        kMouse, "movements are taken, and one sent again with its id is answered");
  const input::MouseMotion taken = prvsly::TestApiMouseTake();
  Check(taken.dx == kFirstMove.dx + kSecondMove.dx && taken.dy == kFirstMove.dy + kSecondMove.dy &&
            taken.buttons == kLeftButton,
        kMouse, "the emulator takes their sum once, and the buttons the last one held");
  const input::MouseMotion again = prvsly::TestApiMouseTake();
  Check(again.dx == 0 && again.dy == 0 && again.buttons == kLeftButton, kMouse,
        "after which no movement waits and the buttons stay held");

  bool all_taken = true;
  for (int index = 0; index < kMouseStepsToLimit; ++index) {
    all_taken = all_taken && prvsly::TestApiMouse("dx=4096&dy=-4096&buttons=0").status == kOk;
  }
  const prvsly::TestApiReply refused = prvsly::TestApiMouse("dx=1&dy=0&buttons=0");
  Check(all_taken && refused.status == kUnavailable &&
            std::string(refused.Reason()) == "the emulator is not reading the mouse",
        kMouse, "a movement past what may wait is refused with 503");
  const input::MouseMotion limit = prvsly::TestApiMouseTake();
  Check(limit.dx == kMouseStepsToLimit * kMouseStepMax && limit.dy == -kMouseStepsToLimit * kMouseStepMax, kMouse,
        "and what waited is taken whole");
}

void TestCard() {
  Check(prvsly::TestApiCard("").status == kBadRequest && prvsly::TestApiCard("show=2").status == kBadRequest, kCard,
        "a show missing or other than 0 or 1 is refused");
  Check(!prvsly::TestApiCardChange(), kCard, "nothing changes before a request");
  Check(prvsly::TestApiCard("show=1").status == kOk, kCard, "the card is asked for");
  const std::optional<prvsly_replacement> shown = prvsly::TestApiCardChange();
  Check(shown && shown->pixels != nullptr && shown->width == prvsly::kTestCardWidth &&
            shown->height == prvsly::kTestCardHeight,
        kCard, "the next frame shows the drawn card in place of the NeXT's picture");
  Check(!prvsly::TestApiCardChange(), kCard, "and the frame after it changes nothing");
  Check(prvsly::TestApiCard("show=0").status == kOk, kCard, "the NeXT's picture is asked for");
  const std::optional<prvsly_replacement> hidden = prvsly::TestApiCardChange();
  Check(hidden && hidden->pixels == nullptr, kCard, "the next frame shows the NeXT's picture again");
}

void TestScreen() {
  const prvsly::TestApiScreenshot before = prvsly::TestApiTakeScreen(prvsly::TheScreenCapture(), WaitWithAFrame);
  Check(before.reply.status == kUnavailable && std::string(before.reply.Reason()) == "no picture yet" &&
            before.ppm.empty(),
        kScreen, "no screenshot before the frame buffer is there");

  prvsly::TheScreenCapture().SetFrameBuffer({.pixels = frame_pixels.data(),
                                             .pitch_bytes = kFrameColumns * static_cast<int>(sizeof(std::uint16_t)),
                                             .rows = kFrameRows});
  prvsly::TheScreenCapture().SetView({.left = 0, .top = 0, .width = 0, .height = kFrameRows});
  const prvsly::TestApiScreenshot no_size = prvsly::TestApiTakeScreen(prvsly::TheScreenCapture(), WaitWithAFrame);
  Check(no_size.reply.status == kInternalError && std::string(no_size.reply.Reason()) == "no picture of a size to send",
        kScreen, "no screenshot of a part without a size");

  prvsly::TheScreenCapture().SetView({.left = 0, .top = 0, .width = kFrameColumns, .height = kFrameRows + 1});
  const prvsly::TestApiScreenshot past = prvsly::TestApiTakeScreen(prvsly::TheScreenCapture(), WaitWithAFrame);
  Check(past.reply.status == kUnavailable && std::string(past.reply.Reason()) == "the emulator showed no frame", kScreen,
        "no screenshot of a part past the frame buffer's rows");

  prvsly::TheScreenCapture().SetView({.left = 0, .top = 0, .width = kFrameColumns, .height = kFrameRows});
  const prvsly::TestApiScreenshot taken = prvsly::TestApiTakeScreen(prvsly::TheScreenCapture(), WaitWithAFrame);
  const std::string header(kFramePpmHeader);
  Check(taken.reply.status == kOk && taken.ppm.size() == header.size() + (static_cast<std::size_t>(kFrameColumns) *
                                                                          kFrameRows * kPpmBytesPerPixel) &&
            std::string(taken.ppm.begin(), taken.ppm.begin() + static_cast<std::ptrdiff_t>(header.size())) == header,
        kScreen, "the frame copied while the request waits is answered as a PPM");

  const prvsly::TestApiScreenshot cube = prvsly::TestApiTakeScreen(prvsly::TheCubeCapture(), WaitWithAFrame);
  Check(cube.reply.status == kUnavailable && std::string(cube.reply.Reason()) == "no picture yet" && cube.ppm.empty(),
        kScreen, "the cube's display has no picture while the emulator copies none, whatever the console's shows");

  const prvsly::TestApiScreenshot late = prvsly::TestApiTakeScreen(prvsly::TheScreenCapture(), WaitWithoutAFrame);
  Check(late.reply.status == kUnavailable && std::string(late.reply.Reason()) == "the emulator showed no frame", kScreen,
        "no screenshot where the emulator shows no frame in time");
}

}  // namespace

int main() {
  TestKeys();
  TestMouse();
  TestCard();
  TestScreen();
  return prvsly::test::Finish();
}
