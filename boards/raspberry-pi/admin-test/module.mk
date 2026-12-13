# boards/raspberry-pi/admin-test: The Pi's side of the admin's test routes: the emulator's screen, keys and mouse, the log, Wi-Fi and firmware settings files on the card, the files of a card's first start, the downloaded CD images, a fetched system's disk, the profiler's recording, and a hold of the card by the emulator's core.

MODULES += boards/raspberry-pi/admin-test
boards/raspberry-pi/admin-test.interface := boards/raspberry-pi/admin-test/pi_test_routes.hpp
boards/raspberry-pi/admin-test.sources := boards/raspberry-pi/admin-test/pi_test_machine.cpp boards/raspberry-pi/admin-test/pi_test_routes.cpp
boards/raspberry-pi/admin-test.depends := boards/raspberry-pi/circle boards/raspberry-pi/log boards/raspberry-pi/profiler boards/raspberry-pi/storage core/concurrency core/next core/profiler core/settings core/storage host interface/admin-access interface/admin-disks interface/admin-frame interface/admin-kernel interface/admin-software interface/admin-test interface/test-api
boards/raspberry-pi/admin-test.test_api := 1
boards/raspberry-pi/admin-test.tests :=
