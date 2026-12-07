# boards/raspberry-pi/display: The Pi 4 and Pi 5 direct display driver: what both boards share.

MODULES += boards/raspberry-pi/display
boards/raspberry-pi/display.interface := boards/raspberry-pi/display/clock.hpp boards/raspberry-pi/display/display_core.hpp boards/raspberry-pi/display/display_list.hpp boards/raspberry-pi/display/hdmi.hpp boards/raspberry-pi/display/hdmi_fields.hpp boards/raspberry-pi/display/hvs_channel.hpp boards/raspberry-pi/display/hvs_fields.hpp boards/raspberry-pi/display/log_source.hpp boards/raspberry-pi/display/memory_areas.hpp boards/raspberry-pi/display/mmio.hpp boards/raspberry-pi/display/mode_setter.hpp boards/raspberry-pi/display/paired_hvs.hpp boards/raspberry-pi/display/pixel_valve.hpp boards/raspberry-pi/display/port_choice.hpp boards/raspberry-pi/display/pv_fields.hpp boards/raspberry-pi/display/refusal.hpp boards/raspberry-pi/display/register_address.hpp
boards/raspberry-pi/display.sources := boards/raspberry-pi/display/scaler_kernels.cpp boards/raspberry-pi/display/firmware.cpp boards/raspberry-pi/display/hdmi.cpp boards/raspberry-pi/display/hvs_channel.cpp boards/raspberry-pi/display/memory_areas.cpp boards/raspberry-pi/display/mode_setter.cpp boards/raspberry-pi/display/ppf.cpp
boards/raspberry-pi/display.depends := boards/raspberry-pi/circle boards/raspberry-pi/log core/bits core/hdmi core/numbers core/picture core/settings core/text
boards/raspberry-pi/display.test_depends := core/testing
boards/raspberry-pi/display.tests := boards/raspberry-pi/display/display_test
boards/raspberry-pi/display/display_test.sources := boards/raspberry-pi/display/display_test.cpp boards/raspberry-pi/display/memory_areas.cpp boards/raspberry-pi/display/scaler_kernels.cpp core/text/text_line.cpp
