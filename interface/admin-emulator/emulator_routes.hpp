/**
 * @file emulator_routes.hpp
 * @brief The routes about the emulated NeXT: starting, stopping and restarting it, the Pi's restart at once and its switching off after the NeXT, a picture of its screen, and the pictures kept.
 *
 * | Route                         | What it does                                                              |
 * |-------------------------------|---------------------------------------------------------------------------|
 * | `POST /api/kiosk/start`       | Lets the NeXT come back (`Kiosk::Start()`).                               |
 * | `POST /api/kiosk/stop`        | Shuts NeXTSTEP down and holds the NeXT off (`Kiosk::Stop()`).             |
 * | `POST /api/kiosk/restart`     | Both, one after the other (`Kiosk::Restart()`).                           |
 * | `POST /api/pi/reboot`         | Restarts the Pi at once, without asking the NeXT (`PowerAction::kRestartAtOnce`). |
 * | `POST /api/pi/poweroff`       | A stop, then the Pi switches off (`PowerAction::kPowerOff`).              |
 * | `GET /api/screen`             | A picture of the screen as a PNG, kept as well as sent.                   |
 * | `GET /api/picture?name=`      | A kept picture, by its name.                                              |
 * | `POST /api/picture/delete`    | Takes a kept picture away, by the `name` its JSON body gives.             |
 *
 * Every route needs a session, which the frame sees to before the set is
 * asked, and every POST an `Origin` of this machine's own page. The five
 * operations answer `{"ok": ..., "reason": ..., <the status>}`, `200` where
 * they did what was asked and `409` where not, as the Python service's
 * `{"ok": finished, **told, **self._status()}` does; the status is the whole
 * of `GET /api/status` (`StatusPart`), of which the set is itself a part:
 * `running`, `held`, `console_active`, `uptime_seconds`, `job` and `power`.
 *
 * The Pi's two routes answer `kReasonOnItsWay` with the `action`,
 * `kActionReboot` or `kActionPowerOff`, as the page's `BoardAnswer` reads
 * it, and end the connection; the Pi acts only once that answer is out
 * (`Answer::RequestPower()`, P059's decision 22). The restart does not ask the
 * NeXT, so NeXTSTEP's disks are left as after a power cut: it is the way out
 * of a NeXT that does not switch itself off, which `POST /api/reboot` waits
 * for. The switching off is a stop first, and the Pi is asked only once the
 * stop finished; a stop that did not is answered as it is for
 * `POST /api/kiosk/stop`, with `409`, and the Pi stays on.
 *
 * A picture of the screen goes out with `X-Previously-Kept` naming the file
 * it was kept as, and without it where it could not be kept. No route reads
 * a path: a picture is asked for by a name, which `PictureNameOf()` reads.
 *
 * A picture goes out piece by piece while other requests are answered, so
 * each answer has a body of its own, lent until its connection is done with
 * it (`BodyLeases`): a picture of the screen in one of `kScreensLent` bodies,
 * a kept picture in one its store lends. A request that finds every body of
 * its kind lent is answered `503` with `kReasonBodiesBusy`. A stop, a restart of the
 * NeXT and a switching off of the Pi take as long as NeXTSTEP takes to shut
 * down, up to `kShutdownSeconds`, so each runs as a long job (`KioskJob`)
 * where the runner the set was given runs it: on the Pi in a task of its
 * own. Its request is answered once the job is done (`LateAnswer`), and the
 * admin answers every other request meanwhile; the status says that the job
 * runs, as `job`. While a job runs, or its answer is not out yet, a stop, a
 * restart, a start and a switching off are answered `409` with
 * `kReasonKioskBusy`, and the NeXT is asked nothing.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_ROUTES_HPP_

#include "core/memory/heap_array.hpp"
#include "core/png/png_writer.hpp"
#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-emulator/kiosk.hpp"
#include "interface/admin-emulator/kiosk_job.hpp"
#include "interface/admin-emulator/pictures.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/job_runner.hpp"
#include "interface/admin-frame/late_answer.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/status_part.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The header that names the file a picture of the screen was kept as: `"X-Previously-Kept"`, which the page reads (`KEPT_HEADER` in `interface/app/service.js`).
inline constexpr std::string_view kKeptHeader = "X-Previously-Kept";

/// The NeXT does not run, so there is no screen to take: answered `503`.
inline constexpr std::string_view kReasonScreenNotRunning = "screen.not-running";
/// The screen could not be read or written as a picture: answered `503`.
inline constexpr std::string_view kReasonScreenUnreadable = "screen.unreadable";
/// No picture of that name is kept: answered `404`.
inline constexpr std::string_view kReasonNoSuchPicture = "picture.no-such";
/// The Pi restarts or switches off once the answer is out, with the `action` the request named: answered `200`.
inline constexpr std::string_view kReasonOnItsWay = "board.on-its-way";
/// The `action` of `POST /api/pi/reboot`'s answer: `"reboot"`, the page's `BoardAction`.
inline constexpr std::string_view kActionReboot = "reboot";
/// The `action` of `POST /api/pi/poweroff`'s answer: `"poweroff"`, the page's `BoardAction`.
inline constexpr std::string_view kActionPowerOff = "poweroff";

/// How many pictures of the screen go out at once: `2`. Each is a PNG of up to `png::PngBytesMax()` of the screen's size, megabytes for a NeXT's, kept for the next once it is out; a third request while two still go out is answered `503` with `kReasonBodiesBusy`.
inline constexpr std::size_t kScreensLent = 2;

/** @brief The set of routes about the emulated NeXT, and the late answer of its long jobs. */
class EmulatorRoutes final : public Routes, public StatusPart, public LateAnswer {
public:
  /**
   * @brief The routes over an emulator and the pictures kept of it.
   * @param emulator The emulator; it outlives the set.
   * @param pictures Where pictures are kept; it outlives the set.
   * @param status The machine's whole status, which the operations' answers carry (`MachineRoutes`); it outlives the set.
   * @param pause Called now and then while a picture is written, to let other work run; `nullptr` for none.
   * @param runner Where a stop, a restart and a switching off of the Pi run while the admin goes on answering; it outlives the set. `nullptr`, the default, runs each at once, inside its request.
   */
  EmulatorRoutes(EmulatorSource &emulator, PictureStore &pictures, const StatusPart &status, png::Pause pause, JobRunner *runner = nullptr)
      : m_pEmulator(&emulator), m_pPictures(&pictures), m_pStatus(&status), m_Pause(pause), m_pRunner(runner), m_Kiosk(emulator) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for the routes in the table of the file, each with its method; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request; the delete reads its body, the picture its query.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Writes the emulator's members of the status: `running`, `held`, `console_active`, `uptime_seconds`, a whole number while the NeXT runs and `null` otherwise, `job`, the record of the last long job (`KioskJob::WriteRecord()`), and `power`, `"restart"` or `"off"` while the Pi is about to do that and `null` otherwise (`EmulatorRun::power`).
   * @param body The writer, inside the status's object.
   */
  void WriteStatus(json::Writer &body) const override;

  /**
   * @brief Whether the long job is done, so its request can be answered.
   * @return `true` once it has ended; `false` while it runs.
   */
  [[nodiscard]] bool Ready() const override;

  /**
   * @brief Answers the request of the job that has ended, as `AnswerJob()` does.
   * @param answer A fresh answer.
   */
  void Write(Answer &answer) override;

  /** @brief Takes note that nobody waits for the job's answer any more, so the next job may begin. */
  void Dropped() override;

private:
  /**
   * @brief Answers an operation with what came of it and the whole status.
   * @param outcome What came of it.
   * @param answer Where the answer goes.
   * @param action The Pi's action the answer names as `action`, `kActionReboot` or `kActionPowerOff`; empty for none, the default, which the NeXT's operations and every refusal answer.
   */
  void Report(const KioskOutcome &outcome, Answer &answer, std::string_view action = {}) const;

  /**
   * @brief Answers `POST /api/pi/reboot`: on its way, and the Pi restarts at once once the answer is out, without the NeXT being asked.
   * @param answer Where the answer goes.
   */
  void RestartThePi(Answer &answer) const;

  /**
   * @brief Answers `POST /api/kiosk/start`, unless a long job is `Busy()`: `Kiosk::Start()`.
   * @param answer Where the answer goes.
   */
  void Start(Answer &answer);

  /**
   * @brief Answers a stop, a restart or a switching off of the Pi: begins its job, and answers at once where it has ended by the time `KioskJob::Begin()` returns, or leaves the answer to the job otherwise (`Answer::Await()`).
   * @param kind Which job.
   * @param answer Where the answer goes; refused `409` with `kReasonKioskBusy` while a job is `Busy()`.
   */
  void RunJob(KioskJobKind kind, Answer &answer);

  /**
   * @brief Answers the job that has ended with its outcome and the whole status. For `KioskJobKind::kPowerOff` a stop that finished is answered on its way, and the Pi switches off once the answer is out; one that did not is answered with its outcome, and the Pi stays on.
   * @param answer Where the answer goes.
   */
  void AnswerJob(Answer &answer);

  /**
   * @brief Answers `GET /api/screen`.
   * @param answer Where the answer goes.
   */
  void ShowScreen(Answer &answer);

  /**
   * @brief Answers `GET /api/picture`.
   * @param request The request, whose query names the picture.
   * @param answer Where the answer goes.
   */
  void ShowPicture(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/picture/delete`.
   * @param request The request, whose body names the picture.
   * @param answer Where the answer goes.
   */
  void DeletePicture(const Request &request, Answer &answer);

  EmulatorSource *m_pEmulator;                       ///< The emulator; never null.
  PictureStore *m_pPictures;                         ///< Where pictures are kept; never null.
  const StatusPart *m_pStatus;                       ///< The machine's whole status; never null.
  png::Pause m_Pause;                                ///< What a picture's writing calls now and then; `nullptr` for nothing.
  JobRunner *m_pRunner = nullptr;                    ///< Where the long jobs run; `nullptr`, the default, to run them inside their request.
  Kiosk m_Kiosk;                                     ///< Starts and stops the NeXT.
  KioskJob m_Job{m_Kiosk};                           ///< The long job about the NeXT and its record; none begun at the start.
  BodyLeases<HeldBytesBody, kScreensLent> m_Screens{};  ///< The pictures of the screen still going out, each grown to the largest picture written into it; none lent at the start.
  HeapArray<std::uint8_t> m_ScreenCopy{};            ///< The pixels of the picture being written as a PNG, copied from the emulator's, which the next picture taken writes over; grown to the largest picture, `png::kBytesPerPixel` bytes a pixel, and empty at the start.
  std::array<char, kKeptNameBytes> m_KeptName{};     ///< The name the last picture was kept as, which its answer's header names; the head is written before the next request is answered, so one serves them all. All `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_ROUTES_HPP_
