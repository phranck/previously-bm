# boards/raspberry-pi/posix: What the Pi's C library lacks of what Previous calls, stat() of the card's root, and <sys/un.h> for SLiRP (include/).

MODULES += boards/raspberry-pi/posix
boards/raspberry-pi/posix.interface := boards/raspberry-pi/posix/posix.h
boards/raspberry-pi/posix.sources := boards/raspberry-pi/posix/posix.cpp
boards/raspberry-pi/posix.depends := core/calendar core/storage core/text
boards/raspberry-pi/posix.tests :=
