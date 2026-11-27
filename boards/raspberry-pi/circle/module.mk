# boards/raspberry-pi/circle: Circle as every Pi module reaches it: its headers that need our warnings off, its clock, its count of cores, the event that wakes them, a wait as one of its tasks, whether core 0's loop waits for an interrupt between its rounds, and the work queue its worker cores take jobs from.

MODULES += boards/raspberry-pi/circle
boards/raspberry-pi/circle.interface := boards/raspberry-pi/circle/card_core_call.hpp boards/raspberry-pi/circle/clock.hpp boards/raspberry-pi/circle/core0_call.hpp boards/raspberry-pi/circle/core_event.hpp boards/raspberry-pi/circle/device_lookup.hpp boards/raspberry-pi/circle/headers.hpp boards/raspberry-pi/circle/pi_cores.hpp boards/raspberry-pi/circle/prompt_rounds.hpp boards/raspberry-pi/circle/task_sleep.hpp boards/raspberry-pi/circle/workers.hpp
boards/raspberry-pi/circle.sources :=
boards/raspberry-pi/circle.depends := core/concurrency core/idle
boards/raspberry-pi/circle.test_depends := core/testing
boards/raspberry-pi/circle.tests := boards/raspberry-pi/circle/prompt_rounds_test
boards/raspberry-pi/circle/prompt_rounds_test.sources := boards/raspberry-pi/circle/prompt_rounds_test.cpp
