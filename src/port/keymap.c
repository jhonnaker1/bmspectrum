/*
 * keymap.c - the PC keyboard to Fuse's keys.
 *
 * The kernel reports keys as USB HID usage codes, by where they are on the
 * keyboard; Fuse takes its own key codes (input_key, as X11's keysyms) and
 * maps them to the Spectrum's keys as its desktop versions do: the letters,
 * digits, Enter and Space as themselves, Shift as Caps Shift, Ctrl and Alt
 * as Symbol Shift, Backspace as Delete (Caps Shift+0), the arrows as Caps
 * Shift+5 to 8, and punctuation as the Symbol Shift key that types it.
 * Keys are taken by position, US layout.
 *
 * Typed characters (typed_keys=1, the default): with Shift held, a digit
 * or punctuation key types the character printed on it (Shift+' a ", for
 * LOAD ""), as the Spectrum's Symbol Shift and the key with that
 * character, Caps Shift let go meanwhile. typed_keys=0 leaves Shift as
 * Caps Shift with every key (Shift+1 EDIT, Shift+5 to 8 the cursor).
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "input.h"
#include "fuse-host.h"
#include "fuse-host-input.h"

#include "../host.h"

#include "bmspectrum.h"

#include <string.h>

int bmspectrum_input_key(int usage)
{
	/* Usages 0x1e-0x38: 1-0, Enter, Escape, Backspace, Tab, Space, - = [ ]
	   \ (non-US #), ; ' ` , . / */
	static const int row[] = {
		INPUT_KEY_1, INPUT_KEY_2, INPUT_KEY_3, INPUT_KEY_4, INPUT_KEY_5,
		INPUT_KEY_6, INPUT_KEY_7, INPUT_KEY_8, INPUT_KEY_9, INPUT_KEY_0,
		INPUT_KEY_Return, INPUT_KEY_Escape, INPUT_KEY_BackSpace, INPUT_KEY_Tab,
		INPUT_KEY_space, INPUT_KEY_minus, INPUT_KEY_equal,
		INPUT_KEY_bracketleft, INPUT_KEY_bracketright, INPUT_KEY_backslash,
		INPUT_KEY_numbersign, INPUT_KEY_semicolon, INPUT_KEY_apostrophe,
		INPUT_KEY_NONE, INPUT_KEY_comma, INPUT_KEY_period, INPUT_KEY_slash
	};
	if (usage >= 0x04 && usage <= 0x1d)
		return INPUT_KEY_a + usage - 0x04;
	if (usage >= 0x1e && usage <= 0x38)
		return row[usage - 0x1e];
	/* The keypad's digits, as the main keys'. */
	if (usage >= 0x59 && usage <= 0x61)
		return INPUT_KEY_1 + usage - 0x59;
	switch (usage) {
	case 0x39: return INPUT_KEY_Caps_Lock;
	case 0x49: return INPUT_KEY_Insert;
	case USAGE_HOME: return INPUT_KEY_Home;
	case USAGE_PAGEUP: return INPUT_KEY_Page_Up;
	case USAGE_DELETE: return INPUT_KEY_BackSpace;
	case USAGE_END: return INPUT_KEY_End;
	case USAGE_PAGEDOWN: return INPUT_KEY_Page_Down;
	case USAGE_RIGHT: return INPUT_KEY_Right;
	case USAGE_LEFT: return INPUT_KEY_Left;
	case USAGE_DOWN: return INPUT_KEY_Down;
	case USAGE_UP: return INPUT_KEY_Up;
	case 0x54: return INPUT_KEY_slash;
	case 0x55: return INPUT_KEY_asterisk;
	case 0x56: return INPUT_KEY_minus;
	case 0x57: return INPUT_KEY_plus;
	case USAGE_KP_ENTER: return INPUT_KEY_KP_Enter;
	case 0x62: return INPUT_KEY_0;
	case 0x63: return INPUT_KEY_period;
	case 0x64: return INPUT_KEY_backslash;   /* the non-US \ key */
	case USAGE_LCTRL: return INPUT_KEY_Control_L;
	case USAGE_LSHIFT: return INPUT_KEY_Shift_L;
	case USAGE_LALT: return INPUT_KEY_Alt_L;
	case USAGE_LGUI: return INPUT_KEY_Super_L;
	case USAGE_RCTRL: return INPUT_KEY_Control_R;
	case USAGE_RSHIFT: return INPUT_KEY_Shift_R;
	case USAGE_RALT: return INPUT_KEY_Alt_R;
	case USAGE_RGUI: return INPUT_KEY_Super_R;
	default: return INPUT_KEY_NONE;
	}
}

/* The Spectrum key Symbol Shift goes with to type the character on usage
   0x1e-0x38 with Shift, US layout, or 0 if the Spectrum has none (some are
   only in its extended mode). */
static int symbol_key(int usage)
{
	switch (usage) {
	case 0x1e: return FUSE_HOST_KEY_1;      /* ! */
	case 0x1f: return FUSE_HOST_KEY_2;      /* @ */
	case 0x20: return FUSE_HOST_KEY_3;      /* # */
	case 0x21: return FUSE_HOST_KEY_4;      /* $ */
	case 0x22: return FUSE_HOST_KEY_5;      /* % */
	case 0x23: return FUSE_HOST_KEY_H;      /* ^ (the Spectrum's up arrow) */
	case 0x24: return FUSE_HOST_KEY_6;      /* & */
	case 0x25: return FUSE_HOST_KEY_B;      /* * */
	case 0x26: return FUSE_HOST_KEY_8;      /* ( */
	case 0x27: return FUSE_HOST_KEY_9;      /* ) */
	case 0x2d: return FUSE_HOST_KEY_0;      /* _ */
	case 0x2e: return FUSE_HOST_KEY_K;      /* + */
	case 0x33: return FUSE_HOST_KEY_Z;      /* : */
	case 0x34: return FUSE_HOST_KEY_P;      /* " */
	case 0x36: return FUSE_HOST_KEY_R;      /* < */
	case 0x37: return FUSE_HOST_KEY_T;      /* > */
	case 0x38: return FUSE_HOST_KEY_C;      /* ? */
	default: return 0;
	}
}

static int shifts_held;          /* bit 0 left Shift, bit 1 right */
static int typed_down[0x39];     /* the Spectrum key a typed key pressed */
static int typed_count;          /* typed keys held */

static void send_shifts(int pressed)
{
	if (shifts_held & 1)
		fuse_host_keyboard_event(INPUT_KEY_Shift_L, pressed);
	if (shifts_held & 2)
		fuse_host_keyboard_event(INPUT_KEY_Shift_R, pressed);
}

void bmspectrum_key_event(int usage, int pressed)
{
	static int typed = -1;
	int key;
	if (typed < 0) {
		const char *v = host_option("typed_keys", "1");
		typed = !(v[0] == '0' || v[0] == 'n' || v[0] == 'f' || strcmp(v, "off") == 0);
	}
	if (usage == USAGE_LSHIFT || usage == USAGE_RSHIFT) {
		int bit = usage == USAGE_LSHIFT ? 1 : 2;
		shifts_held = pressed ? shifts_held | bit : shifts_held & ~bit;
		/* Held back from the Spectrum while a typed key is down. */
		if (typed_count == 0)
			fuse_host_keyboard_event(usage == USAGE_LSHIFT ? INPUT_KEY_Shift_L
			                         : INPUT_KEY_Shift_R, pressed);
		return;
	}
	if (usage >= 0x1e && usage <= 0x38) {
		if (!pressed && typed_down[usage] != 0) {
			fuse_host_spectrum_key_event((fuse_host_key) typed_down[usage], 0);
			typed_down[usage] = 0;
			if (--typed_count == 0) {
				fuse_host_spectrum_key_event(FUSE_HOST_KEY_SYMBOL, 0);
				send_shifts(1);
			}
			return;
		}
		if (pressed && typed && shifts_held && symbol_key(usage) != 0
		    && typed_down[usage] == 0) {
			if (typed_count++ == 0) {
				send_shifts(0);
				fuse_host_spectrum_key_event(FUSE_HOST_KEY_SYMBOL, 1);
			}
			typed_down[usage] = symbol_key(usage);
			fuse_host_spectrum_key_event((fuse_host_key) typed_down[usage], 1);
			return;
		}
	}
	key = bmspectrum_input_key(usage);
	if (key != INPUT_KEY_NONE)
		fuse_host_keyboard_event((input_key) key, pressed);
}

/* After fuse_host_release_all(): nothing is held. */
void bmspectrum_keys_released(void)
{
	int i;
	shifts_held = 0;
	typed_count = 0;
	for (i = 0; i < 0x39; i++)
		typed_down[i] = 0;
}
