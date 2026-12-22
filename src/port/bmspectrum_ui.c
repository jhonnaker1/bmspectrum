/* bmspectrum_ui.c: BMSpectrum's user interface hooks for Fuse
   Copyright (c) 2017 Philip Kendall (Fuse's null_ui.c, which this follows)

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with this program; if not, write to the Free Software Foundation, Inc.,
   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

   Modified for BMSpectrum.

   Fuse calls its user interface through these functions. They are Fuse's
   null user interface (ui/null/null_ui.c), with a display: the Spectrum's
   picture is drawn in RGB565 into the buffer platform.c gives
   (bmspectrum_ui_set_buffer), and errors go to the log and the screen.
   BMSpectrum's menus (menu.c) do what Fuse's own menus would; the dialogs
   Fuse would open (a file to save to, say) answer as the null interface
   does. */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "display.h"
#include "keyboard.h"
#include "machine.h"
#include "spectrum.h"
#include "utils.h"
#include "ui/scaler/scaler.h"
#include "ui/ui.h"
#include "ui/ui_internals.h"
#include "ui/uidisplay.h"

#include "ui/uijoystick.c"   /* no host joysticks: its stubs */

#include "../host.h"
#include "bmspectrum.h"
#include "bmspectrum_ui.h"
#include "osd.h"

/* ---- The picture ------------------------------------------------------------ */

static uint16_t *pixels;
static int pitch_px;
static int buffer_w, buffer_h;
/* The picture Fuse draws: 320x240, or 640x480 for a Timex machine (twice as
   many pixels across for its high resolution modes, so each line is drawn
   twice). */
static int picture_w = DISPLAY_ASPECT_WIDTH, picture_h = DISPLAY_SCREEN_HEIGHT;
static int frame_done;

/* The Spectrum's colours: black, blue, red, magenta, green, cyan, yellow,
   white, then bright. */
static const uint16_t palette[16] = {
	0x0000, 0x0018, 0xc000, 0xc018, 0x0600, 0x0618, 0xc600, 0xc618,
	0x0000, 0x001f, 0xf800, 0xf81f, 0x07e0, 0x07ff, 0xffe0, 0xffff
};

void bmspectrum_ui_set_buffer(uint16_t *buffer, int pitch, int w, int h)
{
	pixels = buffer;
	pitch_px = pitch;
	buffer_w = w;
	buffer_h = h;
}

void bmspectrum_ui_picture_size(int *w, int *h)
{
	*w = picture_w;
	*h = picture_h;
}

int bmspectrum_ui_frame_done(void)
{
	int done = frame_done;
	frame_done = 0;
	return done;
}

static inline void set_pixel(int x, int y, int colour)
{
	if (pixels != NULL && x >= 0 && y >= 0 && x < buffer_w && y < buffer_h)
		pixels[y * pitch_px + x] = palette[colour & 15];
}

int uidisplay_init(int width, int height)
{
	(void) width;
	(void) height;
	/* Fuse says 320x240 (or 640x480 for the Timex machines); its
	   machine_current says which. */
	if (machine_current != NULL && machine_current->timex) {
		picture_w = 2 * DISPLAY_ASPECT_WIDTH;
		picture_h = 2 * DISPLAY_SCREEN_HEIGHT;
	} else {
		picture_w = DISPLAY_ASPECT_WIDTH;
		picture_h = DISPLAY_SCREEN_HEIGHT;
	}
	bmspectrum_picture_changed();
	return 0;
}

int uidisplay_hotswap_gfx_mode(void)
{
	return uidisplay_init(picture_w, picture_h);
}

void uidisplay_area(int x, int y, int w, int h)
{
	(void) x;
	(void) y;
	(void) w;
	(void) h;
}

void uidisplay_frame_end(void)
{
	frame_done = 1;
}

int uidisplay_end(void)
{
	return 0;
}

/* Eight pixels at (X * 8, Y); a Timex machine's are twice the size, in its
   640x480 picture. */
void uidisplay_plot8(int x, int y, libspectrum_byte data, libspectrum_byte ink,
                     libspectrum_byte paper)
{
	int i;
	if (picture_w > DISPLAY_ASPECT_WIDTH) {
		int px = x * 16, py = y * 2;
		for (i = 0; i < 8; i++) {
			int colour = data & (0x80 >> i) ? ink : paper;
			set_pixel(px + 2 * i, py, colour);
			set_pixel(px + 2 * i + 1, py, colour);
			set_pixel(px + 2 * i, py + 1, colour);
			set_pixel(px + 2 * i + 1, py + 1, colour);
		}
		return;
	}
	for (i = 0; i < 8; i++)
		set_pixel(x * 8 + i, y, data & (0x80 >> i) ? ink : paper);
}

/* Sixteen pixels at (X * 16, Y): a Timex machine's high resolution mode. */
void uidisplay_plot16(int x, int y, libspectrum_word data, libspectrum_byte ink,
                      libspectrum_byte paper)
{
	int i, px = x * 16, py = y * 2;
	for (i = 0; i < 16; i++) {
		int colour = data & (0x8000 >> i) ? ink : paper;
		set_pixel(px + i, py, colour);
		set_pixel(px + i, py + 1, colour);
	}
}

void uidisplay_putpixel(int x, int y, int colour)
{
	if (picture_w > DISPLAY_ASPECT_WIDTH) {
		set_pixel(2 * x, 2 * y, colour);
		set_pixel(2 * x + 1, 2 * y, colour);
		set_pixel(2 * x, 2 * y + 1, colour);
		set_pixel(2 * x + 1, 2 * y + 1, colour);
	} else {
		set_pixel(x, y, colour);
	}
}

double bmspectrum_ui_frame_rate(void)
{
	if (machine_current == NULL || machine_current->timings.tstates_per_frame == 0)
		return 0.0;
	return (double) machine_current->timings.processor_speed
	       / machine_current->timings.tstates_per_frame;
}

const char *bmspectrum_ui_machine_name(void)
{
	if (machine_current == NULL)
		return "";
	return libspectrum_machine_name(machine_current->machine);
}

const char *bmspectrum_ui_machine_id(void)
{
	return machine_current != NULL && machine_current->id != NULL ? machine_current->id : "";
}

/* ---- Messages ------------------------------------------------------------------ */

int ui_error_specific(ui_error_level severity, const char *message)
{
	char line[300];
	static const char *const levels[] = {"info", "warning", "error"};
	int level = severity >= 0 && severity <= 2 ? (int) severity : 2;
	snprintf(line, sizeof line, "Fuse %s: %s", levels[level], message);
	host_log(line);
	if (severity >= UI_ERROR_ERROR)
		osd_notify(message);
	return 0;
}

int ui_query_message(const char *message)
{
	(void) message;
	return 1;
}

ui_confirm_save_t ui_confirm_save_specific(const char *message)
{
	(void) message;
	return UI_CONFIRM_SAVE_DONTSAVE;
}

ui_confirm_joystick_t ui_confirm_joystick(libspectrum_joystick libspectrum_type, int inputs)
{
	(void) libspectrum_type;
	(void) inputs;
	return UI_CONFIRM_JOYSTICK_NONE;
}

/* ---- Everything else: as Fuse's null user interface -------------------------- */

keysyms_map_t keysyms_map[] = {
	{ 0, 0 } /* End marker */
};

scaler_type menu_get_scaler(scaler_available_fn selector)
{
	(void) selector;
	return SCALER_NUM;
}

int menu_select_roms_with_title(const char *title, size_t start, size_t count,
                                int is_peripheral)
{
	(void) title;
	(void) start;
	(void) count;
	(void) is_peripheral;
	return 0;
}

void ui_breakpoints_updated(void) {}
int ui_debugger_activate(void) { return 0; }
int ui_debugger_deactivate(int interruptable) { (void) interruptable; return 0; }
int ui_debugger_disassemble(libspectrum_word addr) { (void) addr; return 0; }
int ui_debugger_update(void) { return 0; }
int ui_end(void) { return 0; }
int ui_event(void) { return 0; }
char *ui_get_open_filename(const char *title) { (void) title; return NULL; }
int ui_get_rollback_point(GSList *points) { (void) points; return -1; }
char *ui_get_save_filename(const char *title) { (void) title; return NULL; }
int ui_init(int *argc, char ***argv) { (void) argc; (void) argv; return 0; }
int ui_menu_item_set_active(const char *path, int active) { (void) path; (void) active; return 0; }
int ui_mouse_grab(int startup) { (void) startup; return 1; }
int ui_mouse_release(int suspend) { (void) suspend; return 0; }
void ui_pokemem_selector(const char *filename) { (void) filename; }
int ui_statusbar_update_speed(float speed) { (void) speed; return 0; }
int ui_tape_browser_update(ui_tape_browser_update_type change,
                           libspectrum_tape_block *block)
{
	if (change == UI_TAPE_BROWSER_NEW_BLOCK && block != NULL)
		bmspectrum_tape_block_saved(block);
	else if (change == UI_TAPE_BROWSER_NEW_TAPE)
		bmspectrum_tape_changed();
	return 0;
}
int ui_widgets_reset(void) { return 0; }

int ui_statusbar_update(ui_statusbar_item item, ui_statusbar_state state)
{
	bmspectrum_status(item, state);
	return 0;
}
