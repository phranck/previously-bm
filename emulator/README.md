# emulator

Previous, the NeXT emulator, joined to the host layer. Previous's own source is in `third_party/previous`. `emulator/previous` is the bridge to it: what Previous asks of a machine, the NeXT's screen, sound, keyboards and mouse, its network and sockets, the NeXTbus, the NeXTdimension's i860 (`dimension/`), and the machine that starts Previous and runs it on one thread, with the i860 on the machine's spare core where it has one.

The emulator builds on core and host and knows no board, so the same emulator runs on the Pi and in the desktop simulator.
