# Changelog

## 0.1.0 – not released yet

- First version: BMSpectrum, made from BMCoco 0.5.15, with the XRoar
  emulator replaced by Fuse 1.10.2 (and libspectrum 1.9.0 and zlib 1.3.1)
- Spectrum 16K, 48K, 128K, +2, +2A, +3, +3e and SE, and the Timex TC2048,
  TC2068 and TS2068, with their ROMs included; the Pentagon and Scorpion
  with ROMs of your own
- Tapes, snapshots, and +3 and +D disks, also in .zip and .gz archives
- What a program saves to a +3 or +D disk is written to its file two seconds
  later; the disk as it was is kept as `.bak`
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
- Kernels for the Raspberry Pi Zero, 2, 3, 4 and 5

Earlier history is BMCoco's: see its
[changelog](https://github.com/jhonnaker1/bmcoco/blob/main/CHANGELOG.md).
