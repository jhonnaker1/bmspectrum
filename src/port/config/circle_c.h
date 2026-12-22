/*
 * circle_c.h - included before every C file built for the Pi (the
 * Makefile's -include), to fit newlib to Fuse and libspectrum.
 *
 * newlib's ferror() is also a macro that reads the FILE's fields, so it
 * can't take the void * libspectrum's filesystem.c gives it (as glibc's
 * and macOS's can). Without the macro, ferror() is newlib's function.
 *
 * Fuse's disk_write() (a disk image to a file) has the name of the function
 * FatFs writes the SD card's sectors with, so Fuse's gets another.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_CIRCLE_C_H
#define BMSPECTRUM_CIRCLE_C_H

#include <stdio.h>

#undef ferror

#define disk_write fuse_disk_write

#endif
