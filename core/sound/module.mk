# core/sound: The Pi's sound outputs, as every layer names them, and which of them plays.

MODULES += core/sound
core/sound.interface := core/sound/sound_port.hpp core/sound/sound_state.hpp
core/sound.sources := core/sound/sound_state.cpp
core/sound.depends := core/text
core/sound.test_depends := core/testing
core/sound.tests := core/sound/sound_state_test
core/sound/sound_state_test.sources := core/sound/sound_state_test.cpp core/sound/sound_state.cpp core/text/text_line.cpp
