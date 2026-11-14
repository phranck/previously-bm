# boards

Where each machine starts and everything comes together. A board answers the host layer's functions for its machine and starts the emulator.

`boards/raspberry-pi` is the kernel for the Raspberry Pi 4 and 5, built on Circle, with the Pi's display, sound, USB keyboards and mice, network, settings, SD card and optional GPIO activity LED. A test build of it also holds the profiler's recorder, which records where each core spends its time. `boards/desktop` is the desktop simulator, a program for the host computer that a script or a live page drives, so the emulator can be tested without a Pi.

A board may build on every layer, and no layer builds on a board.
