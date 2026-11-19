# boards/desktop/simulator: The desktop simulator's program, the desktop board's parts put together and driven by a script or the live page, and host/'s functions on the desktop.

MODULES += boards/desktop/simulator
boards/desktop/simulator.desktop := 1
boards/desktop/simulator.interface := boards/desktop/simulator/simulator.hpp
boards/desktop/simulator.sources := boards/desktop/simulator/simulator.cpp boards/desktop/simulator/host_entry.cpp boards/desktop/simulator/mac_paths.cpp boards/desktop/simulator/previously_sim.cpp
boards/desktop/simulator.depends := boards/desktop/clock boards/desktop/input boards/desktop/live boards/desktop/network boards/desktop/picture boards/desktop/script boards/desktop/settings boards/desktop/sound core/memory core/network core/next core/settings core/text emulator/previous/machine host interface/admin-board interface/admin-frame
boards/desktop/simulator.tests :=
