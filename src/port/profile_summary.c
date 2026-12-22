/*
 * profile_summary.c - what a profile sets up, from its bmspectrum.cfg.
 *
 * BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
 * Copyright (C) 2026 aminch <https://github.com/aminch>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Source: BMA800XL's src/port/profile_summary.c.
 *
 * Modified for BMSpectrum: a Spectrum setup; from BMCoco 0.5.16.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "../profiles/profiles.h"
#include "../settings.h"
#include "bmspectrum.h"
#include "fusecfg.h"
#include "peripherals.h"
#include "profile_summary.h"

/* Copies TEXT, cut to fit. */
static void copy(char *out, size_t size, const char *text)
{
	size_t n = strlen(text);
	if (n >= size)
		n = size - 1;
	memcpy(out, text, n);
	out[n] = '\0';
}

static void read_value(const char *id, const char *key, char *out, int size)
{
	profiles_read_value(id, SETTINGS_FILE, key, out, size);
}

/* The file's name, without its folder. */
static void read_file_name(const char *id, const char *key, char *out, size_t size)
{
	char path[256];
	const char *name;
	read_value(id, key, path, sizeof path);
	name = strrchr(path, '/');
	name = name != NULL ? name + 1 : strrchr(path, ':') != NULL ? strrchr(path, ':') + 1 : path;
	copy(out, size, name);
}

/* Adds NAME to a list, "A, B". */
static void add_name(char *out, size_t size, const char *name)
{
	size_t n = strlen(out);
	if (name[0] != '\0')
		snprintf(out + n, size - n, "%s%s", n > 0 ? ", " : "", name);
}

static int is_on(const char *id, const char *key)
{
	char value[8];
	read_value(id, key, value, sizeof value);
	return strcmp(value, "1") == 0 || strcmp(value, "yes") == 0
	    || strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
}

static void read_interface(const char *id, const char *key, int group, char *out, size_t size)
{
	char value[32];
	read_value(id, key, value, sizeof value);
	copy(out, size, bmspectrum_periph_id_name(group, value));
}

void bmspectrum_profile_summary(const char *id, ProfileSummary *s)
{
	static const struct {
		const char *key, *name;
	} fitted[] = {{"interface1", "Interface 1"}, {"multiface", "Multiface"}, {"mouse", "Mouse"},
	              {"printer", "Printer"}};
	static const char *const joysticks[] = {"joy1", "joy2"};
	char value[64];
	size_t i;

	memset(s, 0, sizeof *s);
	read_value(id, "machine", value, sizeof value);
	/* With no machine set it is cmdline.txt's, which is only known while the
	   profile running doesn't set one either. */
	copy(s->machine, sizeof s->machine,
	     value[0] ? bmspectrum_machine_name(value)
	     : settings_get("machine") == NULL ? bmspectrum_machine_name(host_option("machine", "48"))
	     : "Default machine");
	read_interface(id, "disk_interface", PERIPH_DISK, s->disk, sizeof s->disk);
	read_interface(id, "hard_disk", PERIPH_HARD_DISK, s->hard_disk, sizeof s->hard_disk);
	if (s->hard_disk[0] != '\0')
		read_file_name(id, "hard_disk_image", s->hard_disk_image, sizeof s->hard_disk_image);
	for (i = 0; i < sizeof fitted / sizeof fitted[0]; i++)
		if (is_on(id, fitted[i].key))
			add_name(s->fitted, sizeof s->fitted, fitted[i].name);
	read_interface(id, "sound_box", PERIPH_SOUND, s->sound, sizeof s->sound);
	for (i = 0; i < 2; i++) {
		read_value(id, joysticks[i], value, sizeof value);
		add_name(s->joysticks, sizeof s->joysticks,
		         value[0] ? bmspectrum_joystick_id_name(value) : "");
	}
	read_value(id, "rotate", value, sizeof value);
	if (value[0] != '\0' && strcmp(value, "0") != 0)
		snprintf(s->rotation, sizeof s->rotation, "%.6s degrees", value);
	read_file_name(id, "autostart", s->autostart, sizeof s->autostart);
}
