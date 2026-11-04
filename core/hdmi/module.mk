# core/hdmi: EDID, video modes and timings, InfoFrames and the audio clock.

MODULES += core/hdmi
core/hdmi.interface := core/hdmi/audio_clock.hpp core/hdmi/edid.hpp core/hdmi/infoframe.hpp core/hdmi/video_modes.hpp core/hdmi/timing.hpp core/hdmi/tmds.hpp
core/hdmi.sources := core/hdmi/audio_clock.cpp core/hdmi/edid.cpp core/hdmi/infoframe.cpp core/hdmi/video_modes.cpp
core/hdmi.depends := core/bits core/memory core/settings
core/hdmi.test_depends := core/testing
core/hdmi.tests := core/hdmi/hdmi_test
core/hdmi/hdmi_test.sources := core/hdmi/hdmi_test.cpp core/hdmi/audio_clock.cpp core/hdmi/edid.cpp core/hdmi/infoframe.cpp core/hdmi/video_modes.cpp
