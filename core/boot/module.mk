# core/boot: Where the boot screen's device and wordmark stand, the gradient behind them, and how much of them shows at a time.

MODULES += core/boot
core/boot.interface := core/boot/boot_fade.hpp core/boot/boot_layout.hpp
core/boot.sources := core/boot/boot_fade.cpp core/boot/boot_layout.cpp
core/boot.depends := core/memory core/next core/picture core/settings
core/boot.test_depends := core/testing
core/boot.tests := core/boot/boot_fade_test core/boot/boot_layout_test
core/boot/boot_fade_test.sources := core/boot/boot_fade_test.cpp core/boot/boot_fade.cpp
core/boot/boot_layout_test.sources := core/boot/boot_layout_test.cpp core/boot/boot_layout.cpp
