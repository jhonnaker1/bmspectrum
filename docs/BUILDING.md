# Build Instructions

BMSpectrum builds on Linux (Debian, Ubuntu, WSL) and macOS.

## Prerequisites

On Debian or Ubuntu:

```
sudo apt-get install build-essential bison flex perl git python3 curl xz-utils
```

On macOS (Apple silicon or Intel), with the Xcode command line tools and
[Homebrew](https://brew.sh):

```
xcode-select --install
brew install bash gnu-getopt
```

Fuse's generated sources are made with Perl, bison and flex, which the Xcode
tools include (`tools/gen_fuse.sh`). circle-stdlib's `configure` needs bash 4 or later and GNU `getopt`, which
`make_all.sh` puts first on the PATH on macOS. newlib's build would like
`makeinfo` (texinfo) for its manuals and Circle's Wi-Fi firmware download
uses `wget`; without them, `make_all.sh` and `make_wifi_firmware.sh` use
stand-ins (the manuals aren't needed, and `curl` does the download).

The Arm GNU Toolchain 15.2.rel1 is downloaded into
`~/.cache/bmspectrum/toolchains` the first time a build needs it
(`get_gnu_toolchain.sh`), built for your computer (Linux or macOS):
`arm-none-eabi` for the 32-bit Pi Zero, 2 and 3 kernels, `aarch64-none-elf`
for the 64-bit Pi 4 and 5 kernels. If it can't be downloaded,
`BMSPECTRUM_ALLOW_ANY_TOOLCHAIN=1` lets the build use whatever
`arm-none-eabi-gcc` (or `aarch64-none-elf-gcc`) is on the PATH.

## Downloading the files

```
git clone --recursive <BMSpectrum repository URL>
```

or, in an existing clone, `git submodule update --init --recursive`.

## Building an SD card

```
./build_sdcard.sh
```

builds everything from clean and stages the boot partition in
`build/sdcard`, with a kernel for each board: `kernel8-32.img` for the Pi 3
and Pi Zero 2 W, `kernel7.img` for the Pi 2, `kernel.img` for the Pi Zero
and Zero W, `kernel8-rpi4.img` (with `armstub8-rpi4.bin`) for the Pi 4 B
and Pi 400, and `kernel_2712.img` for the Pi 5, Pi 500 and Pi 500+.
`./build_sdcard.sh pi3`, `./build_sdcard.sh pi2`, `./build_sdcard.sh pi0`,
`./build_sdcard.sh pi4` or `./build_sdcard.sh pi5` builds just one, and
`./build_sdcard.sh pi4 pi5` several. Copy the contents of that folder to the root of a FAT32
formatted SD card.

While developing, `./build_sdcard.sh --skip-patches` keeps the third party
libraries already built and only rebuilds the kernel, which takes seconds.
The libraries are built for one board at a time, so without a board it
rebuilds the kernel for the board built last; a board they aren't built for
is built from clean. With
[networking](USER_GUIDE.md#networking-and-the-web-ui) on, a new kernel can
then be uploaded to the Pi from the web UI and the Pi
rebooted from there, without touching the SD card.

## The individual steps

1. `./clean_all.sh` cleans everything, including the third party builds,
   and resets Circle to its pinned revision.
2. `./make_all.sh [pi0|pi2|pi3|pi4|pi5] [--skip-patches]` applies `src/patches/` to
   Circle and circle-newlib, builds circle-stdlib (Circle and newlib) and the Circle addons
   for one board (pi3 if none is given), then the kernel: `kernel8-32.img`
   for pi3, `kernel7.img` for pi2, `kernel.img` for pi0 (Circle's Raspberry
   Pi 1), `kernel8-rpi4.img` (64-bit) for pi4,
   which also builds Circle's `armstub8-rpi4.bin`, `kernel_2712.img`
   (64-bit) for pi5. It only needs running again after
   `clean_all.sh` or a change to the patches or circle-stdlib. To change
   board, run `clean_all.sh` first (make_all.sh refuses otherwise).
3. `source get_gnu_toolchain.sh && make` rebuilds just the kernel (for the
   Pi 4 and 5: `BMSPECTRUM_AARCH=64 source get_gnu_toolchain.sh && make`).
4. `./make_wifi_firmware.sh DIR` puts the Wi-Fi firmware in `DIR/firmware`
   (`build_sdcard.sh` does this).

The Pi 3 kernel also runs on the Pi Zero 2 W. `config.txt` has a section
per board that picks its kernel. The Pi Zero has one core, so its kernel
runs the emulator on core 0 and looks after USB between frames, where the
other boards use core 1 for the emulator. See [PI4.md](PI4.md) and [PI5.md](PI5.md)
for how the Pi 4 and 5 builds differ.

`build_sdcard.sh` also checks that each kernel fits the memory Circle gives it
(`--kernel-max-size` in `make_all.sh`, 16 MB): a bigger one would halt at start
without a word. It ends with `check_release_files.sh`, which checks that the
card has everything.

## Testing on a PC

`tools/profiles_test/run_tests.sh` tests the profiles and settings files
(`src/profiles/`, `src/settings.c`), in a folder standing in for the card.

`tools/hostsim` builds the emulator port (Fuse plus `src/port/`) for the PC,
with a simulated display, sound and input in place of the Raspberry Pi. It
runs scripted tests: starting each machine, typing, tapes, snapshots,
archives, sound, joysticks, resets, full speed, the menu and rotation.

```
tools/hostsim/run_tests.sh
BMSPECTRUM_SOFTWARE=~/spectrum tools/hostsim/run_tests.sh
```

The second also opens some of each kind of file from a folder of Spectrum
software. With `BMSPECTRUM_ROMS` set to a folder of ROMs that BMSpectrum doesn't
ship (see [ROMS.txt](ROMS.txt)), the interfaces that need them are tested too.

The simulator also has the web UI's server, the same code as on the Pi, with
the few parts of Circle it needs made for the PC (`circle_sim.h`,
`webui_sim.cpp`). `BMSPECTRUM_WEB=PORT` starts it, and `live.sh` does so by
itself, so the web UI can be tried in a browser without a Pi.

To use the simulator live in a browser, or to debug with it, see
[SIMULATOR.md](SIMULATOR.md).

`tools/pi4scaler` tests the shared Pi 4/5 ARM smooth scaling and CRT shader
(`src/av/scaler.*`): every pixel is checked against crt-pi worked out in
floating point, and the pictures are written to `tools/pi4scaler/out/`.
`tools/pi4kms` tests the Pi 4/5 direct display drivers (`src/kms/`, see
[PI4.md](PI4.md) and [PI5.md](PI5.md)): shared filter kernels, EDID, mode
choice, HDMI packets and audio clocks, and each board's display lists and
PHY settings.
Both come from BMA800XL.

```
tools/pi4scaler/run_tests.sh
tools/pi4kms/run_tests.sh
```

`build_sdcard.sh` runs all four first and stops if any test fails;
`--skip-tests` leaves them out.

## The web UI

The web UI's pages are in `src/webui/assets/`. They are compiled into the
kernel through `src/webui/webui_assets.c`, which the Makefile regenerates
with `tools/gen_webui_assets.py` whenever an asset changes.

## Layout

| Path                         | What                                        |
|------------------------------|---------------------------------------------|
| `src/main.cpp`, `kernel.*`   | Circle kernel; USB, GPIO, SD card, cores    |
| `src/network.*`              | Ethernet / Wi-Fi start up (from BMC64)      |
| `src/network_time_sync.*`    | Clock from the network (from BMC64)         |
| `src/webui/`                 | Web UI server, file manager and pages (from BMC64) |
| `src/sdcard/`                | SD card helpers used by the web UI (from BMC64) |
| `src/fbl.*`, `crt_pi_*`      | Display layer and CRT shaders (from BMC64)  |
| `src/vchiqsound*`            | Sound through the VideoCore (from BMC64)    |
| `src/options.*`              | `cmdline.txt` options                       |
| `src/settings.*`             | `bmspectrum.cfg`, which the menu saves (from BMCoco) |
| `src/profiles/`              | Profiles (from BMC64 and BMA800XL)          |
| `src/host.h`                 | Interface between kernel and emulator       |
| `src/port/`                  | The emulator port: see [UPDATING.md](UPDATING.md) for each file |
| `tools/gen_fuse.sh`          | Makes Fuse's and libspectrum's generated sources |
| `src/patches/`               | Changes applied to Circle and newlib by `make_all.sh` |
| `sdcard/`                    | Files for the SD card                       |
| `third_party/fuse`, `libspectrum`, `zlib` | Fuse, its file format library, and zlib (submodules) |
| `third_party/circle-stdlib`  | Circle and newlib (submodule)               |
| `src/av/`                    | Shared Pi 4/5 video, ARM scaling / CRT shader and sound |
| `src/v3d/`                   | Shared Pi 4/5 GPU driver and CRT rendering  |
| `src/kms/common/`            | Shared Pi 4/5 filter kernels and mode calculations |
| `src/kms/pi4/`               | Pi 4 direct display driver and PHY          |
| `src/kms/pi5/`               | Pi 5 direct display driver and PHY          |
| `tools/profiles_test`        | PC test of the profiles and settings files (from BMC64) |
| `tools/sdcard/`              | A folder in place of the SD card, for the tests |
| `tools/hostsim`              | PC test harness                             |
| `tools/pi4scaler`            | PC test of shared Pi 4/5 ARM scaling and CRT rendering |
| `tools/pi4kms`               | PC test of the Pi 4 display driver's calculations |
