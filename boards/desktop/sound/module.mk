# boards/desktop/sound: The desktop simulator's sound output, a queue played at the output's rate on its clock, and what was written to it.

MODULES += boards/desktop/sound
boards/desktop/sound.desktop := 1
boards/desktop/sound.interface := boards/desktop/sound/sound_pace.hpp
boards/desktop/sound.sources := boards/desktop/sound/sound_pace.cpp
boards/desktop/sound.depends := host
boards/desktop/sound.test_depends := core/testing
boards/desktop/sound.tests := boards/desktop/sound/sound_pace_test
boards/desktop/sound/sound_pace_test.sources := boards/desktop/sound/sound_pace_test.cpp boards/desktop/sound/sound_pace.cpp
