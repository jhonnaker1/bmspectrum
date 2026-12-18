/*
 * joystick.c - gamepads and GPIO joysticks as the Spectrum's joysticks.
 *
 * Fuse has two joysticks, each plugged into an interface chosen in the
 * menu (Kempston, Sinclair 1 or 2, Cursor, Fuller, Timex; fusecfg.c).
 * Each reads a USB gamepad (its D-pad or left stick, and A or B to fire)
 * and the joystick wired to the GPIO header for it. Only changes are sent
 * to Fuse, once a frame.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "fuse-host-input.h"

#include "../host.h"
#include "bmspectrum.h"

#define NUM_JOYSTICKS 2

/* Which gamepad each joystick reads, from the settings: -2 not looked up
   yet. */
static int joystick_pad[NUM_JOYSTICKS] = {-2, -2};
/* What each joystick last sent: HOST_JOY_* bits. */
static int sent[NUM_JOYSTICKS];

int bmspectrum_joystick_pad(int n)
{
	static const char *const names[NUM_JOYSTICKS] = {"joy1_pad", "joy2_pad"};
	int pad;
	if (n < 0 || n >= NUM_JOYSTICKS)
		return -1;
	if (joystick_pad[n] == -2) {
		/* 0 automatic (gamepad N for joystick N), 1-4 a gamepad, -1 none. */
		pad = host_option_int(names[n], 0);
		if (pad < 0 || pad > HOST_PADS)
			joystick_pad[n] = -1;
		else
			joystick_pad[n] = pad == 0 ? n : pad - 1;
	}
	return joystick_pad[n];
}

void bmspectrum_joystick_settings_changed(void)
{
	int n;
	for (n = 0; n < NUM_JOYSTICKS; n++)
		joystick_pad[n] = -2;
}

/* Joystick N's position and fire, as HOST_JOY_* bits. */
static int joystick_state(int n)
{
	int pad = bmspectrum_joystick_pad(n);
	int state = pad >= 0 ? host_pad_state(pad) : 0;
	int bits = host_gpio_joystick(n);
	if (state < 0)
		state = 0;
	if (state & HOST_PAD_UP)
		bits |= HOST_JOY_UP;
	if (state & HOST_PAD_DOWN)
		bits |= HOST_JOY_DOWN;
	if (state & HOST_PAD_LEFT)
		bits |= HOST_JOY_LEFT;
	if (state & HOST_PAD_RIGHT)
		bits |= HOST_JOY_RIGHT;
	if (state & (HOST_PAD_A | HOST_PAD_B))
		bits |= HOST_JOY_FIRE;
	/* Select and Start together open the menu (platform.c), and aren't
	   the joystick's. */
	return bits;
}

void bmspectrum_joysticks_frame(void)
{
	static const struct {
		int bit;
		fuse_host_joystick_button button;
	} map[] = {
		{HOST_JOY_UP, FUSE_HOST_JOYSTICK_UP},
		{HOST_JOY_DOWN, FUSE_HOST_JOYSTICK_DOWN},
		{HOST_JOY_LEFT, FUSE_HOST_JOYSTICK_LEFT},
		{HOST_JOY_RIGHT, FUSE_HOST_JOYSTICK_RIGHT},
		{HOST_JOY_FIRE, FUSE_HOST_JOYSTICK_FIRE},
	};
	int n;
	unsigned i;
	for (n = 0; n < NUM_JOYSTICKS; n++) {
		int bits = joystick_state(n);
		int changed = bits ^ sent[n];
		if (changed == 0)
			continue;
		for (i = 0; i < sizeof map / sizeof map[0]; i++)
			if (changed & map[i].bit)
				fuse_host_joystick_event(n == 0 ? FUSE_HOST_JOYSTICK_1
				                         : FUSE_HOST_JOYSTICK_2,
				                         map[i].button, (bits & map[i].bit) != 0);
		sent[n] = bits;
	}
}

/* After the menu (fuse_host_release_all() let go of everything): sent
   again as they are. */
void bmspectrum_joysticks_released(void)
{
	int n;
	for (n = 0; n < NUM_JOYSTICKS; n++)
		sent[n] = 0;
}
