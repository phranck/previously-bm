# Host tests

`tests/circle/` builds the pinned Circle integration with stand-ins for hardware-specific services. Its host tests cover large heap blocks, FatFs cluster maps and read-ahead, Bolt keyboard rollover, DHCP domain names, socket handle lifetimes, TCP retransmission and reset behavior, and time conversion. The Raspberry Pi and desktop test drivers live in `tests/pi/` and `tests/desktop/`.
