# Installation

BMSpectrum has not been run on a real Raspberry Pi yet, only in a simulator on
a PC: please report what happens on yours, in the
[issues](https://github.com/jhonnaker1/bmspectrum/issues).

## What you need

- A Raspberry Pi 3 Model B, B+ or A+, a Raspberry Pi Zero 2 W, a
  Raspberry Pi 2 Model B, a Raspberry Pi 4 Model B or Pi 400, a Raspberry
  Pi 5, Pi 500 or Pi 500+, or a Raspberry Pi Zero or Zero W
- A microSD card (any size; BMSpectrum itself needs only a few MB)
- An HDMI display
- A USB keyboard and/or USB gamepad

## Prepare the SD card

1. Download `bmspectrum-v….zip` from the
   [latest release](https://github.com/jhonnaker1/bmspectrum/releases/latest)
   and unzip it. (Or build the files: see [BUILDING.md](BUILDING.md).)
2. Format the SD card as FAT32.
3. Copy the contents of the unzipped folder to the root of the card, so that the
   kernels (`kernel_2712.img`, `kernel8-rpi4.img`, `kernel8-32.img`,
   `kernel7.img`, `kernel.img`) and `config.txt` are at the top level, not in
   a folder (a Pi 4 or 5 with them in a folder shows its firmware's "not
   found" screen).
4. Copy your Spectrum files to the card. The `tapes`, `snapshots` and `disks`
   folders are there for them, but any folder works.
5. Put the card in the Pi, connect the display and keyboard, and switch on.

There is no image to write and nothing to install on the card beyond
copying the files. The Spectrum's ROMs are among them; only the Pentagon and
Scorpion need ROMs of your own (see [ROMS.txt](ROMS.txt)).

## First boot

The Pi starts as a 48K Spectrum. Press **F12** (or **Home**, or
**Select+Start** on a gamepad) for the menu, and *Open a File* to start a
tape, snapshot or disk. *Machine* changes to a 128K, +3 or another.

USB keyboards and gamepads can be plugged in and out while it runs.

The display is set to 720p at 60 Hz. If you get no picture, or want smoother
scrolling on a Pi Zero, 2 or 3 (*Video*, *Refresh Rate* in the menu), see
[Display and timing](USER_GUIDE.md#display-and-timing) and
[Troubleshooting](USER_GUIDE.md#troubleshooting) in the User Guide.

## Networking (optional)

To manage the card's files from a browser, turn on Ethernet or Wi-Fi under
*Network* in the menu, then reboot; the web UI's address is shown at the
bottom of the screen. For Wi-Fi, *Scan for Wi-Fi Networks* lists the
networks in range and asks for the password. See
[Networking and the web UI](USER_GUIDE.md#networking-and-the-web-ui).

## Upgrading

Copy the new files over the old ones, except for files you have changed:
`config.txt` and `cmdline.txt` if you edited them. Your settings
(`bmspectrum.cfg`, `wpa_supplicant.conf`) and Spectrum files are not among
the new files and stay as they are.

With networking on, a new kernel can also be uploaded in the web UI's file
manager and started with **Reboot**. Updates that change other files (the Pi
firmware in the root or in `firmware/`) need the card in a computer.
