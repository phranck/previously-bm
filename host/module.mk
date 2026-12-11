# host: What the emulator needs from a machine: settings, clock, picture, sound, input, network, log, SCSI activity, the system, a spare core, the HTTP admin's start counter and the new admin passwords the Control Board hands it, how far a card's first start is, and what a test build's profiler is told.

MODULES += host
host.interface := host/admin.h host/clock.h host/first_start.h host/input.h host/log.h host/networking.h host/picture.h host/profiler.hpp host/scsi_activity.h host/settings.h host/sound_output.h host/spare_core.h host/system.h host/view.hpp
host.sources :=
host.depends := core/profiler
host.test_depends := core/testing
host.tests := host/profiler_test
host/profiler_test.sources := host/profiler_test.cpp
