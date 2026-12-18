/*
 * config.h - Fuse's build settings for BMSpectrum.
 *
 * Fuse is normally set up by its configure script. BMSpectrum builds it
 * with its own makefile (src/port/fuse.mk), for the Raspberry Pi (Circle's
 * C library) and for the PC simulator, so these are written by hand: what
 * configure found on a Mac with the null user interface (--with-null-ui
 * --disable-sockets, no zlib, libxml2 or libpng), less what Circle doesn't
 * have, and with sound (BMSpectrum's own sound output, platform.c).
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_FUSE_CONFIG_H
#define BMSPECTRUM_FUSE_CONFIG_H

#define PACKAGE "fuse"
#define PACKAGE_BUGREPORT "https://sourceforge.net/p/fuse-emulator/bugs/"
#define PACKAGE_NAME "fuse"
#define PACKAGE_STRING "fuse 1.10.2"
#define PACKAGE_TARNAME "fuse"
#define PACKAGE_URL "https://fuse-emulator.sourceforge.net/"
#define PACKAGE_VERSION "1.10.2"
#define VERSION "1.10.2"
#define FUSE_COPYRIGHT "(c) 1999-2026 Philip Kendall and others"
#define FUSE_RC_VERSION 1,10,2,0

#define BLIP_BUFFER_ACCURACY 32
#define HAVE_ENOUGH_MEMORY 1

#define STDC_HEADERS 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_STRING_STRCASECMP 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_LIBGEN_H 1
#define HAVE_DIRNAME 1
#define HAVE_FSYNC 1
#define HAVE_LIBM 1

#if defined(__LP64__) || defined(_LP64)
#define SIZEOF_LONG 8
#else
#define SIZEOF_LONG 4
#endif

/* The user interface: BMSpectrum's own (bmspectrum_ui.c), which stands in
   for Fuse's null one, whose generated options it uses. */
#define UI_NULL 1

/* The debugger's command parser, made by bison and flex. */
#define YYTEXT_POINTER 1

#define NDEBUG 1

/* Where Fuse's installed data would be (its Makefile passes it). BMSpectrum
   hands Fuse its ROMs itself (platform.c), so it is never looked in. */
#ifndef FUSEDATADIR
#define FUSEDATADIR "/fuse"
#endif

#endif
