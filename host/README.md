# host

What the emulator needs from a machine, as headers and nothing else: the settings, the clock, the picture, the sound output, the keyboards and the mouse, the network, the log, the system itself, and the HTTP admin's start counter and password requests. The emulator calls these functions and never asks which machine answers them.

Each board answers them for its machine: `boards/raspberry-pi` on a Pi 4 or 5, and `boards/desktop` in the desktop simulator. The admin's start counter and password requests are the Pi's alone, since only the F12 menu uses them and the desktop simulator runs no admin. host builds on core alone.
