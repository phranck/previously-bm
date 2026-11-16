# Build Instructions

Previously's bare-metal kernels build on Linux (Debian, Ubuntu, WSL) and macOS, with one `make` in the `bare-metal` folder.

## Prerequisites

On Debian or Ubuntu:

```bash
sudo apt-get install build-essential git python3 curl xz-utils
```

On macOS on Apple silicon, with the Xcode command line tools and [Homebrew](https://brew.sh):

```bash
xcode-select --install
brew install bash gnu-getopt
```

circle-stdlib's `configure` needs bash 4 or later and GNU `getopt`, which the build puts first on the PATH on macOS. newlib's build would like `makeinfo` (texinfo) for its manuals. Without it, the build uses a stand-in, since the manuals aren't needed.

The Arm GNU Toolchain 15.2.rel1 for `aarch64-none-elf` comes into `~/.cache/previously/toolchains` the first time a build needs it, and its archive is checked against the digest Arm publishes beside it (`scripts/build/toolchain.mk`). Arm builds this release for macOS on Apple silicon and for Linux on x86_64 and aarch64, not for macOS on Intel. `PRVSLY_TOOLCHAIN_DIR` can name the same release unpacked elsewhere.

## Downloading the files

```bash
git clone --recursive ssh://git@git.layered.work/phranck/previously-bm.git
cd previously-bm
```

or, in an existing clone, `git submodule sync --recursive` and then `git submodule update --init --recursive`, so each submodule is fetched from the address `.gitmodules` names. Previous itself is in the repository (`third_party/previous`), not a submodule: it is kept in Subversion (see [UPDATING.md](UPDATING.md)).

## Building

```bash
make
```

builds both kernels: `build/pi4/previously-pi4.img` for the Pi 4 B and Pi 400, and `build/pi5/previously-pi5.img` for the Pi 5, Pi 500 and Pi 500+. Each board builds in a folder of its own under `build/`, so both stand side by side.

The first build of a board copies the committed sources of circle-stdlib, with Circle and newlib, into `build/<board>/circle-stdlib`. It applies `patches/circle-newlib/`, configures the copy for the board with Circle's options (`scripts/build/circle_options.mk`) and builds it with the addons the kernel links (`scripts/build/libraries.mk`). That takes a while. Later builds make only what changed, and a new revision of circle-stdlib, a patch added, changed or taken away, or another option builds the board's libraries again. Circle itself comes from the pinned integration in `phranck/circle`, so the sources in `third_party/` are never patched.

Each Pi compilation writes its header dependencies with the object. Vendored headers remain dependencies even when passed with `-isystem`. A missing dependency file rebuilds its object, and a moved header does not leave make with a missing target. The isolated integration tests run the actual kernel makefile with C, C++ and assembly fixtures during `make check`.

Each kernel build ends with the gate over Circle's scheduler (`scripts/gates/scheduler_callers.py`). The scheduler switches tasks for core 0 alone, so every function that can reach it has to run on core 0. The gate reads the kernel's listing, `build/<board>/previously-<board>.lst`, and follows every call and branch upward from the scheduler's entries to the functions nothing calls directly, which run from the reset vector, as a task or through a pointer. Each of those stands in `scripts/gates/scheduler_callers.txt` with its reason: it runs on core 0 only, or nothing in the kernel calls it. For any other the build fails, prints the chain of calls down to the entry and removes the kernel's image, so nothing copies or starts it. It fails as well for a listed function that starts no chain in the kernel, so the list holds what a kernel shows and nothing else. The C library's `__call_exitprocs` counts as an entry, because it runs the static objects' destructors and the kernel's and the network's enter the scheduler; the kernel's own `exit()` runs none (`boards/raspberry-pi/kernel/exit.cpp`). The gate does not follow a call through a pointer. Circle's scheduler counts a yield or a sleep that reaches it from another core and stops the system on a call that needs a task, and the `scheduler` check of `tests/pi/checks.py` reads that count on a Pi.

```bash
python3 scripts/gates/scheduler_callers.py --print build/pi4/previously-pi4.lst
```

prints the functions a kernel's chains start at, in the form of the list.

If `ccache` is on `PATH`, single-source compilations use it for the Arm kernels, Previous and zlib, and the desktop simulator. `make pi4 PRVSLY_CCACHE=/path/to/ccache` selects another executable; `PRVSLY_CCACHE=` disables it. Nothing is downloaded or installed for caching. A cold cache adds overhead, while repeated compilations can reuse identical objects. Header dependencies, including generated headers, still determine what must rebuild. Links, multi-source generators and the host test programs run their compiler directly. clang-tidy always runs every enabled check and does not use a result cache.

| Command | What it does |
|---|---|
| `make`, `make all` | Both kernels |
| `make pi4`, `make pi5` | One kernel |
| `make desktop` | The desktop simulator, `build/desktop/previously-sim` (below) |
| `make test` | The host tests and the desktop simulator's (below) |
| `make check` | The gates on both Pis and the desktop: the modules' dependencies, `clang-tidy` and Doxygen, and the host tests' coverage (below) |
| `make docs` | The modules' interfaces as HTML in `build/docs/` |
| `make card` | The SD card's boot partition in `build/card/` (below) |
| `make clean` | The kernels and their objects |
| `make distclean` | All of `build/`, the boards' libraries included |

`PRVSLY_TEST_API=1` on the command line builds test kernels, as `tests/pi/testloop.py` uses them (below).

## Building an SD card

```bash
PRVSLY_ROMS=/path/to/your/roms make card
```

runs the host tests, builds both kernels for release, and stages the boot partition in `build/card`. It holds both kernels, `armstub8-rpi4.bin` for the Pi 4, the Pi's boot files, the Wi-Fi firmware, the settings, the `kernel` folder with copies of the device trees, where a kernel installed through the admin goes, and the folders for your disks and ROMs. The boot files and the Wi-Fi firmware come from Raspberry Pi's [firmware](https://github.com/raspberrypi/firmware) and RPi-Distro's [firmware-nonfree](https://github.com/RPi-Distro/firmware-nonfree) repositories, at the commits `scripts/build/firmware.json` pins, into `~/.cache/previously/firmware`; `scripts/build/fetch_firmware.py` takes each only with the SHA-256 that list gives. `scripts/build/check_card.py` checks that nothing is missing, that each firmware file has its digest, that the `kernel` folder holds the root's device trees and that no kernel is a test build. The card includes `roms/ND_step1_v43.BIN` from Previous 4.5 (r1858), checked against its pinned SHA-256. Copy the contents of `build/card` to the root of a FAT32 formatted SD card, and your system ROMs into its `roms` folder.

With [networking](USER_GUIDE.md#networking-and-the-web-ui) on, a new kernel can be installed through the admin and the Pi restarted from there, without touching the SD card: `tests/pi/testloop.py put HOST KERNEL --who NAME` sends it to `POST /api/kernel` for the session `NAME` that holds the Pi's lease (see [Testing on the Pi](#testing-on-the-pi)).

`config.txt` has a section per board that picks its kernel. The emulator runs on core 1, and a NeXTdimension's i860 on core 2. See [PI4.md](PI4.md) and [PI5.md](PI5.md) for the Pi 4 and 5 builds.

## Testing on the host

`make desktop` (`scripts/build/desktop.mk`) builds the desktop simulator: Previous, `emulator/previous/` and the front end every kernel has, the F12 menu (`interface/f12/`, `interface/nextstep/`) and the boot screen (`interface/boot/`), on the desktop board (`boards/desktop/`), for the host, with a simulated display, sound and input in place of the Raspberry Pi. It runs scripted tests with your ROMs, starting the NeXT Computer, the NeXTstation and the NeXTstation Turbo Color to their ROM monitors: typing at the monitor, the F12 menu and the settings it saves (mouse speed, start device, the NeXT's Ethernet, a blank disk), the No Start Disk message, a CPU that halts and its message, a card with no ROM, web UI requests, the power key, and ten cold starts in one run.

```bash
PRVSLY_ROMS=/path/to/your/roms tests/desktop/run.py
```

Screenshots (`.ppm`) are written to `build/desktop-tests/`.

To play with the port on the host, run it live:

```bash
scripts/desktop/live_simulator.sh /path/to/your/roms
```

and open http://127.0.0.1:8064/ in a browser: the screen, keyboard, mouse and sound are in the page. The simulator's SD card is `build/desktop-live-card`, set up as the Pi's. This runs the port and Previous on the host, not the Pi kernel, since no emulator shows the Pi's VideoCore display. The web page is served on 127.0.0.1 only.

The simulator can also be driven by a script of key presses, mouse moves and screenshots; see `boards/desktop/script/script_line.hpp` for the commands. [SIMULATOR.md](SIMULATOR.md) has more: setting it up, debugging it with gdb, lldb or strace, and getting a log from the Pi.

Every module has its host tests beside its code, each in a `*_test.cpp`, and its `module.mk` names them. `scripts/build/host_tests.mk` builds them with the bar's flags and sanitizers (`scripts/gates/bar.mk`), runs them, and then runs the tests of both test loops and of the dependency gate. `make test` runs them and then the desktop simulator's tests, which need `PRVSLY_ROMS` and are left out without it.

```bash
PRVSLY_ROMS=/path/to/your/roms make test
```

They cover the code that needs no Raspberry Pi. That is the keys held across several USB keyboards, the key queue from core 0 to the emulator on core 1 (also across two threads under ThreadSanitizer), the Pi 5's power button and core 0's watch over core 1. It is also where the picture goes on the screen and which of its lines changed, and the direct display drivers' filter kernels, EDID, mode choice, HDMI packets, audio clocks, display lists and PHY settings. The settings and log lines are covered too. Circle's integrated heap, FatFs read-ahead, FatFs cluster map and Bolt rollover behavior are tested in `tests/circle/`, and so are the first instructions of its interrupt stub, whose pushes a test build's profiler reads. The profiler's records, its ring and the walk along a stack's frame records are covered as well, and so is a whole recording made with the kernel's own writers, which the profiler's reader on the Mac is tested against. Of the emulator, the NeXT's display copied to the frame buffer, its keys and mouse, its sound kept to the output's pace, Previous's host calls, the ROMs found on the card, the display's pace, the NeXT's speed, the NeXTbus's slots and where the emulator's time goes are tested, and so is the date arithmetic the Pi's C library lacks.

## Testing on the Pi

A test build has more routes in its admin (`interface/admin-test`): a screenshot of the NeXT's screen, keyboard and mouse input, a test card shown in place of the NeXT's picture the way the F12 menu's picture is, which `testloop.py card HOST on --who NAME` and `off` switch, the log, and the profiler's start, stop and recording. With them `tests/pi/testloop.py` puts a new kernel on a Pi and checks it there with nobody at the Pi. A release build has none of them, because they let anyone on the network operate NeXTSTEP.

A test build's kernel also holds the profiler's recorder (`boards/raspberry-pi/profiler`), which records where each core spends its time. While a recording runs, every core's virtual timer interrupts it once a period, 1000 microseconds unless the start names another from 100 to 100000, and the handler writes one sample into the core's own ring of 4 MiB: the counter's count, the interrupted function's program counter and link register, up to 16 of its callers, and on the cores that emulate a CPU the address of the m68k's or the i860's instruction. Code marks the steps a recording shows with `prvsly::profiler::Step` (`host/profiler.hpp`): a NeXT frame, an admin request, one `File_Write()` including its flush, one `File_Read()`, one SCSI block write, one synchronization of the NeXT's files, and one write to the sound's output device. The C patches to `File_Write()` and `File_Read()` call their begin and end hooks; all compile to no-ops without the profiler. A ring that is full overwrites its oldest records and counts them. Without a recording the timer is off, a C++ mark costs one call and one test, and `File_Write()` additionally crosses its C hook. The records and the ring are `core/profiler`, tested on the host. A release build and the desktop simulator hold none of the recorder, and the calls in `host/profiler.hpp` compile to nothing there.

Three of the test build's routes drive the recorder, each for a session. `POST /api/test/profile-start` starts a recording in place of a stopped one, and `period_us` in its query names the period. `POST /api/test/profile-stop` stops it and answers the period, the seconds the recording holds, its size in bytes, and for each core the bytes it wrote and the records it overwrote. `GET /api/test/profile` answers the stopped recording as `application/octet-stream`: a header with the kernel's commit, the board, the clock, the period, each core's figures and the marks' names, and then each core's records, read from the rings without a copy. One download goes out at a time, and no recording starts while it does. A request the routes refuse names its reason, such as `test.profile-recording` for a start while a recording runs, and `interface/admin-test/test_routes.hpp` lists them all. The Pi logs each start with its period and each stop with the seconds held. The UTCP catalog names the three as `start_profile`, `stop_profile` and `get_profile`.

`tests/pi/profiler.py` drives the three routes from the Mac and turns a recording into a trace that [Perfetto](https://ui.perfetto.dev) opens. It takes the host, the admin's password and the Pi's lease as `testloop.py` does.

```bash
tests/pi/profiler.py record next5 build/profiles/next5.pftrace --seconds 20 --who NAME
tests/pi/profiler.py start next5 --period-us 100 --who NAME
tests/pi/profiler.py fetch next5 build/profiles/next5.pftrace --who NAME
tests/pi/profiler.py convert build/profiles/next5.profile build/profiles/next5.pftrace
```

`record` starts a recording, waits the seconds given, 10 without them, stops it and downloads it. `start` only starts one, and `fetch` later stops it and downloads what the rings hold, which are the last seconds before something went wrong. Where no recording runs, `fetch` downloads the last stopped one. `--period-us` names the period. `record` and `fetch` keep the recording beside the trace as a `.profile` file, and `convert` turns a kept one into a trace again without a Pi. A download may take up to 15 minutes, since the largest recording takes about seven at the slowest rate a screenshot has come at.

In the trace each core has a track with its samples and a track for each mark and lane it wrote. A sample is a slice from its time to the core's next sample, at most one period long. It is named after the function the core ran and holds its call stack, so selecting a range in Perfetto shows the flame graph of that time. A mark's begin and end form a slice. The names come from the symbols of the kernel's ELF, read with the toolchain's `nm`, which `make -s print-toolchain-nm` names. The tool takes the ELF from `build/pi4` or `build/pi5` and refuses one that is not the test build of the commit the recording names. Every command prints, for each core, the ten functions it was found in most with their share, the records it overwrote and the samples whose chain holds at most one return address. For the core that runs the m68k or the i860 it also prints the ten addresses of that CPU found most. For each mark and lane the summary prints its completed count, total, mean, median, minimum and maximum in milliseconds, plus the numbers of open begins and unmatched ends. The same pairing code feeds the trace and this summary. The trace names only the kernel's functions, so the NeXT's own code shows in these addresses alone. The tool writes Perfetto's protobuf format itself and needs nothing but Python's standard library. Its parts are tested on the host, the reader against a recording that `core/profiler/recording_fixture_test` writes with the kernel's own writers, and `scripts/build/host_tests.mk` runs those tests.

Every build offers session-protected OpenAPI and UTCP discovery at `/openapi.json` and `/utcp`, and native structured state and Previous controls under `/api/test/` (`interface/admin-utcp`). The Network panel's *UTCP* switch, or `utcp=0` in `previously.cfg`, closes discovery and the native routes at once without disabling the other admin routes. Only a user who switches UTCP off has to enable it again on the card before the next boot. `tests/pi/dialogwatch.py` reads the structured dialog state and recovers a missing start disk with `POST /api/test/start-from-disk`, without requesting a screenshot. Other dialogs still use the visual fixture checks. `GET /api/test/events` streams the NeXT's run state, one `state` event at once and one whenever it changes. The run state includes the NeXTdimension's i860: whether it is halted, its faults counted by kind, and the last fault's kind and address (`emulator/dimension/i860_faults.hpp`), so a halt or a fault on the board is an event. It also names what NeXTSTEP shows, `previous.screen`: `workspace`, `power_panel` or `other`, and the HDMI ports a display is plugged into, `kernel.hdmi_displays`, so plugging a display in or out is an event. `GET /api/test/system-state` also gives the NeXT's network, which no event carries because it changes with every frame. `network.slirp` counts the frames the NeXT's Ethernet chip sent SLiRP and took from it since SLiRP last started, with the frames waiting and those dropped for want of room. `network.ethernet` gives the chip's connection, whether its receiver is copying a frame, its registers as numbers and its buffers' bytes. A start that stops on its network shows there which side stopped. `tests/pi/events.py HOST` reads it with the session `testloop.py` keeps and prints one line per event, such as `14:02:07 next5 state running=true dialog=none screen=workspace starts=3 commit=abc1234 boot=... hdmi_displays=[1] i860_halted=false i860_faults=data_access:2 i860_last=data_access@0xf8001000`, which ends in `dimension=null` without a board. When the stream ends or cannot be opened, it prints one line that says why and exits with 1, so a watcher of its output, such as Claude Code's Monitor, learns of every change and of the end. It only reads, so it needs no lease. As a library it offers `events(HOST)`, which yields each event, and `wait_for_state(HOST, CONDITION, SECONDS)`, which returns the first state `CONDITION` accepts. `tests/pi/events_test.py` tests it on the host, and `scripts/build/host_tests.mk` runs it. `POST /api/test/drive-connection` takes `slot` and `connected` to connect or disconnect an optical or floppy drive in slots 7 to 9. `POST /api/test/drive-eject` takes `slot` to eject any drive in slots 0 to 9. `POST /api/test/blank-floppy` takes `bytes` as a string with one of `737280`, `1474560` or `2949120`, and an optional `write_protected`, to create and insert a 720 KB, 1.44 MB or 2.88 MB floppy without overwriting an existing image. All three use the F12 menu's settings path, and both discovery documents describe their JSON bodies. `POST /api/test/dimension` uses the same settings path for the NeXTdimension. It takes `enabled` and optionally `memory_mb` and `rom`, so recovery can disable the board without a screenshot or a ROM.

The test Pis are shared between sessions, so every `testloop.py` command that reaches a Pi, `status` aside, takes `--who NAME` and runs only while `NAME` and `PILOCK_TOKEN` hold the Pi's lease in `tests/pi/pilock.py` with time left. It checks both again before every request it sends. Without `--who` it exits with 6 (`EXIT_NO_WHO`), and for a session or token without the lease, a lease that ran out, or a `HOST` that names no test Pi (an address does not), it exits with 7 (`EXIT_NO_LEASE`), before anything more reaches the Pi. `HOST` is `next4` or `next5`, or a longer name that starts with one, such as `next5.fritz.box`.

```bash
make pi5 PRVSLY_TEST_API=1
tests/pi/pilock.py acquire --who NAME --host next5
export PILOCK_TOKEN=TOKEN
tests/pi/testloop.py deploy next5 build/pi5/previously-pi5.img --who NAME
tests/pi/testloop.py wait next5 workspace --who NAME
tests/pi/testloop.py screen next5 screen.ppm --who NAME
tests/pi/pilock.py release next5 --who NAME --token TOKEN
```

The `acquire` line prints the host and its lease token. Set `PILOCK_TOKEN` to that token for the `testloop` commands and use it for `TOKEN` when releasing the lease. `pilock.py run` sets it for its command itself. A test that waits for somebody at the Pi keeps its lease with `tests/pi/pilock.py extend next5 --who NAME --token TOKEN`, at most 15 minutes from the moment it is called. Another name, another token or a lease that ran out is refused with exit 4, and the lease stays as it was.

`testloop.py run HOST --who NAME` does all four in one, and `tests/pi/pilock.py run --who NAME --host next5 -- tests/pi/testloop.py run next5 --who NAME` holds the lease for exactly that command. A command that extends its own lease with the token `run` passes it, as `tests/pi/checks.py` does before each check and while it waits, runs until the extended lease runs out. `deploy` refuses a kernel built from uncommitted changes, whose banner names a commit ending in `-dirty`, before anything reaches the Pi, and its message names the banner. `run` refuses such a tree before it builds, so commit first. `deploy` also refuses a kernel whose name is not the one the Pi's firmware loads, `previously-pi4.img` or `previously-pi5.img`, before anything reaches the Pi. Before every restart it shuts NeXTSTEP down as a person does, with the power key and Return on the Power panel, so the disk stays clean. The first test build on a Pi that still runs a release goes on with `--without-shutdown`. That option says that NeXTSTEP will check its disk on the next start, unless the admin's structured state shows the NeXT switched off and the log shows that NeXTSTEP switched it off itself. The Pi needs networking and `enable_logging=file`. `tests/pi/screens.json` holds the parts of the screen the tool recognizes, and `tests/desktop/run.py` reads the same file. The tool also copes with an emulator that runs slowly, as it does with the CRT shader: a request whose connection fails is sent again for up to a minute, a name that does not resolve within 10 s or an answer that is not complete within two minutes counts as a failed connection, a Pi whose name also resolves to an address it no longer has is reached at the address that answers, and the power key is pressed again every 30 s while the Power panel doesn't show. A restart counts once the Pi's status names another `boot` than before, as the admin's page tells it, whether or not the reboot request got its reply. `restart_into()` puts the kernel on the card and then restarts as `restart()` does, which a caller that has the kernel on the card already calls alone. `log_since_start()` gives the log from the banner of the last start on. `tests/pi/testloop_test.py` tests all of this on the host, and `scripts/build/host_tests.mk` runs it.

`tests/pi/checks.py` checks the NeXT that runs on a leased Pi and prints one line a check, which begins with the Pi and the commit of its kernel, so the same command gives comparable lines for every kernel:

```bash
tests/pi/checks.py next4 --who NAME
tests/pi/checks.py next4 load restart --who NAME
tests/pi/checks.py next4 start scheduler --times 30 --who NAME
tests/pi/checks.py next4 --kernel build/pi4/previously-pi4.img --who NAME
```

Without a check named it runs `cores`, `menu`, `drag`, `load` and `scheduler`. `cores` reads each core's load from the admin's activity stream for 5 s, and NeXTSTEP's speed over the same time with, on a NeXTdimension, the i860's share of its clock, as `speed 59%, i860 57%`. `menu` opens the F12 menu with its key, waits until the admin's structured state says it shows, and reads the cores' load with it open and after it closed. `drag` finds the first window from the top, a File Viewer on the Workspace, takes the pointer to its title bar, drags the window towards the middle of the screen, compares it pixel for pixel with itself before the drag, and drags it back. `load` drags it to and fro for a minute and gives the cores' load meanwhile and NeXTSTEP's speed over exactly that minute. The speed comes from two readings of the structured state's `speed`, one before and one after, worked out as the log's speed line works it out (see [Networking and the web UI](USER_GUIDE.md#networking-and-the-web-ui)). `scheduler` runs last. It fails where the structured state's `kernel.secondary_core_scheduler_calls` is not 0, which counts the yields and sleeps Circle's scheduler took from a core other than 0 since the Pi started. The scheduler switches tasks for core 0 alone, so each of them is a fault in the kernel, and the failure quotes the line of the Pi's log since its start that names the first, with its core and its return address. `restart` and `start` run only where they are named. `restart` shuts NeXTSTEP down from its Power panel, switches the NeXT on again, and gives the seconds each step took. It presses the power key once and waits up to 15 minutes for the panel, as the panel comes late with a NeXTdimension. The power key does not switch on a NeXT that Previously shows switched off, so `restart` switches it on with the admin's `POST /api/test/restart-next` once a state event says it is switched off, and waits up to 30 s for a state event that says it runs before it waits for the Workspace. `start` tests a start of the Pi with the kernel it runs. It shuts NeXTSTEP down from its Power panel and restarts the Pi through the admin's reboot, which has to come back as a test build of the commit it reported before, then waits up to 15 minutes for the Workspace. It then reads the Pi's log from the banner of the last start on, which is in the older log (`GET /api/file/log-older`) where the current log file began anew after the start, and waits up to 120 s for two lines in it: the line that says the Pi answers to its name (`Answers to NAME.local`) and the line that says its clock is set from NTP (`Time set from NTP:`). A missing line fails the check and the failure says which of the two it is. Its line gives the seconds until the Power panel, from Return until the NeXT was switched off, from the restart request until the Pi answered, and from then until the Workspace. `scheduler` runs last, so `start scheduler` counts what the start caused.

`restart`, `start` and `--kernel` wait on the admin's stream of state events, `GET /api/test/events`, through `wait_for_state()` of `tests/pi/events.py`. They wait for the Power panel, for the NeXT switched off, for the NeXT running, and for the Workspace, which counts only where the NeXT runs and `previous.screen` says `workspace`. Before it presses the power key, the shutdown reads the structured state once to make sure the Workspace shows. A kernel whose state has no `previous.screen` fails all three with that reason before any key is pressed, and `testloop.py deploy`, which tells the screen from screenshots, puts a kernel that has it on such a Pi. A stream that cannot be opened, as right after the Pi's restart, is opened again every 2 s until the wait's time is up. A wait that ends without its state fails with what did not happen, and a stream that ended or could not be opened adds its own reason. A wait opens the stream anew at least once a minute and extends the lease before it does, so a wait as long as the lease still ends with its result before `pilock.py run` stops the command. `menu` asks the structured state again once a second, because the events do not name the F12 menu. `drag` and `load` look at screenshots.

With `--kernel FILE`, the kernel goes onto the Pi before the checks run. A file that `deploy` would refuse is refused before anything on the Pi changes, and so is a release, since every check needs a test build's routes, while `deploy` takes a release. A test build is told from its file as `scripts/build/check_card.py` tells it (`scripts/build/kernel_build.py`). Otherwise NeXTSTEP is shut down from its Power panel, the kernel is put on the card, and the Pi restarts into it and has to report the commit the kernel's banner names. The checks begin 60 s after its Workspace shows. Where the kernel does not go onto the Pi after the shutdown, or the NeXT does not show its Workspace on it, the command exits with 1 and runs no check. Where `restart` or `start` fails, and where the kernel of `--kernel` does not go on or does not start, the Pi's log since its start is kept in `log.txt` of a new folder in the system's temporary folder, whose name begins with `checks-` and the check's name, and the failure names that file. The NeXT is then brought back to its Workspace: one that does not show it is started again with `POST /api/test/restart-next`, and the failure says how that went. A `--times` run that stops there leaves the Pi on its Workspace. With `--times N`, a whole number of 1 or more, the named checks run N times, round after round, and each line names its round: `next4 abc1234 round 3 of 30 start: ...`. A round in which a check did not hold is finished, its remaining checks still run, and no further round starts. A last line says how many rounds held, `next4 abc1234 rounds: 30 of 30 held`, or `next4 abc1234 rounds: 6 of 30 held, stopped after round 7`. Without `--times`, and with `--times 1`, the lines are the plain ones of one round. `--kernel` puts the kernel on the Pi once, before the first round. The command extends its lease before each check, before each step that waits, and before each part of a wait on the stream of state events. It exits with 0 where every round of every check held and with 1 where one did not, and a failed `drag` names the folder that keeps its pictures. The pictures are compared with ImageMagick, whose `magick` has to be on the `PATH` (`brew install imagemagick`). `tests/pi/checks_test.py` tests what needs no Pi: the stream's lines, the speed between two readings of the state, the wait for the F12 menu, the waits on the stream of state events and the lease they keep, the log and the way back to the Workspace after a failed start, the scheduler's count and the log line it quotes, switching the NeXT on, the lines of the name and the clock that `start` waits for, `--kernel`, `--times` and its rounds, the title bar on a recorded screen, the pointer and the drag, and the count of pixels that differ.

## C and C++

C and C++ are held to the SEI CERT C and C++ coding standards and, for C++, the C++ Core Guidelines. `PRVSLY_BAR_FILES` in `scripts/build/kernel.mk` lists the files that meet that bar: the modules' (`core/`, `host/`, `boards/`, `interface/` and `patches/`). Its target `print-bar-files` prints the ones a board's build compiles, with their headers.

`scripts/gates/bar.mk` holds the bar's flags, for the kernel and the host tests alike. Everything C++ builds as C++20, the listed files with `-Wall -Wextra -Werror -Wshadow -Wconversion -Wsign-conversion`, and the host tests also with AddressSanitizer and UndefinedBehaviorSanitizer, which stop a test at their first report.

`scripts/gates/tidy.sh` runs `clang-tidy` over the listed files with the flags of a board's test build, failing on any finding: `cert-*`, `bugprone-*` and `clang-analyzer-*`, for C++ also `cppcoreguidelines-*`, for C `readability-magic-numbers`, and for both `-Wdocumentation`, so a comment naming a parameter the function doesn't have fails. A module's `.h` headers, `host/`'s among them, are C, shared between C and C++, and are checked as C. A module's `.hpp` headers are C++. `tidy.sh` needs Homebrew's `llvm` and the board's libraries built.

Every listed file is documented with Doxygen: the file itself, and every type, function, member, constant and parameter in it. `scripts/gates/docs.sh` runs Doxygen over them with `scripts/gates/Doxyfile` and fails on anything undocumented, as `tidy.sh` does on a finding. It reads the shared files with the board's own driver, since both drivers declare the same names, and with that board's `RASPPI` and the test build's endpoints, as the build compiles them. It needs Doxygen (`brew install doxygen`) and the board's libraries built.

`scripts/gates/coverage.py` builds the host tests a second time with clang's source-based coverage, into `build/host-coverage/`, and runs them. A file of the modules whose lines the host tests run fails below 90 % of them. A module's source that no host test runs fails too, unless `scripts/gates/coverage_exempt.txt` names it. That list says where each of those is tested instead: on the Pi by `tests/pi/testloop.py`, or in the desktop simulator by `tests/desktop/run.py`. The coverage tools have to match the compiler that built the tests. On macOS they are Xcode's, through `xcrun`, and elsewhere `llvm-profdata` and `llvm-cov` on the PATH.

```bash
make check
scripts/gates/tidy.sh pi4
scripts/gates/docs.sh pi5
scripts/gates/coverage.py
```

`make check` runs the dependency gate, `tidy.sh` and `docs.sh` for both Pis and the desktop, and the coverage gate. It builds the boards' libraries first where they aren't. `tidy.sh` and `docs.sh` also run on their own for one board.

## The web UI

The web UI is the admin's interface: the files of `admin/web`, which `make web` builds out of `admin/interface` (needs esbuild and node). `admin/interface/nextstep.css` and `nextstep.js` are made out of `design/kit/` by `make kit`. Both sets of files are committed, and `make kit-test` fails where one has drifted from its sources; it also runs the kit's and the page's tests in Node, and `make kit-lint` runs oxlint and the type check. Node's packages come from `admin/package-lock.json` and are installed the first time a target needs them. `scripts/build/admin_files.mk` has `scripts/build/admin_files.py` write them as one C++ source into `build/generated/`, which is compiled into the kernel. The admin serves them on port 80, or on 8080 where it cannot have 80.

## Layout

| Path                         | What                                        |
|------------------------------|---------------------------------------------|
| `interface/admin-*`          | The admin: its HTTP server, routes and the web UI's files |
| `sdcard/`                    | Files for the SD card                       |
| `third_party/previous`       | Previous (from its Subversion trunk; `scripts/build/fetch_previous.py`) |
| `third_party/zlib`           | zlib (submodule)                            |
| `third_party/doxygen-awesome-css` | The theme of the documentation's pages (submodule) |
| `third_party/circle-stdlib`  | Circle and newlib (submodule)               |
| `scripts/desktop/`           | The desktop simulator's live runner (`live_simulator.sh`) |
| `core/`                      | Code that knows no hardware, one module per folder, tested on the host ([README](../core/README.md)) |
| `host/`                      | What the emulator needs from a machine ([README](../host/README.md)) |
| `emulator/previous/`         | The bridge to Previous: what its `host.h` asks of the machine, the header before each of its files and the SDL types it names (`host/`), where the emulator's time goes (`profile/`), the NeXT's display copied to the frame buffer with Previous's screen and status bar calls (`screen/`), the keyboards and the mouse as the NeXT's (`input/`), the NeXT's sound kept to the output's pace (`sound/`), the sockets SLiRP and Previous's servers use, 127.0.0.1 in memory and the rest through the machine (`sockets/`), SLiRP and the servers kept going on the emulator's thread (`network/`), the NeXTbus slot's address mapping (`bus/`), the NeXTdimension's i860 on the emulator's thread or the spare core (`dimension/`), and Previous started and run with its front end, its settings and ROMs on the card, its dialogs and the requests to restart the NeXT or switch the Pi off (`machine/`) ([README](../emulator/README.md)) |
| `boards/desktop/`            | The desktop simulator: `host/` on the host, its clock (`clock/`), picture, sound, keyboard and mouse, network and settings, the script that drives it (`script/`), and the program (`simulator/`) ([README](../boards/README.md)) |
| `boards/raspberry-pi/`       | The Raspberry Pi 4 and 5: what the emulator calls and how `exit()` ends the machine (`kernel/`), Circle's headers and clock (`circle/`), the network, its clock, its name and mDNS responder and the emulator's sockets (`network/`), the settings from `cmdline.txt` and `previously.cfg` (`settings/`), the card's files (`storage/`), the optional SCSI activity LED (`gpio/`), what the C library lacks of what Previous calls and `stat()` of the card's root (`posix/`), picture, sound, input, log, the direct display driver (`display/`, with `pi4/` and `pi5/`), and a test build's profiler (`profiler/`) ([README](../boards/README.md)) |
| `interface/f12/`, `interface/nextstep/`, `interface/boot/` | The F12 menu with its messages and notifications, its drawing in NeXTSTEP's look, and the boot screen, which every kernel and the desktop simulator show ([README](../interface/README.md)) |
| `interface/test-api/`        | The test builds' web endpoints ([README](../interface/README.md)) |
| `patches/`                   | Changes applied to circle-newlib and Previous ([README](../patches/README.md)); Circle itself comes from the pinned integration fork |
| `tests/circle/`              | Host tests for Circle's integrated changes and for the interrupt stub's pushes |
| `scripts/build/`             | What the `Makefile` uses: the toolchain (`toolchain.mk`), each board's libraries (`libraries.mk`) and kernel (`kernel.mk`), the modules for every build (`modules.mk`), Previous and zlib (`previous_library.mk`, with their sources from their own CMake files, `previous_sources.py`), the desktop simulator (`desktop.mk`), the host tests (`host_tests.mk`), the documentation (`docs.py`, with its colors in `docs.css` and its logo in `docs-logo.svg`, written by `docs_logo.py`, `docs-layout.js`, which keeps the logo above the sidebar, `docs-search.js`, which gives the search field its keys, its icons in `docs-icons.css`, written by `docs_icons.py`, and its faces, fetched by `docs_fonts.py`), the card's firmware (`firmware.json`, `fetch_firmware.py`) and its check (`check_card.py`), and how a kernel's file tells a test build and a build of uncommitted changes, which `tests/pi/` reads as well (`kernel_build.py`) |
| `scripts/gates/`             | The bar's flags (`bar.mk`) and files (`bar_files.sh`), the modules' dependencies (`depends.py`), `clang-tidy` (`tidy.sh`), Doxygen (`docs.sh`, `Doxyfile`, and a board's Circle options for it in `circle_options.py`), the host tests' coverage (`coverage.py`, `coverage_exempt.txt`), and who can reach Circle's scheduler in a linked kernel (`scheduler_callers.py`, with the reviewed functions in `scheduler_callers.txt`) |
| `tests/desktop/`             | The desktop simulator's tests (`run.py`) |
| `tests/pi/`                  | Testing on the Pi (`testloop.py`), the checks of a running NeXT (`checks.py`), watching the NeXT's state as it changes (`events.py`), and telling what a screenshot shows (`screens.py`, `screens.json`) |

Each module's `module.mk` says in its first line what the module holds. It lists the module's interface, its sources, the modules it depends on, and its tests. The interface is the headers other code may include; every other header and every source is private to the module, and only the module's own files and tests include them. `scripts/gates/depends.py` checks every module against its `module.mk` before the host tests run. A module's files include only what its `depends` names, and its tests only what `test_depends` adds. No module depends on a layer above its own, which in order from the bottom are `core/`, `host/`, `emulator/`, `interface/` and `boards/`; `patches/` and `tests/` depend only on `core/`. No modules depend on each other in a circle. No file outside a module, in another module or outside them all, includes a header the module keeps private.

`python3 scripts/build/docs.py` (`make docs`) builds the documentation of the interfaces as HTML, one set per board in `build/docs/pi4/` and `build/docs/pi5/`, starting at `index.html`. The first page lists the modules by layer, each layer introduced by the `README.md` in its folder, and each module with what the first line of its `module.mk` says it holds and its interface headers. The pages show the interface headers and their public parts only. They wear [Doxygen Awesome](https://github.com/jothepro/doxygen-awesome-css) (`third_party/doxygen-awesome-css`) in the colors of `scripts/build/docs.css`, with the website's racing board and the name centered above the sidebar, which can be dragged as wide as `docs.css` allows. Command-K, or Control-K without a Command key, reaches the search field from anywhere on a page, and Escape leaves it. The lists, the menu and the layers carry [Phosphor](https://github.com/phosphor-icons/core)'s icons in their duotone weight. `docs.css` names each icon where it stands, and `python3 scripts/build/docs_icons.py` writes the icons it names into `scripts/build/docs-icons.css`. It is run again whenever `docs.css` names another, and the host tests fail until it is. The pages are set in [Inter Tight](https://fonts.google.com/specimen/Inter+Tight) and, for code, in FiraCode Nerd Font from [Nerd Fonts](https://github.com/ryanoasis/nerd-fonts) with its ligatures. `scripts/build/docs_fonts.py` pins both archives by address and SHA-256 and fetches them into `build/fonts` the first time `make docs` runs, so only that run needs the network. `python3 scripts/build/docs_logo.py` writes that logo, `scripts/build/docs-logo.svg`, out of the hero at previous.li, and is run again whenever the hero changes. Like the gate, they read the code with the board's Circle options, so the board's libraries have to be built. The Doxygen gate (`scripts/gates/docs.sh`) still requires everything documented, private parts included, as they are for those who work on a module.
