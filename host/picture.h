/**
 * @file picture.h
 * @brief The emulator's picture: its frame buffer, the part of it shown,
 *        and the display it is shown on.
 *
 * All of it runs on core 1. `prvsly_picture_show()` also copies the pictures
 * the admin asked for, once a frame; Circle's tasks run on core 0
 * (`Kernel::Run()` in `boards/raspberry-pi/kernel/pi_kernel.cpp`), and core 3
 * writes the log file. On the Pi the kernel's `HostAv`
 * does the work (`boards/raspberry-pi/kernel/host_av.hpp`), in the desktop
 * simulator `SimPicture` (`boards/desktop/picture/sim_picture.hpp`), which
 * has no window.
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_PICTURE_H_
#define PRVSLY_HOST_PICTURE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocates the emulator's RGB565 frame buffer.
 *
 * The emulator asks for it once, as it starts (`prvsly_next_main` in
 * `emulator/previous/machine/front_end.cpp`), and without it logs
 * `"no display"` and waits for ever. On the Pi the whole buffer is then
 * shown, or kept and shown nowhere on a Pi without a display, which runs
 * headless (`Pi4Video` in `boards/raspberry-pi/picture/video_output.hpp`),
 * the admin's and a test build's pictures of the screen copy from it
 * (`ScreenCapture::SetFrameBuffer` in `core/screenshot/screen_capture.hpp`),
 * and core 0's watch hears
 * `SettingUpPicture` meanwhile.
 *
 * @param width Its pixels a row, more than `0`; the emulator asks for the
 *        NeXT screen's `1120` (`PRVSLY_NEXT_SCREEN_WIDTH` in
 *        `emulator/previous/screen/next_screen.h`).
 * @param height Its rows, more than `0`; the emulator asks for `832`.
 * @param pixels Where the address of its first pixel goes. The buffer is
 *        black, RGB565 as `core/picture/rgb565.h` lays it out, its rows one
 *        after another.
 * @param pitch Where its bytes a row go: @p width times `2`, as the rows
 *        have no gap between them.
 * @return `0` once the buffer is there, on a Pi without a display too.
 *         `-1` on the Pi and `1` in the desktop simulator if a side isn't
 *         more than `0` or the memory is missing; @p pixels and @p pitch are
 *         then left as they were.
 */
int prvsly_picture_open(int width, int height, uint16_t **pixels, int *pitch);

/**
 * @brief The part of the frame buffer that is shown.
 *
 * The emulator shows the NeXT's whole screen, at `0`, `0`, `1120` by `832`
 * (`ApplyView` in `emulator/previous/machine/front_end.cpp`); the Control Board
 * shows its own picture in place of it (`prvsly_picture_replace()`). On the
 * Pi the display places
 * the part at its aspect, as large as the `scale` setting allows, read anew
 * each time (`HostAv::SetView`); the admin's and a test build's pictures of
 * the screen copy the part (`ScreenCapture::SetView`); and core 0's watch
 * hears `LayingOutPicture`
 * meanwhile. A part with a negative edge or a side of `0` or less leaves
 * the Pi's display showing what it showed. The desktop simulator reports
 * the part and its aspect to the standard error (`"[sim] view "`).
 *
 * @param x Its left column, from `0`.
 * @param y Its top row, from `0`.
 * @param w Its columns, more than `0`.
 * @param h Its rows, more than `0`.
 * @param aspect Its width over its height on the screen. The emulator
 *        passes the NeXT screen's 1120/832 times the `aspect` setting. The
 *        Pi takes one that isn't a positive number as square
 *        (`av::PlaceView()`).
 */
void prvsly_picture_view(int x, int y, int w, int h, double aspect);

/**
 * @brief Shows a picture in place of the emulator's, or the emulator's
 *        again.
 *
 * The Control Board shows its picture this way, so that nothing of NeXTSTEP shows
 * beside a menu that looks like it. The emulator's frame buffer and view stay
 * as they are, and come back as they were. On the Pi the picture stands in
 * the middle of the screen, sharp at the largest whole multiple of its size
 * the display takes, or shrunk to fit a smaller one, and the border color
 * fills the screen around it; the `scale` setting doesn't apply
 * (`Pi4Video::SetReplacement()`). A test build's
 * screenshots, and the desktop simulator's screenshots and live page, show
 * the picture itself, at its own size (`prvsly_screen_shown()` in
 * `core/screenshot/screenshot.h`).
 *
 * @param pixels The picture, RGB565 as `core/picture/rgb565.h` lays it out,
 *        its rows one after another; `NULL` shows the emulator's again. They
 *        are read where they are until the next call, so they stay there, and
 *        what is drawn into them shows from the next frame on.
 * @param width Its columns, from `1` to `4096` (`PRVSLY_REPLACEMENT_SIDE_MAX`
 *        in `core/picture/replacement.h`); with any other the emulator's is
 *        shown, as with `NULL`.
 * @param height Its rows, likewise.
 * @param border The color around it, RGB565 as `core/picture/rgb565.h` lays
 *        it out: any, the Control Board's desk purple for its picture, `0` for
 *        black; nothing with the emulator's picture.
 */
void prvsly_picture_replace(const uint16_t *pixels, int width, int height, uint16_t border);

/**
 * @brief Allocates the RGB565 buffer of the second display: the cube's own
 *        display beside a NeXTdimension's picture, or the notice that the
 *        NeXT has one display.
 *
 * NeXTSTEP 3.3 uses the cube's MegaPixel Display as a second screen beside
 * the NeXTdimension's once its Preferences switch it on. Every other NeXT
 * has one screen. The emulator asks for this buffer once a run, at its first
 * frame (`emulator/previous/machine/front_end.cpp`), and fills it while
 * `prvsly_picture_second_shown()` answers `1`: with the cube's display where
 * a NeXTdimension's picture is shown, with the notice otherwise
 * (`emulator/previous/machine/second_picture.hpp`). On the Pi 5 with its
 * pictures in memory the buffer is shown on the HDMI output the console's
 * picture is not on, while a display is plugged in there, scaled as that
 * picture is (`av::SecondScreen` in
 * `boards/raspberry-pi/picture/second_screen.hpp`); core 0's watch hears
 * `SettingUpPicture` meanwhile. A second call gives the same buffer.
 *
 * @param width Its pixels a row, more than `0`: the NeXT screen's `1120`.
 * @param height Its rows, more than `0`: `832`.
 * @param pixels Where the address of its first pixel goes. The buffer is
 *        black, its rows one after another.
 * @param pitch Where its bytes a row go: @p width times `2`.
 * @return `0` once the buffer is there. `-1` on the Pi where the board can't
 *         show a second picture, a side isn't more than `0` or the memory is
 *         missing, and `1` always in the desktop simulator; @p pixels and
 *         @p pitch are then left as they were.
 */
int prvsly_picture_open_second(int width, int height, uint16_t **pixels, int *pitch);

/**
 * @brief Whether the second display's buffer is shown on a display of its
 *        own.
 *
 * The emulator fills the buffer from `prvsly_picture_open_second()` only
 * then, so a NeXT without a second display costs nothing.
 *
 * @return `1` on the Pi while the buffer is shown on the other HDMI output
 *         (`Pi4Video::SecondShown()`); `0` otherwise, and always in the
 *         desktop simulator.
 */
int prvsly_picture_second_shown(void);

/**
 * @brief Shows the frame buffer.
 *
 * On the Pi it first copies the frame for a screenshot a test build's web
 * UI waits for, then lets Circle's tasks run and shows the frame
 * (`HostAv::Present`); core 0's watch hears `RunningTasks` and
 * `ShowingFrame` in turn. In the desktop simulator it moves the
 * simulated clock on and then runs what is due: its script's lines, the
 * typed text's keys, or its live page.
 *
 * @param wait_vsync `0` shows the frame and returns; with the kernel's
 *        display driver a frame the screen already shows is left as it is.
 *        Any other value returns after the display's next vertical blank,
 *        which paces the emulator to the display, and on a Pi without a
 *        display after the next refresh of 60 Hz on the clock
 *        (`core/picture/clock_refresh.hpp`). In the desktop simulator
 *        any other value moves the clock to the next refresh, at 60 Hz
 *        unless `PRVSLY_SIM_REFRESH` says otherwise, and `0` moves it on by
 *        0.1 ms.
 *        The front end passes `0` for each of the NeXT's frames and `1`
 *        while it measures the refresh rate or waits
 *        (`emulator/previous/machine/front_end.cpp`), and the Control Board and
 *        its messages pass `1` (`FrontPicture::Present()` in
 *        `interface/f12/front/front_picture.hpp`).
 */
void prvsly_picture_show(int wait_vsync);

/**
 * @brief Whether `prvsly_picture_show(0)` would show a frame now without
 *        waiting for the display.
 *
 * With the kernel's display driver the buffer a frame is drawn into stays
 * on the screen until the display's next refresh after the last frame, and
 * `prvsly_picture_show()` waits until it is free. The front end shows each
 * of the NeXT's frames only once this answers `1`, and leaves a frame due
 * until then (`Tick` in `emulator/previous/machine/front_end.cpp`), so the
 * emulator never spends the rest of a refresh waiting.
 *
 * @return `0` on the Pi while the kernel's display driver still shows the
 *         buffer drawn next (`HostAv::FrameReady()`); `1` otherwise, with the
 *         firmware's framebuffer, and always in the desktop simulator.
 */
int prvsly_picture_ready(void);

/**
 * @brief The display's count of its refreshes, where it has one.
 *
 * The front end shows each of the NeXT's frames once this count has moved
 * since the last frame, so the frames follow the display's own refresh, one
 * for each (`prvsly::FramePacer` in
 * `emulator/previous/machine/machine_rules.hpp`). Where there is no count,
 * it shows them a refresh apart on its clock. It reads the count only after
 * `prvsly_picture_ready()` answered `1`, so on the Pi no frame is still
 * being handed over and the call never waits.
 *
 * @param count Where the count goes, not `NULL`: with the kernel's display
 *        driver the HVS channel's frame count, from `0` to `63`, which then
 *        starts at `0` again (`av::KmsScreen::FrameCount()`). Left as it was
 *        where the call returns `0`.
 * @return `1` with the kernel's display driver; `0` with the firmware's
 *         framebuffer, on a Pi without a display, and always in the desktop
 *         simulator.
 */
int prvsly_picture_refresh_count(unsigned *count);

/**
 * @brief The seconds `prvsly_picture_show()` spent in its parts
 *        (`prvsly_picture_times()`), which together are all of its time.
 *
 * C has no defaults: `prvsly_picture_times()` fills in every field.
 */
struct prvsly_show_times {
	/** Copying a picture of the screen for the admin or a test build, and
	    taking up a test build's change of its test card, from `0` up. */
	double capture;
	/** Circle's tasks, from `0` up. */
	double tasks;
	/** Showing the frame, from `0` up. */
	double picture;
	/** The kernel's display driver's flips one refresh after the flip
	    before, each a new frame on the screen (`prvsly::FlipCounts` in
	    `core/picture/flip_pace.hpp`), from `0` up; `0` without it. */
	uint32_t flips_next;
	/** Its flips in the same refresh as the flip before, a frame the
	    screen never showed, from `0` up; `0` without it. */
	uint32_t flips_same;
	/** Its flips two or more refreshes after the flip before, so a refresh
	    showed the old frame again, from `0` up; `0` without it. */
	uint32_t flips_later;
};

/**
 * @brief The time `prvsly_picture_show()` spent since the last call, in its
 *        parts.
 *
 * The front end logs each part's share of the time every 10 s
 * (`ReportSpeed` in `emulator/previous/machine/front_end.cpp`). On the Pi
 * each call starts the count anew; the desktop simulator gives `0` for
 * each, as nothing else shares the emulator's thread.
 *
 * @param times Where the seconds of each part go, not `NULL`.
 */
void prvsly_picture_times(struct prvsly_show_times *times);

/**
 * @brief The display's size.
 *
 * The Control Board's Info panel shows it (`interface/f12/front/menu_front.cpp`), and
 * the boot screen is laid out for it (`interface/boot/boot_front.cpp`).
 *
 * @param width Where its pixels a row go: on the Pi the video mode's with
 *        the kernel's display driver, else the display's as the firmware
 *        reports it (`av::QueryDisplaySize()`), and `0` without a display;
 *        `1280` in the desktop simulator.
 * @param height Where its rows go, likewise; `720` in the desktop
 *        simulator.
 */
void prvsly_display_size(int *width, int *height);

/**
 * @brief Asks for the display to refresh at a frame rate.
 *
 * Only the Pi 4 and 5 with `video_driver=kms`, while the kernel's display
 * driver is in use, set the video mode. The `resolution` setting, `auto`,
 * `1920x1080`, `1280x720` or `1024x768`, read anew each time, chooses the
 * mode's size
 * (`HostAv::MatchRate`), and core 0's watch hears `SettingVideoMode`
 * meanwhile. A new size is laid out again before the next frame.
 *
 * @param fps Frames a second, more than `0`. The emulator asks for the
 *        NeXT's `60` (`PRVSLY_NEXT_DISPLAY_HZ` in
 *        `emulator/previous/machine/next_machine.h`) as it starts, and after
 *        the Control Board changes the resolution
 *        (`prvsly_next_display_mode_changed` in
 *        `emulator/previous/machine/front_end.cpp`).
 * @return `1` if the mode changed, and after a change in the menu the
 *         emulator then measures the refresh rate again; `0` if it stayed,
 *         as it always does with another driver and in the desktop
 *         simulator.
 */
int prvsly_display_match_rate(double fps);

/**
 * @brief Whether the resolution setting applies.
 *
 * The Control Board's Display panel offers its Resolution only then
 * (`Shown::ResolutionChoice` in `interface/f12/menu_structure.hpp`).
 *
 * @return `1` on the Pi 4 and 5 with `video_driver=kms` while the kernel's
 *         display driver is in use, which falls back to the firmware's
 *         framebuffer where it can't take the HVS over or show the picture;
 *         `0` otherwise, and always in the desktop simulator.
 */
int prvsly_display_resolution_choice(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_PICTURE_H_ */
