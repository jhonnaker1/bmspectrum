/*
 * disks.c - saves changed disks to their files.
 *
 * Fuse keeps a disk in memory and writes its file only when it is ejected.
 * The Pi can be switched off at any time, so BMSpectrum writes a changed
 * disk back about two seconds after the last change to it, and before
 * anything that would lose it.
 *
 * Fuse's disk_write() empties the file it writes before it knows that it
 * can write it (a copy protected disk doesn't fit a .dsk, say). So a disk
 * is written to a new file beside its own, which takes the old one's place
 * only once it is complete. The first time, the old one is kept as .bak.
 *
 * Fuse also leaves out, without a word, what a plain .dsk has no room for:
 * deleted data marks and wrong checksums, which some disks are protected
 * with. So the new file is read back, and every sector compared, first.
 *
 * A disk that couldn't be saved is write protected when it is opened, so
 * that the Spectrum's software says so, rather than seeming to save.
 * Compiled with Fuse's headers.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "config.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "peripherals/disk/disk.h"
#include "peripherals/disk/drive.h"
#include "peripherals/disk/fdd.h"

#include "../host.h"
#include "bmspectrum.h"
#include "osd.h"
#include "peripherals.h"

/* disk.dirty: Fuse sets it to 1 with every byte written, and only tests
   that it isn't 0. BMSpectrum changes it to one of these. */
#define DIRTY_SEEN   2   /* the change was noticed, and will be saved */
#define DIRTY_FAILED 3   /* it couldn't be; tried again when it changes */

#define SAVE_DELAY 2.0   /* seconds without a change */

#define PATH_SIZE 600

static double last_change;

static void report(const char *what, const char *path, const char *why, int show)
{
	const char *slash = strrchr(path, '/');
	const char *name = slash != NULL ? slash + 1 : path;
	char text[PATH_SIZE + 160];
	snprintf(text, sizeof text, "BMSpectrum: %s %s%s%s", what, path,
	         why != NULL ? ": " : "", why != NULL ? why : "");
	host_log(text);
	if (show) {
		snprintf(text, sizeof text, "%s %s", what, name);
		osd_notify(text);
	}
}

/* The types of file Fuse writes as it read them, by extension. Not .fdi
   (written write protected), .scl (files, not a disk) or .td0 (never
   written); nor a disk in a .gz. */
static const char *savable_ext(const char *path)
{
	static const char *const exts[] = {
		".dsk", ".mgt", ".img", ".trd", ".udi", ".opd", ".opu", ".d40", ".d80", NULL
	};
	const char *dot = strrchr(path, '.');
	int i;
	for (i = 0; dot != NULL && exts[i] != NULL; i++)
		if (strcasecmp(dot, exts[i]) == 0)
			return exts[i];
	return NULL;
}

/* Track IDX of a disk, looked through for sectors. T is a copy, so that
   nothing changes in the disk itself. */
struct scan {
	disk_t t;
	int pos;
};

static void scan_start(struct scan *s, const disk_t *d, int cylinder, int side)
{
	s->t = *d;
	s->pos = 0;
	s->t.c_bpt = 0;      /* no such track: nothing in it */
	if (cylinder < d->cylinders && side < d->sides) {
		DISK_SET_TRACK((&s->t), side, cylinder);
	}
}

/* The next address mark with a value from LOW to HIGH, or -1. As in Fuse's
   id_read() and datamark_read(). */
static int scan_mark(struct scan *s, int low, int high)
{
	int after_a1 = FALSE;
	for (; s->pos < s->t.c_bpt; s->pos++) {
		int byte = s->t.track[s->pos];
		int clock = s->t.clocks[s->pos / 8] & (1 << (s->pos % 8));
		if (byte == 0xa1 && clock)
			after_a1 = TRUE;
		else if (byte >= low && byte <= high && (clock || after_a1))
			return s->pos++;
		else
			after_a1 = FALSE;
	}
	return -1;
}

static int same_bytes(const struct scan *a, int at_a, const struct scan *b, int at_b, int n)
{
	int left_a = a->t.c_bpt - at_a, left_b = b->t.c_bpt - at_b;
	if (left_a < n || left_b < n) {
		if (left_a != left_b)
			return FALSE;
		n = left_a;
	}
	return memcmp(a->t.track + at_a, b->t.track + at_b, (size_t) n) == 0;
}

/* Every sector the same: its address, its kind of data mark, its data, and
   the checksums. What lies between sectors may differ. */
static int same_sectors(const disk_t *a, const disk_t *b)
{
	int cylinders = a->cylinders > b->cylinders ? a->cylinders : b->cylinders;
	int sides = a->sides > b->sides ? a->sides : b->sides;
	int cylinder, side;
	for (cylinder = 0; cylinder < cylinders; cylinder++)
		for (side = 0; side < sides; side++) {
			struct scan sa, sb;
			scan_start(&sa, a, cylinder, side);
			scan_start(&sb, b, cylinder, side);
			for (;;) {
				int id_a = scan_mark(&sa, 0xfe, 0xfe), id_b = scan_mark(&sb, 0xfe, 0xfe);
				int data_a, data_b;
				if (id_a < 0 && id_b < 0)
					break;
				/* the mark, track, side, sector, size, checksum */
				if (id_a < 0 || id_b < 0 || !same_bytes(&sa, id_a, &sb, id_b, 7))
					return FALSE;
				sa.pos = id_a + 7;
				sb.pos = id_b + 7;
				data_a = scan_mark(&sa, 0xf8, 0xfe);
				data_b = scan_mark(&sb, 0xf8, 0xfe);
				if (data_a < 0 && data_b < 0)
					break;
				if (data_a < 0 || data_b < 0
				    || !same_bytes(&sa, data_a, &sb, data_b,
				                   1 + (0x80 << (sa.t.track[id_a + 4] & 7)) + 2))
					return FALSE;
			}
		}
	return TRUE;
}

static int reads_back(const disk_t *d, const char *path)
{
	disk_t copy;
	int same;
	memset(&copy, 0, sizeof copy);
	copy.flag = d->flag;
	if (disk_open(&copy, path, 0, 0) != DISK_OK)
		return FALSE;
	same = same_sectors(d, &copy);
	disk_close(&copy);
	return same;
}

/* Writes disk D to a new file beside PATH, named in TEMP. Returns NULL, or
   why it can't (and there is then no such file). */
static const char *write_beside(disk_t *d, const char *path, char *temp, size_t size)
{
	const char *ext = savable_ext(path);
	disk_type_t type = d->type;
	disk_error_t status = d->status;
	int error;
	if (ext == NULL)
		return "not a type of file that can be saved";
	if ((size_t) snprintf(temp, size, "%s.saving%s", path, ext) >= size)
		return "its path is too long";
	d->type = DISK_TYPE_NONE;     /* by the file's extension */
	error = disk_write(d, temp);
	d->type = type;
	d->status = status;
	if (error != DISK_OK) {
		remove(temp);
		return disk_strerror(error);
	}
	if (!reads_back(d, temp)) {
		remove(temp);
		return "this type of file can't hold all that is on it";
	}
	return NULL;
}

int bmspectrum_replace_file(const char *temp, const char *path, int keep)
{
	char bak[PATH_SIZE + 16];
	struct stat st;
	/* FatFs doesn't rename a file over another. */
	snprintf(bak, sizeof bak, "%s.bak", path);
	keep = keep && stat(bak, &st) != 0;
	if ((keep ? rename(path, bak) : remove(path)) != 0) {
		remove(temp);
		return FALSE;
	}
	if (rename(temp, path) != 0) {
		if (keep)
			rename(bak, path);
		return FALSE;
	}
	return TRUE;
}

static int save_disk(disk_t *d)
{
	const char *path = d->filename, *why;
	char temp[PATH_SIZE];
	struct stat st;
	if (path == NULL)
		return FALSE;
	/* Gone, or a USB stick changed: not to be put somewhere else. */
	if (stat(path, &st) != 0) {
		report("Can't save", path, "the file is gone", TRUE);
		return FALSE;
	}
	why = write_beside(d, path, temp, sizeof temp);
	if (why != NULL) {
		report("Can't save", path, why, TRUE);
		return FALSE;
	}
	if (!bmspectrum_replace_file(temp, path, TRUE)) {
		report("Can't save", path, "the old file can't be replaced", TRUE);
		return FALSE;
	}
	report("Saved", path, NULL, TRUE);
	return TRUE;
}

/* ---- Every drive ------------------------------------------------------------- */

static int waiting;      /* disks with changes noticed and not saved */

static void notice_change(const disk_drive_info_t *drive)
{
	disk_t *d;
	if (drive->fdd == NULL || !drive->fdd->loaded)
		return;
	d = &drive->fdd->disk;
	if (d->dirty == 1) {
		d->dirty = DIRTY_SEEN;
		last_change = host_time();
	}
	if (d->dirty == DIRTY_SEEN)
		waiting++;
}

static void save_changed(const disk_drive_info_t *drive)
{
	if (drive->fdd != NULL && drive->fdd->loaded && drive->fdd->disk.dirty)
		drive->fdd->disk.dirty = save_disk(&drive->fdd->disk) ? 0 : DIRTY_FAILED;
}

void bmspectrum_disks_tick(void)
{
	waiting = 0;
	disk_drive_foreach(notice_change);
	if (waiting > 0 && host_time() - last_change >= SAVE_DELAY)
		disk_drive_foreach(save_changed);
	bmspectrum_drives_tick();
}

void bmspectrum_save_disks(void)
{
	disk_drive_foreach(save_changed);
	bmspectrum_save_drives();
}

static const char *opened_path;

static void protect_unsavable(const disk_drive_info_t *drive)
{
	char temp[PATH_SIZE], unzipped[PATH_SIZE];
	const char *path, *why;
	disk_t *d;
	if (drive->fdd == NULL || !drive->fdd->loaded || drive->fdd->disk.wrprot)
		return;
	d = &drive->fdd->disk;
	path = d->filename;
	if (path != NULL && strcmp(path, opened_path) != 0)
		return;         /* another drive's, opened before */
	bmspectrum_sd_path(unzipped, sizeof unzipped, "unzipped/");
	if (path == NULL)
		why = "two files, a side each";
	else if (strncmp(path, unzipped, strlen(unzipped)) == 0)
		why = "from an archive";
	else if (d->have_weak)
		why = "copy protected";
	else {
		why = write_beside(d, path, temp, sizeof temp);
		if (why == NULL)
			remove(temp);
	}
	if (why != NULL) {
		fdd_wrprot(drive->fdd, 1);
		report("Write protected:", path != NULL ? path : opened_path, why, FALSE);
	}
}

void bmspectrum_disk_opened(const char *path)
{
	opened_path = path;
	disk_drive_foreach(protect_unsavable);
}

static const char *eject_root;
static int ejected;

static void eject_from(const disk_drive_info_t *drive)
{
	const char *path;
	if (drive->fdd == NULL || !drive->fdd->loaded)
		return;
	path = drive->fdd->disk.filename;
	if (path == NULL || strncasecmp(path, eject_root, strlen(eject_root)) != 0)
		return;
	if (drive->fdd->disk.dirty)
		report("Not saved:", path, "its USB stick was removed", FALSE);
	drive->fdd->disk.dirty = 0;
	disk_drive_eject(drive->controller_index, drive->drive_index);
	ejected++;
}

int bmspectrum_eject_disks_from(const char *root)
{
	eject_root = root;
	ejected = 0;
	disk_drive_foreach(eject_from);
	return ejected + bmspectrum_eject_drives_from(root);
}
