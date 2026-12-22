BMSpectrum - bare metal ZX Spectrum emulator for the Raspberry Pi
================================================================

Copy everything here to the root of a FAT32 SD card and boot a Raspberry
Pi 5, 500, 4, 400, 3, Zero 2 W, 2, Zero or Zero W from it, with a USB
keyboard or gamepad connected.

It starts as a 48K Spectrum. Press F12 for the menu: open a file, tape,
machine, joysticks, video, keyboard, sound, network. Profiles there keeps
several setups to switch between.

  F12           Menu                F10 / Shift+F10  Reset / hard reset
  F11           Full speed          Shift+Space      BREAK
  F9            Screen capture (a PNG, in the screencaptures folder)
  Shift         CAPS SHIFT          Ctrl, Alt        SYMBOL SHIFT
  Esc           EDIT                Tab              EXTENDED MODE

A gamepad is a Kempston joystick: stick or D-pad to move, A or B to fire,
Home (or Select+Start) for the menu. Joysticks in the menu changes that.

Put your files in the tapes, snapshots and disks folders (or anywhere).
They can be in .zip archives.

What a program saves to a tape, or to a disk, is written to its
file two seconds later: wait for "Saved" on the screen before switching
off. The tape or disk as it was is kept as .bak. With no .tap or .tzx tape
in, saves go to tapes/saved-1.tap. Save Snapshot in the menu (F12) keeps
the running program in the snapshots folder.

Video is 720p at 60 Hz, which every display takes. A Spectrum runs at 50
Hz: on a Pi Zero, 2 or 3 scrolling is smoother with Refresh Rate, under
Video in the menu, set to 50 Hz, if your display takes it (a Pi 4 or 5
switches itself).

Networking: choose Ethernet or Wi-Fi under Network in the menu (or add
network=ethernet or network=wifi to cmdline.txt), then open the address
shown on screen in a browser to manage the files on this card.

Licences: BMSpectrum is under the GPL version 3 (LICENSE.txt). The
licenses folder has the notices for other projects' code it includes, and
the firmware's licences are with it. The Spectrum ROMs in the roms folder
are not under the GPL, and may not be sold: see roms/README.copyright.

Options are in cmdline.txt; see docs/USER_GUIDE.md in BMSpectrum's source
for all of them.
