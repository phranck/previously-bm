# boards/raspberry-pi/picture: The picture on the Pi: the firmware's framebuffer or the direct display driver.

MODULES += boards/raspberry-pi/picture
boards/raspberry-pi/picture.interface := boards/raspberry-pi/picture/published_picture.hpp boards/raspberry-pi/picture/video_output.hpp
boards/raspberry-pi/picture.sources := boards/raspberry-pi/picture/device_memory.cpp boards/raspberry-pi/picture/framebuffer_screen.cpp boards/raspberry-pi/picture/kms_screen.cpp boards/raspberry-pi/picture/second_screen.cpp boards/raspberry-pi/picture/video_output.cpp
boards/raspberry-pi/picture.depends := boards/raspberry-pi/circle boards/raspberry-pi/display/board boards/raspberry-pi/log core/concurrency core/hdmi core/memory core/picture core/watch host
boards/raspberry-pi/picture.test_depends := core/testing
boards/raspberry-pi/picture.tests := boards/raspberry-pi/picture/framebuffer_screen_test
boards/raspberry-pi/picture/framebuffer_screen_test.sources := boards/raspberry-pi/picture/framebuffer_screen_test.cpp boards/raspberry-pi/picture/framebuffer_screen.cpp core/picture/view_layout.cpp core/text/text_line.cpp core/testing/allocation_failure.cpp
boards/raspberry-pi/picture/framebuffer_screen_test.flags := -Itests/circle/framebuffer_stubs -isystem third_party/circle-stdlib/libs/circle/include -ffunction-sections -fdata-sections -Wl,-dead_strip -Wno-unused-private-field
