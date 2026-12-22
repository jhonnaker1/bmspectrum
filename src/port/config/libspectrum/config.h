/*
 * config.h - libspectrum's build settings for BMSpectrum.
 *
 * Written by hand for BMSpectrum's own makefile (src/port/fuse.mk): what
 * configure found on a Mac (--with-fake-glib --without-bzip2
 * --without-libgcrypt --with-wav-backend=pcm), less what Circle's C library
 * doesn't have (iconv: tape text falls back to its own conversion). zlib is
 * BMSpectrum's own copy (third_party/zlib), for compressed .szx, .rzx, .csw
 * and .udi files, TZX CSW blocks, and .zip and .gz archives.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_LIBSPECTRUM_CONFIG_H
#define BMSPECTRUM_LIBSPECTRUM_CONFIG_H

#define PACKAGE "libspectrum"
#define PACKAGE_BUGREPORT "https://sourceforge.net/p/fuse-emulator/bugs/"
#define PACKAGE_NAME "libspectrum"
#define PACKAGE_STRING "libspectrum 1.9.0"
#define PACKAGE_TARNAME "libspectrum"
#define PACKAGE_URL "https://fuse-emulator.sourceforge.net/libspectrum.php"
#define PACKAGE_VERSION "1.9.0"
#define VERSION "1.9.0"
#define LIBSPECTRUM_COPYRIGHT "(c) 1999-2026 Philip Kendall and others"
#define LIBSPECTRUM_RC_VERSION 1,9,0,0

#define STDC_HEADERS 1
#define HAVE_ZLIB_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_FCNTL_H 1
#define HAVE_STRCASECMP 1
#define HAVE_STRNCASECMP 1
#define HAVE_SNPRINTF 1
#define HAVE_OPEN 1
#define HAVE_CLOSE 1
#define HAVE_FSTAT 1
#define HAVE_UNLINK 1
#define HAVE_FSEEKO 1
#define HAVE_FTELLO 1
#define HAVE_ACCESS 1

/* WAV tapes are read by libspectrum's own code. */
#define WAV_INTERNAL_PCM 1

#endif
