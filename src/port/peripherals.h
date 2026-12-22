/*
 * peripherals.h - the interfaces fitted to the Spectrum (peripherals.c), and
 * the microdrives and hard disk (drives.c).
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_PERIPHERALS_H_
#define BMSPECTRUM_PERIPHERALS_H_

#include <stddef.h>

/* ---- peripherals.c -------------------------------------------------------------- */

/* One of each group can be fitted: disk_interface=, hard_disk= and
   sound_box=. Choice 0 is None. */
enum { PERIPH_DISK, PERIPH_HARD_DISK, PERIPH_SOUND, PERIPH_GROUPS };
int bmspectrum_periph_choice(int group);
const char *bmspectrum_periph_name(int group, int choice);   /* NULL after the last */
/* The one a setting ID stands for in bmspectrum.cfg; "" for none. */
const char *bmspectrum_periph_id_name(int group, const char *id);
const char *bmspectrum_periph_roms(int group, int choice);   /* or NULL */
/* FALSE if the one chosen isn't there: the machine can't have it, or its
   ROM is missing. */
int bmspectrum_periph_fitted(int group);

/* On or off: interface1=, multiface=, mouse=, mouse_swap= and printer=. */
enum { PERIPH_INTERFACE1, PERIPH_MULTIFACE, PERIPH_MOUSE, PERIPH_MOUSE_SWAP, PERIPH_PRINTER };
int bmspectrum_periph_on(int which);
/* GROUP or WHICH (-1: neither) was set in the menu: what was fitted for a
   file no longer counts. */
void bmspectrum_periph_chosen(int group, int which);

#define INTERFACE1_ROM "if1-2.rom"
int bmspectrum_interface1_fitted(void);
int bmspectrum_multiface_fitted(void);
const char *bmspectrum_multiface_rom(void);
/* The hard disk interface chosen, a Fuse periph_type; 0 for none. */
int bmspectrum_hard_disk_type(void);

/* Fits what the settings say, resetting the Spectrum if that needs it. */
int bmspectrum_apply_peripherals(void);
/* The same at start up, with what was fitted in the log. */
void bmspectrum_start_peripherals(void);
/* After a file was opened: a snapshot unplugs things. */
void bmspectrum_peripherals_opened(void);
/* Resets the Spectrum, with what the settings say fitted. */
void bmspectrum_reset(int hard);
/* Fits the interface the file at PATH needs. FALSE, and WHY, if it can't. */
int bmspectrum_fit_for_file(const char *path, char *why, size_t size);

/* The button on an interface fitted (a Multiface's red one), or NULL. */
const char *bmspectrum_button_name(void);
void bmspectrum_press_button(void);

/* The USB mouse to the Kempston mouse: called once a frame. */
void bmspectrum_mouse_frame(void);
/* Fuse let go of the buttons (fuse_host_release_all). */
void bmspectrum_mouse_released(void);

/* ---- drives.c ---------------------------------------------------------------------- */

#define MICRODRIVES 8

/* The cartridge in microdrive N (from 0): its file, or NULL if none. */
const char *bmspectrum_microdrive_file(int n);
int bmspectrum_insert_microdrive(int n, const char *path);
/* A new cartridge, to be formatted, in disks/microdrive-1.mdr and so on. */
int bmspectrum_new_microdrive(int n);
void bmspectrum_eject_microdrive(int n);

/* Attaches hard_disk_image= to the hard disk interface fitted. FALSE if it
   can't be. */
int bmspectrum_attach_hard_disk(void);
void bmspectrum_eject_hard_disk(void);
/* The image attached, in PATH ("" if none). FALSE if no interface is
   fitted. */
int bmspectrum_hard_disk_file(char *path, size_t size);

/* As disks.c's, for these; it calls them. */
void bmspectrum_drives_tick(void);
void bmspectrum_save_drives(void);
int bmspectrum_eject_drives_from(const char *root);
/* Fuse's status bar: a microdrive's motor. */
void bmspectrum_microdrive_running(int on);

#endif
