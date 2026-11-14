# boards/raspberry-pi/kernel: The Pi's kernel, its start and its cores, and what the emulator calls on the Pi (host/), with the picture, sound and SCSI activity LED behind it.

MODULES += boards/raspberry-pi/kernel
boards/raspberry-pi/kernel.interface := boards/raspberry-pi/kernel/host_av.hpp boards/raspberry-pi/kernel/idle_wait.hpp boards/raspberry-pi/kernel/pi_kernel.hpp boards/raspberry-pi/kernel/log_source.hpp boards/raspberry-pi/kernel/pi5_power_button.hpp
boards/raspberry-pi/kernel.sources := boards/raspberry-pi/kernel/host_av.cpp boards/raspberry-pi/kernel/host_av_pi4.cpp boards/raspberry-pi/kernel/host_entry.cpp boards/raspberry-pi/kernel/background_task.cpp boards/raspberry-pi/kernel/pi_kernel.cpp boards/raspberry-pi/kernel/boot.cpp
boards/raspberry-pi/kernel.depends := boards/raspberry-pi/admin boards/raspberry-pi/circle boards/raspberry-pi/gpio boards/raspberry-pi/input boards/raspberry-pi/log boards/raspberry-pi/network boards/raspberry-pi/picture boards/raspberry-pi/profiler boards/raspberry-pi/settings boards/raspberry-pi/sound boards/raspberry-pi/storage core/concurrency core/memory core/picture core/screenshot core/settings core/sound core/text core/watch host emulator/previous/machine interface/admin-access interface/admin-board interface/test-api
boards/raspberry-pi/kernel.test_depends := core/testing
boards/raspberry-pi/kernel.tests := boards/raspberry-pi/kernel/background_task_test
boards/raspberry-pi/kernel/background_task_test.sources := boards/raspberry-pi/kernel/background_task_test.cpp boards/raspberry-pi/kernel/background_task.cpp third_party/circle-stdlib/libs/circle/lib/sched/task.cpp core/testing/allocation_failure.cpp $(OUT)/tests/circle/tcp/lib/string.o $(OUT)/tests/circle/assertion_failed.o
boards/raspberry-pi/kernel/background_task_test.flags := -Itests/circle/task_stubs -isystem third_party/circle-stdlib/libs/circle/include -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=3 -ffunction-sections -fdata-sections -Wl,-dead_strip -Wno-unused-private-field
$(OUT)/boards/raspberry-pi/kernel/background_task_test: $(wildcard tests/circle/task_stubs/circle/*.h tests/circle/task_stubs/circle/*/*.h)
