# boards/desktop/picture: The desktop simulator's picture, the emulator's frame buffer, the part shown and its screenshot.

MODULES += boards/desktop/picture
boards/desktop/picture.desktop := 1
boards/desktop/picture.interface := boards/desktop/picture/sim_picture.hpp
boards/desktop/picture.sources := boards/desktop/picture/sim_picture.cpp
boards/desktop/picture.depends := core/memory core/screenshot
boards/desktop/picture.test_depends := core/testing
boards/desktop/picture.tests := boards/desktop/picture/sim_picture_test
boards/desktop/picture/sim_picture_test.sources := boards/desktop/picture/sim_picture_test.cpp boards/desktop/picture/sim_picture.cpp
