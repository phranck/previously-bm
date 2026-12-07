# boards/raspberry-pi/log: Where the log goes on the Pi, and log lines for Circle's logger.

MODULES += boards/raspberry-pi/log
boards/raspberry-pi/log.interface := boards/raspberry-pi/log/log.hpp boards/raspberry-pi/log/log_destination.hpp boards/raspberry-pi/log/log_device.hpp boards/raspberry-pi/log/log_hold.hpp boards/raspberry-pi/log/log_route.hpp boards/raspberry-pi/log/paths.hpp
boards/raspberry-pi/log.sources := boards/raspberry-pi/log/log.cpp boards/raspberry-pi/log/log_device.cpp
boards/raspberry-pi/log.depends := boards/raspberry-pi/circle boards/raspberry-pi/storage core/concurrency core/log core/settings core/text host
boards/raspberry-pi/log.test_depends := core/testing
boards/raspberry-pi/log.tests := boards/raspberry-pi/log/log_destination_test boards/raspberry-pi/log/log_route_test
boards/raspberry-pi/log/log_destination_test.sources := boards/raspberry-pi/log/log_destination_test.cpp
boards/raspberry-pi/log/log_route_test.sources := boards/raspberry-pi/log/log_route_test.cpp
