# core/profiler: A profile's records, the ring one core writes them into, the walk along a stack's frame records, the header of a recording and a stopped recording as the bytes a download hands over, for the test builds' profiler.

MODULES += core/profiler
core/profiler.interface := core/profiler/frame_walk.hpp core/profiler/recording.hpp core/profiler/recording_bytes.hpp core/profiler/records.hpp core/profiler/ring.hpp
core/profiler.sources := core/profiler/recording.cpp core/profiler/recording_bytes.cpp
core/profiler.depends := core/memory
core/profiler.test_api := 1
core/profiler.test_depends := core/testing
core/profiler.tests := core/profiler/frame_walk_test core/profiler/recording_bytes_test core/profiler/recording_fixture_test core/profiler/recording_test core/profiler/ring_test
core/profiler/frame_walk_test.sources := core/profiler/frame_walk_test.cpp
core/profiler/recording_bytes_test.sources := core/profiler/recording_bytes_test.cpp core/profiler/recording_bytes.cpp core/profiler/recording.cpp
# Also run by tests/pi/profiler_recording_test.py with --write, which reads the recording it writes.
core/profiler/recording_fixture_test.sources := core/profiler/recording_fixture_test.cpp core/profiler/recording_bytes.cpp core/profiler/recording.cpp
core/profiler/recording_test.sources := core/profiler/recording_test.cpp core/profiler/recording.cpp
core/profiler/ring_test.sources := core/profiler/ring_test.cpp
