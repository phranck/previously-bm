# Host tests

`tests/circle/` builds the pinned Circle integration with stand-ins for hardware-specific services. Its host tests cover large heap blocks, FatFs cluster maps and read-ahead, DHCP domain names, a repeated TCP SYN, a socket's yield per send, the Pi 5 Ethernet's transmit descriptors, the fan pin an application names, the memory sizes taken from the RAM size, the scheduler's guard against calls from other cores, and the counter's conversion to clock ticks. The Raspberry Pi and desktop test drivers live in `tests/pi/` and `tests/desktop/`.
