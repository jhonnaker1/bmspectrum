# Updating Fuse, libspectrum, zlib and Circle

## Fuse and libspectrum

Fuse and its library libspectrum are git submodules in `third_party/fuse` and
`third_party/libspectrum`, pinned to commits of 2026-12-22 (`a87fd971`)
and 2026-12-20 (`1ca38c0`), a little after releases 1.10.2 and 1.9.0, for their
fixes. They are used unmodified; everything specific to BMSpectrum is outside
them:

| File | What it holds |
| --- | --- |
| `src/port/fuse.mk` | The lists of Fuse, libspectrum and zlib sources to compile |
| `src/port/config/fuse/config.h`, `config/libspectrum/config.h` | Their build options (normally made by configure) |
| `src/port/config/circle_c.h` | Included first in every C file for the Pi: works around clashes with newlib and FatFs |
| `tools/gen_fuse.sh` | Makes the sources that Fuse's own makefiles generate, and a corrected copy of libspectrum's `sp.c` |
| `src/port/platform.c` | The main loop, timing and sound output, opening files |
| `src/port/bmspectrum_ui.c` | Fuse's user interface functions (`ui/ui.h`) |
| `src/port/fusecfg.c` | Fuse's settings from BMSpectrum's |
| `src/port/keymap.c`, `joystick.c`, `menu.c`, `osd.c` | Keyboard, joysticks and the menu |
| `src/port/unzip.c` | Choosing the file to open in a `.zip` |
| `src/port/disks.c` | Saving changed disks to their files. It uses Fuse's own headers (`disk.h`, `drive.h`, `fdd.h`) |
| `src/port/tapes.c` | Keeping what the ROM's SAVE writes to tape, and recording what other programs do |
| `src/port/peripherals.c` | The *Peripherals* menu's interfaces, mouse and printer. It uses Fuse's `periph.h`, `settings.h` and `machine.h` |
| `src/port/drives.c` | Saving microdrives and hard disks. It uses the headers in Fuse's `peripherals/ide` |
| `src/port/diskio.c` | The file functions libspectrum and Fuse use (`libspectrum_fs_install()`): big buffers, and hard disk images read and written in big pieces |
| `src/port/snapshots.c` | Save Snapshot |
| `src/port/screen_capture.c`, `screen_capture_name.c` | PNG screen captures, on zlib |
| `src/port/web_requests.c` | What the web UI asks for, done between frames: inserting, ejecting, screen captures |
| `src/port/menu_profiles.c`, `profile_summary.c` | The *Profiles* page, and what each profile sets up |
| `src/port/hdmimode.c` | *Refresh Rate* on the Pi Zero, 2 and 3 |
| `src/port/noscaler.c` | In place of Fuse's picture scalers, whose tables are too big for the kernel |
| `src/port/compat.c`, `posix_extra.c`, `fswrap.c` | File and time services that newlib and FatFs lack |
| `tools/hostsim/circle_sim.h` | The parts of Circle that `src/webui/` uses, for the simulator: a new one used there is needed here too |

The port talks to Fuse through its host interface (`fuse-host.h`,
`fuse-host-input.h`, `fuse-host-media.h`, `fuse-host-settings.h`).

To move to a new release:

1. Check out the new release in both submodules. Fuse says which libspectrum
   it needs.
2. Compare what they build, between the old commit and the new:

   ```
   cd third_party/fuse
   git diff OLD NEW --stat -- '*Makefile.am' configure.ac
   ```

   - Sources added or removed go in `src/port/fuse.mk`.
   - New `AC_DEFINE`s and `AC_CHECK`s in `configure.ac` may need a line in
     the `config.h` files. A missing one can fail quietly, as Fuse then takes
     the system to lack that feature. Never run configure inside the
     submodules: the `config.h` it makes would be used instead of
     BMSpectrum's (the Makefile stops if it finds one).
   - Changes to how generated files are made go in `tools/gen_fuse.sh`. See
     whether libspectrum has corrected `sp.c`; if so, use its own again.
   - Changes to `ui/ui.h` or the `fuse-host*.h` files may need the same in
     `src/port/`.
3. Change `PACKAGE_VERSION`, `VERSION` and the rest in the `config.h` files,
   and the version in the menu's About page, `sdcard/licenses/fuse.txt` and
   [THIRD_PARTY.md](THIRD_PARTY.md). Compare `third_party/fuse/roms` with
   `sdcard/roms`, `README.copyright` included.
4. Build and test on the PC, then for the Pi:

   ```
   tools/hostsim/run_tests.sh
   ./build_sdcard.sh
   ```

5. Commit the submodules and the port's changes together.

If the linker reports a function defined twice, or a kernel fails in a way the
simulator doesn't, look for a name that Fuse shares with Circle, FatFs or
newlib: `circle_c.h` renames Fuse's `disk_write()`, which FatFs also has.

## zlib

zlib is a submodule in `third_party/zlib`, pinned to 1.4. BMSpectrum builds
only inflating and deflating, without the `gz*` file functions
(`ZLIB_SRCS` in `src/port/fuse.mk`). To update it, check out the new tag, run
the tests, and change the version in `sdcard/licenses/zlib.txt` and
[THIRD_PARTY.md](THIRD_PARTY.md).

## circle-stdlib (Circle and newlib)

circle-stdlib is a submodule in `third_party/circle-stdlib`, pinned to v21,
the revision BMC64 uses. `make_all.sh` applies the patches in `src/patches/` to
Circle and circle-newlib before building; [src/patches/README.md](../src/patches/README.md) says
what each is for.

To update, move the submodule to a new circle-stdlib release, run
`git submodule update --init --recursive`, then `./build_sdcard.sh`. If a
patch no longer applies, update it from the matching BMC64 patch or by
hand. `src/fbl.cpp` and `src/vchiqsoundbasedevice.cpp` use Circle's VC4
addon and may need the same changes BMC64 makes when it updates Circle.
