# Testing and debugging Previously on the host

Previously is not tested in QEMU. On the Pi it runs directly on the hardware, on the Circle kernel, with no Linux underneath. QEMU's Raspberry Pi machines lack too much of what Previously uses, such as the VideoCore display, HDMI sound, USB and Wi-Fi, to run it. strace has nothing to follow either, because it traces a Linux program's system calls and Previously makes none.

Previously has a **desktop simulator** instead (`boards/desktop/`). It is the emulator code the Pi runs, built as an ordinary program for Linux or macOS: Previous with `emulator/previous/`, and the Control Board with its messages, notifications and boot screen from `interface/`. A simulated display, sound, keyboard, mouse and SD card take the place of the Pi's. Because it is an ordinary program, **gdb, lldb, strace and every other tool work on it** as on any program.

## What it can and can't show

The simulator runs the NeXT's emulation, its ROM and NeXTSTEP, the Control Board, the disk handling, and Previously's pacing and sound logic. A problem in any of those usually shows up in it too.

It does **not** run the Pi's side: the Circle kernel, the Pi's display and sound drivers, USB, Wi-Fi with Circle's network stack, and the SD card driver. The host is also much faster than a Pi, so the simulator cannot tell whether a Pi keeps up. The speed in the Control Board's Info panel on the Pi tells that.

Look in the simulator first. When a problem does not show there, the Pi's log, described at the end of this page, comes next.

## Setting it up

The simulator needs a C compiler, `make`, `git`, `curl`, `unzip` and Python 3, and no Raspberry Pi toolchain.

On **Linux** (Debian, Ubuntu, Raspberry Pi OS):

```bash
sudo apt install build-essential git curl unzip python3 gdb strace
```

On **macOS**, Xcode's command line tools (`xcode-select --install`) bring `clang`, `make`, `git` and the `lldb` debugger.

Clone the source and fetch zlib, which is a git submodule. Previous needs no fetching, because it lives in the repository in `third_party/previous`.

```bash
git clone https://github.com/phranck/previously-bm.git
cd previously-bm
git submodule update --init third_party/zlib
```

`make submodules` works as well, but it also clones circle-stdlib and the submodules its build reads, which only the Pi's build uses ([building-and-testing.md](building-and-testing.md#downloading-the-files)).

The tests need a folder with your NeXT ROMs, which Previously does not include. Its subfolders are searched too.

```bash
PRVSLY_ROMS=/path/to/your/roms tests/desktop/run.py
```

The first build takes a few minutes, because Previous's CPU core is generated C. The tests start the NeXT Computer, the NeXTstation and the NeXTstation Turbo Color to their ROM monitors, since no disk is there to start from, and type at the monitor. They check the Control Board and the settings it saves (mouse speed, the start device, the NeXT's Ethernet, making a blank disk), the No Start Disk message, a CPU that halts and its message, a card with no ROM, the power key and the web UI's requests, and they start the NeXT again ten times in one run.

Every test gets a folder of its own under `build/desktop-tests/`, which takes the place of the SD card and holds the test's log (`log.txt`) and screenshots (`.ppm`).

With `PRVSLY_DISK` set to a NeXTSTEP 3.3 disk image that logs in on its own, one more test starts a NeXTcube Turbo from a copy of that image to the Workspace, switches it off with the power key and Return on the Power panel, and starts it again to the Workspace. Every test runs on a build with AddressSanitizer and UndefinedBehaviorSanitizer in `build/desktop-sanitize`, and a report from either stops the test it came from and fails it. `PRVSLY_SANITIZE=0` runs them on the plain build instead. `scripts/desktop/live_simulator.sh` uses the plain build unless given `PRVSLY_SANITIZE=1`, because the sanitizers make it slower than real time.

```bash
PRVSLY_DISK=/path/to/nextstep.img PRVSLY_ROMS=/path/to/your/roms tests/desktop/run.py
```

## Using it live

```bash
scripts/desktop/live_simulator.sh /path/to/your/roms
```

Then open <http://127.0.0.1:8064/> in a browser. The page carries the NeXT's screen, sound, keyboard and mouse, and F12 opens the Control Board as on the Pi. The simulator's SD card is `build/desktop-live-card`, laid out as the Pi's: your ROMs in `roms`, and a `disks` folder for disk images. A NeXTSTEP hard disk image there goes into SCSI Disk 0 through the Control Board's Disks panel and its Insert Disk....

`PRVSLY_CMDLINE` takes the options of `cmdline.txt`:

```bash
PRVSLY_CMDLINE="volume=50" scripts/desktop/live_simulator.sh
```

The simulator writes the same messages as the Pi's log, Previous's included, to the terminal. Ctrl+C stops it.

## Debugging it

### Where is it stuck? (gdb or lldb)

Start it live as above and bring it into the state where it hangs. Then attach a debugger from another terminal.

On Linux:

```text
sudo gdb -p $(pgrep -f /previously-sim)
(gdb) thread apply all bt
```

On macOS:

```text
lldb -p $(pgrep -f /previously-sim)
(lldb) thread backtrace all
```

The backtrace shows each thread's place in Previously's and Previous's source, since the simulator is built with debugging information. While the emulation runs as it should, the main thread is somewhere below `m68k_go()`, the NeXT's CPU, or `Timing_Sync()`, where it waits for real time to catch up. `continue` lets it run on, and `detach` followed by `quit` leaves it running without the debugger.

To have the debugger from the start, run the simulator from its SD card folder:

```text
cd build/desktop-live-card
PRVSLY_SIM_LIVE=8064 PRVSLY_CMDLINE="root=." gdb ../desktop/previously-sim
(gdb) run < /dev/null
```

Press Ctrl+C in gdb once it hangs.

### Previous's own logs

`previous.cfg`, Previous's settings file on the simulator's SD card as on the Pi's, has a `[Log]` section. Its `nTextLogLevel` sets how much Previous logs, and Previous's lines go wherever Previously's own messages go.

### Scripts

The simulator also reads a script from its standard input: key presses, mouse movements and screenshots, timed in frames, so a problem can be repeated exactly. For example:

```bash
cd build/desktop-live-card
printf '1200 shot monitor.ppm\n1210 key 0x45 1\n1212 key 0x45 0\n1240 shot menu.ppm\n1241 quit\n' |
    PRVSLY_CMDLINE="root=." ../desktop/previously-sim
```

Once `make desktop` has built the simulator, this saves the ROM monitor at frame 1200, presses F12 (USB HID usage 0x45), and saves the Control Board's picture at frame 1240, which is 1120 by 720 for the simulator's display of 1280 by 720. `boards/desktop/script/script_line.hpp` lists every command, and `tests/desktop/run.py` holds many examples.

These environment variables change how the simulator runs:

| Variable                     | What it does                                               |
|------------------------------|------------------------------------------------------------|
| `PRVSLY_CMDLINE`             | Options as in `cmdline.txt` (`root=.` is the SD card)      |
| `PRVSLY_SIM_REFRESH`         | The display's refresh rate (default 60)                    |
| `PRVSLY_SIM_REFRESH_LATER`   | Change the display's refresh rate to this at frame 30      |
| `PRVSLY_SIM_RATE`            | The sound output's rate (48000 for a Pi 4 or 5's HDMI)     |
| `PRVSLY_SIM_CHUNK`           | The frames the sound output takes at a time (1536 for a Pi 5's HDMI) |
| `PRVSLY_SIM_IP`              | Pretend the network is up with this address (from frame 100) |
| `PRVSLY_SIM_WIFI`            | Pretend Wi-Fi is running, with a few networks to choose from |
| `PRVSLY_SIM_LIVE`            | Run in real time with the live page on this port, without a script |

## On the Pi itself

The Pi has no debugger and no strace, but it keeps a log. With `enable_logging=file` added to the line in `cmdline.txt`, Previously writes `previously.log` into the root of the SD card. With `enable_logging=uart` instead, it writes the log to the serial port, GPIO14 TX and GPIO15 RX at 115200 baud, for a USB serial adapter, and not to the card. The serial port goes on working when the SD card does not.

The log shows:

- The Pi, the display and sound, the ROMs found, and the machine.
- Previous's own messages: the ROM loaded, the disks inserted, the CPU, the MMU and the FPU.
- `Emulator has not moved for 3 s; last seen:` and what the emulator was doing, once the emulation has stood still for 3 seconds. For a hang, this is the most useful line.

A report about a problem helps most with:

1. What you did, step by step, and what happened.
2. The version of Previously and which Pi it ran on.
3. `previously.log` from the card, and `previously.log.old` if it is there, written with `enable_logging=file`. Take the card out right after the problem, since the log is written as it goes.
4. Your `cmdline.txt`, `previously.cfg` and `previous.cfg`.
5. For a problem with a disk or a program, which one it is, or the file itself if it may be shared.
