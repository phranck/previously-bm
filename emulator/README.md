# emulator

Previous, the NeXT emulator, joined to the host layer. Previous's own source is in `third_party/previous`. `emulator/previous` is the bridge to it: what Previous asks of a machine, the NeXT's screen, sound, keyboards and mouse, its network and sockets, the NeXTbus, and the machine that starts Previous and runs it on one thread.

The emulator builds on core and host and knows no board, so the same emulator runs on the Pi and in the desktop simulator.
