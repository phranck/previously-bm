/**
 * @file config.h
 * @brief Previous's build options, which its CMake build would write from
 *        `cmake/config-cmake.h`.
 *
 * Previous is built by `scripts/build/previous_library.mk`, for the Pi's C
 * library (newlib) and for the desktop simulator's alike, so both compile
 * the same code: only what newlib has is on, and zlib (`third_party/zlib`)
 * is the one library besides the C library. Each option is on with `1` and
 * off when it is not defined; Previous's files test it with `#if` or
 * `#ifdef`. Its SLiRP undefines some again after it includes this file
 * (`slirp/slirp_config.h` in Previous), and they are off there.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_HOST_INCLUDE_CONFIG_H_
#define PRVSLY_EMULATOR_PREVIOUS_HOST_INCLUDE_CONFIG_H_

/** @brief zlib is there, for gzipped disk images: `1`. Previous's
 *         `File_Load` reads a file whose name ends in `.gz` through zlib,
 *         and `File_Save` writes one so (`file.c`); off, both take every
 *         file as it is. */
#define HAVE_LIBZ 1
/** @brief Its header too: `1`, so `file.c` includes `<zlib.h>`. */
#define HAVE_ZLIB_H 1

/** @brief The C library has `<strings.h>`: `1`, so Previous's `str.h` and
 *         its CPU core's `cpu/sysdeps.h` include it. */
#define HAVE_STRINGS_H 1
/** @brief And `<sys/time.h>`: `1`, so `file.c` and the CPU core's
 *         `cpu/sysdeps.h` include it. SLiRP undefines it again. */
#define HAVE_SYS_TIME_H 1
/** @brief And `strdup()`: `1`, so SLiRP declares and defines no `strdup()`
 *         of its own (`slirp/misc.h` and `slirp/misc.c`), and the CPU core's
 *         `my_strdup` is the C library's (`cpu/sysdeps.h`). */
#define HAVE_STRDUP 1
/** @brief And `fseeko()`: `1`. Off, Previous's `includes/file.h` would make
 *         every `fseeko()` an `fseek()`. */
#define HAVE_FSEEKO 1
/** @brief And `ftello()`: `1`. Off, `includes/file.h` would make every
 *         `ftello()` an `ftell()`. */
#define HAVE_FTELLO 1

#ifdef PRVSLY_HOST_LIBC
/**
 * @brief `posix_memalign()`, for the NeXT's memory: `1`, on the desktop only,
 *        whose build defines `PRVSLY_HOST_LIBC` (`scripts/build/desktop.mk`).
 *
 * With it the CPU core's `malloc_aligned` (`cpu/maccess.h`) places the
 * NeXT's RAM, video memory, I/O space and ROM at 64 KiB boundaries
 * (`memory_init` in `cpu/memory.c`). On the Pi, newlib's is Circle's
 * `memalign()`, which asserts an alignment of at most a cache line, 64
 * bytes, and so stops every core before anything is shown. Without it
 * Previous takes plain `malloc()`, which its memory banks don't mind.
 */
#define HAVE_POSIX_MEMALIGN 1
#endif

#ifdef __APPLE__
/** @brief `struct stat`'s access time is `st_atimespec` on macOS: `1`, for
 *         the NFS server (`slirp/rpc/nfs.c` and `vfs.c`), which elsewhere
 *         reads it as `st_atim`. */
#define HAVE_STRUCT_STAT_ST_ATIMESPEC 1
/** @brief Its modification time `st_mtimespec`: `1`, which elsewhere is
 *         `st_mtim`, as for the access time. */
#define HAVE_STRUCT_STAT_ST_MTIMESPEC 1
#endif

/** @brief Where Previous's data is beside its program: `"."`, the program's
 *         own folder (`Paths_Init` in `paths.c`). Previous's default ROM
 *         paths start there (`Configuration_SetDefault` in
 *         `configuration.c`); where the ROM a setting names is not there,
 *         the emulator names the one it finds in `roms/` instead (`UseRom`
 *         in `emulator/previous/machine/machine_settings.cpp`). */
#define BIN2DATADIR "."

/**
 * @brief The NeXT's DSP56001 is emulated: `1`.
 *
 * The CPU core runs the DSP alongside it while the DSP runs
 * (`run_other_MPUs` in `cpu/newcpu.c`), `dsp/dsp.c` emulates it only with
 * this option, and a change of the DSP's type or memory in Previous's
 * settings resets the NeXT (`change.c`). The build compiles Previous's
 * `src/dsp/` and the DSP's debugger only with this option on:
 * `scripts/build/previous_sources.py` reads every `ENABLE_` option this file
 * defines as `1` and takes it as on in Previous's CMake files.
 */
#define ENABLE_DSP_EMU 1

/**
 * @brief The NeXT's CPU runs on the emulator's one thread: `1`.
 *
 * Previous reads it in one place, the NeXT's vertical blank
 * (`Video_VBL_Handler` in `video.c`): with it, every blank is counted,
 * raises the NeXT's video interrupt and schedules the next, and no repaint
 * thread is asked for the picture, which the front end copies itself
 * (`emulator/previous/screen/`). Off, only every second blank would raise
 * the interrupt, and the others would ask the SDL front end's thread, which
 * is not built, to repaint.
 */
#define ENABLE_RENDERING_THREAD 1

/* Trace logs cost a little speed on every chip access, and nothing turns
   them on here. Undefined, every `LOG_TRACE()` in Previous is empty
   (`debug/log.h`). */
#undef ENABLE_TRACING

#endif /* PRVSLY_EMULATOR_PREVIOUS_HOST_INCLUDE_CONFIG_H_ */
