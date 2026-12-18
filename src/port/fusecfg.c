/*
 * fusecfg.c - Fuse's settings from BMSpectrum's.
 *
 * BMSpectrum's settings (cmdline.txt and bmspectrum.cfg) that are Fuse's
 * own options, put into Fuse while it runs through its host interface
 * (fuse_host_copy_settings, fuse_host_apply_settings), and the names the
 * menu shows for them. Compiled with Fuse's headers (its settings.h).
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "fuse-host-settings.h"
#include "fuse-joystick.h"
#include "settings.h"

#include "../host.h"
#include "bmspectrum.h"
#include "fusecfg.h"

/* joy1= and joy2=: the interfaces, by these names. */
static const char *const joystick_ids[JOYSTICK_TYPE_COUNT] = {
	"none", "cursor", "kempston", "sinclair1", "sinclair2", "timex1", "timex2",
	"fuller"
};
static const char *const joystick_names[JOYSTICK_TYPE_COUNT + 1] = {
	"None", "Cursor (5 6 7 8, 0 fires)", "Kempston", "Sinclair 1 (6 7 8 9 0)",
	"Sinclair 2 (1 2 3 4 5)", "Timex 1", "Timex 2", "Fuller", NULL
};

const char *const *bmspectrum_joystick_type_names(void)
{
	return joystick_names;
}

const char *bmspectrum_joystick_type_id(int type)
{
	return type >= 0 && type < JOYSTICK_TYPE_COUNT ? joystick_ids[type] : "none";
}

/* Joystick N's (0 or 1) interface from the settings: by default joystick 1
   is a Kempston, the most games' choice, and joystick 2 Sinclair 1. */
int bmspectrum_joystick_type(int n)
{
	const char *id = host_option(n == 0 ? "joy1" : "joy2",
	                             n == 0 ? "kempston" : "sinclair1");
	int i;
	for (i = 0; i < JOYSTICK_TYPE_COUNT; i++)
		if (strcmp(id, joystick_ids[i]) == 0)
			return i;
	return JOYSTICK_TYPE_NONE;
}

static int option_on(const char *name, int default_value)
{
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

int bmspectrum_apply_settings(void)
{
	settings_info *s = NULL;
	fuse_host_operation_result result;
	int j1 = bmspectrum_joystick_type(0), j2 = bmspectrum_joystick_type(1);
	if (fuse_host_copy_settings(&s) != FUSE_HOST_OPERATION_OK || s == NULL)
		return FALSE;
	/* The joysticks' interfaces aren't among the settings Fuse takes
	   while it runs; its own joystick menus (GTK, the widget UI) set them
	   straight, as here. */
	settings_current.joystick_1_output = j1;
	settings_current.joystick_2_output = j2;
	s->joystick_1_output = j1;
	s->joystick_2_output = j2;
	/* A Kempston joystick needs its interface. */
	s->joy_kempston = j1 == JOYSTICK_TYPE_KEMPSTON || j2 == JOYSTICK_TYPE_KEMPSTON;
	/* Tapes load as fast as they can, and the ROM's loader is skipped for
	   standard blocks (tape traps): fastload= and traps= turn them off. */
	s->fastload = option_on("fastload", TRUE);
	s->accelerate_loader = option_on("fastload", TRUE);
	s->tape_traps = option_on("traps", TRUE);
	/* An issue 2 keyboard, for the few old games that need one. */
	s->issue2 = option_on("issue2", FALSE);
	result = fuse_host_apply_settings(s, 0);
	if (result == FUSE_HOST_OPERATION_NEEDS_RESET)
		result = fuse_host_apply_settings(s, 1);
	fuse_host_free_settings(s);
	if (result != FUSE_HOST_OPERATION_OK) {
		char text[80];
		snprintf(text, sizeof text, "BMSpectrum: Fuse's settings not applied (%d)",
		         (int) result);
		host_log(text);
		return FALSE;
	}
	return TRUE;
}

int bmspectrum_enable_plusd(void)
{
	settings_info *s = NULL;
	fuse_host_operation_result result;
	if (settings_current.plusd || settings_current.disciple)
		return TRUE;
	if (fuse_host_copy_settings(&s) != FUSE_HOST_OPERATION_OK || s == NULL)
		return FALSE;
	s->plusd = 1;
	/* Fitting an interface resets the Spectrum. */
	result = fuse_host_apply_settings(s, 1);
	fuse_host_free_settings(s);
	host_log(result == FUSE_HOST_OPERATION_OK ? "BMSpectrum: +D interface fitted"
	         : "BMSpectrum: can't fit the +D interface");
	return result == FUSE_HOST_OPERATION_OK;
}
