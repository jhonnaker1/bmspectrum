# BMSpectrum

BMSpectrum is a bare metal ZX Spectrum emulator for the Raspberry Pi Zero, 2,
3, 4 and 5. It runs the [Fuse](https://fuse-emulator.sourceforge.net/)
emulator directly on the hardware, with no Linux underneath, the same way
[BMC64](https://github.com/randyrossi/bmc64) does for the Commodore 64,
[BMA800XL](https://github.com/aminch/bma800xl) for the Atari 800XL and
[BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy Color Computer.

BMSpectrum is a fork of BMCoco with the emulator replaced by Fuse. BMCoco is
a fork of BMA800XL by Adam Minchinton, which is based on BMC64 by Randy
Rossi; the kernel, display, sound, network and web UI come from those
projects. It wouldn't be possible without them, or without Fuse by Philip
Kendall and others; see the [third-party](docs/THIRD_PARTY.md)
acknowledgements.

> **Status:** version 0.1.0, the first release. The kernels build for every
> board, and the Pi 4's has loaded a tape in the QEMU emulator, but
> BMSpectrum has not been run on a real Raspberry Pi yet.

- Emulates the Spectrum 16K, 48K, 128K, +2, +2A, +3, +3e and SE, and the
  Timex TC2048, TC2068 and TS2068, with their ROMs included
- The Pentagon and Scorpion too, with ROMs of your own
- Tapes (TAP, TZX, PZX, CSW) that load themselves, and fast; snapshots (Z80,
  SNA, SZX, SP); +3 disks (DSK) and +D disks (MGT); and any of them in a ZIP
  or GZ archive
- Frames locked to the display's refresh, on a display that takes 50 Hz, for
  smooth scrolling, with the sound kept in step
- USB keyboards; USB gamepads, and joysticks wired to the GPIO header, as
  Kempston, Sinclair, Cursor, Fuller or Timex joysticks
- USB sticks as well as the SD card (up to three)
- A menu (F12) for everything: files, tape, machine, joysticks, video,
  sound, network
- Profiles: complete setups, each with its own settings, to switch between
- Optional Ethernet or Wi-Fi with BMC64's web UI: manage the SD card from a
  browser and start programs

Programs can save to tapes and disks, and *Save Snapshot* in the
menu keeps any program as it is, to go on with later.

## ROMs

The Spectrum's ROMs are included, as Fuse includes them: Amstrad, who own
most of them, allow them to be passed on, but not sold. The Pentagon's,
Scorpion's and TR-DOS's aren't. See [docs/ROMS.txt](docs/ROMS.txt).

## Supported hardware

| Raspberry Pi | Kernel |
|---|---|
| Zero, Zero W | `kernel.img` |
| 2 Model B | `kernel7.img` |
| 3 Model B, B+, A+, Zero 2 W | `kernel8-32.img` |
| 4 Model B, 400 | `kernel8-rpi4.img` (64-bit) |
| 5, 500, 500+ | `kernel_2712.img` (64-bit) |

The card has a kernel for each and each Pi starts its own. Video and sound
go out over HDMI; sound can also go to the 3.5mm jack, on boards that have
one. On the Pi 4 and 5 BMSpectrum runs the display at the Spectrum's own
rate, and draws the CRT effect with the 3D GPU: see [docs/PI4.md](docs/PI4.md)
and [docs/PI5.md](docs/PI5.md).

## Getting started

1. Format an SD card as FAT32.
2. Download `bmspectrum-v….zip` from the
   [latest release](https://github.com/jhonnaker1/bmspectrum/releases/latest)
   and copy what is in it to the root of the card.
3. Copy your Spectrum files to the card. The `tapes`, `snapshots` and `disks`
   folders are there for them, but any folder works.
4. Boot the Pi with a USB keyboard connected. A 48K Spectrum starts. Press
   **F12** for the menu, then *Open a File* to start something.

The display is set to 720p at 60 Hz, which every display takes. On a Pi
Zero, 2 or 3, scrolling is smoother at 50 Hz: choose it in the menu, under
*Video*, *Refresh Rate*. See the
[User Guide](docs/USER_GUIDE.md#display-and-timing).

## Keys

| Key                  | Does                                                 |
|----------------------|------------------------------------------------------|
| F12                  | Menu                                                 |
| F11                  | Full speed on/off (as fast as the Pi can)            |
| F9 / Print Screen    | Save a screen capture                                |
| F10 / Shift+F10      | Reset / hard reset                                   |
| Shift                | CAPS SHIFT                                           |
| Ctrl, Alt            | SYMBOL SHIFT                                         |
| Shift+Space          | BREAK                                                |
| Esc, Tab             | EDIT, EXTENDED MODE                                  |
| Backspace, arrows    | DELETE, the cursor                                   |

A gamepad's D-pad or left stick moves and **A** or **B** fires. **Home**, or
**Select+Start** together, opens the menu, where the D-pad moves, **A**
chooses and **B** goes back.

See the [User Guide](docs/USER_GUIDE.md) for all the details. All the
documents are listed in [docs/README.md](docs/README.md).

## Building

```
./build_sdcard.sh
```

builds the kernels for every board (`./build_sdcard.sh pi4` builds one) and
stages the SD card files in `build/sdcard/`. It works on Linux and macOS. See
[docs/BUILDING.md](docs/BUILDING.md).

BMSpectrum can also run on a PC, in a simulator, for testing and debugging:
see [docs/SIMULATOR.md](docs/SIMULATOR.md).

## How it fits together

```
src/main.cpp, kernel.cpp   Circle kernel: USB, GPIO, SD card; runs Fuse on core 1
src/fbl.cpp                Display (dispmanx layer, optional CRT shader), from BMC64
src/vchiqsound*.cpp        Sound over HDMI or the headphone jack, from BMC64
src/network.cpp, webui/    Ethernet / Wi-Fi and the web UI, from BMC64
src/host.h                 What the kernel offers the emulator
src/settings.c             The menu's settings (bmspectrum.cfg)
src/profiles/              Profiles, from BMC64 and BMA800XL
src/port/                  Fuse's user interface, sound, timing, menu and joysticks
src/port/fuse.mk           Which Fuse, libspectrum and zlib sources are built
src/port/config/           Their build options
src/av/, v3d/, kms/        Pi 4 and 5 video, sound, GPU and display drivers
third_party/fuse           Fuse (submodule)
third_party/libspectrum    Fuse's file format library (submodule)
third_party/zlib           zlib (submodule)
third_party/circle-stdlib  Circle and newlib (submodule)
tools/profiles_test        Tests the profiles and settings files on a PC
tools/hostsim              Runs the emulator port on a PC for testing
tools/pi4scaler, pi4kms    Test the Pi 4/5 video code on a PC
```

Fuse is used unmodified: everything specific to BMSpectrum is in `src/`.

## Licence

BMSpectrum is free software under the GNU General Public License version 3;
see [LICENSE](LICENSE). It includes software from other projects under their
own licences, and Spectrum ROMs that are not free software and may not be
sold; see [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
