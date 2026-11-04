# boards/raspberry-pi/picture: The picture on the Pi: the firmware's framebuffer or the direct display driver.

MODULES += boards/raspberry-pi/picture
boards/raspberry-pi/picture.interface := boards/raspberry-pi/picture/video_output.hpp
boards/raspberry-pi/picture.sources := boards/raspberry-pi/picture/device_memory.cpp boards/raspberry-pi/picture/framebuffer_screen.cpp boards/raspberry-pi/picture/kms_screen.cpp boards/raspberry-pi/picture/video_output.cpp
boards/raspberry-pi/picture.depends := boards/raspberry-pi/display/board boards/raspberry-pi/log core/hdmi core/memory core/picture host
boards/raspberry-pi/picture.tests := 
