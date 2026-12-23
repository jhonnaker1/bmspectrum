/*
 * drives.c - microdrives (Interface 1) and hard disk images.
 *
 * As with disks (disks.c): Fuse keeps what is written to them in memory
 * until they are ejected, and the Pi can be switched off at any time, so
 * BMSpectrum saves them itself.
 *
 * A microdrive cartridge is saved two seconds after its motor stops, to a
 * new file that then takes the old one's place; the first old one is kept
 * as .bak. Fuse remembers the name it last saved to, so the cartridge's own
 * file is remembered here. A hard disk image can be very big: the changed
 * sectors are written into it where they belong, and there is no .bak.
 * Compiled with Fuse's headers.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "fuse-host.h"
#include "fuse-host-media.h"
#include "peripherals/ide/divide.h"
#include "peripherals/ide/divmmc.h"
#include "peripherals/ide/nemoide.h"
#include "peripherals/ide/simpleide.h"
#include "peripherals/ide/zxatasp.h"
#include "peripherals/ide/zxcf.h"
#include "peripherals/ide/zxmmc.h"

#include "../host.h"
#include "bmspectrum.h"
#include "diskio.h"
#include "osd.h"
#include "peripherals.h"

#define PATH_SIZE 600
#define SAVE_DELAY 2.0          /* seconds after the motor stops */
#define SAVING ".saving.mdr"

static void report(const char *what, const char *path, const char *why)
{
	const char *slash = strrchr(path, '/');
	char text[PATH_SIZE + 160];
	snprintf(text, sizeof text, "BMSpectrum: %s %s%s%s", what, path,
	         why != NULL ? ": " : "", why != NULL ? why : "");
	host_log(text);
	snprintf(text, sizeof text, "%s %s", what, slash != NULL ? slash + 1 : path);
	osd_notify(text);
}

/* ---- Microdrives ------------------------------------------------------------------- */

static struct {
	char path[PATH_SIZE];   /* "" if there's no cartridge */
	int is_new;             /* made here since the start: no .bak */
	int from_archive;       /* its file is only a copy: not saved */
} drives[MICRODRIVES];

static int motor_on;
static double motor_stopped;

void bmspectrum_microdrive_running(int on)
{
	if (motor_on && !on)
		motor_stopped = host_time();
	motor_on = on;
}

/* Keeps DRIVES up to date (Open a File puts cartridges in too). TRUE if the
   cartridge in N has changes to save. */
static int look_at(int n)
{
	fuse_microdrive_info *info = NULL;
	char unzipped[PATH_SIZE];
	int modified = FALSE;
	if (fuse_host_copy_microdrive_info(n, &info) != FUSE_HOST_OPERATION_OK || info == NULL)
		return FALSE;
	if (!info->inserted) {
		memset(&drives[n], 0, sizeof drives[n]);
	} else {
		if (info->filename != NULL && strcmp(info->filename, drives[n].path) != 0
		    && strstr(info->filename, SAVING) == NULL) {
			memset(&drives[n], 0, sizeof drives[n]);
			snprintf(drives[n].path, sizeof drives[n].path, "%s", info->filename);
			bmspectrum_sd_path(unzipped, sizeof unzipped, "unzipped/");
			drives[n].from_archive =
				strncmp(info->filename, unzipped, strlen(unzipped)) == 0;
			if (drives[n].from_archive && !info->write_protected)
				fuse_host_set_microdrive_write_protected(n, 1);
		}
		modified = info->available && info->modified && !drives[n].from_archive;
	}
	fuse_microdrive_info_free(info);
	return modified;
}

/* The cartridge in the file at PATH has the sectors a cartridge has. */
static int good_file(const char *path)
{
	size_t length = 0;
	unsigned char *data = bmspectrum_read_file(path, &length);
	int ok = data != NULL && length >= 10 * 543 && length % 543 == 1;
	free(data);
	return ok;
}

static void save_microdrive(int n)
{
	const char *path = drives[n].path;
	char temp[PATH_SIZE + 16];
	struct stat st;
	if (path[0] == '\0')
		return;
	snprintf(temp, sizeof temp, "%s" SAVING, path);
	if (!drives[n].is_new && stat(path, &st) != 0)
		report("Can't save", path, "the file is gone");
	else if (fuse_host_save_microdrive(n, temp) != FUSE_HOST_OPERATION_OK || !good_file(temp)) {
		remove(temp);
		report("Can't save", path, "is the SD card full?");
	} else if (stat(path, &st) != 0 ? rename(temp, path) != 0
	           : !bmspectrum_replace_file(temp, path, !drives[n].is_new))
		report("Can't save", path, "the old file can't be replaced");
	else
		report("Saved", path, NULL);
}

const char *bmspectrum_microdrive_file(int n)
{
	look_at(n);
	return drives[n].path[0] != '\0' ? drives[n].path : NULL;
}

/* Whatever is in it was saved, or can't be. */
static fuse_host_operation_result let_go(fuse_host_operation_result result,
                                         fuse_media_decision_id id)
{
	if (result == FUSE_HOST_OPERATION_NEEDS_DECISION)
		result = fuse_host_answer_microdrive_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL);
	return result;
}

int bmspectrum_insert_microdrive(int n, const char *path)
{
	fuse_media_decision_id id = 0;
	bmspectrum_save_drives();
	if (let_go(fuse_host_insert_microdrive(n, path, &id), id) != FUSE_HOST_OPERATION_OK)
		return FALSE;
	drives[n].path[0] = '\0';
	look_at(n);
	return TRUE;
}

int bmspectrum_new_microdrive(int n)
{
	fuse_media_decision_id id = 0;
	char path[PATH_SIZE];
	struct stat st;
	int i;
	bmspectrum_save_drives();
	bmspectrum_sd_path(path, sizeof path, "disks");
	mkdir(path, 0777);
	for (i = 1; i < 10000; i++) {
		char name[48];
		snprintf(name, sizeof name, "disks/microdrive-%d.mdr", i);
		bmspectrum_sd_path(path, sizeof path, name);
		if (stat(path, &st) != 0)
			break;
	}
	if (i == 10000 || let_go(fuse_host_new_microdrive(n, &id), id) != FUSE_HOST_OPERATION_OK)
		return FALSE;
	memset(&drives[n], 0, sizeof drives[n]);
	snprintf(drives[n].path, sizeof drives[n].path, "%s", path);
	drives[n].is_new = TRUE;
	save_microdrive(n);
	return stat(path, &st) == 0;
}

void bmspectrum_eject_microdrive(int n)
{
	fuse_media_decision_id id = 0;
	bmspectrum_save_drives();
	let_go(fuse_host_eject_microdrive(n, &id), id);
	look_at(n);
}

/* ---- The hard disk ------------------------------------------------------------------ */

static int hard_disk_dirty(void)
{
	switch (bmspectrum_hard_disk_type()) {
	case PERIPH_TYPE_SIMPLEIDE: return simpleide_dirty(LIBSPECTRUM_IDE_MASTER);
	case PERIPH_TYPE_NEMOIDE: return nemoide_dirty(LIBSPECTRUM_IDE_MASTER);
	case PERIPH_TYPE_ZXATASP: return zxatasp_dirty(LIBSPECTRUM_IDE_MASTER);
	case PERIPH_TYPE_DIVIDE: return divide_dirty(LIBSPECTRUM_IDE_MASTER);
	case PERIPH_TYPE_ZXCF: return zxcf_has_dirty_media();
	case PERIPH_TYPE_DIVMMC: return divmmc_has_dirty_media();
	case PERIPH_TYPE_ZXMMC: return zxmmc_has_dirty_media();
	default: return FALSE;
	}
}

static void save_hard_disk(void)
{
	static int told;
	int saved;
	if (!hard_disk_dirty() && !diskio_waiting())
		return;
	fuse_host_commit_mass_storage(bmspectrum_hard_disk_type(), LIBSPECTRUM_IDE_MASTER);
	/* The sectors are now in diskio.c. Those that couldn't be written are
	   still waiting, here or there. */
	saved = diskio_flush();
	if (saved && !hard_disk_dirty())
		told = FALSE;
	else if (!told) {
		told = TRUE;
		report("Can't write to", host_option("hard_disk_image", ""), NULL);
	}
}

int bmspectrum_hard_disk_file(char *path, size_t size)
{
	fuse_mass_storage_info *info = NULL;
	int active = FALSE;
	path[0] = '\0';
	if (bmspectrum_hard_disk_type() == PERIPH_TYPE_UNKNOWN)
		return FALSE;
	if (fuse_host_copy_mass_storage_info(bmspectrum_hard_disk_type(), LIBSPECTRUM_IDE_MASTER,
	                                     &info) == FUSE_HOST_OPERATION_OK && info != NULL) {
		active = info->active;
		if (info->backing_name != NULL)
			snprintf(path, size, "%s", info->backing_name);
	}
	fuse_mass_storage_info_free(info);
	return active;
}

void bmspectrum_eject_hard_disk(void)
{
	fuse_media_decision_id id = 0;
	char path[PATH_SIZE];
	if (!bmspectrum_hard_disk_file(path, sizeof path) || path[0] == '\0')
		return;
	save_hard_disk();
	if (fuse_host_eject_mass_storage(bmspectrum_hard_disk_type(), LIBSPECTRUM_IDE_MASTER, &id)
	    == FUSE_HOST_OPERATION_NEEDS_DECISION)
		fuse_host_answer_mass_storage_eject(id, FUSE_MEDIA_DECISION_DISCARD);
}

int bmspectrum_attach_hard_disk(void)
{
	fuse_media_decision_id id = 0;
	const char *image = host_option("hard_disk_image", "");
	char path[PATH_SIZE];
	if (image == NULL || image[0] == '\0' || !bmspectrum_hard_disk_file(path, sizeof path)
	    || path[0] != '\0')
		return TRUE;
	if (fuse_host_insert_mass_storage(bmspectrum_hard_disk_type(), LIBSPECTRUM_IDE_MASTER,
	                                  image, &id) != FUSE_HOST_OPERATION_OK) {
		report("Can't open", image, NULL);
		return FALSE;
	}
	return TRUE;
}

/* ---- For disks.c ---------------------------------------------------------------------- */

void bmspectrum_drives_tick(void)
{
	int n;
	for (n = 0; n < MICRODRIVES; n++)
		if (look_at(n) && !motor_on && host_time() - motor_stopped >= SAVE_DELAY)
			save_microdrive(n);
	save_hard_disk();
	diskio_tick();
}

void bmspectrum_save_drives(void)
{
	int n;
	for (n = 0; n < MICRODRIVES; n++)
		if (look_at(n))
			save_microdrive(n);
	save_hard_disk();
}

int bmspectrum_eject_drives_from(const char *root)
{
	fuse_media_decision_id id;
	char path[PATH_SIZE];
	int n, ejected = 0;
	for (n = 0; n < MICRODRIVES; n++) {
		look_at(n);
		if (strncasecmp(drives[n].path, root, strlen(root)) != 0 || drives[n].path[0] == '\0')
			continue;
		id = 0;
		let_go(fuse_host_eject_microdrive(n, &id), id);
		look_at(n);
		ejected++;
	}
	if (bmspectrum_hard_disk_file(path, sizeof path) && path[0] != '\0'
	    && strncasecmp(path, root, strlen(root)) == 0) {
		id = 0;
		if (fuse_host_eject_mass_storage(bmspectrum_hard_disk_type(), LIBSPECTRUM_IDE_MASTER,
		                                 &id) == FUSE_HOST_OPERATION_NEEDS_DECISION)
			fuse_host_answer_mass_storage_eject(id, FUSE_MEDIA_DECISION_DISCARD);
		ejected++;
	}
	return ejected;
}
