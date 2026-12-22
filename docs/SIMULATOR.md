# Testing and debugging BMSpectrum on a PC

On the Pi BMSpectrum runs bare metal, on the Circle kernel with no Linux
underneath. QEMU's Raspberry Pi machines don't emulate enough of the Pi for it
(the SD card, USB and HDMI sound don't work with Circle there): the Pi 4's
kernel gets as far as running Fuse in QEMU only when built with those left
out, which is no test of them.

What BMSpectrum has instead is a **PC simulator** (`tools/hostsim`): the same
emulator code that runs on the Pi (Fuse and BMSpectrum's port of it,
`src/port/`), built as an ordinary program for Linux or macOS, with a
simulated display, sound, keyboard, joysticks and SD card in place of the
Pi's. Because it's an ordinary program, **gdb, lldb, strace and the rest
work on it** as on any other program.

## What it can and can't show

The simulator runs the Spectrum emulation, the menu, opening files, and
BMSpectrum's pacing and sound logic. A problem in any of those usually shows
up in it too.

It does **not** run the Pi side: the Circle kernel, the Pi's display and
sound drivers, USB, Wi-Fi and the web UI, and the SD card driver. And a PC is
much faster than a Pi; `BMSPECTRUM_SIM_FRAME_MS` (below) makes each frame
slow, to stand in for a Pi that can't keep up.

So the simulator is the first place to look, and if a problem doesn't show
up there, the Pi's log (at the end of this page) is the next.

## Setting it up

You need a C compiler, `make`, `git`, Python 3, Perl, bison and flex. No Raspberry Pi
toolchain is needed for the simulator.

**Linux** (Debian, Ubuntu, Raspberry Pi OS):

```
sudo apt install build-essential bison flex perl git python3 gdb strace
```

**macOS**: install Xcode's command line tools (`xcode-select --install`),
which include `clang`, `make`, `git` and the `lldb` debugger.

In a clone of BMSpectrum's repository, get Fuse and its libraries (git
submodules; circle-stdlib is only for the Pi build):

```
git submodule update --init third_party/fuse third_party/libspectrum third_party/zlib
```

Build and run the tests:

```
tools/hostsim/run_tests.sh
```

They use the ROMs BMSpectrum ships, and small programs made for the tests. To
also open some of each kind of file from your own Spectrum software:

```
BMSPECTRUM_SOFTWARE=~/spectrum tools/hostsim/run_tests.sh
```

If there is an Interface 1 ROM (`if1-2.rom`) among it, microdrives are tested
too. The interfaces whose ROMs BMSpectrum doesn't ship (Beta 128, Opus
Discovery, Didaktik 80, Interface 1, Multiface and uSpeech) are tested with a
folder of your own ROMs, named as in [ROMS.txt](ROMS.txt) or in MAME's zips:

```
BMSPECTRUM_ROMS=~/roms tools/hostsim/run_tests.sh
```

The tests run several at a time and take about 15 seconds.

Each test runs in its own folder under `tools/hostsim/out/`, which stands
in for the SD card, with its log (`log.txt`) and screenshots (`.ppm`).

## Using it live

```
tools/hostsim/live.sh
```

then open <http://127.0.0.1:8064/> in a browser; the web UI, as on the Pi, is
at <http://127.0.0.1:8065/>. The Spectrum's screen, sound,
keyboard and gamepads are in the page, and F12 opens BMSpectrum's menu as on
the Pi. The page is served to this computer only. The simulator's SD card is
`tools/hostsim/out/live`: copy tapes, snapshots and disks there. Running the
tests empties `tools/hostsim/out`, this folder included. Options from
`cmdline.txt` go in `BMSPECTRUM_CMDLINE`:

```
BMSPECTRUM_CMDLINE="machine=128" tools/hostsim/live.sh
```

For the Pentagon or Scorpion, give it a folder with their ROMs and the others:
`tools/hostsim/live.sh /path/to/roms`.

Its messages (the same as the Pi's log) go to the terminal. Ctrl+C stops
it.

## Debugging it

### Where is it stuck? (gdb or lldb)

Start it live as above, get it into the state where it's stuck, and attach
a debugger to it from another terminal.

Linux:

```
sudo gdb -p $(pgrep -f build/bmspectrum_sim)
(gdb) thread apply all bt
```

macOS:

```
lldb -p $(pgrep -f build/bmspectrum_sim)
(lldb) thread backtrace all
```

The backtrace shows where each thread is, in BMSpectrum's and Fuse's source
(the simulator is built with debugging information). When the emulation is
running normally, the main thread is somewhere under `fuse_run_frame()` (the
Spectrum) or `host_video_present()` (waiting for the next frame). Type
`continue` to let it go on, or `detach` and `quit` to leave it running.

To run it under the debugger from the start instead, run it from its SD
card folder:

```
cd tools/hostsim/out/live
BMSPECTRUM_LIVE=8064 BMSPECTRUM_CMDLINE="root=." gdb ../../build/bmspectrum_sim
(gdb) run < /dev/null
```

and press Ctrl+C in gdb when it's stuck.

### Scripts

The simulator can also run a script of key presses, typing and screenshots
on its standard input, with time measured in frames, so that a problem can
be repeated exactly. For example, from the live simulator's folder:

```
cd tools/hostsim/out/live
printf '200 type p2+2\\n\n400 shot sum.ppm\n401 quit\n' |
    BMSPECTRUM_CMDLINE="root=." ../../build/bmspectrum_sim
```

types `P` (PRINT), `2+2` and Enter at frame 200 and saves the screen at frame
400. The commands are listed at the top of `tools/hostsim/host_sim.c`, and
`tools/hostsim/run_tests.sh` has many examples.

Useful settings, as environment variables:

| Variable                     | Does                                                        |
|------------------------------|-------------------------------------------------------------|
| `BMSPECTRUM_CMDLINE`             | Options as in `cmdline.txt` (`root=.` is the SD card)       |
| `BMSPECTRUM_REFRESH`             | The display's refresh rate (default 60)                     |
| `BMSPECTRUM_SIM_FRAME_MS`        | Make each frame's emulation take this long, like a slow Pi  |
| `BMSPECTRUM_SIM_RATE`            | The sound output's rate (48000 for a Pi 4 or 5's HDMI)      |
| `BMSPECTRUM_SIM_WAV`             | Save the sound to this WAV file                             |
| `BMSPECTRUM_SIM_CPU`             | Print how long each frame takes to emulate on the PC        |
| `BMSPECTRUM_IP`                  | Pretend the network is up with this address (from frame 100) |
| `BMSPECTRUM_WIFI`                | Pretend Wi-Fi is running, with a few networks to choose from |
| `BMSPECTRUM_USB`                 | Have the first N USB sticks plugged in from the start: the folders `usb/`, `usb2/` and `usb3/` (the script's `usb` command plugs one in or pulls it out) |
| `BMSPECTRUM_REFRESH_LATER`       | Change the display's refresh rate to this at frame 30: a display slightly off its first measurement |

## On the Pi itself

On the Pi there is no debugger or strace, but there is a log. Add
`enable_logging=file` to the line in `cmdline.txt`, and BMSpectrum writes
`bmspectrum.log` in the root of the SD card (and to the serial port: GPIO14 TX
and GPIO15 RX at 115200 baud, for a USB serial adapter, which keeps working
even when the SD card doesn't).

What the log shows:

- The Pi, the display and sound, the machine set up, and the CPU
  clock speed.
- Every 30 seconds the load: how much of each frame the emulation takes.
  Over 100% means the Pi can't keep up.
- If the emulation stops moving for 3 seconds, `Emulator has not moved for
  3 s; last seen:` and what it was doing (emulating, showing a frame,
  running Circle's tasks such as the network, writing sound...). That line
  is the most useful one for a hang.

When something goes wrong, the most helpful report has:

1. What you did, step by step, and what happened.
2. The BMSpectrum version and which Pi.
3. `bmspectrum.log` from the card, with `enable_logging=file` (taking the card
   out right after the problem; the log is written as it goes).
4. Your `cmdline.txt`, and `bmspectrum.cfg`.
5. If it involves a tape, disk or program, which one, or the file if it's free
   to share.
