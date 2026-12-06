# boards/raspberry-pi/display/pi4: What only the Pi 4's direct display driver has.

MODULES += boards/raspberry-pi/display/pi4
boards/raspberry-pi/display/pi4.interface := boards/raspberry-pi/display/pi4/display_driver.hpp boards/raspberry-pi/display/pi4/regs.hpp
boards/raspberry-pi/display/pi4.sources := boards/raspberry-pi/display/pi4/display_driver.cpp boards/raspberry-pi/display/pi4/list_entry.cpp boards/raspberry-pi/display/pi4/hvs_output.cpp boards/raspberry-pi/display/pi4/mode_setting.cpp boards/raspberry-pi/display/pi4/phy_settings.cpp
boards/raspberry-pi/display/pi4.depends := boards/raspberry-pi/display core/bits core/hdmi core/numbers
boards/raspberry-pi/display/pi4.test_depends := core/testing
boards/raspberry-pi/display/pi4.raspi := 4
boards/raspberry-pi/display/pi4.tests := boards/raspberry-pi/display/pi4/pi4_display_test
boards/raspberry-pi/display/pi4/pi4_display_test.sources := boards/raspberry-pi/display/pi4/pi4_display_test.cpp boards/raspberry-pi/display/memory_areas.cpp boards/raspberry-pi/display/pi4/list_entry.cpp boards/raspberry-pi/display/pi4/phy_settings.cpp boards/raspberry-pi/display/ppf.cpp core/hdmi/edid.cpp core/hdmi/video_modes.cpp
