# BMSpectrum User Guide

BMSpectrum turns a Raspberry Pi into a ZX Spectrum. It runs the Fuse emulator
by Philip Kendall and others on the bare hardware, so it starts in a couple of
seconds.

## What it can't do yet

- It has not been run on a real Raspberry Pi yet, only in a simulator on a
  PC and (the Pi 4's kernel) in QEMU.

## The SD card

| File or folder   | What it is                                                  |
|------------------|-------------------------------------------------------------|
| `kernel8-32.img`, `kernel7.img`, `kernel.img`, `kernel8-rpi4.img`, `kernel_2712.img` | BMSpectrum for the Pi 3 and Zero 2 W, the Pi 2, the Pi Zero and Zero W, the Pi 4 and Pi 400, and the Pi 5, 500 and 500+ |
| `bootcode.bin`, `start.elf`, `fixup.dat`, `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware |
| `config.txt`     | Raspberry Pi firmware settings: the display mode            |
| `cmdline.txt`    | BMSpectrum's options (see Options)                          |
| `bmspectrum.cfg` | Settings changed in the menu (written by BMSpectrum)        |
| `roms/`          | The Spectrum's ROMs (see [ROMS.txt](ROMS.txt))              |
| `tapes/`, `snapshots/`, `disks/` | For your Spectrum files (any folder works)  |
| `printer/`       | What the Spectrum prints (made by BMSpectrum; see Peripherals) |
| `unzipped/`      | The file last opened from each `.zip` (made by BMSpectrum; it can be deleted) |
| `profiles/`      | Profiles (made by the first one, see Profiles)            |
| `firmware/`      | Wi-Fi firmware                                              |

## USB sticks

Tapes, snapshots, disks and cartridges can also be opened from USB sticks
(FAT32, FAT16 or exFAT, up to three). While one is plugged in, the menu's file
browser has a **<Drives>** entry at the top of each folder, for a page listing
**SD:** (the card) and the sticks, **USB:**, **USB2:** and **USB3:**; **..** at
the top of a drive goes there too. The first stick plugged in is USB:, the next
USB2:, and so on. Pulling a stick out ejects the tape inserted from it.

## The menu

**F12** (or a gamepad's **Home** button, or **Select+Start**) opens the
menu; **Esc** goes back a page and F12 closes it. The arrow keys or D-pad
move, **Enter** or **A** chooses, **B** goes back; **Space** also ticks or
clears a `[ ]` item. In a list, typing a letter jumps to the next item
starting with it.

| Item           | What it does |
|----------------|--------------|
| Open a File    | Open a tape (which then loads itself), snapshot, disk or cartridge (see Files) |
| Save Snapshot  | Keep the running program as it is, to go on with later (see Saving a snapshot) |
| Tape           | Insert a tape without loading it, play or stop it, rewind, eject; Record (see Saving to tape); Fast Loading |
| Eject Cartridge | Shown while a cartridge is in: takes it out, which resets the Spectrum |
| Machine        | Which Spectrum to emulate (see Machines) |
| Joysticks      | The interface each of the two joysticks is plugged into, and which gamepad it is (see Joysticks) |
| Peripherals    | Disk and hard disk interfaces, microdrives, a Multiface, a mouse, a printer and sound boxes (see Peripherals) |
| Video          | The screen size (smaller for a TV that cuts off the edges), the rotation (for a game drawn on its side), the frame lock, the refresh rate (Pi Zero, 2 and 3), the resolution (Pi 5), the CRT effect and its curvature, smooth scaling |
| Keyboard       | Where the Spectrum's keys are |
| Sound          | Volume, and HDMI or the headphone jack |
| Network        | Ethernet or Wi-Fi, the web UI, the time zone and clock (see below) |
| Profiles       | Complete setups to switch between (see Profiles) |
| Full Speed     | As fast as the Pi can, instead of the Spectrum's own speed (also F11) |
| Reset, Hard Reset | F10 and Shift+F10 |
| About          | Versions, the machine, ROM status, display, load and network |
| Reboot, Shut Down | Restart BMSpectrum, or halt the Pi. Shut Down also from a keyboard's power key (Fn+F10 on a Pi 400, which switches off; Fn+F10 starts it again) or the Pi 5's power button |

Settings changed in the menu are kept in `bmspectrum.cfg` and used at the next
boot.

## Profiles

A profile is a complete setup with its own settings: a 48K with a Kempston
joystick for games, say, and a +3 with a hard disk. *Main* is the one that is
always there, and all there is until you make another.

- *Profiles, New from Current Settings* asks for a name, copies the settings
  as they are, and reboots into the new profile. What you change from then on
  is only changed there.
- *Profiles, Select Profile* shows what a profile sets up and reboots into
  it. It is also used at every power-on until you choose another.
- *Rename Profile* renames the one running (not Main). *Delete Profile*
  deletes one that isn't running, and its settings; disks and tapes stay.

The web UI's Profiles page does the same, except for making new ones.

Some settings belong to the Pi rather than the Spectrum and are the same in
every profile: the network, web UI and PIN, time zone, logging,
`task_time_us`, the display driver, resolution, refresh rate (Pi Zero, 2 and
3), screen size, CRT on the GPU, sound output and buffer, GPIO joysticks and
the start-up screen. The ROMs are shared too. Tapes, disks and cartridges put
in by hand aren't part of a profile, as they aren't kept at a reboot.

On the card, Main's settings and the shared ones are in `bmspectrum.cfg`. Each
other profile is a folder in `profiles`, with its name in `profile.txt` and
its settings in its own `bmspectrum.cfg`; `profiles/active.txt` says which one
runs (`profile=` and the folder's name). If that one can't be read, or
`active.txt` is deleted, Main starts.

## Files

*Open a File* opens a file by its type:

| Files | What happens |
|---|---|
| Tapes: `.tap` `.tzx` `.pzx` `.csw` | The Spectrum is reset and the tape loads itself |
| Snapshots: `.z80` `.sna` `.szx` `.sp` | The program goes on from where it was saved |
| +3 disks: `.dsk` | The machine changes to a +3 if it isn't one, and starts the disk |
| +D disks: `.mgt` `.img` | A +D interface is fitted. Type `RUN` to start a disk that has its G+DOS system on it; the others need a system disk first |
| Other disks: `.opd` `.opu`, `.d40` `.d80`, `.trd` `.scl` | An Opus Discovery, a Didaktik 80 or a Beta 128 is fitted, with a ROM of your own (see Peripherals) |
| Microdrive cartridges: `.mdr` | Interface 1 is fitted, with a ROM of your own, and the cartridge put in microdrive 1 |
| Cartridges: `.rom` (Interface 2), `.dck` (Timex) | The Spectrum restarts with it plugged in. A `.dck` changes the machine to a Timex TC2068 if it isn't one that takes them. *Eject Cartridge* in the menu takes it out |
| Archives: `.zip` `.gz` | The first file in it that can be opened is |

BMSpectrum's tests open all of those, the row of other disks and microdrives
with ROMs that don't come with it. The browser also lists more that Fuse can open (`.rzx`
recordings, `.wav` tapes and others), which haven't
been tried in BMSpectrum. A TR-DOS disk (`.trd`, `.scl`) opens in a Beta 128 on
a 48K or 128K, or in a Pentagon or Scorpion, which have one built in.

Tapes load as fast as the Pi can. A few programs with unusual loaders may not
load that way: turn off *Fast Loading* in *Tape*, and if that isn't enough,
set `traps=0` in `cmdline.txt`, which has the ROM load them in real time.

To load a tape by hand, choose *Insert a Tape* in *Tape*, close the menu, and
type `LOAD ""` (on a 48K: **J**, then **Ctrl+P** twice, and Enter).

### Saving a snapshot

*Save Snapshot* in the menu keeps the Spectrum exactly as it is: open the file
later, and the program goes on from there. It works on every machine, and with
games that have no saving of their own.

It offers a name made from the program's, such as `Manic Miner-1`; press Enter
to take it, or type another (**Delete** clears it). Snapshots go in the SD
card's `snapshots` folder, as `.szx` files, which most Spectrum emulators open.

The tape or disk in use isn't part of a snapshot. If the program needs its disk
again, open the disk first and then the snapshot: opening a disk starts it.

### Saving to tape

`SAVE` works as on a Spectrum, but in an instant: type `SAVE "name"` (on a 48K:
**S**, then the name in quotes), press Enter, and press Enter again at `Start
tape, then press any key`. Games that save with the ROM, as most do, work the
same way.

About two seconds later it is written to the SD card or USB stick, and `Saved
to` and the file's name show on the screen. Wait for that before you switch the
Pi off.

- With a `.tap` or `.tzx` tape in, it goes on the end of that tape. What was on
  the tape isn't touched, and the first time, the tape as it was is kept with
  `.bak` added to its name.
- With no tape in, or one that can't be added to (from a `.zip` or `.gz`,
  another type, marked read only, or on a USB stick you have pulled out), it
  goes on a new tape in the SD card's `tapes` folder: `saved-1.tap`,
  `saved-2.tap` and so on. What you save next goes on the same tape.

*Tape* in the menu shows where `SAVE` goes. To start a new tape, choose *Eject*
there first. To load what you saved, choose *Rewind* there and type `LOAD
"name"`, or open the tape's file.

A +3 saves to disk unless you type `SAVE "t:"` first (and `LOAD "t:"` to load
from tape).

**Programs that save in a way of their own**, without the ROM, need the tape
recorder:

1. Get the program to the point where it is about to save.
2. Choose *Tape*, *Record*. The menu closes, and `Recording` shows at the
   bottom of the screen.
3. Have the program save. It takes as long as it did on a real Spectrum.
4. Choose *Tape*, *Stop Recording*.

What was recorded is a new tape in the SD card's `tapes` folder:
`recorded-1.tzx`, `recorded-2.tzx` and so on. Everything saved while it
records is on it, with the ROM's `SAVE` too. A reset, opening a file, a change
of machine, a reboot or a shut down stops it as well, and it stops by itself
after 45 minutes; what was recorded until then is kept.

With `traps=0` in `cmdline.txt`, use *Record* for every `SAVE`.

### Saving to disk

What the Spectrum writes to a disk goes into the disk's file by
itself: about two seconds after the Spectrum stops writing, and before a
reboot, a shut down, a change of machine or another file is opened. `Saved`
and the file's name show on the screen. Wait for that before you switch the Pi
off or pull a USB stick out.

The first time, the disk as it was is kept beside it with `.bak` added to its
name. To go back to it, delete the disk and take the `.bak` off the name.

If the power goes just as a disk is being replaced, its file may be missing.
The new one is then beside it, with `.saving` in its name: rename it.

Some disks are write protected, and the Spectrum's software says so when it
tries to write:

- disks in a `.zip` or `.gz` archive: unpack them first
- disks that a file of the same type can't hold as BMSpectrum would write it:
  copy protected ones, and `.dsk` files with tracks of different kinds
- `.fdi`, `.scl` and `.td0` files
- files marked read only on the SD card or USB stick

A TR-DOS disk with no `boot` program is given a small one when it is opened,
which starts the first BASIC program on it. If the Spectrum then writes to the
disk, that goes into its file too.

While a Didaktik 80 formats a disk, `Can't save` may show for a moment: the
disk is not complete yet. `Saved` follows once it is.

Microdrive cartridges are saved in the same way, `.bak` and all. A hard disk
image is written to where it is, about a second after the Spectrum writes to it,
with no `.bak`: copy it first if you may want it back.

## Peripherals

What is plugged into the back of the Spectrum. Choosing any of these but the
mouse and the printer **resets the Spectrum**, as they could only be plugged in
with it switched off.

| Item | What it is |
|---|---|
| Disk | A disk interface: +D or DISCiPLE; or, with ROMs of your own, Beta 128, Opus Discovery or Didaktik 80. One at a time |
| Interface 1 | Sinclair's, for microdrives, with a ROM of your own. *Microdrive 1* and *2* then appear, to insert a cartridge (`.mdr`), make a new one or eject it. A new one goes in the `disks` folder as `microdrive-1.mdr`, and has to be formatted: `FORMAT "m";1;"name"` |
| Hard Disk | A hard disk or memory card interface: simple 8-bit IDE, DivIDE, DivMMC, ZXMMC, ZXCF or ZXATASP, or Nemo IDE on a Pentagon 1024 or Scorpion. *Image* then appears, to choose its `.hdf` file |
| Multiface | Multiface One on a 48K, 128 on a 128K or +2, 3 on a +2A or +3, with ROMs of your own |
| Press the ... Button | Appears when a Multiface, DISCiPLE or Didaktik 80 is fitted: its button |
| Kempston Mouse | A USB mouse as a Kempston mouse, for programs that can use one. *Swap Its Buttons* and *Speed* then appear |
| Printer | A ZX Printer on a 48K, and the serial or parallel printer of the later ones |
| Sound | A Melodik (the 128K's sound chip, for a 48K), Fuller Box, SpecDrum or Currah uSpeech, the last with ROMs of your own |

`(no ROM)` marks what needs a file that isn't in the `roms` folder;
[ROMS.txt](ROMS.txt) lists them. `(off)` after the one chosen means the machine
running can't have it. The +2A and +3 take few: the hard disk interfaces,
Multiface 3, the mouse and their own printer. The Melodik, Fuller Box, uSpeech
and Didaktik 80 are for the 48K only.

**The Multiface's button** stops the Spectrum and shows a menu: **S** saves the
running program, **R** returns to it. Saved to tape, it goes into the tape that
is in, or on a new one in the `tapes` folder. A program saved with a Multiface 3
only loads while one is fitted and on: press its button, then **R**, put the
tape in with *Insert a Tape* in the *Tape* menu, and choose *Loader* on the +3.
(*Open a File* resets the Spectrum, which switches the Multiface off.)

**The Didaktik 80's button** saves the running program to the disk that is in,
as `SNAPSHOT00`. `LOAD *"SNAPSHOT00"` brings it back.

**Printing**: text goes on the end of `printer.txt` in the SD card's `printer`
folder, and what a ZX Printer draws on the end of `zxprinter.pbm`, a picture
that many image viewers open. To start again, delete them or give them other
names. A 48K doesn't see its ZX Printer while a +D or DISCiPLE is fitted.

**DivIDE, DivMMC and the others** start without the software they need: it has
to be on the hard disk image or loaded from tape, as the real ones came with
it in a chip of their own that starts out empty here, each time the Pi starts.

**Snapshots**: opening one unplugs the interfaces it doesn't mention, as Fuse
does. The mouse, printer and joysticks are plugged in again at once, and the
rest at the next reset (F10).

## Machines

| Machine | `machine=` |
|---|---|
| Spectrum 16K, 48K (the default) | `16`, `48` |
| Spectrum 48K (NTSC), a 60 Hz one | `48_ntsc` |
| Spectrum 128K, +2 | `128`, `plus2` |
| Spectrum +2A, +3, +3e | `plus2a`, `plus3`, `plus3e` |
| Spectrum SE | `se` |
| Timex TC2048, TC2068, TS2068 | `2048`, `2068`, `ts2068` |
| Pentagon 128K, 512K, 1024K | `pentagon`, `pentagon512`, `pentagon1024` |
| Scorpion ZS 256 | `scorpion` |

The Pentagons and the Scorpion need ROMs of your own (see
[ROMS.txt](ROMS.txt)), and are marked `(no ROMs)` in the menu until they are
in `roms`. If the machine set at start up has none, a 48K starts instead and
BMSpectrum says which files are missing.

## Keyboard

| PC key                 | Spectrum                                      |
|------------------------|-----------------------------------------------|
| F12                    | BMSpectrum menu                               |
| F11                    | Full speed on/off                             |
| F9, Print Screen       | Save a screen capture (see below)             |
| F10, Shift+F10         | Reset, hard reset                             |
| Shift                  | CAPS SHIFT                                    |
| Ctrl, Alt, Windows     | SYMBOL SHIFT                                  |
| Shift+Space            | BREAK                                         |
| Esc                    | EDIT                                          |
| Tab                    | EXTENDED MODE                                 |
| Caps Lock              | CAPS LOCK                                     |
| Backspace, Delete      | DELETE                                        |
| Arrow keys             | The cursor keys (CAPS SHIFT and 5 to 8)       |
| Keypad digits, Enter   | The same keys                                 |

Keys are taken by where they are on the keyboard, in the US layout.
Punctuation keys type what is printed on them: Shift+' types `"` and Shift+8
`*`. With `typed_keys=0` in `cmdline.txt`, Shift is only ever CAPS SHIFT, as on
the Spectrum (Shift+1 is EDIT, Shift+5 to 8 the cursor).

In 48K BASIC the Spectrum types whole words: at the start of a line, **J** is
`LOAD`, **P** is `PRINT` and **R** is `RUN`. The 128K, +2 and +3 have a BASIC
where words are typed letter by letter.

### Screen captures

**F9** or **Print Screen** saves the picture, border and all, as a 640x480 PNG
file in the SD card's `screencaptures` folder. The files are numbered and named
after the program: `000001-manic-miner.png`. They are always upright, with
nothing of BMSpectrum's own drawn over them and without the CRT effect. The web
UI can take them too, and show them.

## Joysticks

The Spectrum had no joystick of its own but several interfaces for one, and a
game asks which it has. BMSpectrum has two joysticks, each plugged into one of
them, chosen in the menu's *Joysticks* page:

| Interface | `joy1=`, `joy2=` | |
|---|---|---|
| Kempston | `kempston` | The commonest. Joystick 1's, unless you change it |
| Sinclair 1 | `sinclair1` | Types 6, 7, 8, 9 and 0. Joystick 2's |
| Sinclair 2 | `sinclair2` | Types 1 to 5 |
| Cursor | `cursor` | Types 5, 6, 7 and 8, and 0 to fire (Protek, AGF) |
| Fuller | `fuller` | |
| Timex 1, 2 | `timex1`, `timex2` | The Timex 2068's ports |
| None | `none` | |

Each takes its input from:

- a USB gamepad (by default gamepad 1 for joystick 1, gamepad 2 for joystick
  2; *Read From* changes it): the D-pad or left stick moves, and **A** or
  **B** fires.
- a joystick wired to the GPIO header.

**Joysticks on the GPIO header**: set `gpio_joysticks=1` in `cmdline.txt`,
then reboot. The wiring is BMC64's "GPIO Config 1". The pins are active low
(each switch connects the pin to ground) and BMSpectrum turns on the Pi's
pull-ups:

| Signal | Joystick 1 (GPIO) | Joystick 2 (GPIO) |
|--------|-------------------|-------------------|
| Up     | 17                | 5                 |
| Down   | 18                | 6                 |
| Left   | 27                | 12                |
| Right  | 22                | 13                |
| Fire   | 23                | 19                |

Ground is on pins 6, 9, 14, 20, 25, 30, 34 or 39 of the header. In the menus
either GPIO joystick moves the cursor and fire chooses, as a gamepad's D-pad
and A do.

## Display and timing

A Spectrum draws 50 pictures a second (50.08 for a 48K, 50.02 for a 128K).
When the display's refresh rate is within 2% of the machine's, each picture is
shown on exactly one display refresh, which gives perfectly smooth scrolling.
Otherwise the emulator keeps the Spectrum's own speed and pictures are shown
as they come, so movement is a little uneven. *About* shows which is in use.

- **On a Pi 4 or 5**, BMSpectrum switches the display to the machine's rate
  itself, if the display has a 50 Hz mode (see [PI4.md](PI4.md)).
- **On a Pi Zero, 2 or 3** (or a Pi 4 with `video_driver=hvs` or `firmware`),
  `config.txt` sets the rate. It comes as 720p at 60 Hz, which every display
  takes. On a Pi Zero, 2 or 3, choose 50 Hz in *Video*, *Refresh Rate*:
  BMSpectrum changes `hdmi_mode` in `config.txt` (keeping the file as it was as
  `config.txt.bak`) and restarts, then asks whether to keep it. Some TVs and
  monitors, many of them sold in America, show no picture at 50 Hz: wait, and
  after 20 seconds with no answer it goes back to 60 Hz. On a Pi 4 with those
  drivers, set `hdmi_mode=19` in `config.txt` by hand.

`vsync=on` or `vsync=off` in `cmdline.txt` (or *Frame Lock* in the menu)
forces one or the other. With `vsync=on` and a 60 Hz display a Spectrum runs a
fifth too fast.

**When the Pi can't keep up**: if pictures take longer to emulate than the
display shows them for, BMSpectrum stops waiting for the display and runs as
fast as the Pi can, until they fit again. *About* shows the load, and with
logging on it is logged every 30 seconds.

## Networking and the web UI

BMSpectrum can join your network over Ethernet or Wi-Fi and serve a web page
for managing the SD card from any browser on the same network, so files can
be copied to and from the Pi without taking the card out. It is the web UI
from BMC64.

Turn it on in the menu's *Network*. For Ethernet, set *Network* to Ethernet
and reboot. For Wi-Fi, choose *Scan for Wi-Fi Networks*: the first time,
it offers to switch Wi-Fi on and reboot; after that it lists the networks
it can hear, strongest first. Pick yours: it fills in *Wi-Fi Network*, and
if the network needs a password, *Wi-Fi Password* is next. Then reboot.
Set *Wi-Fi Country* to your two letter country code too; it decides which
channels are allowed. A hidden network can be typed in under *Wi-Fi
Network* instead. Or, in `cmdline.txt` (on the same single line as the other options):

- Ethernet: `network=ethernet`
- Wi-Fi: `network=wifi`, and copy `wpa_supplicant.conf.example` to
  `wpa_supplicant.conf` in the root of the card with your network's name,
  password and country.

Wi-Fi needs the files in the `firmware` folder, which `build_sdcard.sh` puts
there.

Once the Pi has an address, it is shown at the bottom of the screen for a
few seconds (`WEB UI: HTTP://192.168.1.50/`) and written to the log.
Open that address in a browser.

The web UI has:

- **Dashboard**: the Pi's model, address, uptime, temperature, power and
  throttling warnings and free space on the card. Buttons to **Take Screen
  Capture**, **Hard Reset** the Spectrum, **Reboot** BMSpectrum, **Shut Down** (the
  Pi halts; switch it off, then on again to restart; a Pi 400 switches
  itself off, and its power key starts it again), and **Disable Web UI**
  until the next reboot. **Media** shows the disk drives the Spectrum has now,
  its microdrives (with an Interface 1), tape and hard disk, and what is in
  them, and a cartridge while one is in; **Eject** saves any changes first, as in
  the menu. Ejecting a cartridge resets the Spectrum.
- **Files**: browse the SD card and USB sticks (a button for each drive
  while a stick is plugged in; reload the page after plugging one in);
  upload (or drag and drop) files into a folder, download, rename, delete, and create folders. Clicking a disk
  image, tape, snapshot or cartridge **opens it** on the Spectrum, the same
  as *Open a File*. **Actions** has the rest: a disk can also be inserted in a
  drive of your choice, a cartridge in a microdrive, a tape in the recorder, or
  a `.hdf` image used as the hard disk, without starting anything. The drive
  or interface has to be fitted already (*Peripherals* in the menu). `cmdline.txt`, `config.txt`, `bmspectrum.cfg` and
  `wpa_supplicant.conf` can be **edited** in the browser; changes take
  effect after a reboot, and the previous version is kept as `.bak`.
- **Profiles**: what each profile sets up, to switch to, rename or delete
  one, or edit its files (see Profiles). New ones are made in the menu.
- **Screen Captures**: look at, download and delete them.

Uploads can't overwrite `cmdline.txt`, `config.txt` or `wpa_supplicant.conf`
(edit them instead), or anything in `firmware`. Everything else, including
the kernels, can be replaced, so a new build of BMSpectrum can be
uploaded and started with **Reboot**. A mistake in `cmdline.txt` or
`config.txt` can stop the Pi starting, and then needs the card in a computer
(the `.bak` copy makes that easy).

The web UI is open to anyone on your network. To protect it with a PIN, set
`webui_pin=1234` in `cmdline.txt`; the browser then asks for a user name
(anything) and the PIN. To network without the web UI, set `webui=0`.

The network also sets the Pi's clock, so files saved on the card get the
right date and time. Set `timezone` to your offset from UTC in minutes, for
example `timezone=600` for UTC+10 or `timezone=330` for India's UTC+5:30, or
choose it on the Network page. If the network's clock can't be reached at
first, BMSpectrum tries again every 15 seconds for two minutes, then every 5
minutes.

The Network page shows the clock (local time, 24-hour), or *Not set* with
how long until the next try. *Sync Time Now* looks the time up again at
once.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces.
The menu saves the options it changes to `bmspectrum.cfg`, one `name=value` per
line, and those win over `cmdline.txt`. Either file can be edited from the
web UI. With a profile other than Main running, most are in the profile's
own `bmspectrum.cfg` (see Profiles).

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `machine`           | see Machines                 | `48`     | Machine to emulate |
| `autostart`         | path, e.g. `/tapes/game.tzx` | none     | File to open at boot |
| `fastload`          | `0`, `1`                     | `1`      | Tapes load as fast as the Pi can (Tape, Fast Loading) |
| `traps`             | `0`, `1`                     | `1`      | Load standard tape blocks at once, without the ROM's loader |
| `issue2`            | `0`, `1`                     | `0`      | An issue 2 Spectrum's keyboard, which a few early games need |
| `joy1`, `joy2`      | see Joysticks                | `kempston`, `sinclair1` | The interface each joystick is plugged into |
| `joy1_pad`, `joy2_pad` | `0` automatic, `1`-`4` a gamepad, `-1` none | `0` | Gamepad for joystick 1 and 2 |
| `disk_interface`    | `none`, `plusd`, `disciple`, `beta128`, `opus`, `didaktik80` | `none` | Disk interface (see Peripherals) |
| `interface1`        | `0`, `1`                     | `0`      | Interface 1, for microdrives |
| `hard_disk`         | `none`, `simpleide`, `divide`, `divmmc`, `zxmmc`, `zxcf`, `zxatasp`, `nemoide` | `none` | Hard disk interface |
| `hard_disk_image`   | path, e.g. `/disks/hd.hdf`   | none     | The hard disk in it |
| `multiface`         | `0`, `1`                     | `0`      | The Multiface for the machine |
| `mouse`             | `0`, `1`                     | `0`      | A USB mouse as a Kempston mouse |
| `mouse_swap`        | `0`, `1`                     | `0`      | Swap its buttons |
| `mouse_speed`       | 10 to 400                    | `100`    | Its speed, in percent |
| `printer`           | `0`, `1`                     | `0`      | Printer, to files in `printer` |
| `sound_box`         | `none`, `melodik`, `fuller`, `specdrum`, `uspeech` | `none` | Sound interface |
| `gpio_joysticks`    | `0`, `1`                     | `0`      | Joysticks on the GPIO header |
| `typed_keys`        | `0`, `1`                     | `1`      | Punctuation keys type what is printed on them (see Keyboard) |
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Height of the picture as a fraction of the screen (Video, Screen Size; less for a TV that cuts off the edges) |
| `rotate`            | `0`, `90`, `180`, `270`      | `0`      | Turn the picture clockwise (Video, Rotation): for a game drawn on its side for a monitor turned on its side, as arcade games were, so that it plays on a monitor that stays as it is. 90 and 270 show it upright, narrow, in the middle of the screen; changing to or from them takes a reboot. |
| `smooth`            | `0`, `1`                     | `0`      | Bilinear filtering instead of sharp pixels |
| `crt_shader`        | `0`, `1`                     | `0`      | CRT look (scanlines) from BMC64 |
| `crt_curvature`     | `0`, `1`                     | `0`      | With `crt_shader`, a curved screen |
| `crt_gpu`           | `0`, `1`                     | `1`      | Pi 4 and 5: the 3D GPU draws the smooth and CRT pictures; `0` has the ARM draw them (see [PI4.md](PI4.md)) |
| `vsync`             | `auto`, `on`, `off`          | `auto`   | Lock frames to the display (see Display and timing) |
| `resolution`        | `auto`, `1920x1080`, `1280x720` | `auto` | Pi 5 only, with `video_driver=kms`: the display's resolution; `auto` keeps the one the firmware chose (the Pi 5's firmware ignores `hdmi_mode`) |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`    | Pi 4 and 5: `kms` runs the display at the Spectrum's exact frame rate; `hvs` leaves the mode set in `config.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [PI4.md](PI4.md) and [PI5.md](PI5.md)) |
| `audio_out`         | `auto`, `hdmi`, `headphones` | `auto`   | Where the sound goes (`auto`: HDMI, or the headphone jack if the display takes no sound) |
| `volume`            | 0 to 100                     | `70`     | Sound volume |
| `audio_buffer_ms`   | 20 to 500 (at least 32 on a Pi 4, 40 on a Pi 5)                    | `60`     | Sound buffer; raise it if the sound breaks up |
| `splash`            | `0`, `1`                     | `1`      | The start-up screen (BMSpectrum's name and version, for 1.5 s) |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `webui`             | `0`, `1`                     | `1`      | Web UI when networking is on |
| `webui_pin`         | digits                       | none     | PIN for the web UI |
| `timezone`          | minutes east of UTC          | `0`      | Time zone for the network clock |
| `task_time_us`      | microseconds                 | `1000` (Pi 4, 5), `0` | The least time the network and web UI get each frame; `0` gives them one turn a frame |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |

## Logging

BMSpectrum logs what it is doing, which helps when something doesn't work:
the version, the display and sound set up, gamepads coming and going,
network status, and Fuse's own messages (a file it can't open, say). Choose where it goes with `enable_logging` in `cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud
  (all boards, the Pi 5 too). Needs a USB serial adapter.
- **File**: the serial port, and `bmspectrum.log` in the root of the SD card.
  The file starts with what was logged since boot, is written to the card
  every few seconds (and is complete after a crash, a hang or switching
  off), and starts again at boot once it is over 1 MB. Download it from
  the web UI's file manager to send with a bug report. Writing it costs a
  little time on each frame, so switch it off once you have what you need.

## Troubleshooting

**"ROMs not found"**: the ROM files are missing from the `roms` folder; copy
them from BMSpectrum's files again (see [ROMS.txt](ROMS.txt)).

**No picture**: if you changed `hdmi_mode` in `config.txt`, put it back to
`hdmi_mode=4`. Otherwise uncomment `hdmi_safe=1` there. If that works, your
display doesn't accept 720p at 60 Hz; try another `hdmi_mode`.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or
`audio_out=hdmi` in `cmdline.txt`.

**Sound breaks up, or games run slowly**: the Pi may be falling behind:
*About* shows the load. Turn off the CRT effect and smooth scaling in *Video*.
Otherwise raise `audio_buffer_ms` in `cmdline.txt`, e.g. to 100.

**Keyboard or gamepad not working**: unplug it and plug it in again; devices
can come and go while the emulator runs. Some keyboards need a longer
`usbpowerdelay` (add `usbpowerdelay=1000` to `cmdline.txt`).

**8BitDo M30 2.4G buttons are wrong**: its receiver can be left in Switch
mode, where it acts as a Switch Pro controller. With the pad connected,
hold Home (the heart) and D-pad Down for 5 seconds until the LEDs flash; it
goes back to its own mode and keeps it.

**The TV cuts off the top and bottom of the picture or the menu**: many TVs
enlarge the picture and crop its edges (overscan). Make *Video*, *Screen
Size* smaller (90% usually does), or turn overscan off on the TV ("Just
Scan", "Screen Fit" or "1:1").

**A tape doesn't load**: turn off *Fast Loading* in *Tape*; see Files. Some
programs need a 48K and won't load on a 128K, or the other way round: choose
the machine in *Machine* first.

**A game doesn't respond to the gamepad**: choose the joystick in the game's
own controls menu. Kempston is BMSpectrum's choice for joystick 1; if the game
hasn't got it, choose one it has in *Joysticks*.

**A program says the disk is write protected**: it is one that can't be
saved; see Saving to disk. Use another disk for what you save.
