/**
 * @file video_output.cpp
 * @brief The Pi 4 and Pi 5 display: see `video_output.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/picture/video_output.hpp"

#include "boards/raspberry-pi/picture/log_source.hpp"
#include "boards/raspberry-pi/picture/published_picture.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/log/log_device.hpp"
#include "core/picture/clock_refresh.hpp"
#include "core/picture/take_port.hpp"
#include "core/watch/display_plan.hpp"
#include "boards/raspberry-pi/display/board/plugged_ports.hpp"

#include <circle/timer.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace {

/// The scale `Allocate()` lays the whole buffer out at: `1.0`, as large as
/// the screen takes, until the emulator sets its own view with the `scale`
/// setting.
constexpr double kWholeScale = 1.0;
/// The ticks of Circle's clock from one refresh to the next without a
/// display: `16666`, `CLOCKHZ` over `prvsly::kClockRefreshHz`, 60 Hz to the
/// clock's microsecond (`Pi4Video::WaitForClockRefresh()`).
constexpr std::uint64_t kClockRefreshTicks = CLOCKHZ / prvsly::kClockRefreshHz;

}  // namespace

void Pi4Video::Initialize(Driver driver, unsigned lines, prvsly::Workers &workers) {
  m_pWorkers = &workers;
  m_Driver = driver;
  if (driver == Driver::Kms) {
    // The mode the resolution setting asks for, until the emulator asks for
    // its frame rate (MatchRate()); a display plugged in before that gets it.
    m_Rate = kms::ModeRequest{.fps = kms::kStartingRequest.fps,
                              .audio_sample_rate = kms::kStartingRequest.audio_sample_rate,
                              .lines = lines};
  }
  const kms::Size display = av::QueryDisplaySize();
  if (!m_Framebuffer.Initialize(display)) {
    // Without a display the firmware may give no framebuffer. The NeXT runs
    // all the same, its frames in the emulator's buffer alone, which the
    // admin's screenshots and the screen look read.
    prvsly::LogLine(av::kLogSource, LogNotice) << "No framebuffer: the NeXT runs without a display";
    FlushStartupLog();
    return;
  }
  m_Display = display;
  m_bHaveFramebuffer = true;
  FlushStartupLog();

  // The direct display driver takes over from the firmware's framebuffer,
  // which stays as the fall back if it can't.
  if (driver != Driver::Firmware) {
    static_cast<void>(TakeConsole(std::nullopt));
  }
  FlushStartupLog();
}

std::unique_ptr<av::KmsScreen> Pi4Video::AttachKms(std::optional<unsigned> only) {
  auto screen = std::make_unique<av::KmsScreen>();
  if (!screen->Attach(m_Framebuffer.Memory(), m_Framebuffer.Pitch(), only, m_Rate.value_or(kms::kStartingRequest))) {
    return nullptr;
  }
  prvsly::LogLine(av::kLogSource, LogNotice) << "Picture by the kernel's display lists on the HVS";
  return screen;
}

bool Pi4Video::TakeConsole(std::optional<unsigned> port) {
  return prvsly::TakePort(
      [&] {
        m_Kms = AttachKms(port);
        if (!m_Kms && port) {
          m_Kms = AttachKms(std::nullopt);
        }
        return m_Kms != nullptr;
      },
      [&] { static_cast<void>(SetMode()); },
      [&] {
        m_bKmsResize = false;
        LayOut();
        return m_Kms != nullptr;
      });
}

void Pi4Video::TakeDisplays() {
  const unsigned came = m_nDisplayCame.exchange(0, std::memory_order_acquire);
  const unsigned went = m_nDisplayWent.exchange(0, std::memory_order_acquire);
  const bool check = std::exchange(m_bSecondCheck, false);
  if (came == 0 && went == 0 && !check) {
    return;
  }
  if (m_Driver == Driver::Firmware) {
    if (came != 0) {
      m_nDisplayTaken.store(came, std::memory_order_release);
    }
    return;
  }
  AwaitPicture();
  const DisplayChange change{.came = came != 0 ? std::optional<unsigned>{came - 1} : std::nullopt,
                             .went = went != 0 ? std::optional<unsigned>{went - 1} : std::nullopt};
  const ConsolePlan plan = PlanConsole(ConsolePort(), change, kms::PluggedPorts());
  if (plan.left && plan.take) {
    prvsly::LogLine(av::kLogSource, LogNotice) << "HDMI" << *plan.left << ": the picture moves to HDMI" << *plan.take;
  }
  if (plan.kept && change.came) {
    prvsly::LogLine(av::kLogSource, LogNotice)
        << "HDMI" << *change.came << ": the picture stays on HDMI" << *plan.kept << ", whose display is still plugged in";
  }
  if (plan.take) {
    MoveConsole(*plan.take);
  }
  FollowSecond(change.came);
}

std::optional<unsigned> Pi4Video::ConsolePort() const {
  return m_Kms ? std::optional<unsigned>{m_Kms->Port()} : std::nullopt;
}

prvsly::ShownPicture Pi4Video::Shown() const {
  if (m_Kms) {
    const kms::Size size = m_Kms->Size();
    const std::optional<unsigned> second = m_Second.Port();
    return {.width = static_cast<std::uint16_t>(size.width),
            .height = static_cast<std::uint16_t>(size.height),
            .port = static_cast<std::uint8_t>(m_Kms->Port()),
            .sent = true,
            .second_port = second ? static_cast<std::uint8_t>(*second) : prvsly::kFirmwarePort,
            .second_open = m_Second.Opened()};
  }
  if (m_bHaveFramebuffer) {
    return {.width = static_cast<std::uint16_t>(m_Display.width),
            .height = static_cast<std::uint16_t>(m_Display.height),
            .port = prvsly::kFirmwarePort,
            .sent = true};
  }
  return {};
}

void Pi4Video::MoveConsole(unsigned port) {
  m_Second.Release();
  if (m_Kms) {
    m_Kms->Release();
    m_Kms.reset();
  }
  static_cast<void>(TakeConsole(port));
  m_nDisplayTaken.store(port + 1, std::memory_order_release);
}

void Pi4Video::FollowSecond(std::optional<unsigned> renew) {
  const auto plugged = kms::PluggedPorts();
  const SecondPlan plan = PlanSecond<plugged.size()>({.console = ConsolePort(),
                                                      .shown = m_Second.Port(),
                                                      .came = renew,
                                                      .opened = m_Second.Opened(),
                                                      .two_screens = m_Kms && m_Kms->CanShowSecond(),
                                                      .plugged = plugged});
  switch (plan.step) {
    case SecondStep::Keep:
      return;
    case SecondStep::Release:
      m_Second.Release();
      return;
    case SecondStep::Show:
      static_cast<void>(
          m_Second.Show(*m_Kms, plan.port, m_Driver == Driver::Kms ? m_Rate : std::nullopt, m_fScale));
      return;
  }
}

int Pi4Video::OpenSecond(int width, int height, uint16_t **pixels, int *pitch) {
  AwaitPicture();
  // Without a display at the start there is no driver to ask yet, and the
  // buffer is given all the same: a display plugged in later may show it
  // (FollowSecond() asks the board then).
  if (m_Driver == Driver::Firmware || (m_Kms && !m_Kms->CanShowSecond()) ||
      !m_Second.Open(width, height, pixels, pitch)) {
    return -1;
  }
  m_bSecondCheck = true;
  return 0;
}

av::SourcePicture Pi4Video::Source() const {
  if (Bordered()) {
    const kms::Size size = m_BorderedLayout.size;
    return {.pixels = m_Bordered.Span(), .pitch = size.width, .view = {.left = 0, .top = 0, .width = size.width, .height = size.height}};
  }
  if (Replaced()) {
    const auto width = static_cast<unsigned>(m_Replacement.width);
    const auto height = static_cast<unsigned>(m_Replacement.height);
    return {.pixels = {m_Replacement.pixels, std::size_t{width} * height},
            .pitch = width,
            .view = {.left = 0, .top = 0, .width = width, .height = height}};
  }
  return {.pixels = m_Source.Span(), .pitch = m_nSourceWidth, .view = m_View};
}

bool Pi4Video::Replaced() const { return prvsly_replacement_present(&m_Replacement) != 0; }

bool Pi4Video::Bordered() const {
  return Replaced() && !m_Bordered.Empty() &&
         m_Bordered.Span().size() == std::size_t{m_BorderedLayout.size.width} * m_BorderedLayout.size.height;
}

void Pi4Video::FitBorder() {
  if (!Replaced()) {
    m_Bordered.Reset();
    return;
  }
  const av::Bordered layout = av::BorderPicture(DisplaySize(), {.width = static_cast<unsigned>(m_Replacement.width),
                                                                .height = static_cast<unsigned>(m_Replacement.height)});
  const std::size_t pixels = std::size_t{layout.size.width} * layout.size.height;
  if (m_Bordered.Span().size() != pixels && !m_Bordered.Allocate(pixels)) {
    return;
  }
  m_BorderedLayout = layout;
  m_Bordered.Fill(m_Replacement.border);
  CopyIntoBorder();
}

void Pi4Video::CopyIntoBorder() {
  if (!Bordered()) {
    return;
  }
  const auto width = static_cast<std::size_t>(m_Replacement.width);
  const auto height = static_cast<std::size_t>(m_Replacement.height);
  const std::span<const std::uint16_t> picture{m_Replacement.pixels, width * height};
  const std::span<std::uint16_t> bordered = m_Bordered.Span();
  for (std::size_t row = 0; row < height; ++row) {
    const std::size_t start = (m_BorderedLayout.top + row) * m_BorderedLayout.size.width + m_BorderedLayout.left;
    std::ranges::copy(picture.subspan(row * width, width), bordered.subspan(start, width).begin());
  }
}

av::ViewRequest Pi4Video::Request(av::PictureFit fit) const {
  if (Replaced()) {
    const av::ViewRect shown = Source().view;
    return {.view_height = shown.height,
            .aspect = static_cast<double>(shown.width) / shown.height,
            .scale = kWholeScale,
            .fit = av::PictureFit::WholeMultiples};
  }
  return {.view_height = m_View.height, .aspect = m_fAspect, .scale = m_fScale, .fit = fit};
}

void Pi4Video::LayOut() {
  if (!m_bHaveFramebuffer && !m_Kms) {
    return;
  }
  FitBorder();
  const av::ViewRect view = Source().view;
  if (view.width == 0 || view.height == 0) {
    return;
  }
  if (m_Kms) {
    SetViewKms();
    return;
  }
  m_Framebuffer.Place(Request(av::PictureFit::WholeMultiples), view);
}

void Pi4Video::SetReplacement(const prvsly_replacement &replacement) {
  AwaitPicture();
  const bool was = Replaced();
  const av::ViewRect before = Source().view;
  m_Replacement = prvsly_replacement_present(&replacement) != 0 ? replacement : prvsly_replacement{};
  const av::ViewRect after = Source().view;
  // Only another picture or another size is laid out again: new pixels of
  // the same size are read with the next frame.
  if ((m_bHaveFramebuffer || m_Kms) && (was != Replaced() || before.width != after.width || before.height != after.height)) {
    LayOut();
  }
}

int Pi4Video::Allocate(int width, int height, uint16_t **pixels, int *pitch) {
  AwaitPicture();
  if (width <= 0 || height <= 0) {
    return -1;
  }
  const auto columns = static_cast<unsigned>(width);
  const auto lines = static_cast<unsigned>(height);
  if (!m_Source.Allocate(std::size_t{columns} * lines)) {
    m_nSourceWidth = 0;
    return -1;
  }
  m_nSourceWidth = columns;
  m_Source.Fill(0);
  *pixels = m_Source.Span().data();
  *pitch = width * static_cast<int>(sizeof(std::uint16_t));
  SetView({.left = 0, .top = 0, .width = width, .height = height, .aspect = static_cast<double>(width) / height},
          kWholeScale);
  return 0;
}

void Pi4Video::SetView(const HostView &view, double scale) {
  AwaitPicture();
  if (view.left < 0 || view.top < 0 || view.width <= 0 || view.height <= 0) {
    return;
  }
  m_View = {.left = static_cast<unsigned>(view.left),
            .top = static_cast<unsigned>(view.top),
            .width = static_cast<unsigned>(view.width),
            .height = static_cast<unsigned>(view.height)};
  m_fAspect = view.aspect;
  if (scale != m_fScale) {
    static_cast<void>(m_Second.LayOut(scale));
  }
  m_fScale = scale;
  // A picture shown in place of the emulator's keeps its place; the view is
  // laid out when it goes.
  if (!Replaced()) {
    LayOut();
  }
}

void Pi4Video::SetViewKms() {
  const av::ViewRect view = Source().view;
  const av::Placement placement = av::PlaceView(m_Kms->Size(), Request(av::PictureFit::Fill), av::kHvsAlignment);
  // The HVS takes the view as it is and scales it: sharply at a whole
  // multiple of the view's height, smoothly at any other size, where
  // nearest neighbour would show some lines more often than others or
  // leave some out.
  if (m_Kms->ShowPicture({.source = {.width = view.width, .height = view.height},
                           .left = placement.left,
                           .top = placement.top,
                           .shown = {.width = placement.width, .height = placement.height},
                           .nearest = placement.whole_multiple})) {
    return;
  }
  // The port runs its own mode by now (TakeConsole()), so no other mode
  // comes that would show it. Back to the firmware's framebuffer.
  prvsly::LogLine(av::kLogSource, LogWarning) << "Can't show the picture on the HVS; using the framebuffer";
  m_Second.Release();
  m_Kms->Release();
  m_Kms.reset();
  LayOut();
}

void Pi4Video::Present(bool wait_vsync) {
  if (m_Source.Empty()) {
    return;
  }
  TakeDisplays();
  // The last frame's job may have fallen back to the framebuffer, and
  // TakeDisplays() may have moved the picture, so both are settled first.
  AwaitPicture();
  prvsly::PublishPicture(Shown());
  if (!m_bHaveFramebuffer && !m_Kms) {
    return;
  }
  // On the HVS the worker shows the frame and returns, and core 1 waits for
  // the refresh in AwaitRefresh(); the firmware's framebuffer waits on the
  // worker.
  m_bWaitVsync = wait_vsync && !m_Kms;
  m_nRefreshFrom = m_Kms ? m_Kms->FrameCount() : 0;
  while (!m_pWorkers->Post(m_PictureJob)) {
  }
}

void Pi4Video::AwaitRefresh() {
  if (m_Source.Empty()) {
    return;
  }
  // The job may drop m_Kms as it falls back to the framebuffer, so m_Kms is
  // read once it is done.
  AwaitPicture();
  if (m_Kms) {
    static_cast<void>(m_Kms->WaitForRefresh(m_nRefreshFrom));
  } else if (!m_bHaveFramebuffer) {
    WaitForClockRefresh();
  }
}

void Pi4Video::WaitForClockRefresh() {
  const std::uint64_t due = prvsly::NextClockRefresh(m_nClockRefresh, CTimer::GetClockTicks64(), kClockRefreshTicks);
  while (CTimer::GetClockTicks64() < due) {
  }
  m_nClockRefresh = due;
}

void Pi4Video::RunPictureJob(void *context) { static_cast<Pi4Video *>(context)->PresentOnWorker(); }

void Pi4Video::PresentOnWorker() {
  CopyIntoBorder();
  if (m_Kms) {
    if (m_bKmsResize && Source().view.width > 0) {
      m_bKmsResize = false;
      FitBorder();
      SetViewKms();
    }
    // SetViewKms() may have fallen back to the framebuffer, or to nothing
    // without one.
    if (m_Kms) {
      PresentKms();
      // Paced by the console's output: the cube's display is drawn only
      // where it takes the frame without waiting.
      m_Second.Present();
      return;
    }
  }
  if (m_bHaveFramebuffer) {
    PresentFramebuffer(m_bWaitVsync);
  }
}

void Pi4Video::PresentFramebuffer(bool wait_vsync) {
  m_Framebuffer.DrawSharp(Source());
  m_Framebuffer.Flip(wait_vsync);
}

void Pi4Video::PresentKms() {
  const av::SourcePicture source = Source();
  // Nothing to draw or show when the screen already shows the view as it
  // is; a wait for the refresh is waited for on core 1 all the same.
  if (m_Kms->ShowsView(source)) {
    return;
  }
  m_Kms->PresentView(source);
}

bool Pi4Video::FrameReady() const { return m_PictureJob.Idle() && (!m_Kms || m_Kms->CanPresent()); }

kms::Size Pi4Video::DisplaySize() const {
  AwaitPicture();
  return m_Kms ? m_Kms->Size() : m_Display;
}

bool Pi4Video::MatchRate(double fps, unsigned audio_fs, unsigned lines) {
  AwaitPicture();
  m_Rate = kms::ModeRequest{.fps = fps, .audio_sample_rate = audio_fs, .lines = lines};
  return SetMode();
}

bool Pi4Video::SetMode() {
  if (!m_Kms || m_Driver != Driver::Kms || !m_Rate) {
    return false;
  }
  const av::RateMatch match = m_Kms->MatchRate(*m_Rate);
  if (match.resized) {
    // A new size: the picture is laid out again before the next frame.
    m_bKmsResize = true;
  }
  m_Second.MatchRate(*m_Rate, m_fScale);
  return match.changed;
}

bool Pi4Video::ResolutionChoice() const {
  AwaitPicture();
  return m_Kms && m_Driver == Driver::Kms;
}

void Pi4Video::Blank() {
  AwaitPicture();
  if (m_Kms) {
    m_Kms->Blank();
    m_Second.Blank();
    return;
  }
  if (m_bHaveFramebuffer) {
    m_Framebuffer.Clear();
  }
}
