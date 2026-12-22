/*
 * peripherals.c - what is plugged into the Spectrum's edge connector.
 *
 * The Peripherals menu's settings (bmspectrum.cfg), put into Fuse. Most
 * interfaces can only be fitted with the Spectrum off, so changing them
 * resets it; the mouse and printer don't need that. An interface with a ROM
 * is fitted only if its file is in the roms folder.
 *
 * Opening a snapshot makes Fuse unplug everything the snapshot doesn't
 * mention, and most kinds can't mention much. What can be plugged in while
 * a program runs is plugged in again at once, the rest at the next reset.
 * Compiled with Fuse's headers.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "config.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "fuse-host.h"
#include "fuse-host-input.h"
#include "fuse-host-settings.h"
#include "fuse-joystick.h"
#include "machine.h"
#include "periph.h"
#include "settings.h"
#include "utils.h"

#include "../host.h"
#include "bmspectrum.h"
#include "fusecfg.h"
#include "osd.h"
#include "peripherals.h"

/* ---- The choices --------------------------------------------------------------- */

struct interface {
	const char *id;         /* in bmspectrum.cfg */
	const char *name;       /* in the menu */
	const char *roms;       /* the files it needs, or NULL */
	periph_type type;
	size_t setting;         /* its place in settings_info */
};
#define SETTING(name) offsetof(settings_info, name)
#define FIELD(s, offset) (*(int *) ((char *) (s) + (offset)))

#define MAX_INTERFACES 8
static const struct {
	const char *option;
	struct interface choice[MAX_INTERFACES + 1];
} groups[PERIPH_GROUPS] = {
	{"disk_interface", {
		{"none", "None", NULL, PERIPH_TYPE_UNKNOWN, 0},
		{"plusd", "+D", "plusd.rom", PERIPH_TYPE_PLUSD, SETTING(plusd)},
		{"disciple", "DISCiPLE", "disciple.rom", PERIPH_TYPE_DISCIPLE, SETTING(disciple)},
		{"beta128", "Beta 128", "trdos.rom", PERIPH_TYPE_BETA128, SETTING(beta128)},
		{"opus", "Opus Discovery", "opus.rom", PERIPH_TYPE_OPUS, SETTING(opus)},
		{"didaktik80", "Didaktik 80", "didaktik80.rom", PERIPH_TYPE_DIDAKTIK80,
		 SETTING(didaktik80)},
		{NULL, NULL, NULL, PERIPH_TYPE_UNKNOWN, 0}}},
	{"hard_disk", {
		{"none", "None", NULL, PERIPH_TYPE_UNKNOWN, 0},
		{"simpleide", "Simple 8-bit IDE", NULL, PERIPH_TYPE_SIMPLEIDE,
		 SETTING(simpleide_active)},
		{"divide", "DivIDE", NULL, PERIPH_TYPE_DIVIDE, SETTING(divide_enabled)},
		{"divmmc", "DivMMC", NULL, PERIPH_TYPE_DIVMMC, SETTING(divmmc_enabled)},
		{"zxmmc", "ZXMMC (+3)", NULL, PERIPH_TYPE_ZXMMC, SETTING(zxmmc_enabled)},
		{"zxcf", "ZXCF", NULL, PERIPH_TYPE_ZXCF, SETTING(zxcf_active)},
		{"zxatasp", "ZXATASP", NULL, PERIPH_TYPE_ZXATASP, SETTING(zxatasp_active)},
		{"nemoide", "Nemo IDE (ZX-BUS)", NULL, PERIPH_TYPE_NEMOIDE, SETTING(nemoide_active)},
		{NULL, NULL, NULL, PERIPH_TYPE_UNKNOWN, 0}}},
	{"sound_box", {
		{"none", "None", NULL, PERIPH_TYPE_UNKNOWN, 0},
		{"melodik", "Melodik (AY chip)", NULL, PERIPH_TYPE_MELODIK, SETTING(melodik)},
		{"fuller", "Fuller Box", NULL, PERIPH_TYPE_FULLER, SETTING(fuller)},
		{"specdrum", "SpecDrum", NULL, PERIPH_TYPE_SPECDRUM, SETTING(specdrum)},
		{"uspeech", "Currah uSpeech", "uspeech.rom sp0256-al2.rom", PERIPH_TYPE_USPEECH,
		 SETTING(uspeech)},
		{NULL, NULL, NULL, PERIPH_TYPE_UNKNOWN, 0}}},
};

/* Fitted for a file that was opened, whatever the settings say, until
   something else is chosen in the menu. */
static int auto_disk;           /* an index in groups[PERIPH_DISK], or 0 */
static int auto_interface1;

static int find(int group, const char *id)
{
	int i;
	for (i = 0; groups[group].choice[i].id != NULL; i++)
		if (strcasecmp(id, groups[group].choice[i].id) == 0)
			return i;
	return 0;
}

int bmspectrum_periph_choice(int group)
{
	if (group == PERIPH_DISK && auto_disk != 0)
		return auto_disk;
	return find(group, host_option(groups[group].option, "none"));
}

const char *bmspectrum_periph_name(int group, int choice)
{
	return groups[group].choice[choice].name;
}

const char *bmspectrum_periph_id_name(int group, const char *id)
{
	int i = find(group, id);
	return i == 0 ? "" : groups[group].choice[i].name;
}

const char *bmspectrum_periph_roms(int group, int choice)
{
	return groups[group].choice[choice].roms;
}

int bmspectrum_periph_fitted(int group)
{
	int i = bmspectrum_periph_choice(group);
	return i == 0 || periph_is_active(groups[group].choice[i].type);
}

static int option_on(const char *name)
{
	const char *value = host_option(name, "0");
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

int bmspectrum_periph_on(int which)
{
	static const char *const options[] = {
		"interface1", "multiface", "mouse", "mouse_swap", "printer"
	};
	if (which == PERIPH_INTERFACE1 && auto_interface1)
		return TRUE;
	return option_on(options[which]);
}

void bmspectrum_periph_chosen(int group, int which)
{
	if (group == PERIPH_DISK)
		auto_disk = 0;
	if (which == PERIPH_INTERFACE1)
		auto_interface1 = FALSE;
}

static int have_roms(const char *roms)
{
	char missing[160];
	return roms == NULL || bmspectrum_roms_present(roms, missing, sizeof missing);
}

/* The Multiface for the machine running: each has its own. */
const char *bmspectrum_multiface_rom(void)
{
	if (machine_current->capabilities & LIBSPECTRUM_MACHINE_CAPABILITY_PLUS3_MEMORY)
		return "mf3.rom";
	if (machine_current->capabilities & LIBSPECTRUM_MACHINE_CAPABILITY_128_MEMORY)
		return "mf128.rom";
	return "mf1.rom";
}

int bmspectrum_interface1_fitted(void)
{
	return periph_is_active(PERIPH_TYPE_INTERFACE1);
}

int bmspectrum_multiface_fitted(void)
{
	return periph_is_active(PERIPH_TYPE_MULTIFACE_1)
	    || periph_is_active(PERIPH_TYPE_MULTIFACE_128)
	    || periph_is_active(PERIPH_TYPE_MULTIFACE_3);
}

int bmspectrum_hard_disk_type(void)
{
	return groups[PERIPH_HARD_DISK].choice[bmspectrum_periph_choice(PERIPH_HARD_DISK)].type;
}

/* ---- Into Fuse -------------------------------------------------------------------- */

/* Where printing goes. Fuse opens the files when something is printed, and
   adds to what is there. */
static void set_printer_files(void)
{
	static int done;
	char path[512];
	if (done || !bmspectrum_periph_on(PERIPH_PRINTER))
		return;
	done = TRUE;
	bmspectrum_sd_path(path, sizeof path, "printer");
	mkdir(path, 0777);
	bmspectrum_sd_path(path, sizeof path, "printer/printer.txt");
	libspectrum_free(settings_current.printer_text_filename);
	settings_current.printer_text_filename = utils_safe_strdup(path);
	bmspectrum_sd_path(path, sizeof path, "printer/zxprinter.pbm");
	libspectrum_free(settings_current.printer_graphics_filename);
	settings_current.printer_graphics_filename = utils_safe_strdup(path);
}

/* What can be plugged in and out while a program runs. */
static void plug_in_running(void)
{
	set_printer_files();
	settings_current.kempston_mouse = bmspectrum_periph_on(PERIPH_MOUSE);
	settings_current.mouse_swap_buttons = bmspectrum_periph_on(PERIPH_MOUSE_SWAP);
	settings_current.zxprinter = bmspectrum_periph_on(PERIPH_PRINTER);
	settings_current.printer = bmspectrum_periph_on(PERIPH_PRINTER);
	settings_current.joy_kempston = bmspectrum_joystick_type(0) == JOYSTICK_TYPE_KEMPSTON
	                                || bmspectrum_joystick_type(1) == JOYSTICK_TYPE_KEMPSTON;
	periph_update();
}

int bmspectrum_apply_peripherals(void)
{
	settings_info *s = NULL;
	fuse_host_operation_result result;
	const char *mf;
	int g, i;

	plug_in_running();
	if (fuse_host_copy_settings(&s) != FUSE_HOST_OPERATION_OK || s == NULL)
		return FALSE;
	for (g = 0; g < PERIPH_GROUPS; g++) {
		int chosen = bmspectrum_periph_choice(g);
		for (i = 1; groups[g].choice[i].id != NULL; i++)
			FIELD(s, groups[g].choice[i].setting) =
				i == chosen && have_roms(groups[g].choice[i].roms);
	}
	s->interface1 = bmspectrum_periph_on(PERIPH_INTERFACE1) && have_roms(INTERFACE1_ROM);
	mf = bmspectrum_periph_on(PERIPH_MULTIFACE) && have_roms(bmspectrum_multiface_rom())
	     ? bmspectrum_multiface_rom() : "";
	s->multiface1 = strcmp(mf, "mf1.rom") == 0;
	s->multiface128 = strcmp(mf, "mf128.rom") == 0;
	s->multiface3 = strcmp(mf, "mf3.rom") == 0;
	result = fuse_host_apply_settings(s, 0);
	if (result == FUSE_HOST_OPERATION_NEEDS_RESET) {
		bmspectrum_save_disks();
		result = fuse_host_apply_settings(s, 1);
		host_log("BMSpectrum: interfaces changed: the Spectrum is reset");
	}
	fuse_host_free_settings(s);
	if (result != FUSE_HOST_OPERATION_OK) {
		char text[80];
		snprintf(text, sizeof text, "BMSpectrum: peripherals not applied (%d)", (int) result);
		host_log(text);
		return FALSE;
	}
	bmspectrum_attach_hard_disk();
	return TRUE;
}

void bmspectrum_start_peripherals(void)
{
	char text[240], missing[160];
	int g;
	bmspectrum_apply_peripherals();
	for (g = 0; g < PERIPH_GROUPS; g++) {
		int chosen = bmspectrum_periph_choice(g);
		const struct interface *c = &groups[g].choice[chosen];
		if (chosen == 0)
			continue;
		if (c->roms != NULL && !bmspectrum_roms_present(c->roms, missing, sizeof missing))
			snprintf(text, sizeof text, "BMSpectrum: %s not fitted: no %s", c->name, missing);
		else
			snprintf(text, sizeof text, "BMSpectrum: %s %s", c->name,
			         bmspectrum_periph_fitted(g) ? "fitted" : "not for this machine");
		host_log(text);
	}
}

void bmspectrum_peripherals_opened(void)
{
	plug_in_running();
}

void bmspectrum_reset(int hard)
{
	fuse_host_reset(hard ? FUSE_HOST_RESET_HARD : FUSE_HOST_RESET_SOFT);
	bmspectrum_apply_peripherals();
}

/* ---- Fitted for a file ---------------------------------------------------------------- */

static int fit_disk(const char *id, char *why, size_t size)
{
	int i = find(PERIPH_DISK, id), old = auto_disk;
	char missing[160];
	if (bmspectrum_periph_choice(PERIPH_DISK) == i && bmspectrum_periph_fitted(PERIPH_DISK))
		return TRUE;
	if (!bmspectrum_roms_present(groups[PERIPH_DISK].choice[i].roms, missing, sizeof missing)) {
		snprintf(why, size, "This disk needs %s in the roms folder", missing);
		return FALSE;
	}
	auto_disk = i;
	bmspectrum_apply_peripherals();
	if (!bmspectrum_periph_fitted(PERIPH_DISK)) {
		snprintf(why, size, "The %s doesn't fit this machine",
		         groups[PERIPH_DISK].choice[i].name);
		auto_disk = old;
		bmspectrum_apply_peripherals();
		return FALSE;
	}
	return TRUE;
}

static int is_one_of(const char *ext, const char *const list[])
{
	int i;
	for (i = 0; list[i] != NULL; i++)
		if (strcasecmp(ext, list[i]) == 0)
			return TRUE;
	return FALSE;
}

int bmspectrum_fit_for_file(const char *path, char *why, size_t size)
{
	static const char *const plusd[] = {".mgt", ".img", NULL};
	static const char *const opus[] = {".opd", ".opu", NULL};
	static const char *const didaktik[] = {".d40", ".d80", NULL};
	static const char *const beta[] = {".trd", ".scl", NULL};
	const char *dot = strrchr(path, '.');
	char missing[160];
	why[0] = '\0';
	if (dot == NULL)
		return TRUE;
	if (is_one_of(dot, plusd))
		return periph_is_active(PERIPH_TYPE_DISCIPLE) || fit_disk("plusd", why, size);
	if (is_one_of(dot, opus))
		return fit_disk("opus", why, size);
	if (is_one_of(dot, didaktik))
		return fit_disk("didaktik80", why, size);
	if (is_one_of(dot, beta)) {
		/* A Pentagon or Scorpion has it built in; without either, Fuse
		   tries to change to a Scorpion. */
		if (!(machine_current->capabilities & LIBSPECTRUM_MACHINE_CAPABILITY_TRDOS_DISK)
		    && have_roms("trdos.rom") && !fit_disk("beta128", why, size))
			why[0] = '\0';
		return TRUE;
	}
	if (strcasecmp(dot, ".mdr") == 0) {
		if (bmspectrum_interface1_fitted())
			return TRUE;
		if (!bmspectrum_roms_present(INTERFACE1_ROM, missing, sizeof missing)) {
			snprintf(why, size, "A microdrive needs %s in the roms folder", missing);
			return FALSE;
		}
		auto_interface1 = TRUE;
		bmspectrum_apply_peripherals();
		if (bmspectrum_interface1_fitted())
			return TRUE;
		auto_interface1 = FALSE;
		snprintf(why, size, "Interface 1 doesn't fit this machine");
		return FALSE;
	}
	if (strcasecmp(dot, ".hdf") == 0 && bmspectrum_hard_disk_type() == PERIPH_TYPE_UNKNOWN) {
		snprintf(why, size, "Choose a Hard Disk interface in Peripherals");
		return FALSE;
	}
	return TRUE;
}

/* ---- Buttons and the mouse ------------------------------------------------------------ */

static const struct {
	fuse_machine_button button;
	const char *name;
} buttons[] = {
	{FUSE_MACHINE_BUTTON_MULTIFACE_RED, "Press the Multiface's Button"},
	{FUSE_MACHINE_BUTTON_DISCIPLE_MAGIC, "Press the DISCiPLE's Button"},
	{FUSE_MACHINE_BUTTON_DIDAKTIK_SNAP, "Press the Didaktik's Button"},
};

static int button_there(void)
{
	int i, there;
	for (i = 0; i < 3; i++) {
		there = 0;
		if (fuse_host_machine_button_available(buttons[i].button, &there)
		    == FUSE_HOST_OPERATION_OK && there)
			return i;
	}
	return -1;
}

const char *bmspectrum_button_name(void)
{
	int i = button_there();
	return i < 0 ? NULL : buttons[i].name;
}

void bmspectrum_press_button(void)
{
	int i = button_there();
	if (i >= 0)
		fuse_host_press_machine_button(buttons[i].button);
}

static int mouse_held;

void bmspectrum_mouse_released(void)
{
	mouse_held = 0;
}

/* The Kempston mouse counts in 8 bits, which wrap: a program sees a move
   of more than 127 since it last looked as one the other way. */
#define MOUSE_MOST 100

static int mouse_step(int moved, int speed, int *left_over)
{
	int hundredths = moved * speed + *left_over, step = hundredths / 100;
	*left_over = hundredths % 100;
	return step > MOUSE_MOST ? MOUSE_MOST : step < -MOUSE_MOST ? -MOUSE_MOST : step;
}

void bmspectrum_mouse_frame(void)
{
	static int left_x, left_y;
	int dx = 0, dy = 0, held = 0, changed, speed;
	/* Read when there's no mouse interface too, so that nothing waits. */
	if (!host_mouse_read(&dx, &dy, &held))
		held = 0;
	if (!settings_current.kempston_mouse) {
		mouse_held = 0;
		return;
	}
	if (dx != 0 || dy != 0) {
		speed = host_option_int("mouse_speed", 100);
		if (speed < 10 || speed > 400)
			speed = 100;
		fuse_host_mouse_motion(mouse_step(dx, speed, &left_x), mouse_step(dy, speed, &left_y));
	}
	changed = held ^ mouse_held;
	if (changed & 1)
		fuse_host_mouse_event(FUSE_HOST_MOUSE_LEFT, held & 1);
	if (changed & 2)
		fuse_host_mouse_event(FUSE_HOST_MOUSE_RIGHT, (held >> 1) & 1);
	mouse_held = held;
}
