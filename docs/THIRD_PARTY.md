# Third-Party Software

BMSpectrum incorporates software and other materials from third-party projects. Third-party components remain subject to their respective copyright and license terms.

The original copyright, license, and attribution notices supplied with these components are retained with their source where applicable. The notices and licences for code BMSpectrum adapts from other projects are in [`sdcard/licenses/`](../sdcard/licenses/), which becomes the `licenses` folder of the SD card.

## Fuse and libspectrum

BMSpectrum incorporates [Fuse](https://fuse-emulator.sourceforge.net/), the Free Unix Spectrum Emulator, by Philip Kendall and others, version 1.10.2 with later fixes (commit a87fd971), and its library libspectrum, version 1.9.0 with later fixes (commit 1ca38c0), under the GNU General Public License version 2 or later. BMSpectrum uses them under version 3.

See `third_party/fuse/` and `third_party/libspectrum/` for the source and its accompanying copyright and license information. They are unmodified, but for one file: `tools/gen_fuse.sh` builds a corrected copy of libspectrum's `sp.c`. The menus are drawn with Fuse's font.

Fuse's sound uses Shay Green's Blip_Buffer (`sound/blipbuffer.c`), under the GNU Lesser General Public License version 2.1 or later, and libspectrum's `buffer.c` was first published by Patrik Rak under the MIT licence.

Their notices are in [`sdcard/licenses/fuse.txt`](../sdcard/licenses/fuse.txt); the licences are [`LICENSE`](../LICENSE) (GPL version 3), [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt) and [`sdcard/licenses/LGPL-3.0.txt`](../sdcard/licenses/LGPL-3.0.txt).

## Spectrum ROMs

The ROMs in [`sdcard/roms/`](../sdcard/roms/) are the ones Fuse ships. **Most are not under the GPL.** The Spectrum's own are copyright Amstrad, who allow them to be passed on but not sold, or built into hardware; a product that contains them may be sold if the charge is for the product, not the ROMs. The Timex and +3e ROMs are derived from them. The +D and DISCiPLE ROMs are copyright Datel, who allow distribution; the Spectrum SE's are under the GNU General Public License version 2 or later, and SpeccyBoot's under the MIT licence.

Fuse's notice for them, unchanged, is on the SD card twice: [`roms/README.copyright`](../sdcard/roms/README.copyright) and [`licenses/spectrum-roms.txt`](../sdcard/licenses/spectrum-roms.txt).

## zlib

BMSpectrum incorporates [zlib](https://zlib.net) 1.4 by Jean-loup Gailly and Mark Adler, for compressed files, archives and screen captures, under the zlib licence. See `third_party/zlib/` and [`sdcard/licenses/zlib.txt`](../sdcard/licenses/zlib.txt).

## BMCoco and BMA800XL

BMSpectrum is a fork of [BMCoco](https://github.com/jhonnaker1/bmcoco) 0.5.15, the bare metal Tandy Color Computer emulator, which is a fork of [BMA800XL](https://github.com/aminch/bma800xl), the bare metal Atari 800XL emulator for the Raspberry Pi. Both are under the GNU General Public License version 3. BMA800XL's kernel, display, sound, network and web UI code is used here, including its Raspberry Pi 4 and Pi 5 display, sound and GPU drivers, as merged into BMCoco up to BMA800XL 1.4.2; BMCoco's menu, keyboard, joystick and simulator code is the base of BMSpectrum's. Later additions: screen captures and the web UI's media controls, from BMA800XL through BMCoco 0.5.16; profiles (from BMC64 through BMA800XL) and the Network page's clock, from BMA800XL through BMCoco 0.5.17; and the three picture buffers and picture layout on the Pi 4 and 5, from [BMApple2](https://github.com/jhonnaker1/bmapple2).

## circle-stdlib

BMSpectrum uses the [circle-stdlib project](https://github.com/smuehlst/circle-stdlib), v21, which includes [Circle](https://github.com/rsta2/circle) by Rene Stange and the newlib C library.

See [`third_party/circle-stdlib/`](https://github.com/smuehlst/circle-stdlib/tree/v21) for the version used by BMSpectrum and its accompanying copyright and license information. newlib's notices are in [`sdcard/licenses/newlib.txt`](../sdcard/licenses/newlib.txt) and [`sdcard/licenses/libgloss.txt`](../sdcard/licenses/libgloss.txt).

The Raspberry Pi 4 and Pi 5 HDMI sound ([`src/av/hdmisound.cpp`](../src/av/hdmisound.cpp)) is adapted from Circle's HDMI sound driver, under Circle's GNU General Public License version 3 or later.

## GCC Runtime

BMSpectrum links runtime code from the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 15.2.rel1 (GCC), under the GNU General Public License version 3 with the GCC Runtime Library Exception 3.1. The toolchain's GCC licence section is in [`sdcard/licenses/GCC-Runtime.txt`](../sdcard/licenses/GCC-Runtime.txt).

## BMC64

BMSpectrum incorporates source code from the [BMC64 project](https://github.com/randyrossi/bmc64) by Randy Rossi and contributors.

See [BMC64](https://github.com/randyrossi/bmc64) for its source and its accompanying copyright and license information.

BMC64-derived files retain their original license and attribution notices: the Apache License 2.0 (see [the included license](../sdcard/licenses/Apache-2.0.txt)) or BMC64's GNU General Public License version 3. Modifications are identified in their headers.

## Raspberry Pi Firmware

BMSpectrum includes the Raspberry Pi boot firmware (`bootcode.bin`, `start.elf`, `fixup.dat`, and for the Raspberry Pi 4 `start4.elf` and `fixup4.dat`) and the Raspberry Pi 4 and Pi 5 device trees from the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware).

Their licences are next to them, in [`sdcard/firmware/`](../sdcard/firmware/) and on the SD card: `LICENCE.broadcom` for the firmware and `COPYING.linux` for the device trees. See the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware/tree/master/boot) for more.

The Raspberry Pi 0 to 3 firmware is from firmware release 1.20260907. The
Raspberry Pi 4 and 5 firmware, device trees and overlay are the ones Circle
51.1.1 uses (see its `boot/Makefile`). The device trees and overlay are
unmodified builds of the device tree sources in the
[Raspberry Pi kernel](https://github.com/raspberrypi/linux) (Linux 6.12).

## crt-pi

BMSpectrum uses the crt-pi CRT shader by davej, as included in BMC64, under the GNU General Public License version 2 or later: on the ARM, and compiled for the Raspberry Pi 4 and Pi 5's 3D GPU from [`tools/v3dshader/crt.frag`](../tools/v3dshader/crt.frag). See [`sdcard/licenses/crt-pi.txt`](../sdcard/licenses/crt-pi.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

## Mesa

BMSpectrum uses the [Mesa 3D graphics library](https://mesa3d.org/)'s Broadcom V3D drivers in three ways. The adapted files, with their copyright notices, and Mesa's MIT licence are in [`sdcard/licenses/Mesa-MIT.txt`](../sdcard/licenses/Mesa-MIT.txt).

- **Adapted into the Raspberry Pi 4 and Pi 5 kernels** ([`src/v3d/`](../src/v3d/)): control list packet layouts and packing rules, the rendering job, texture and tile layouts, and the GPU's device facts. The V3D 4.2 (Pi 4) material is from Mesa 26.2.4, the V3D 7.1 (Pi 5) material from Mesa 25.2.8.
- **Adapted into the shader compiler tool** ([`tools/v3dshader/`](../tools/v3dshader/)): the shader preparation that Mesa's drivers do before compiling. The tool is built on a PC against Mesa 25.2.8 and is not part of the SD card.
- **As the shader compiler:** the compiled shaders in `src/v3d/` (`shader_*.h`, `shader71_*.h`) are output of Mesa 25.2.8's V3D compiler. Compiling with Mesa doesn't make them Mesa code: the crt-pi shaders are under crt-pi's licence (above), the others are BMSpectrum's.

## Linux

For the 3D GPU of the Raspberry Pi 4 and Pi 5, BMSpectrum adapts parts of the Linux kernel's V3D driver and BCM2835 power domain driver ([`src/v3d/`](../src/v3d/)), from the [Raspberry Pi kernel](https://github.com/raspberrypi/linux/tree/rpi-6.18.y) (`rpi-6.18.y`), under the GNU General Public License version 2 or later. See [`sdcard/licenses/Linux-V3D.txt`](../sdcard/licenses/Linux-V3D.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

The Raspberry Pi 4 and Pi 5 display implementation ([`src/kms/pi4/`](../src/kms/pi4/), [`src/kms/pi5/`](../src/kms/pi5/) and the HDMI sound in [`src/av/`](../src/av/)) was independently written using hardware information documented in the Linux vc4 driver (`rpi-6.18.y`). No code from that driver was copied or incorporated.

## Circle ARM stub

For the Raspberry Pi 4, BMSpectrum includes `armstub8-rpi4.bin`, built from [Circle's `boot/armstub`](https://github.com/rsta2/circle/tree/master/boot/armstub) source, under Circle's [GNU General Public License version 3](https://github.com/rsta2/circle/blob/master/COPYING).

## Wi-Fi Firmware

BMSpectrum includes the Wi-Fi firmware for the Raspberry Pi's wireless chip from the [RPi-Distro firmware-nonfree repository](https://github.com/RPi-Distro/firmware-nonfree), downloaded when BMSpectrum is built.

See the `firmware/` folder on the SD card for the Broadcom, Cypress and Synaptics licenses that accompany it.

The Pi 5's files (`brcmfmac43455-sdio.raspberrypi,5-model-b.*`) are copies of the `brcmfmac43455-sdio.*` files under the name Circle looks for on the Pi 5, under the same Cypress license.

## Other Third-Party Components

Additional third-party components and supporting materials may be present in the BMSpectrum source tree. Where such material is accompanied by its own copyright, license, or attribution notices, those notices and terms continue to apply.
