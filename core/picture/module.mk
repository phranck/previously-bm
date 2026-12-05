# core/picture: Where the picture goes on the screen, colors dithered into its pixels, a picture resized, which of its lines changed, which rows were stored into, how a display's flips fall on its refreshes, how the HVS reaches the pictures' memory, the order in which a screen takes a port, its mode before its picture, its pixels and their lines converted, a part of it found wherever it stands, when a display without a vertical blank refreshes, when a frame handed to an HVS has had its refresh, and where the picture goes as the admin names it.

MODULES += core/picture
core/picture.interface := core/picture/clock_refresh.hpp core/picture/dither.hpp core/picture/find_part.hpp core/picture/flip_pace.hpp core/picture/frame_shadow.hpp core/picture/hvs_reach.hpp core/picture/picture.hpp core/picture/pixel_lines.hpp core/picture/refresh_wait.hpp core/picture/replacement.h core/picture/resample.hpp core/picture/rgb565.h core/picture/rgb565.hpp core/picture/row_marks.hpp core/picture/shown_picture.hpp core/picture/source_picture.hpp core/picture/take_port.hpp core/picture/view_layout.hpp
core/picture.sources := core/picture/dither.cpp core/picture/find_part.cpp core/picture/frame_shadow.cpp core/picture/pixel_lines.cpp core/picture/resample.cpp core/picture/view_layout.cpp
core/picture.depends := core/hdmi core/memory core/numbers core/settings
core/picture.test_depends := core/testing
core/picture.tests := core/picture/clock_refresh_test core/picture/dither_test core/picture/find_part_test core/picture/flip_pace_test core/picture/frame_shadow_test core/picture/hvs_reach_test core/picture/pixel_lines_test core/picture/refresh_wait_test core/picture/resample_test core/picture/rgb565_test core/picture/row_marks_test core/picture/row_marks_threads_test core/picture/take_port_test core/picture/view_layout_test
core/picture/clock_refresh_test.sources := core/picture/clock_refresh_test.cpp
core/picture/dither_test.sources := core/picture/dither_test.cpp core/picture/dither.cpp
core/picture/find_part_test.sources := core/picture/find_part_test.cpp core/picture/find_part.cpp
core/picture/flip_pace_test.sources := core/picture/flip_pace_test.cpp
core/picture/frame_shadow_test.sources := core/picture/frame_shadow_test.cpp core/hdmi/edid.cpp core/hdmi/video_modes.cpp core/picture/frame_shadow.cpp core/picture/pixel_lines.cpp
core/picture/hvs_reach_test.sources := core/picture/hvs_reach_test.cpp
core/picture/pixel_lines_test.sources := core/picture/pixel_lines_test.cpp core/picture/pixel_lines.cpp
core/picture/refresh_wait_test.sources := core/picture/refresh_wait_test.cpp
core/picture/resample_test.sources := core/picture/resample_test.cpp core/picture/resample.cpp
core/picture/rgb565_test.sources := core/picture/rgb565_test.cpp
core/picture/row_marks_test.sources := core/picture/row_marks_test.cpp
core/picture/row_marks_threads_test.sources := core/picture/row_marks_threads_test.cpp
core/picture/row_marks_threads_test.sanitizers := thread
core/picture/take_port_test.sources := core/picture/take_port_test.cpp
core/picture/view_layout_test.sources := core/picture/view_layout_test.cpp core/hdmi/edid.cpp core/hdmi/video_modes.cpp core/picture/view_layout.cpp
