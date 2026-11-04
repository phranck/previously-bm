# host: What the emulator needs from a machine: settings, clock, picture, sound, input, network, log and the system.

MODULES += host
host.interface := host/clock.h host/input.h host/log.h host/networking.h host/picture.h host/settings.h host/sound_output.h host/system.h host/view.hpp
host.sources := 
host.depends := 
host.tests := 
