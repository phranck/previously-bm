# boards/raspberry-pi/display/pi5: What only the Pi 5's direct display driver has.

MODULES += boards/raspberry-pi/display/pi5
boards/raspberry-pi/display/pi5.interface := boards/raspberry-pi/display/pi5/display_driver.hpp boards/raspberry-pi/display/pi5/regs.hpp
boards/raspberry-pi/display/pi5.sources := boards/raspberry-pi/display/pi5/ddc.cpp boards/raspberry-pi/display/pi5/ddc_plan.cpp boards/raspberry-pi/display/pi5/display_driver.cpp boards/raspberry-pi/display/pi5/list_entry.cpp boards/raspberry-pi/display/pi5/hvs_output.cpp boards/raspberry-pi/display/pi5/memory_areas.cpp boards/raspberry-pi/display/pi5/mode_setting.cpp boards/raspberry-pi/display/pi5/phy_settings.cpp
boards/raspberry-pi/display/pi5.depends := boards/raspberry-pi/display boards/raspberry-pi/log core/bits core/hdmi core/numbers core/picture
boards/raspberry-pi/display/pi5.test_depends := core/testing
boards/raspberry-pi/display/pi5.raspi := 5
boards/raspberry-pi/display/pi5.tests := boards/raspberry-pi/display/pi5/pi5_display_test
boards/raspberry-pi/display/pi5/pi5_display_test.sources := boards/raspberry-pi/display/pi5/pi5_display_test.cpp boards/raspberry-pi/display/pi5/ddc_plan.cpp boards/raspberry-pi/display/pi5/list_entry.cpp boards/raspberry-pi/display/pi5/memory_areas.cpp boards/raspberry-pi/display/pi5/phy_settings.cpp boards/raspberry-pi/display/ppf.cpp core/hdmi/edid.cpp core/hdmi/video_modes.cpp
