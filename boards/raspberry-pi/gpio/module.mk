# boards/raspberry-pi/gpio: General-purpose outputs driven by activity events, with pulses long enough to see.

MODULES += boards/raspberry-pi/gpio
boards/raspberry-pi/gpio.interface := boards/raspberry-pi/gpio/activity.hpp boards/raspberry-pi/gpio/scsi_led.hpp
boards/raspberry-pi/gpio.sources := boards/raspberry-pi/gpio/activity.cpp boards/raspberry-pi/gpio/scsi_led.cpp
boards/raspberry-pi/gpio.depends :=
boards/raspberry-pi/gpio.test_depends := core/testing
boards/raspberry-pi/gpio.tests := boards/raspberry-pi/gpio/activity_test boards/raspberry-pi/gpio/scsi_led_test
boards/raspberry-pi/gpio/activity_test.sources := boards/raspberry-pi/gpio/activity_test.cpp boards/raspberry-pi/gpio/activity.cpp
boards/raspberry-pi/gpio/activity_test.flags := -Itests/circle/throttle_stubs -isystem third_party/circle-stdlib/libs/circle/include -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=3
boards/raspberry-pi/gpio/scsi_led_test.sources := boards/raspberry-pi/gpio/scsi_led_test.cpp boards/raspberry-pi/gpio/scsi_led.cpp
