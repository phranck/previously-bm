# host: What the emulator needs from a machine: settings, clock, picture, sound, input, network, log, the system, a spare core, and the HTTP admin's start counter.

MODULES += host
host.interface := host/admin.h host/clock.h host/input.h host/log.h host/networking.h host/picture.h host/settings.h host/sound_output.h host/spare_core.h host/system.h host/view.hpp
host.sources := 
host.depends := 
host.tests := 
