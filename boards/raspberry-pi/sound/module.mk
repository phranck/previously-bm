# boards/raspberry-pi/sound: Sound on the Pi: a USB sound device, HDMI and the Pi 4's headphone jack.

MODULES += boards/raspberry-pi/sound
boards/raspberry-pi/sound.interface := boards/raspberry-pi/sound/sound_latency.hpp boards/raspberry-pi/sound/sound_order.hpp boards/raspberry-pi/sound/sound_output.hpp
boards/raspberry-pi/sound.sources := boards/raspberry-pi/sound/hdmi_sound_device.cpp boards/raspberry-pi/sound/sound_output.cpp
boards/raspberry-pi/sound.depends := boards/raspberry-pi/circle boards/raspberry-pi/display boards/raspberry-pi/display/board boards/raspberry-pi/log core/concurrency core/hdmi core/idle core/memory core/numbers core/settings core/sound core/watch host
boards/raspberry-pi/sound.test_depends := core/testing emulator/previous/sound
boards/raspberry-pi/sound.tests := boards/raspberry-pi/sound/sound_latency_test boards/raspberry-pi/sound/sound_order_test
boards/raspberry-pi/sound/sound_latency_test.sources := boards/raspberry-pi/sound/sound_latency_test.cpp emulator/previous/sound/sound_pacing.cpp
boards/raspberry-pi/sound/sound_order_test.sources := boards/raspberry-pi/sound/sound_order_test.cpp core/sound/sound_state.cpp core/text/text_line.cpp
