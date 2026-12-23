# Changelog

## 0.1.1 – 2026-12-23

- Hard disk images are read and written in bigger pieces, so the Spectrum
  waits less for the SD card: what it writes in a second goes to the card
  together and in order, not a sector at a time, and reads fetch 4 to 32 KB
  ahead. The log says every 30 seconds how long it waited
- Moving about in big hard disk images is faster (FatFs's fast seek, from
  BMNeXT)
- Disks, tapes, snapshots and archives are read 32 KB at a time, not 512 bytes

## 0.1.0 – 2026-12-22

- First version: BMSpectrum, made from BMCoco 0.5.15, with the XRoar
  emulator replaced by Fuse 1.10.2 (and libspectrum 1.9.0, both with fixes made since, and zlib 1.4)
- Spectrum 16K, 48K, 128K, +2, +2A, +3, +3e and SE, and the Timex TC2048,
  TC2068 and TS2068, with their ROMs included; the Pentagon and Scorpion
  with ROMs of your own
- Tapes, snapshots, and +3 and +D disks, also in .zip and .gz archives
- What a program saves to a disk is written to its file two seconds later; the disk as it was is kept as `.bak`
- What a program saves to tape goes on the end of the `.tap` or `.tzx` that is
  in, or on a new tape in the `tapes` folder
- Save Snapshot in the menu keeps the running program, on any machine, as a
  `.szx` in the `snapshots` folder
- *Record* in the *Tape* menu keeps what programs save in a way of their own,
  as a `.tzx` in the `tapes` folder
- *Peripherals* in the menu: disk interfaces (+D and DISCiPLE; Beta 128, Opus
  Discovery and Didaktik 80 with ROMs of your own), Interface 1 and
  microdrives, hard disks, Multiface, Kempston mouse, printers, and the
  Melodik, Fuller Box, SpecDrum and uSpeech
- Tapes load themselves, and fast
- USB gamepads and joysticks on the GPIO header as Kempston, Sinclair,
  Cursor, Fuller or Timex joysticks
- From BMCoco, BMA800XL and BMC64: the menu (F12), frames locked to the
  display, the CRT effect, USB sticks (exFAT too), Ethernet and Wi-Fi with the web UI
- *Refresh Rate* under *Video* on the Pi Zero, 2 and 3: 50 Hz for smooth
  scrolling, going back to 60 Hz by itself if there is no picture
- The Pi 5 at its full clock (2.4 GHz, not 1.5), more time for the network each
  frame on the Pi 4 and 5 (`task_time_us`), a network clock that tries again
  after 15 s, and half hour time zones, from BMCoco 0.5.16
- Screen captures, from BMA800XL: **F9** or **Print Screen** saves the picture
  as a PNG file in the `screencaptures` folder, named after the program. The
  web UI can take one too, and has a page to look at, download and delete them
- The web UI shows what is in the Spectrum's drives, microdrives, tape recorder
  and hard disk, ejects it, and puts disks, tapes and images in without
  starting them; changes are saved first
- Pi 4 and 5: a frame that takes a little too long is shown as soon as it is
  ready, with three picture buffers, and the picture keeps its shape on 5:4
  monitors (1280x1024), from BMApple2
- Profiles, from BMA800XL and BMCoco: complete setups, each with its own
  settings, to switch between in the menu or the web UI
- The Network page shows the clock, and has *Sync Time Now*, from BMA800XL
- *Eject Cartridge* in the menu and the web UI, for Interface 2 (`.rom`) and
  Timex (`.dck`) cartridges
- Kernels for the Raspberry Pi Zero, 2, 3, 4 and 5

Earlier history is BMCoco's: see its
[changelog](https://github.com/jhonnaker1/bmcoco/blob/main/CHANGELOG.md).
