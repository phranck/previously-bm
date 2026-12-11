# host

What the emulator needs from a machine, as headers and nothing else: the settings, the clock, the picture, the sound output, the keyboards and the mouse, the network, the log, SCSI disk activity, the system itself, a spare core, and the HTTP admin's start counter and the new admin passwords the Control Board hands it. The emulator calls these functions and never asks which machine answers them.

`profiler.hpp` is what measured code tells a test build's profiler: the steps it marks and where an emulated CPU is. Only a test build of the Pi's kernel answers it, and in every other build its calls are empty.

Each board answers them for its machine: `boards/raspberry-pi` on a Pi 4 or 5, and `boards/desktop` in the desktop simulator. The admin's start counter and its new passwords are the Pi's alone, since the desktop simulator runs no admin: it answers with a count of none and takes no password. host builds on core alone.
