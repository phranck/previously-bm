# boards/raspberry-pi/profiler: The profiler of a test build on the Pi: every core samples itself from its virtual timer's interrupt into a ring of its own, and takes the marks and the emulated CPUs' program counters of host/profiler.hpp.

MODULES += boards/raspberry-pi/profiler
boards/raspberry-pi/profiler.interface := boards/raspberry-pi/profiler/sampler.hpp
boards/raspberry-pi/profiler.sources := boards/raspberry-pi/profiler/sampler.cpp
boards/raspberry-pi/profiler.depends := boards/raspberry-pi/circle core/profiler host
boards/raspberry-pi/profiler.test_api := 1
boards/raspberry-pi/profiler.tests :=
