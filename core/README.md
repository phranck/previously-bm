# core

The code that knows no hardware. Each folder is one module: bit fields of a register word, dates and times, the settings' keys and defaults, the fan's speed from the SoC's temperature, EDID and video timings, what the keyboards and the mouse hold, the log's text, multicast DNS, checked indexing, the picture's place on the screen, screenshots, the profiler's records and the ring a core writes them into, and core 0's watch over core 1.

core builds on nothing but itself, so every other layer may build on it. It needs no machine, so all of it is tested on the host, the computer the build runs on.
