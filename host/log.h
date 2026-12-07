/**
 * @file log.h
 * @brief The machine's log, as the emulator writes to it, and where it
 *        goes.
 *
 * The emulator writes its lines on core 1, and the NeXTdimension's i860 on
 * the spare core (`host/spare_core.h`). The Pi's kernel chooses where
 * the log goes as it starts, by the `enable_logging` setting
 * (`Kernel::StartConsole` in `boards/raspberry-pi/kernel/pi_kernel.cpp`).
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_LOG_H_
#define PRVSLY_HOST_LOG_H_

#ifdef __cplusplus
extern "C" {
#endif

/** @name Where the log goes.
 *
 * These are the values of the Pi's `prvsly::LogDestination`
 * (`boards/raspberry-pi/log/log_destination.hpp`), whose alternatives take
 * them, and the log device sends every line by it (`LogDevice::Write` in
 * `boards/raspberry-pi/log/log_device.cpp`). The desktop simulator has no
 * destination: it writes the emulator's lines to its standard error. */
/** @{ */
/** Nowhere: `0`. The log device drops every line. The Pi's kernel chooses it
 *  as it starts for any `enable_logging` but `"uart"` and `"file"`, and the
 *  log device falls back to it when the log file can't be opened or
 *  written. */
#define PRVSLY_LOG_OFF  0
/** The serial port, GPIO14 and GPIO15 at 115200 baud: `1` (`kSerialBaud` in
 *  `boards/raspberry-pi/kernel/pi_kernel.cpp`). The log goes there as the
 *  Pi starts, until the kernel has read `enable_logging`, and with
 *  `enable_logging=uart` after that. */
#define PRVSLY_LOG_UART 1
/** The file `/previously.log` on the SD card, and not the serial port
 *  (`kLogFilePath` in `boards/raspberry-pi/log/log_device.hpp`): `2`, for
 *  `enable_logging=file`. As the log turns to it, the file takes what
 *  Circle's logger has held since the Pi started
 *  (`Kernel::SetLogDestination`), and a file larger than 1 MiB is started
 *  anew (`kFileLimitBytes` in `log_device.cpp`). Core 1 writes the waiting
 *  lines to the file once a frame (`HostAv::Present`) and while it waits
 *  (`prvsly_sleep_us()`). */
#define PRVSLY_LOG_FILE 2
/** @} */

/**
 * @brief Writes a line of text to the log.
 *
 * On the Pi it becomes one notice line from `"prvsly"` in Circle's log
 * (`kKernelLogSource` in `boards/raspberry-pi/kernel/log_source.hpp`),
 * written whole. In the desktop simulator it goes to the standard error
 * after `"[log] "`, cut to a line of 255 characters (`prvsly::TextLine`),
 * where `tests/desktop/run.py` reads it.
 *
 * @param message The text, without its line end, not `NULL`.
 */
void prvsly_log(const char *message);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_LOG_H_ */
