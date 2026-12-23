/*
 * diskio.h - Fuse's and libspectrum's files, read and written in big pieces
 * (diskio.c).
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_DISKIO_H
#define BMSPECTRUM_DISKIO_H

#include <stdio.h>

/* Before Fuse starts: libspectrum takes its file functions only before it
   opens anything. FALSE if it doesn't; its own are used then. */
int diskio_install(void);

/* Writes out what was written to hard disk images and is waiting. FALSE if
   some of it couldn't be: it is kept, and tried again the next time. */
int diskio_flush(void);

/* TRUE if something is waiting. */
int diskio_waiting(void);

/* Once a second: forgets what was read ahead and not used since, and logs
   now and then how long the Spectrum waited for its hard disk. */
void diskio_tick(void);

/* fopen(), for a file read or written from end to end. */
FILE *diskio_fopen(const char *path, const char *mode);

#endif
