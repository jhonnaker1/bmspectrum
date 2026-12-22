/*
 * bmspectrum_ui.h - between Fuse's user interface hooks (bmspectrum_ui.c)
 * and the rest of the port.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_UI_H_
#define BMSPECTRUM_UI_H_

#include <stdint.h>
#include <libspectrum.h>

/* Where Fuse draws the Spectrum's picture (RGB565, PITCH pixels a line). */
void bmspectrum_ui_set_buffer(uint16_t *buffer, int pitch, int w, int h);
/* The picture's size: 320x240, or 640x480 for a Timex machine. */
void bmspectrum_ui_picture_size(int *w, int *h);
/* TRUE once since Fuse finished drawing a frame. */
int bmspectrum_ui_frame_done(void);

/* The machine's frame rate (Hz), and its name, as Fuse gives them. */
double bmspectrum_ui_frame_rate(void);
const char *bmspectrum_ui_machine_name(void);
/* Its id ("48", "plus3"), as machine= has it. */
const char *bmspectrum_ui_machine_id(void);

/* platform.c: the picture's size changed (another machine). */
void bmspectrum_picture_changed(void);
/* tapes.c: the Spectrum saved BLOCK to tape; and another tape is in, or
   none. */
void bmspectrum_tape_block_saved(libspectrum_tape_block *block);
void bmspectrum_tape_changed(void);

/* platform.c: Fuse's status bar: the tape, disks and so on (ui_statusbar_item
   and ui_statusbar_state, as ints). */
void bmspectrum_status(int item, int state);

#endif
