/**
 * @file emulator_routes.cpp
 * @brief The routes about the emulated NeXT: see `emulator_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-emulator/emulator_routes.hpp"

#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <algorithm>
#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathStart = "/api/kiosk/start";         ///< `POST`: lets the NeXT come back.
constexpr std::string_view kPathStop = "/api/kiosk/stop";           ///< `POST`: shuts NeXTSTEP down and holds the NeXT off.
constexpr std::string_view kPathRestart = "/api/kiosk/restart";     ///< `POST`: both, one after the other.
constexpr std::string_view kPathScreen = "/api/screen";             ///< `GET`: a picture of the screen.
constexpr std::string_view kPathPicture = "/api/picture";           ///< `GET`: a kept picture.
constexpr std::string_view kPathDeletePicture = "/api/picture/delete";  ///< `POST`: takes a kept picture away.
constexpr std::string_view kPathPiReboot = "/api/pi/reboot";        ///< `POST`: restarts the Pi at once, without asking the NeXT.
constexpr std::string_view kPathPiPowerOff = "/api/pi/poweroff";    ///< `POST`: shuts NeXTSTEP down, then switches the Pi off.

constexpr std::string_view kKeyName = "name";                      ///< The picture's name, in the query of `GET /api/picture` and the body of the delete.
constexpr std::string_view kKeySeconds = "seconds";                ///< Answered with `kReasonStillShuttingDown`: the wait that ran out.
constexpr std::string_view kKeyAction = "action";                  ///< Answered with `kReasonOnItsWay`: `kActionReboot` or `kActionPowerOff`.
constexpr std::string_view kKeyRunning = "running";                ///< In the status: whether the NeXT runs.
constexpr std::string_view kKeyHeld = "held";                      ///< In the status: whether the admin holds it off.
constexpr std::string_view kKeyConsoleActive = "console_active";   ///< In the status: whether the emulator can switch it on.
constexpr std::string_view kKeyUptime = "uptime_seconds";          ///< In the status: how long it has been running.
constexpr std::string_view kKeyJob = "job";                        ///< In the status: the last stop, restart or switching off of the Pi, and how it stands (`KioskJob::WriteRecord()`).
constexpr std::string_view kKeyPower = "power";                    ///< In the status: what the Pi is about to do, `kPowerRestart`, `kPowerOff` or `null` for neither.
constexpr std::string_view kPowerRestart = "restart";              ///< `power`: the Pi restarts once the NeXT is off.
constexpr std::string_view kPowerOff = "off";                      ///< `power`: the Pi switches off once the NeXT is off.

/// The room a picture's name is read into: `kPictureNameBytesMax` bytes; a longer name is no picture's.
using NameBuffer = std::array<char, kPictureNameBytesMax>;

}  // namespace

RouteAccess EmulatorRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool read = method == http::Method::kGet && (path == kPathScreen || path == kPathPicture);
  const bool change = method == http::Method::kPost &&
                      (path == kPathStart || path == kPathStop || path == kPathRestart || path == kPathDeletePicture || path == kPathPiReboot || path == kPathPiPowerOff);
  return read || change ? RouteAccess::kSession : RouteAccess::kNone;
}

void EmulatorRoutes::WriteStatus(json::Writer &body) const {
  const EmulatorRun run = m_pEmulator->Run();
  body.Key(kKeyRunning);
  body.Bool(run.running);
  body.Key(kKeyHeld);
  body.Bool(m_Kiosk.Held());
  body.Key(kKeyConsoleActive);
  body.Bool(run.ready);
  body.Key(kKeyUptime);
  if (run.uptime) {
    body.Integer(*run.uptime);
  } else {
    body.Null();
  }
  body.Key(kKeyJob);
  m_Job.WriteRecord(body);
  body.Key(kKeyPower);
  switch (run.power) {
  case PowerUnderWay::kRestart:
    body.String(kPowerRestart);
    break;
  case PowerUnderWay::kOff:
    body.String(kPowerOff);
    break;
  case PowerUnderWay::kNone:
    body.Null();
    break;
  }
}

void EmulatorRoutes::Report(const KioskOutcome &outcome, Answer &answer, std::string_view action) const {
  answer.SetStatus(outcome.finished ? http::kStatusOk : http::kStatusConflict);
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kAnswerKeyOk);
  body.Bool(outcome.finished);
  body.Key(kAnswerKeyReason);
  body.String(outcome.reason);
  if (outcome.seconds) {
    body.Key(kKeySeconds);
    body.Integer(*outcome.seconds);
  }
  if (!action.empty()) {
    body.Key(kKeyAction);
    body.String(action);
  }
  m_pStatus->WriteStatus(body);
  body.EndObject();
}

void EmulatorRoutes::RestartThePi(Answer &answer) const {
  Report({.finished = true, .reason = kReasonOnItsWay}, answer, kActionReboot);
  answer.RequestPower(PowerAction::kRestartAtOnce);
}

void EmulatorRoutes::Start(Answer &answer) {
  if (m_Job.Busy()) {
    answer.Refuse(http::kStatusConflict, kReasonKioskBusy);
    return;
  }
  Report(m_Kiosk.Start(), answer);
}

void EmulatorRoutes::RunJob(KioskJobKind kind, Answer &answer) {
  if (m_Job.Busy()) {
    answer.Refuse(http::kStatusConflict, kReasonKioskBusy);
    return;
  }
  m_Job.Begin(kind, m_pRunner);
  if (m_Job.State() != KioskJobState::kRunning) {
    AnswerJob(answer);
    return;
  }
  m_Job.SetAwaited(true);
  answer.Await(*this);
}

void EmulatorRoutes::AnswerJob(Answer &answer) {
  const KioskOutcome &outcome = m_Job.Outcome();
  // A switching off of the Pi asks the Pi only once NeXTSTEP has gone, so a NeXT that does not go is answered as such
  // and the Pi stays on; nothing is left asked of the Pi that a later switching off of the NeXT could set off.
  if (m_Job.Kind() != KioskJobKind::kPowerOff || !outcome.finished) {
    Report(outcome, answer);
    return;
  }
  Report({.finished = true, .reason = kReasonOnItsWay}, answer, kActionPowerOff);
  answer.RequestPower(PowerAction::kPowerOff);
}

bool EmulatorRoutes::Ready() const { return m_Job.State() != KioskJobState::kRunning; }

void EmulatorRoutes::Write(Answer &answer) {
  m_Job.SetAwaited(false);
  AnswerJob(answer);
}

void EmulatorRoutes::Dropped() { m_Job.SetAwaited(false); }

void EmulatorRoutes::ShowScreen(Answer &answer) {
  if (!m_pEmulator->Running()) {
    answer.Refuse(http::kStatusUnavailable, kReasonScreenNotRunning);
    return;
  }
  const std::optional<png::RgbImage> taken = m_pEmulator->Screen();
  if (!taken) {
    answer.Refuse(http::kStatusUnavailable, kReasonScreenUnreadable);
    return;
  }
  // The picture is valid only until the next is taken, and the writing pauses, in which a stop's job may take one of its own (`Kiosk`), so it is written from a copy.
  if (m_ScreenCopy.Span().size() < taken->rgb.size() && !m_ScreenCopy.Allocate(taken->rgb.size())) {
    answer.Refuse(http::kStatusUnavailable, kReasonScreenUnreadable);
    return;
  }
  std::ranges::copy(taken->rgb, m_ScreenCopy.Span().begin());
  const png::RgbImage picture{.width = taken->width, .height = taken->height, .rgb = m_ScreenCopy.Span()};
  const std::size_t room = png::PngBytesMax(picture.width, picture.height);
  if (room == 0) {
    answer.Refuse(http::kStatusUnavailable, kReasonScreenUnreadable);
    return;
  }
  BodyLeases<HeldBytesBody, kScreensLent>::Lease *lease = m_Screens.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  HeldBytesBody &body = lease->Held();
  const std::span<std::uint8_t> out = body.Room(room);
  if (out.empty()) {
    lease->Release();
    answer.Refuse(http::kStatusUnavailable, kReasonScreenUnreadable);
    return;
  }
  const std::size_t written = png::WritePng(picture, out, m_Pause);
  if (written == 0) {
    lease->Release();  // no answer holds it, so the next request may take it
    answer.Refuse(http::kStatusUnavailable, kReasonScreenUnreadable);
    return;
  }
  body.Hold(written);
  // Kept as well as sent, because a screenshot is a document; whether keeping it worked does not change what the browser gets.
  const std::optional<std::array<char, kKeptNameBytes>> kept = m_pPictures->Keep(out.first(written));
  answer.SetSource(*lease, kPngType);
  if (kept) {
    m_KeptName = *kept;
    static_cast<void>(answer.AddField(kKeptHeader, std::string_view(m_KeptName.data(), m_KeptName.size())));  // the first field a route adds always fits
  }
}

void EmulatorRoutes::ShowPicture(const Request &request, Answer &answer) {
  NameBuffer buffer{};
  const std::optional<std::size_t> length = http::QueryText(request.head->query, kKeyName, buffer);
  const std::optional<std::string_view> name = length ? PictureNameOf(std::string_view(buffer.data(), *length)) : std::nullopt;
  if (!name) {
    answer.Refuse(http::kStatusNotFound, kReasonNoSuchPicture);
    return;
  }
  const OpenedBody picture = m_pPictures->Open(*name);
  switch (picture.outcome) {
    case BodyOpen::kOpened:
      answer.SetSource(*picture.body, PictureContentType(*name));
      break;
    case BodyOpen::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonNoSuchPicture);
      break;
    case BodyOpen::kBusy:
      answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
      break;
  }
}

void EmulatorRoutes::DeletePicture(const Request &request, Answer &answer) {
  NameBuffer buffer{};
  std::optional<std::size_t> length;
  if (!request.body.empty()) {
    json::Document document;
    const std::array<std::string_view, 1> allowed{kKeyName};
    if (!document.Parse(request.body) || !document.Root().OnlyMembers(allowed)) {
      answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
      return;
    }
    const std::optional<json::Value> member = document.Root().Member(kKeyName);
    length = member ? member->Text(buffer) : std::nullopt;
  }
  const std::optional<std::string_view> name = length ? PictureNameOf(std::string_view(buffer.data(), *length)) : std::nullopt;
  if (!name || !m_pPictures->Remove(*name)) {
    answer.Refuse(http::kStatusNotFound, kReasonNoSuchPicture);
    return;
  }
  answer.Succeed();
}

void EmulatorRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  if (path == kPathStart) {
    Start(answer);
  } else if (path == kPathStop) {
    RunJob(KioskJobKind::kStop, answer);
  } else if (path == kPathRestart) {
    RunJob(KioskJobKind::kRestart, answer);
  } else if (path == kPathScreen) {
    ShowScreen(answer);
  } else if (path == kPathPicture) {
    ShowPicture(request, answer);
  } else if (path == kPathPiReboot) {
    RestartThePi(answer);
  } else if (path == kPathPiPowerOff) {
    RunJob(KioskJobKind::kPowerOff, answer);
  } else {
    DeletePicture(request, answer);
  }
}

}  // namespace prvsly::admin
