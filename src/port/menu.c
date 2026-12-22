/*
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
 * Modified for BMSpectrum.
 *
 * menu.c - the BMSpectrum menu.
 *
 * F12, a gamepad's Home button or Select+Start open it. Everything about
 * the emulated Spectrum (programs, tapes, the machine, joysticks, video)
 * and BMSpectrum's own settings (network, sound, power). Settings are
 * saved in bmspectrum.cfg and used again at the next boot. Fuse is told
 * through its host interface (fuse-host.h).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "fuse-host.h"
#include "fuse-host-input.h"
#include "fuse-host-media.h"
#include "fuse-tape.h"

#include "../host.h"
#include "../profiles/profiles.h"
#include "bmspectrum.h"
#include "bmspectrum_ui.h"
#include "fusecfg.h"
#include "osd.h"
#include "peripherals.h"
#include "web_requests.h"

#ifndef BMSPECTRUM_VERSION
#define BMSPECTRUM_VERSION "dev"
#endif

#define WPA_CONFIG "wpa_supplicant.conf"

/* Something changed that only takes effect after a reboot. */
static int reboot_needed;

/* Where the file browser was last ("" until it's first used). */
static char browse_dir[256];

/* The tape last opened (Fuse doesn't say). */
static char tape_name[512];

/* ---- Settings ---------------------------------------------------------- */

static void save_setting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		osd_message("Cannot save bmspectrum.cfg", TRUE);
}

static void save_setting_int(const char *name, int value)
{
	char text[16];
	snprintf(text, sizeof(text), "%d", value);
	save_setting(name, text);
}

static int setting_on(const char *name, int default_value)
{
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "yes") == 0
	    || strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
}

static unsigned check(int on)
{
	return OSD_ITEM_CHECK | (on ? OSD_ITEM_CHECKED : 0);
}

static const char *base_name(const char *path)
{
	const char *slash;
	if (path == NULL)
		return NULL;
	slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static void power(int off)
{
	bmspectrum_request_power(off);
	bmspectrum_idle();
}

/* ---- USB sticks ---------------------------------------------------------- */

/* The sticks the media were loaded from, as host_usb_stick() numbers them. */
static unsigned usb_seen[HOST_USB_STICKS];

static int on_stick(int n, const char *path)
{
	const char *root = host_usb_root(n);
	return path != NULL && root != NULL && strncasecmp(path, root, strlen(root)) == 0;
}

/* Called once a second. When a stick is pulled out (or swapped), the tape
   and disks loaded from it are ejected. Fuse has a snapshot or cartridge in
   memory, and they stay. */
void bmspectrum_check_usb_sticks(void)
{
	int n;
	for (n = 0; n < HOST_USB_STICKS; n++) {
		unsigned stick = host_usb_stick(n);
		if (stick == usb_seen[n])
			continue;
		if (usb_seen[n] != 0 && (on_stick(n, tape_name)
		                         || on_stick(n, bmspectrum_tape_file()))) {
			fuse_media_decision_id id = 0;
			/* What was saved to it and isn't in its file yet goes to
			   a new tape on the SD card. */
			bmspectrum_tape_file_gone();
			if (fuse_host_request_tape_eject(&id) == FUSE_HOST_OPERATION_NEEDS_DECISION)
				fuse_host_answer_tape_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL);
			tape_name[0] = '\0';
			osd_notify("USB stick removed: its tape ejected");
		}
		if (usb_seen[n] != 0 && host_usb_root(n) != NULL
		    && bmspectrum_eject_disks_from(host_usb_root(n)) > 0)
			osd_notify("USB stick removed: its disk ejected");
		usb_seen[n] = stick;
	}
}

/* ---- Files --------------------------------------------------------------- */

/* What Fuse opens: tapes, snapshots, disks, cartridges, recordings, and
   any of them in a .zip or .gz archive. */
static const char *const open_exts[] = {
	"tap", "tzx", "pzx", "csw", "wav", "spc", "sta", "ltp",
	"z80", "sna", "szx", "sp", "snp", "zxs", "slt", "zx-state", "rzx",
	"dsk", "trd", "scl", "udi", "fdi", "td0", "mgt", "img", "opd", "opu", "d40", "d80",
	"mdr", "dck", "rom", "hdf", "pok", "zip", "gz", NULL
};
static const char *const tape_exts[] = {
	"tap", "tzx", "pzx", "csw", "wav", "spc", "sta", "ltp", NULL
};

int bmspectrum_tape_present(void)
{
	fuse_tape_info *info = NULL;
	int present = FALSE;
	if (fuse_host_copy_tape_info(&info) == FUSE_HOST_OPERATION_OK && info != NULL)
		present = info->present;
	fuse_tape_info_free(info);
	return present;
}

static int is_archive(const char *path)
{
	const char *dot = strrchr(path, '.');
	return dot != NULL && (strcasecmp(dot, ".zip") == 0 || strcasecmp(dot, ".gz") == 0);
}

static int is_tape(const char *path)
{
	const char *dot = strrchr(path, '.');
	int i;
	if (dot == NULL)
		return FALSE;
	for (i = 0; tape_exts[i] != NULL; i++)
		if (strcasecmp(dot + 1, tape_exts[i]) == 0)
			return TRUE;
	return FALSE;
}

static int browse(const char *title, const char *const exts[], char *path, size_t size)
{
	if (browse_dir[0] == '\0')
		snprintf(browse_dir, sizeof(browse_dir), "%s", bmspectrum_sd_root());
	return osd_browse(title, browse_dir, sizeof(browse_dir), exts, path, size);
}

void bmspectrum_menu_opened(const char *path, int had_tape)
{
	/* An archive's contents are known only by what they did: a tape
	   appearing. */
	if (is_tape(path) || (is_archive(path) && !had_tape && bmspectrum_tape_present()))
		snprintf(tape_name, sizeof tape_name, "%s", path);
}

/* Opens a tape (which then loads itself), snapshot, disk or cartridge. */
static int open_file(void)
{
	char path[512];
	int had_tape;
	if (!browse("Open a File", open_exts, path, sizeof(path)))
		return FALSE;
	had_tape = bmspectrum_tape_present();
	if (!bmspectrum_open_file(path)) {
		osd_message("Fuse could not open that file.", TRUE);
		return FALSE;
	}
	bmspectrum_menu_opened(path, had_tape);
	return TRUE;
}

/* TRUE if one was saved: the menu closes, and the program goes on. */
static int save_snapshot(void)
{
	char name[OSD_COLS - 3];
	bmspectrum_snapshot_name(name, sizeof name);
	for (;;) {
		if (!osd_edit("Save Snapshot: its name", name, sizeof name, FALSE))
			return FALSE;
		if (!bmspectrum_snapshot_name_ok(name)) {
			osd_message("A name can't have \\ / : * ? \" < > or |, "
			            "or start or end with a dot or space.", TRUE);
			continue;
		}
		if (!bmspectrum_snapshot_exists(name)
		    || osd_confirm("Save Snapshot", "Replace the one with that name?"))
			break;
		if (osd_closing())
			return FALSE;
	}
	if (bmspectrum_save_snapshot(name))
		return TRUE;
	osd_message("The snapshot could not be saved. Is the SD card full?", TRUE);
	return FALSE;
}

/* ---- Tape -------------------------------------------------------------------- */

int bmspectrum_insert_tape(const char *path)
{
	fuse_media_decision_id id = 0;
	fuse_host_operation_result r;
	bmspectrum_tape_opening();
	r = fuse_host_insert_tape_file(path, &id);
	if (r == FUSE_HOST_OPERATION_NEEDS_DECISION)
		r = fuse_host_answer_tape_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL);
	if (r != FUSE_HOST_OPERATION_OK)
		return FALSE;
	snprintf(tape_name, sizeof tape_name, "%s", path);
	bmspectrum_tape_opened(path);
	bmspectrum_snapshot_opened(path);
	return TRUE;
}

void bmspectrum_eject_tape(void)
{
	fuse_media_decision_id id = 0;
	bmspectrum_stop_recording();
	if (fuse_host_request_tape_eject(&id) == FUSE_HOST_OPERATION_NEEDS_DECISION)
		fuse_host_answer_tape_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL);
	tape_name[0] = '\0';
}

/* TRUE once recording: the menu closes, for the program to save. */
static int tape_menu(void)
{
	enum { T_INSERT, T_PLAY, T_REWIND, T_EJECT, T_RECORD, T_FAST };
	int sel = 0;
	for (;;) {
		fuse_tape_info *info = NULL;
		int present = FALSE, playing = FALSE, blocks = 0, block = -1;
		char where[32];
		if (fuse_host_copy_tape_info(&info) == FUSE_HOST_OPERATION_OK && info != NULL) {
			present = info->present;
			playing = info->playing;
			blocks = (int) info->block_count;
			block = info->current_block;
		}
		fuse_tape_info_free(info);
		if (!present)
			tape_name[0] = '\0';
		snprintf(where, sizeof where, "block %d of %d", block + 1, blocks);
		{
			struct osd_item items[] = {
				{"Tape", present ? (tape_name[0] ? base_name(tape_name) : "inserted")
				                 : "none", OSD_ITEM_LABEL, -1},
				{"", present ? where : NULL, OSD_ITEM_LABEL, -1},
				{"SAVE goes to", bmspectrum_tape_file()[0]
				                 ? base_name(bmspectrum_tape_file())
				                 : "a new tape", OSD_ITEM_LABEL, -1},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Insert a Tape", NULL, OSD_ITEM_SUBMENU, T_INSERT},
				{playing ? "Stop" : "Play", NULL, 0, T_PLAY},
				{"Rewind", NULL, 0, T_REWIND},
				{"Eject", NULL, 0, T_EJECT},
				{bmspectrum_tape_recording() ? "Stop Recording" : "Record", NULL, 0, T_RECORD},
				{"Fast Loading", NULL, check(setting_on("fastload", TRUE)), T_FAST},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"A tape opened from Open a File loads", NULL, OSD_ITEM_LABEL, -1},
				{"itself. One inserted here waits for", NULL, OSD_ITEM_LABEL, -1},
				{"LOAD \"\" (J, then Ctrl+P twice) and", NULL, OSD_ITEM_LABEL, -1},
				{"Play. Record is for programs that SAVE", NULL, OSD_ITEM_LABEL, -1},
				{"in a way of their own.", NULL, OSD_ITEM_LABEL, -1},
			};
			int chosen = osd_menu("Tape", items, sizeof items / sizeof items[0], &sel);
			char path[512];
			switch (chosen) {
			case T_INSERT:
				if (browse("Insert a Tape", tape_exts, path, sizeof path)
				    && !bmspectrum_insert_tape(path))
					osd_message("Fuse could not open that tape.", TRUE);
				break;
			case T_PLAY:
				if (playing)
					fuse_host_stop_tape();
				else
					fuse_host_toggle_tape_play();
				break;
			case T_REWIND:
				fuse_host_rewind_tape();
				break;
			case T_RECORD:
				if (bmspectrum_tape_recording())
					bmspectrum_stop_recording();
				else if (bmspectrum_start_recording())
					return TRUE;
				else
					osd_message("Fuse can't record now.", TRUE);
				break;
			case T_EJECT:
				bmspectrum_eject_tape();
				break;
			case T_FAST:
				save_setting("fastload", setting_on("fastload", TRUE) ? "0" : "1");
				bmspectrum_apply_settings();
				break;
			default:
				return FALSE;
			}
		}
	}
}

/* ---- Cartridges --------------------------------------------------------------- */

static const struct {
	fuse_cartridge_slot slot;
	const char *name;
} cartridge_slots[BMSPECTRUM_MEDIA_CARTRIDGES] = {
	{FUSE_CARTRIDGE_INTERFACE2, "Interface 2"},
	{FUSE_CARTRIDGE_TIMEX_DOCK, "Timex dock"},
};

/* TRUE if there is a cartridge in slot N (from 0), and its file in PATH: ""
   for one that a snapshot brought. */
static int cartridge_in(int n, char *path, size_t size)
{
	fuse_cartridge_info *info = NULL;
	int loaded = FALSE;
	path[0] = '\0';
	if (fuse_host_copy_cartridge_info(cartridge_slots[n].slot, &info) == FUSE_HOST_OPERATION_OK
	    && info != NULL && info->loaded) {
		loaded = TRUE;
		snprintf(path, size, "%s", info->filename != NULL ? info->filename : "");
	}
	fuse_cartridge_info_free(info);
	return loaded;
}

int bmspectrum_eject_cartridge(int n)
{
	char path[8];
	if (n < 0 || n >= BMSPECTRUM_MEDIA_CARTRIDGES || !cartridge_in(n, path, sizeof path))
		return FALSE;
	/* The Spectrum is reset: what programs wrote is saved first. */
	bmspectrum_save_disks();
	bmspectrum_stop_recording();
	return fuse_host_eject_cartridge(cartridge_slots[n].slot) == FUSE_HOST_OPERATION_OK;
}

/* TRUE if it was taken out: the menu closes, for the Spectrum to start. */
static int eject_cartridge(int n)
{
	if (!osd_confirm("Eject Cartridge", "Take it out? The Spectrum is reset."))
		return FALSE;
	if (bmspectrum_eject_cartridge(n))
		return TRUE;
	osd_message("Fuse could not eject the cartridge.", TRUE);
	return FALSE;
}

/* ---- Machine ----------------------------------------------------------------- */

/* The machines, by Fuse's ids, and the ROM files each needs. */
static const struct {
	const char *id, *name, *roms;
} machines[] = {
	{"16", "Spectrum 16K", "48.rom"},
	{"48", "Spectrum 48K", "48.rom"},
	{"48_ntsc", "Spectrum 48K (NTSC)", "48.rom"},
	{"128", "Spectrum 128K", "128-0.rom 128-1.rom"},
	{"plus2", "Spectrum +2", "plus2-0.rom plus2-1.rom"},
	{"plus2a", "Spectrum +2A", "plus3-0.rom plus3-1.rom plus3-2.rom plus3-3.rom"},
	{"plus3", "Spectrum +3", "plus3-0.rom plus3-1.rom plus3-2.rom plus3-3.rom"},
	{"plus3e", "Spectrum +3e", "plus3e-0.rom plus3e-1.rom plus3e-2.rom plus3e-3.rom"},
	{"se", "Spectrum SE", "se-0.rom se-1.rom"},
	{"2048", "Timex TC2048", "tc2048.rom"},
	{"2068", "Timex TC2068", "tc2068-0.rom tc2068-1.rom"},
	{"ts2068", "Timex TS2068", "tc2068-0.rom tc2068-1.rom"},
	{"pentagon", "Pentagon 128K", "128p-0.rom 128p-1.rom trdos.rom"},
	{"pentagon512", "Pentagon 512K", "128p-0.rom 128p-1.rom trdos.rom gluck.rom"},
	{"pentagon1024", "Pentagon 1024K", "128p-0.rom 128p-1.rom trdos.rom gluck.rom"},
	{"scorpion", "Scorpion ZS 256", "256s-0.rom 256s-1.rom 256s-2.rom 256s-3.rom"},
};
#define NUM_MACHINES ((int) (sizeof machines / sizeof machines[0]))

int bmspectrum_roms_present(const char *roms, char *missing, size_t size)
{
	char list[128], *name, *save = NULL;
	missing[0] = '\0';
	snprintf(list, sizeof list, "%s", roms);
	for (name = strtok_r(list, " ", &save); name != NULL; name = strtok_r(NULL, " ", &save)) {
		char path[512], file[300];
		FILE *f;
		snprintf(file, sizeof file, "roms/%s", name);
		bmspectrum_sd_path(path, sizeof path, file);
		f = fopen(path, "rb");
		if (f != NULL) {
			fclose(f);
			continue;
		}
		snprintf(missing + strlen(missing), size - strlen(missing), "%s%s",
		         missing[0] ? ", " : "", name);
	}
	return missing[0] == '\0';
}

const char *bmspectrum_machine_name(const char *id)
{
	int i;
	for (i = 0; i < NUM_MACHINES; i++)
		if (strcmp(id, machines[i].id) == 0)
			return machines[i].name;
	return id;
}

static int machine_roms(int i, char *missing, size_t size)
{
	return bmspectrum_roms_present(machines[i].roms, missing, size);
}

int bmspectrum_machine_roms(const char *id, char *missing, size_t size)
{
	int i;
	for (i = 0; i < NUM_MACHINES; i++)
		if (strcmp(id, machines[i].id) == 0)
			return machine_roms(i, missing, size);
	snprintf(missing, size, "?");
	return FALSE;
}

/* The machine running, which isn't always the one set: one without its ROMs
   starts as a 48K, and a snapshot brings its own. */
static int current_machine(void)
{
	const char *id = bmspectrum_ui_machine_id();
	int i;
	for (i = 0; i < NUM_MACHINES; i++)
		if (strcmp(id, machines[i].id) == 0)
			return i;
	return 1;
}

static const char *machine_name(void)
{
	return machines[current_machine()].name;
}

/* TRUE if every ROM in LIST is there; if not, says which aren't. */
static int check_roms(const char *list)
{
	char missing[160], text[320];
	if (list == NULL || bmspectrum_roms_present(list, missing, sizeof missing))
		return TRUE;
	snprintf(text, sizeof text, "ROMs not found: %s\n\n"
	         "Copy them into the roms folder on the SD card (see ROMS.txt "
	         "there).", missing);
	osd_message(text, TRUE);
	return FALSE;
}

/* Returns TRUE if the machine changed (the menu then closes). */
static int machine_menu(void)
{
	static char names[NUM_MACHINES][40];
	const char *choices[NUM_MACHINES + 1];
	char missing[160];
	int i, chosen;
	for (i = 0; i < NUM_MACHINES; i++) {
		snprintf(names[i], sizeof names[i], "%s%s", machines[i].name,
		         machine_roms(i, missing, sizeof missing) ? "" : " (no ROMs)");
		choices[i] = names[i];
	}
	choices[NUM_MACHINES] = NULL;
	chosen = osd_choose("Machine", choices, current_machine());
	if (chosen < 0)
		return FALSE;
	if (chosen == current_machine()) {
		if (strcmp(host_option("machine", "48"), machines[chosen].id) != 0)
			save_setting("machine", machines[chosen].id);
		return FALSE;
	}
	if (!check_roms(machines[chosen].roms))
		return FALSE;
	bmspectrum_save_disks();
	bmspectrum_stop_recording();
	if (fuse_host_select_machine(machines[chosen].id) != FUSE_HOST_OPERATION_OK) {
		/* Fuse can't go on after a failed change: start again. */
		save_setting("machine", machines[chosen].id);
		osd_message("Fuse could not change machine; BMSpectrum restarts.", TRUE);
		power(0);
		return TRUE;
	}
	save_setting("machine", machines[chosen].id);
	bmspectrum_apply_peripherals();       /* some are for some machines only */
	return TRUE;
}

/* ---- Joysticks ---------------------------------------------------------------- */

static const char *pad_name(int n)
{
	static char text[2][32];
	int pad = bmspectrum_joystick_pad(n);
	if (pad < 0)
		return "None";
	snprintf(text[n], sizeof text[n], "Gamepad %d%s", pad + 1,
	         host_pad_state(pad) < 0 ? " (none)" : "");
	return text[n];
}

static void choose_pad(int n)
{
	static const char *const choices[] = {
		"Automatic", "Gamepad 1", "Gamepad 2", "Gamepad 3", "Gamepad 4", "None", NULL
	};
	static const char *const keys[] = {"joy1_pad", "joy2_pad"};
	int current = host_option_int(keys[n], 0), i;
	if (current < 0 || current > HOST_PADS)
		current = 5;
	i = osd_choose(n == 0 ? "Joystick 1: Gamepad" : "Joystick 2: Gamepad", choices, current);
	if (i < 0)
		return;
	save_setting_int(keys[n], i == 5 ? -1 : i);
	bmspectrum_joystick_settings_changed();
}

static void choose_interface(int n)
{
	const char *const *names = bmspectrum_joystick_type_names();
	int i = osd_choose(n == 0 ? "Joystick 1" : "Joystick 2", names,
	                   bmspectrum_joystick_type(n));
	if (i < 0)
		return;
	save_setting(n == 0 ? "joy1" : "joy2", bmspectrum_joystick_type_id(i));
	bmspectrum_apply_settings();
}

static void joysticks_menu(void)
{
	enum { J_TYPE1, J_PAD1, J_TYPE2, J_PAD2 };
	int sel = 0;
	for (;;) {
		const char *const *names = bmspectrum_joystick_type_names();
		struct osd_item items[] = {
			{"Joystick 1", names[bmspectrum_joystick_type(0)], OSD_ITEM_SUBMENU, J_TYPE1},
			{"  Read From", pad_name(0), OSD_ITEM_SUBMENU, J_PAD1},
			{"Joystick 2", names[bmspectrum_joystick_type(1)], OSD_ITEM_SUBMENU, J_TYPE2},
			{"  Read From", pad_name(1), OSD_ITEM_SUBMENU, J_PAD2},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Each joystick is a gamepad's D-pad or", NULL, OSD_ITEM_LABEL, -1},
			{"stick, A or B to fire, and the GPIO", NULL, OSD_ITEM_LABEL, -1},
			{"joystick wired for it. A game's", NULL, OSD_ITEM_LABEL, -1},
			{"controls menu says which interface", NULL, OSD_ITEM_LABEL, -1},
			{"it wants: Kempston is the commonest.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen = osd_menu("Joysticks", items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case J_TYPE1: choose_interface(0); break;
		case J_PAD1: choose_pad(0); break;
		case J_TYPE2: choose_interface(1); break;
		case J_PAD2: choose_pad(1); break;
		default: return;
		}
	}
}

/* ---- Peripherals ---------------------------------------------------------- */

static const char *const periph_options[] = {"disk_interface", "hard_disk", "sound_box"};
static const char *const periph_ids[PERIPH_GROUPS][9] = {
	{"none", "plusd", "disciple", "beta128", "opus", "didaktik80"},
	{"none", "simpleide", "divide", "divmmc", "zxmmc", "zxcf", "zxatasp", "nemoide"},
	{"none", "melodik", "fuller", "specdrum", "uspeech"},
};

static void choose_interface_of(int group, const char *title)
{
	static char names[9][40];
	const char *choices[10];
	char missing[160];
	int now = bmspectrum_periph_choice(group), i, n;
	for (n = 0; bmspectrum_periph_name(group, n) != NULL; n++) {
		const char *roms = bmspectrum_periph_roms(group, n);
		snprintf(names[n], sizeof names[n], "%s%s", bmspectrum_periph_name(group, n),
		         roms == NULL || bmspectrum_roms_present(roms, missing, sizeof missing)
		         ? "" : " (no ROM)");
		choices[n] = names[n];
	}
	choices[n] = NULL;
	i = osd_choose(title, choices, now);
	if (i < 0 || !check_roms(bmspectrum_periph_roms(group, i)))
		return;
	bmspectrum_save_disks();
	if (group == PERIPH_HARD_DISK && i != now)
		bmspectrum_eject_hard_disk();
	bmspectrum_periph_chosen(group, -1);
	save_setting(periph_options[group], periph_ids[group][i]);
	bmspectrum_apply_peripherals();
	if (!bmspectrum_periph_fitted(group))
		osd_message("This machine can't have that one. It is fitted when you "
		            "choose a machine that can.", TRUE);
}

static void switch_periph(int which, const char *option)
{
	int on = !bmspectrum_periph_on(which);
	if (on && which == PERIPH_INTERFACE1 && !check_roms(INTERFACE1_ROM))
		return;
	if (on && which == PERIPH_MULTIFACE && !check_roms(bmspectrum_multiface_rom()))
		return;
	bmspectrum_save_disks();
	bmspectrum_periph_chosen(-1, which);
	save_setting(option, on ? "1" : "0");
	bmspectrum_apply_peripherals();
	if (on && ((which == PERIPH_INTERFACE1 && !bmspectrum_interface1_fitted())
	           || (which == PERIPH_MULTIFACE && !bmspectrum_multiface_fitted())))
		osd_message("This machine can't have that. It is fitted when you "
		            "choose a machine that can.", TRUE);
}

static void microdrive_menu(int n)
{
	static const char *const exts[] = {"mdr", NULL};
	static const char *const choices[] = {
		"Insert a Cartridge", "New Cartridge", "Eject", NULL
	};
	char path[512];
	switch (osd_choose(n == 0 ? "Microdrive 1" : "Microdrive 2", choices, 0)) {
	case 0:
		if (browse("Insert a Cartridge", exts, path, sizeof path)
		    && !bmspectrum_insert_microdrive(n, path))
			osd_message("Fuse could not open that cartridge.", TRUE);
		break;
	case 1:
		if (bmspectrum_new_microdrive(n)) {
			char text[64];
			snprintf(text, sizeof text, "A new cartridge. Format it with\n"
			         "FORMAT \"m\";%d;\"name\"", n + 1);
			osd_message(text, TRUE);
		} else
			osd_message("It could not be made. Is the SD card full?", TRUE);
		break;
	case 2:
		bmspectrum_eject_microdrive(n);
		break;
	default:
		break;
	}
}

int bmspectrum_choose_hard_disk(const char *path)
{
	bmspectrum_eject_hard_disk();
	save_setting("hard_disk_image", path);
	return bmspectrum_attach_hard_disk();
}

void bmspectrum_forget_hard_disk(void)
{
	bmspectrum_eject_hard_disk();
	save_setting("hard_disk_image", "");
}

static void hard_disk_menu(void)
{
	static const char *const exts[] = {"hdf", NULL};
	static const char *const choices[] = {"Choose an Image", "Eject", NULL};
	char path[512];
	switch (osd_choose("Hard Disk Image", choices, 0)) {
	case 0:
		if (browse("Hard Disk Image", exts, path, sizeof path)
		    && !bmspectrum_choose_hard_disk(path))
			osd_message("Fuse could not open that image.", TRUE);
		break;
	case 1:
		bmspectrum_forget_hard_disk();
		break;
	default:
		break;
	}
}

static void choose_mouse_speed(void)
{
	static const char *const choices[] = {"25%", "50%", "100%", "200%", NULL};
	static const int speeds[] = {25, 50, 100, 200};
	int now = host_option_int("mouse_speed", 100), current = 2, i;
	for (i = 0; i < 4; i++)
		if (speeds[i] == now)
			current = i;
	i = osd_choose("Mouse Speed", choices, current);
	if (i >= 0)
		save_setting_int("mouse_speed", speeds[i]);
}

/* TRUE if a button was pressed: the menu closes, for the interface's own
   menu. */
static int peripherals_menu(void)
{
	enum { P_DISK, P_IF1, P_MDR1, P_MDR2, P_HARD, P_IMAGE, P_MULTIFACE, P_BUTTON, P_MOUSE,
	       P_SWAP, P_SPEED, P_PRINTER, P_SOUND };
	int sel = 0;
	for (;;) {
		const char *button = bmspectrum_button_name();
		const char *mdr1 = bmspectrum_microdrive_file(0), *mdr2 = bmspectrum_microdrive_file(1);
		int mouse = bmspectrum_periph_on(PERIPH_MOUSE);
		char value[PERIPH_GROUPS][48], speed[12];
		/* A copy: the web UI can change it while the menu is open. */
		char image[512];
		int n_items, k, n, g;
		for (g = 0; g < PERIPH_GROUPS; g++)
			snprintf(value[g], sizeof value[g], "%s%s",
			         bmspectrum_periph_name(g, bmspectrum_periph_choice(g)),
			         bmspectrum_periph_fitted(g) ? "" : " (off)");
		snprintf(image, sizeof image, "%s", host_option("hard_disk_image", ""));
		snprintf(speed, sizeof speed, "%d%%", host_option_int("mouse_speed", 100));
		struct osd_item items[] = {
			{"Disk", value[PERIPH_DISK], OSD_ITEM_SUBMENU, P_DISK},
			{"Interface 1", NULL, check(bmspectrum_periph_on(PERIPH_INTERFACE1)), P_IF1},
			{"  Microdrive 1", mdr1 ? base_name(mdr1) : "empty", OSD_ITEM_SUBMENU, P_MDR1},
			{"  Microdrive 2", mdr2 ? base_name(mdr2) : "empty", OSD_ITEM_SUBMENU, P_MDR2},
			{"Hard Disk", value[PERIPH_HARD_DISK], OSD_ITEM_SUBMENU, P_HARD},
			{"  Image", image[0] ? base_name(image) : "none", OSD_ITEM_SUBMENU, P_IMAGE},
			{"Multiface", NULL, check(bmspectrum_periph_on(PERIPH_MULTIFACE)), P_MULTIFACE},
			{button, NULL, 0, P_BUTTON},
			{"Kempston Mouse", NULL, check(mouse), P_MOUSE},
			{"  Swap Its Buttons", NULL, check(bmspectrum_periph_on(PERIPH_MOUSE_SWAP)), P_SWAP},
			{"  Speed", speed, OSD_ITEM_SUBMENU, P_SPEED},
			{"Printer", NULL, check(bmspectrum_periph_on(PERIPH_PRINTER)), P_PRINTER},
			{"Sound", value[PERIPH_SOUND], OSD_ITEM_SUBMENU, P_SOUND},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Changing these resets the Spectrum,", NULL, OSD_ITEM_LABEL, -1},
			{"but for the mouse and printer. What is", NULL, OSD_ITEM_LABEL, -1},
			{"printed goes to the printer folder.", NULL, OSD_ITEM_LABEL, -1},
		};
		n_items = sizeof items / sizeof items[0];
		for (k = n = 0; k < n_items; k++) {
			int id = items[k].id;
			if (((id == P_MDR1 || id == P_MDR2) && !bmspectrum_interface1_fitted())
			    || (id == P_IMAGE && bmspectrum_periph_choice(PERIPH_HARD_DISK) == 0)
			    || (id == P_BUTTON && button == NULL)
			    || ((id == P_SWAP || id == P_SPEED) && !mouse))
				continue;
			items[n++] = items[k];
		}
		switch (osd_menu("Peripherals", items, n, &sel)) {
		case P_DISK: choose_interface_of(PERIPH_DISK, "Disk Interface"); break;
		case P_IF1: switch_periph(PERIPH_INTERFACE1, "interface1"); break;
		case P_MDR1: microdrive_menu(0); break;
		case P_MDR2: microdrive_menu(1); break;
		case P_HARD: choose_interface_of(PERIPH_HARD_DISK, "Hard Disk Interface"); break;
		case P_IMAGE: hard_disk_menu(); break;
		case P_MULTIFACE: switch_periph(PERIPH_MULTIFACE, "multiface"); break;
		case P_BUTTON: bmspectrum_press_button(); return TRUE;
		case P_MOUSE: switch_periph(PERIPH_MOUSE, "mouse"); break;
		case P_SWAP: switch_periph(PERIPH_MOUSE_SWAP, "mouse_swap"); break;
		case P_SPEED: choose_mouse_speed(); break;
		case P_PRINTER: switch_periph(PERIPH_PRINTER, "printer"); break;
		case P_SOUND: choose_interface_of(PERIPH_SOUND, "Sound Interface"); break;
		default: return FALSE;
		}
	}
}

/* ---- For the web UI -------------------------------------------------------- */

static void copy_name(char *dst, size_t size, const char *src)
{
	snprintf(dst, size, "%s", src != NULL ? src : "");
}

/* What is in the machine: the drives it has now, and what is in them. */
void bmspectrum_media_read(struct bmspectrum_media *media)
{
	int controller, slot, i;
	memset(media, 0, sizeof *media);
	for (controller = FUSE_DISK_CONTROLLER_PLUS3; controller <= FUSE_DISK_CONTROLLER_DIDAKTIK;
	     controller++)
		for (slot = 0; slot < BMSPECTRUM_MEDIA_SLOTS; slot++) {
			fuse_disk_drive_info *info = NULL;
			if (fuse_host_copy_disk_drive_info(controller, slot, &info)
			    == FUSE_HOST_OPERATION_OK && info != NULL
			    && info->available && info->enabled
			    && media->drives < BMSPECTRUM_MEDIA_DRIVES) {
				struct bmspectrum_media_drive *d = &media->drive[media->drives++];
				size_t length;
				d->unit = controller * BMSPECTRUM_MEDIA_SLOTS + slot;
				copy_name(d->name, sizeof d->name, info->name);
				length = strlen(d->name);
				if (length > 0 && d->name[length - 1] == ':')
					d->name[length - 1] = '\0';
				d->loaded = info->loaded;
				copy_name(d->path, sizeof d->path, info->filename);
			}
			fuse_disk_drive_info_free(info);
		}
	if (bmspectrum_interface1_fitted())
		media->microdrives = BMSPECTRUM_MEDIA_MICRODRIVES;
	for (i = 0; i < media->microdrives; i++)
		copy_name(media->microdrive[i], sizeof media->microdrive[i],
		          bmspectrum_microdrive_file(i));
	media->tape_present = bmspectrum_tape_present();
	if (media->tape_present)
		copy_name(media->tape, sizeof media->tape, tape_name);
	for (i = 0; i < BMSPECTRUM_MEDIA_CARTRIDGES; i++) {
		struct bmspectrum_media_cartridge *c = &media->cartridge[i];
		c->loaded = cartridge_in(i, c->path, sizeof c->path);
		copy_name(c->name, sizeof c->name, cartridge_slots[i].name);
	}
	if (bmspectrum_hard_disk_file(media->hard_disk, sizeof media->hard_disk))
		copy_name(media->hard_disk_interface, sizeof media->hard_disk_interface,
		          bmspectrum_periph_name(PERIPH_HARD_DISK,
		                                 bmspectrum_periph_choice(PERIPH_HARD_DISK)));
}

/* ---- Video -------------------------------------------------------------- */

static const char *vsync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		return "On";
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		return "Off";
	if (bmspectrum_vsync_locked() && bmspectrum_overloaded())
		return "Auto (Pi too slow)";
	return bmspectrum_vsync_locked() ? "Auto (locked)" : "Auto (timer)";
}

/* The picture's height as a percentage of the screen's (the scale option):
   less for a TV that cuts off the edges (overscan). */
static int screen_size(void)
{
	double scale = host_option_double("scale", 1.0);
	if (scale <= 0.1 || scale > 1.0)
		scale = 1.0;
	return (int) (scale * 100.0 + 0.5);
}

static void choose_screen_size(void)
{
	static const char *const choices[] = {
		"100%: fill the screen", "95%", "90%", "85%", "80%", NULL
	};
	static const int sizes[] = {100, 95, 90, 85, 80};
	int size = screen_size(), current = 0, k, i;
	char text[16];
	for (k = 1; k < 5; k++)
		if (abs(sizes[k] - size) < abs(sizes[current] - size))
			current = k;
	i = osd_choose("Screen Size", choices, current);
	if (i < 0)
		return;
	snprintf(text, sizeof text, "%d.%02d", sizes[i] / 100, sizes[i] % 100);
	save_setting("scale", text);
	bmspectrum_video_settings_changed();
}

/* 50 or 60 Hz, on a Pi Zero, 2 or 3 (see hdmimode.c). */
static void choose_hdmi_rate(void)
{
	static const char *const rates[] = {"50 Hz: smooth scrolling", "60 Hz: for any display", NULL};
	int now = bmspectrum_hdmi_rate(), i;
	if (now == 0) {
		osd_message("config.txt has an hdmi_mode of its own. Change it there.", TRUE);
		return;
	}
	i = osd_choose("Refresh Rate", rates, now == 50 ? 0 : 1);
	if (i < 0 || (i == 0) == (now == 50))
		return;
	if (i == 0 && host_display_50hz() == HOST_50HZ_NO
	    && !osd_confirm("Refresh Rate", "The display doesn't list 50 Hz. Try?"))
		return;
	if (!osd_confirm("Refresh Rate", "This restarts BMSpectrum. Go on?"))
		return;
	if (bmspectrum_set_hdmi_rate(i == 0 ? 50 : 60))
		power(0);
	else
		osd_message("config.txt could not be changed.", TRUE);
}

static void video_menu(void)
{
	enum { V_SIZE, V_ROTATE, V_VSYNC, V_RATE, V_RESOLUTION, V_SHADER,
	       V_CURVATURE, V_SMOOTH };
	static const char *const rotations[] = {
		"Normal", "90: a quarter turn right", "180: upside down",
		"270: a quarter turn left", NULL
	};
	static const char *const rotation_values[] = {"Normal", "90", "180", "270"};
	/* The Pi 5 only: its firmware ignores hdmi_mode (from BMA800XL). */
	static const char *const resolutions[] = {"auto", "1920x1080", "1280x720", NULL};
	static const char *const resolution_names[] = {"Auto", "1920x1080", "1280x720", NULL};
	int sel = 0;
	for (;;) {
		const char *res = host_option("resolution", "auto");
		int res_index = 0, n_items, k, n, rate = 0;
		char size_text[8];
		snprintf(size_text, sizeof size_text, "%d%%", screen_size());
		if (host_display_50hz() != HOST_50HZ_NOT_HERE)
			rate = bmspectrum_hdmi_rate();
		for (k = 0; resolutions[k] != NULL; k++)
			if (strcmp(res, resolutions[k]) == 0)
				res_index = k;
		struct osd_item items[] = {
			{"Screen Size", size_text, OSD_ITEM_SUBMENU, V_SIZE},
			{"Rotation", rotation_values[bmspectrum_rotation() / 90], OSD_ITEM_SUBMENU, V_ROTATE},
			{"Frame Lock", vsync_mode(), OSD_ITEM_SUBMENU, V_VSYNC},
			{"Refresh Rate (reboot)", rate == 50 ? "50 Hz" : rate == 60 ? "60 Hz" : "config.txt",
			 OSD_ITEM_SUBMENU, V_RATE},
			{"Resolution", resolution_names[res_index], OSD_ITEM_SUBMENU, V_RESOLUTION},
			{"CRT Effect (reboot)", NULL, check(setting_on("crt_shader", FALSE)), V_SHADER},
			{"CRT Curvature (reboot)", NULL, check(setting_on("crt_curvature", FALSE)), V_CURVATURE},
			{"Smooth Scaling (reboot)", NULL, check(setting_on("smooth", FALSE)), V_SMOOTH},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"If your TV cuts off the edges, make", NULL, OSD_ITEM_LABEL, -1},
			{"the Screen Size smaller.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, i;
		n_items = sizeof(items) / sizeof(items[0]);
		/* Refresh Rate is for the Pi Zero, 2 and 3, Resolution for the Pi 5
		   (with video_driver=kms). */
		for (k = n = 0; k < n_items; k++)
			if (!(items[k].id == V_RATE && host_display_50hz() == HOST_50HZ_NOT_HERE)
			    && !(items[k].id == V_RESOLUTION && !host_display_resolution_choice()))
				items[n++] = items[k];
		n_items = n;
		chosen = osd_menu("Video", items, n_items, &sel);
		switch (chosen) {
		case V_SIZE:
			choose_screen_size();
			break;
		case V_ROTATE:
			/* For a game drawn on its side, for a monitor turned on its
			   side (an arcade game's, say). */
			i = osd_choose("Rotation", rotations, bmspectrum_rotation() / 90);
			if (i >= 0 && i * 90 != bmspectrum_rotation()) {
				save_setting_int("rotate", i * 90);
				if (!bmspectrum_set_rotation(i * 90)) {
					reboot_needed = TRUE;
					osd_message("Turning the picture on its side, or back, "
					            "takes a reboot.", TRUE);
				}
			}
			break;
		case V_RATE:
			choose_hdmi_rate();
			if (osd_closing() || bmspectrum_pending_requests())
				return;
			break;
		case V_RESOLUTION:
			i = osd_choose("Resolution", resolution_names, res_index);
			if (i >= 0 && i != res_index) {
				save_setting("resolution", resolutions[i]);
				bmspectrum_display_mode_changed();
			}
			break;
		case V_CURVATURE:
			save_setting("crt_curvature", setting_on("crt_curvature", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_VSYNC: {
			static const char *const choices[] = {
				"Automatic", "On: follow the display", "Off: keep exact time", NULL
			};
			static const char *const values[] = {"auto", "on", "off"};
			const char *mode = host_option("vsync", "auto");
			int current = strcmp(mode, "on") == 0 ? 1 : strcmp(mode, "off") == 0 ? 2 : 0;
			i = osd_choose("Frame Lock", choices, current);
			if (i >= 0) {
				save_setting("vsync", values[i]);
				bmspectrum_video_settings_changed();
			}
			break;
		}
		case V_SHADER:
			save_setting("crt_shader", setting_on("crt_shader", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_SMOOTH:
			save_setting("smooth", setting_on("smooth", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		default:
			return;
		}
	}
}

/* ---- Sound ---------------------------------------------------------------- */

static void sound_menu(void)
{
	enum { S_VOLUME, S_OUTPUT };
	static const char *const outputs[] = {"auto", "hdmi", "analog"};
	static const char *const output_names[] = {"Automatic", "HDMI", "Headphone jack", NULL};
	int sel = 0;
	for (;;) {
		char volume[16];
		const char *out = host_option("audio_out", "auto");
		int out_index = strcmp(out, "hdmi") == 0 ? 1
		                : strcmp(out, "analog") == 0 || strcmp(out, "headphones") == 0 ? 2 : 0;
		struct osd_item items[] = {
			{"Volume", volume, OSD_ITEM_SUBMENU, S_VOLUME},
			{"Output (reboot)", output_names[out_index], OSD_ITEM_SUBMENU, S_OUTPUT},
		};
		int chosen, i;
		snprintf(volume, sizeof(volume), "%d%%", host_option_int("volume", 70));
		chosen = osd_menu("Sound", items, 2, &sel);
		switch (chosen) {
		case S_VOLUME: {
			static const char *const levels[] = {
				"0%", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%",
				"90%", "100%", NULL
			};
			i = osd_choose("Volume", levels, (host_option_int("volume", 70) + 5) / 10);
			if (i >= 0) {
				save_setting_int("volume", i * 10);
				bmspectrum_sound_settings_changed();
			}
			break;
		}
		case S_OUTPUT:
			i = osd_choose("Sound Output", output_names, out_index);
			if (i >= 0 && i != out_index) {
				save_setting("audio_out", outputs[i]);
				reboot_needed = TRUE;
			}
			break;
		default:
			return;
		}
	}
}

/* ---- Network --------------------------------------------------------------- */

/* The time zones offered: every whole hour from UTC-12 to UTC+14, and the
   zones a half or three quarters of an hour off (Newfoundland, India,
   Nepal, Myanmar, central Australia, the Chatham Islands...), in minutes
   east of UTC (the timezone option). */
static const int time_zones[] = {
	-720, -660, -600, -570, -540, -480, -420, -360, -300, -240, -210, -180,
	-120, -60, 0, 60, 120, 180, 210, 240, 270, 300, 330, 345, 360, 390, 420,
	480, 525, 540, 570, 600, 630, 660, 720, 765, 780, 840,
};
#define TIME_ZONES ((int) (sizeof time_zones / sizeof time_zones[0]))

/* "UTC", "UTC+10" or "UTC+5:30". */
static void time_zone_name(char *text, size_t size, int minutes)
{
	int a = minutes < 0 ? -minutes : minutes;
	if (minutes == 0)
		snprintf(text, size, "UTC");
	else if (a % 60 == 0)
		snprintf(text, size, "UTC%c%d", minutes < 0 ? '-' : '+', a / 60);
	else
		snprintf(text, size, "UTC%c%d:%02d", minutes < 0 ? '-' : '+', a / 60, a % 60);
}

/* The Wi-Fi network: its name, and its password (8 to 63 characters,
   written in quotes) or a key worked out from it (64 hex digits, written
   as they are: wifi_psk_raw), as wpa_supplicant.conf has them. */
static char wifi_ssid[33], wifi_psk[65], wifi_country[3];
static int wifi_psk_raw;

static void wpa_path(char *path, size_t size)
{
	const char *root = bmspectrum_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/", WPA_CONFIG);
}

/* A value from wpa_supplicant.conf: in quotes up to the last one on the
   line, as wpa_supplicant reads it (so a password may have a " in it), or
   up to the end of the line. Returns whether it was in quotes. */
static int copy_quoted(char *dst, size_t size, const char *src)
{
	const char *end = src + strcspn(src, "\r\n");
	int quoted = FALSE;
	if (*src == '"') {
		const char *last;
		src++;
		for (last = end; last > src && last[-1] != '"'; last--)
			;
		if (last > src) {
			end = last - 1;
			quoted = TRUE;
		}
	} else {
		while (end > src && (end[-1] == ' ' || end[-1] == '\t'))
			end--;
	}
	if ((size_t) (end - src) >= size)
		end = src + size - 1;
	memcpy(dst, src, end - src);
	dst[end - src] = '\0';
	return quoted;
}

static void read_wifi_config(void)
{
	char path[256], line[160];
	FILE *f;
	wifi_ssid[0] = wifi_psk[0] = '\0';
	wifi_psk_raw = FALSE;
	strcpy(wifi_country, "US");
	wpa_path(path, sizeof(path));
	f = fopen(path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f) != NULL) {
		char *p = line + strspn(line, " \t");
		if (strncmp(p, "country=", 8) == 0)
			copy_quoted(wifi_country, sizeof(wifi_country), p + 8);
		else if (strncmp(p, "ssid=", 5) == 0 && wifi_ssid[0] == '\0')
			copy_quoted(wifi_ssid, sizeof(wifi_ssid), p + 5);
		else if (strncmp(p, "psk=", 4) == 0 && wifi_psk[0] == '\0')
			wifi_psk_raw = !copy_quoted(wifi_psk, sizeof(wifi_psk), p + 4);
	}
	fclose(f);
}

static int write_wifi_config(void)
{
	char path[256];
	FILE *f;
	wpa_path(path, sizeof(path));
	f = fopen(path, "w");
	if (f == NULL)
		return FALSE;
	fprintf(f, "country=%s\n\nnetwork={\n\tssid=\"%s\"\n", wifi_country, wifi_ssid);
	if (wifi_psk[0] != '\0' && wifi_psk_raw)
		fprintf(f, "\tpsk=%s\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else if (wifi_psk[0] != '\0')
		fprintf(f, "\tpsk=\"%s\"\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else
		fprintf(f, "\tkey_mgmt=NONE\n");
	fprintf(f, "}\n");
	return fclose(f) == 0;
}

static void edit_wifi(const char *title, char *value, size_t size, int secret)
{
	char text[64];
	snprintf(text, sizeof(text), "%s", value);
	if (osd_edit(title, text, size < sizeof(text) ? size : sizeof(text), secret)) {
		snprintf(value, size, "%s", text);
		if (value == wifi_psk)
			wifi_psk_raw = FALSE;     /* typed: a password */
		if (write_wifi_config())
			reboot_needed = TRUE;
		else
			osd_message("Cannot write " WPA_CONFIG, TRUE);
	}
}

static int compare_signal(const void *a, const void *b)
{
	return ((const struct host_wifi_ap *) b)->signal - ((const struct host_wifi_ap *) a)->signal;
}

/* Returns 1 if a network was chosen, 2 if it also needs a password. */
static int scan_wifi(void)
{
	enum { MAX_APS = 20 };
	static struct host_wifi_ap aps[MAX_APS];
	static char signal[MAX_APS][16];
	struct osd_item items[MAX_APS];
	int n, i, sel = 0, chosen;

	osd_message("Scanning for Wi-Fi networks...", FALSE);
	n = host_wifi_scan(aps, MAX_APS);
	if (n < 0) {
		if (osd_confirm("Wi-Fi is Off", "Switch to Wi-Fi and reboot?")) {
			save_setting("network", "wifi");
			power(0);
		}
		return 0;
	}
	if (n == 0) {
		osd_message("No Wi-Fi networks found.", TRUE);
		return 0;
	}
	qsort(aps, n, sizeof(aps[0]), compare_signal);
	for (i = 0; i < n; i++) {
		snprintf(signal[i], sizeof(signal[i]), "%s%d", aps[i].secure ? "* " : "", aps[i].signal);
		items[i] = (struct osd_item){aps[i].ssid, signal[i], 0, i};
	}
	chosen = osd_menu("Choose a Wi-Fi Network", items, n, &sel);
	if (chosen < 0)
		return 0;
	if (!aps[chosen].secure || strcmp(wifi_ssid, aps[chosen].ssid) != 0) {
		wifi_psk[0] = '\0';
		wifi_psk_raw = FALSE;
	}
	snprintf(wifi_ssid, sizeof(wifi_ssid), "%s", aps[chosen].ssid);
	if (!write_wifi_config()) {
		osd_message("Cannot write " WPA_CONFIG, TRUE);
		return 0;
	}
	save_setting("network", "wifi");
	reboot_needed = TRUE;
	return aps[chosen].secure && wifi_psk[0] == '\0' ? 2 : 1;
}

/* The Network page's status line and clock (from BMA800XL), brought up to
   date once a second while the page is shown. */
static char network_status[64], clock_text[32];
static double next_clock_check;

static void clock_status(char *text, size_t size)
{
	int minute;
	unsigned retry;
	enum host_clock_state state = host_clock_status(&minute, &retry);
	if (minute >= 0)
		snprintf(text, size, "%02d:%02d%s", minute / 60, minute % 60,
		         state == HOST_CLOCK_SYNCING ? " (syncing)" : "");
	else if (state == HOST_CLOCK_OFF)
		snprintf(text, size, "Not set");
	else if (state == HOST_CLOCK_IDLE && retry > 0)
		snprintf(text, size, "Not set (retry in %us)", retry);
	else if (state == HOST_CLOCK_SYNCING)
		snprintf(text, size, "Setting...");
	else
		snprintf(text, size, "Not set (waiting)");
}

static int network_page_changed(void)
{
	char status[sizeof(network_status)], clock[sizeof(clock_text)];
	int changed;
	if (host_time() < next_clock_check)
		return FALSE;
	next_clock_check = host_time() + 1.0;
	host_network_status(status, sizeof(status));
	clock_status(clock, sizeof(clock));
	changed = strcmp(status, network_status) != 0 || strcmp(clock, clock_text) != 0;
	strcpy(network_status, status);
	strcpy(clock_text, clock);
	return changed;
}

static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE,
	       N_SYNC, N_REBOOT };
	static const char *const devices[] = {"off", "ethernet", "wifi", NULL};
	static const char *const device_names[] = {"Off", "Ethernet", "Wi-Fi", NULL};
	int sel = 2;
	for (;;) {
		char tz[16];
		const char *net = host_option("network", "off");
		const char *pin = host_option("webui_pin", "");
		int device = strcmp(net, "ethernet") == 0 ? 1 : strcmp(net, "wifi") == 0 ? 2 : 0;
		int minutes = host_option_int("timezone", 0);
		int chosen, i;

		read_wifi_config();
		next_clock_check = 0;
		network_page_changed();
		time_zone_name(tz, sizeof(tz), minutes);
		{
			struct osd_item items[] = {
				{network_status, NULL, OSD_ITEM_LABEL, -1},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Network", device_names[device], OSD_ITEM_SUBMENU, N_DEVICE},
				{"Scan for Wi-Fi Networks", NULL, OSD_ITEM_SUBMENU, N_SCAN},
				{"Wi-Fi Network", wifi_ssid[0] ? wifi_ssid : "(none)", OSD_ITEM_SUBMENU, N_SSID},
				{"Wi-Fi Password", wifi_psk[0] ? "********" : "(none)", OSD_ITEM_SUBMENU, N_PASSWORD},
				{"Wi-Fi Country", wifi_country, OSD_ITEM_SUBMENU, N_COUNTRY},
				{"Web UI", NULL, check(setting_on("webui", TRUE)), N_WEBUI},
				{"Web UI PIN", pin[0] ? pin : "(none)", OSD_ITEM_SUBMENU, N_PIN},
				{"Time Zone", tz, OSD_ITEM_SUBMENU, N_TIMEZONE},
				{"Clock", clock_text, OSD_ITEM_LABEL, -1},
				{"Sync Time Now", NULL, 0, N_SYNC},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Changes apply after a reboot.", NULL, OSD_ITEM_LABEL, -1},
				{"Reboot Now", NULL, 0, N_REBOOT},
			};
			osd_menu_refresh(network_page_changed);
			chosen = osd_menu("Network", items, sizeof(items) / sizeof(items[0]), &sel);
			osd_menu_refresh(NULL);
		}
		switch (chosen) {
		case N_DEVICE:
			i = osd_choose("Network", device_names, device);
			if (i >= 0 && i != device) {
				save_setting("network", devices[i]);
				reboot_needed = TRUE;
			}
			break;
		case N_SCAN:
			if (scan_wifi() == 2) {
				wifi_psk[0] = '\0';
				edit_wifi("Wi-Fi Password", wifi_psk, sizeof(wifi_psk), TRUE);
			}
			break;
		case N_SSID:
			edit_wifi("Wi-Fi Network Name", wifi_ssid, sizeof(wifi_ssid), FALSE);
			break;
		case N_PASSWORD:
			wifi_psk[0] = '\0';
			edit_wifi("Wi-Fi Password (blank: none)", wifi_psk, sizeof(wifi_psk), TRUE);
			break;
		case N_COUNTRY:
			edit_wifi("Two Letter Country Code", wifi_country, sizeof(wifi_country), FALSE);
			break;
		case N_WEBUI:
			save_setting("webui", setting_on("webui", TRUE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case N_PIN: {
			char text[9];
			snprintf(text, sizeof(text), "%s", pin);
			if (osd_edit("Web UI PIN (blank: none)", text, sizeof(text), FALSE)) {
				save_setting("webui_pin", text);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_TIMEZONE: {
			static char labels[TIME_ZONES][12];
			static const char *zones[TIME_ZONES + 1];
			int z, current = -1, utc = 0;
			for (z = 0; z < TIME_ZONES; z++) {
				time_zone_name(labels[z], sizeof(labels[0]), time_zones[z]);
				zones[z] = labels[z];
				if (time_zones[z] == 0)
					utc = z;
				if (time_zones[z] == minutes)
					current = z;
			}
			if (current < 0)
				current = utc;   /* an offset of its own in cmdline.txt */
			zones[TIME_ZONES] = NULL;
			z = osd_choose("Time Zone", zones, current);
			if (z >= 0 && time_zones[z] != minutes) {
				save_setting_int("timezone", time_zones[z]);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_SYNC:
			if (strcmp(net, "off") == 0)
				osd_message("The network is off.", TRUE);
			else
				host_clock_sync();
			break;
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

/* ---- Information ----------------------------------------------------------- */

static void about(void)
{
	char text[900], status[64];
	const char *missing = bmspectrum_missing_roms();
	int w, h, load_avg, load_max;
	host_display_size(&w, &h);
	bmspectrum_load(&load_avg, &load_max);
	host_network_status(status, sizeof(status));
	snprintf(text, sizeof(text),
	         "BMSpectrum " BMSPECTRUM_VERSION "\n"
	         "Bare metal ZX Spectrum emulator\n"
	         "for the Raspberry Pi.\n\n"
	         "Emulation: Fuse 1.10.2+ by Philip\n"
	         "Kendall and others (GPL 2).\n"
	         "Based on BMCoco, BMA800XL and BMC64.\n\n"
	         "Machine: %s\n"
	         "ROMs: %s\n"
	         "Display: %dx%d %.2f Hz\n"
	         "Machine: %.2f Hz, %s\n"
	         "Load: %d%% of a frame (most %d%%)\n"
	         "Network: %s",
	         bmspectrum_machine_description(), missing ? missing : "OK",
	         w, h, bmspectrum_refresh_rate(), bmspectrum_machine_rate(),
	         !bmspectrum_vsync_locked() ? "timer paced"
	         : bmspectrum_overloaded() ? "Pi too slow: timer paced" : "locked to display",
	         load_avg, load_max, status);
	osd_info("About BMSpectrum", text);
}

static void keys_help(void)
{
	osd_info("Keyboard",
	         "Keys are where the Spectrum's are:\n"
	         "Shift is CAPS SHIFT, Ctrl and Alt are\n"
	         "SYMBOL SHIFT. Backspace deletes, the\n"
	         "arrows move the cursor, Esc is EDIT,\n"
	         "Shift+Space is BREAK, Tab is EXTENDED\n"
	         "MODE; punctuation types what's on the\n"
	         "key.\n\n"
	         "A keyword (48K BASIC) is its key:\n"
	         "LOAD is J, then Ctrl+P for \".\n\n"
	         "F10 Reset, Shift+F10 Hard Reset,\n"
	         "F11 Full Speed, F12 Menu, F9 or Print\n"
	         "Screen a picture of the screen.");
}

static void offer_reboot(void)
{
	if (osd_confirm("Reboot?", "Settings changed that need a reboot. Reboot now?"))
		power(0);
}

/* ---- Main menu ---------------------------------------------------------------- */

void bmspectrum_menu(void)
{
	enum {
		M_OPEN, M_SNAPSHOT, M_TAPE, M_CARTRIDGE, M_MACHINE = M_CARTRIDGE + BMSPECTRUM_MEDIA_CARTRIDGES,
		M_JOYSTICKS, M_PERIPHERALS, M_VIDEO, M_KEYBOARD, M_SOUND, M_NETWORK, M_PROFILES, M_TURBO, M_RESET, M_HARD_RESET, M_ABOUT, M_REBOOT, M_OFF
	};
	static int sel = 2;
	char title[48];

	snprintf(title, sizeof(title), "BMSpectrum %s", BMSPECTRUM_VERSION);
	reboot_needed = FALSE;
	osd_open();
	for (;;) {
		char cart[BMSPECTRUM_MEDIA_CARTRIDGES][512];
		const char *cart_name[BMSPECTRUM_MEDIA_CARTRIDGES];
		int cart_in[BMSPECTRUM_MEDIA_CARTRIDGES], c;
		for (c = 0; c < BMSPECTRUM_MEDIA_CARTRIDGES; c++) {
			cart_in[c] = cartridge_in(c, cart[c], sizeof cart[c]);
			cart_name[c] = cart[c][0] ? base_name(cart[c]) : cartridge_slots[c].name;
		}
		struct osd_item items[] = {
			{bmspectrum_machine_description(), NULL, OSD_ITEM_LABEL, -1},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Open a File", NULL, OSD_ITEM_SUBMENU, M_OPEN},
			{"Save Snapshot", NULL, OSD_ITEM_SUBMENU, M_SNAPSHOT},
			{"Tape", tape_name[0] ? base_name(tape_name) : NULL, OSD_ITEM_SUBMENU, M_TAPE},
			{"Eject Cartridge", cart_name[0], 0, M_CARTRIDGE},
			{"Eject Cartridge", cart_name[1], 0, M_CARTRIDGE + 1},
			{"Machine", machine_name(), OSD_ITEM_SUBMENU, M_MACHINE},
			{"Joysticks", NULL, OSD_ITEM_SUBMENU, M_JOYSTICKS},
			{"Peripherals", NULL, OSD_ITEM_SUBMENU, M_PERIPHERALS},
			{"Video", NULL, OSD_ITEM_SUBMENU, M_VIDEO},
			{"Keyboard", NULL, OSD_ITEM_SUBMENU, M_KEYBOARD},
			{"Sound", NULL, OSD_ITEM_SUBMENU, M_SOUND},
			{"Network", NULL, OSD_ITEM_SUBMENU, M_NETWORK},
			{"Profiles", profiles_running()->name, OSD_ITEM_SUBMENU, M_PROFILES},
			{"Full Speed (F11)", NULL, check(bmspectrum_turbo()), M_TURBO},
			{"Reset (F10)", NULL, 0, M_RESET},
			{"Hard Reset (Shift+F10)", NULL, 0, M_HARD_RESET},
			{"About", NULL, OSD_ITEM_SUBMENU, M_ABOUT},
			{"Reboot", NULL, 0, M_REBOOT},
			{"Shut Down", NULL, 0, M_OFF},
		};
		int n_items = sizeof(items) / sizeof(items[0]), n = 0, k, chosen;
		int leave = FALSE;

		/* Eject only what is in. */
		for (k = 0; k < n_items; k++) {
			int slot = items[k].id - M_CARTRIDGE;
			if (slot < 0 || slot >= BMSPECTRUM_MEDIA_CARTRIDGES || cart_in[slot])
				items[n++] = items[k];
		}
		chosen = osd_menu(title, items, n, &sel);

		switch (chosen) {
		case M_OPEN: leave = open_file(); break;
		case M_SNAPSHOT: leave = save_snapshot(); break;
		case M_TAPE: leave = tape_menu(); break;
		case M_CARTRIDGE: case M_CARTRIDGE + 1:
			leave = eject_cartridge(chosen - M_CARTRIDGE);
			break;
		case M_MACHINE: leave = machine_menu(); break;
		case M_JOYSTICKS: joysticks_menu(); break;
		case M_PERIPHERALS: leave = peripherals_menu(); break;
		case M_VIDEO: video_menu(); break;
		case M_KEYBOARD: keys_help(); break;
		case M_SOUND: sound_menu(); break;
		case M_NETWORK: network_menu(); break;
		case M_PROFILES: bmspectrum_profiles_menu(); break;
		case M_TURBO: bmspectrum_set_turbo(!bmspectrum_turbo()); break;
		case M_RESET: bmspectrum_reset(FALSE); leave = TRUE; break;
		case M_HARD_RESET: bmspectrum_reset(TRUE); leave = TRUE; break;
		case M_ABOUT: about(); break;
		case M_REBOOT:
			if (osd_confirm("Reboot", "Reboot BMSpectrum?"))
				power(0);
			break;
		case M_OFF:
			if (osd_confirm("Shut Down", "Shut down? It's then safe to switch off."))
				power(1);
			break;
		default:
			leave = TRUE;
			break;
		}
		if (leave || osd_closing())
			break;
	}
	if (reboot_needed && !osd_closing())
		offer_reboot();
	osd_close();
}
