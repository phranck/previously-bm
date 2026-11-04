# core/boot: The boot screen's motion and the board's speed streaks.

MODULES += core/boot
core/boot.interface := core/boot/boot_motion.hpp core/boot/boot_trail.hpp
core/boot.sources := core/boot/boot_motion.cpp core/boot/boot_trail.cpp
core/boot.depends := core/memory core/settings
core/boot.test_depends := core/testing
core/boot.tests := core/boot/boot_motion_test core/boot/boot_trail_test
core/boot/boot_motion_test.sources := core/boot/boot_motion_test.cpp core/boot/boot_motion.cpp
core/boot/boot_trail_test.sources := core/boot/boot_trail_test.cpp core/boot/boot_trail.cpp
