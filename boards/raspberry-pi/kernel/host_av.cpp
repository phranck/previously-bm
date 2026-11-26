/**
 * @file host_av.cpp
 * @brief The picture and sound: what every board has (see `host_av.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/host_av.hpp"

#include "boards/raspberry-pi/storage/card.hpp"
#include "core/screenshot/screen_capture.hpp"
#include "interface/test-api/testapi.hpp"

#include <optional>

void HostAv::Present(bool wait_vsync) {
  const ClockTicks start = ClockNow();
#if PRVSLY_TEST_API
  // The test card or the NeXT's picture, as the web UI asked for it.
  if (const std::optional<prvsly_replacement> change = prvsly::TestApiCardChange()) {
    SetReplacement(*change);
  }
  // A hold of the card the test loop asked for, taken between two frames, where the emulator holds no lock of the card
  // (`card::HoldIfRequested()`). Previous sleeps only while it runs ahead of real time (`Timing_Sync()` in
  // `third_party/previous/src/timing.c`), which in real-time mode it rarely does, so its waits can be seconds
  // apart, while a frame comes many times a second.
  prvsly::card::HoldIfRequested();
#endif
  // The admin's and the test build's pictures of the screen, copied between two frames.
  prvsly::TheScreenCapture().Present();
  m_pBeat->Beat(Core1Stage::RunningTasks);
  const ClockTicks captured = ClockNow();
  m_pBeat->Beat(Core1Stage::WritingLog);
  const ClockTicks tasks_done = ClockNow();
  m_pLog->Drain();
  m_pBeat->Beat(Core1Stage::ShowingFrame);
  const ClockTicks log_done = ClockNow();
  ShowFrame(wait_vsync);
  m_pBeat->Beat(Core1Stage::Emulating);
  m_Spent.capture += captured - start;
  m_Spent.tasks += tasks_done - captured;
  m_Spent.log += log_done - tasks_done;
  m_Spent.picture += ClockNow() - log_done;
}

prvsly_show_times HostAv::TakePresentTimes() {
  const prvsly::FlipCounts flips = m_Video.TakeFlipCounts();
  const prvsly_show_times times = {.capture = Seconds(m_Spent.capture),
                                   .tasks = Seconds(m_Spent.tasks),
                                   .log = Seconds(m_Spent.log),
                                   .picture = Seconds(m_Spent.picture),
                                   .flips_next = flips.next,
                                   .flips_same = flips.same,
                                   .flips_later = flips.later};
  m_Spent = {};
  return times;
}
