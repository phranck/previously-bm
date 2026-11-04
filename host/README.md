# host

What the emulator needs from a machine, as headers and nothing else: the settings, the clock, the picture, the sound output, the keyboards and the mouse, the network, the log and the system itself. The emulator calls these functions and never asks which machine answers them.

Each board answers them for its machine: `boards/raspberry-pi` on a Pi 4 or 5, and `boards/desktop` in the desktop simulator. host builds on core alone.
