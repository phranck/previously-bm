/**
 * @file SDL.h
 * @brief The types Previous's host.h names after SDL's, without SDL.
 *
 * Previous's `src/includes/host.h` includes `<SDL3/SDL.h>` for the types of
 * its threads, locks and atomics, and nothing else of SDL is in the parts
 * of Previous that are built. Every build of Previous's files puts this
 * folder on Previous's include path (`PRVSLY_PREVIOUS_INCLUDE` in
 * `emulator/previous/host/module.mk`); `host_calls.cpp` implements
 * `host.h`'s calls on these types.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_HOST_SDL3_SDL_H_
#define PRVSLY_EMULATOR_PREVIOUS_HOST_SDL3_SDL_H_

/* host.h names uint32_t, int32_t and uint64_t without including them. */
#include <stdint.h>

/**
 * @brief An int that `host_atomic_set()` and `host_atomic_add()` change
 *        atomically: `host.h`'s `atomic_int`.
 *
 * Previous's timing keeps a count of vertical blanks for each display in
 * one (`vblCounter` in `timing.c`), and the NeXTdimension the cycles its
 * i860 may still run (`i860cycles` in
 * `emulator/previous/dimension/i860.hpp`), which the i860's loop counts
 * down through `std::atomic_ref` on `value`.
 */
typedef struct SDL_AtomicInt {
	/** The number, any `int`. A static one starts at `0`; a blank count
	    goes up by `1` at each blank and back to `0` as it is reported. */
	int value;
} SDL_AtomicInt;

/** A lock, `host.h`'s `lock_t`: `0` while nobody holds it, `1` while it is
 *  held (`kFree` and `kHeld` in `host_calls.cpp`). A static one starts at
 *  `0`, free. */
typedef int SDL_SpinLock;

/** A thread, which is never made: nothing that is built asks for one. */
typedef struct SDL_Thread SDL_Thread;

/** What a thread would run, given its `data`; never run, as no thread is
 *  made. */
typedef int (*SDL_ThreadFunction)(void *data);

/** A semaphore, which is never made: nothing that is built asks for one. */
typedef struct SDL_Semaphore SDL_Semaphore;

/** A mutex, `host.h`'s `mutex_t`, as `host_calls.cpp` defines it. */
typedef struct SDL_Mutex SDL_Mutex;

/** An SDL window, only named as a pointer by the NeXTdimension's display holder. */
typedef struct SDL_Window SDL_Window;

/** An SDL renderer, only named as a pointer by the NeXTdimension's display holder. */
typedef struct SDL_Renderer SDL_Renderer;

/** An SDL texture, only named as a pointer by the NeXTdimension's display holder. */
typedef struct SDL_Texture SDL_Texture;

#endif /* PRVSLY_EMULATOR_PREVIOUS_HOST_SDL3_SDL_H_ */
