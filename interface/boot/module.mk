# interface/boot: The boot screen, the emulated NeXT and the wordmark on a gradient while the NeXT starts behind them, and its turn once a frame on the emulator's thread, which answers the machine's prvsly_front_boot_frame().

MODULES += interface/boot
interface/boot.interface := interface/boot/boot_picture.hpp interface/boot/boot_settings.hpp
interface/boot.sources := interface/boot/boot_front.cpp interface/boot/boot_picture.cpp
interface/boot.depends := core/boot core/memory core/next core/picture core/settings core/text emulator/previous/machine host interface/nextstep
interface/boot.test_depends := core/testing
interface/boot.tests := interface/boot/boot_picture_test
interface/boot/boot_picture_test.sources := interface/boot/boot_picture_test.cpp interface/boot/boot_picture.cpp interface/nextstep/canvas.cpp core/boot/boot_layout.cpp core/picture/dither.cpp
