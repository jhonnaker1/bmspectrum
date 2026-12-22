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
#include "settings.h"

#include <libspectrum.h>
#include "peripherals/disk/crc.h"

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

/* The sectors of a track: where each one's address mark and data mark are
   (-1: it has no data). */
#define MOST_SECTORS 128
struct sectors {
	int n;
	int id[MOST_SECTORS], data[MOST_SECTORS];
};

static void find_sectors(struct scan *s, struct sectors *found)
{
	for (found->n = 0; found->n < MOST_SECTORS; found->n++) {
		int id = scan_mark(s, 0xfe, 0xfe), data;
		if (id < 0)
			break;
		s->pos = id + 7;     /* the mark, track, side, sector, size, checksum */
		data = scan_mark(s, 0xf8, 0xfe);
		found->id[found->n] = id;
		found->data[found->n] = data;
		if (data < 0) {
			found->n++;
			break;
		}
	}
}

/* The checksum of the address at ID, from its mark on, is right. */
static int good_id(const struct scan *s, int id)
{
	libspectrum_word crc = 0xcdb4;    /* of the three A1 before the mark */
	int i;
	if (id + 7 > s->t.c_bpt)
		return FALSE;
	for (i = 0; i < 5; i++)
		crc = crc_fdc(crc, s->t.track[id + i]);
	return s->t.track[id + 5] == crc >> 8 && s->t.track[id + 6] == (crc & 0xff);
}

/* An image of nothing but the sectors' data doesn't say what side each is
   labelled as, and Fuse labels them 0 and 1 when it opens one. TR-DOS
   formats both sides as side 0, and the Didaktik the second as side 2;
   neither minds which it reads. */
static int sides_unlabelled(const disk_t *d)
{
	switch (d->type) {
	case DISK_TRD: case DISK_D40: case DISK_D80:
	case DISK_MGT: case DISK_IMG: case DISK_OPD:
		return TRUE;
	default:
		return FALSE;
	}
}

static int same_but_for_side(const struct scan *a, int id_a, const struct scan *b, int id_b)
{
	const libspectrum_byte *at_a = a->t.track + id_a, *at_b = b->t.track + id_b;
	return good_id(a, id_a) && good_id(b, id_b)
	    && at_a[1] == at_b[1] && at_a[3] == at_b[3] && at_a[4] == at_b[4];
}

static int same_sector(const struct scan *a, int id_a, int data_a,
                       const struct scan *b, int id_b, int data_b)
{
	if (!same_bytes(a, id_a, b, id_b, 7)
	    && !(sides_unlabelled(&b->t) && same_but_for_side(a, id_a, b, id_b)))
		return FALSE;
	if (data_a < 0 || data_b < 0)
		return data_a < 0 && data_b < 0;
	return same_bytes(a, data_a, b, data_b, 1 + (0x80 << (a->t.track[id_a + 4] & 7)) + 2);
}

/* Every sector the same: its address, its kind of data mark, its data, and
   the checksums. What lies between sectors may differ, and so may their
   order around the track: FORMAT chooses one, and an image of nothing but
   the sectors' data (.trd, .opd, .mgt) doesn't say which. */
static int same_sectors(const disk_t *a, const disk_t *b /* read back */)
{
	int cylinders = a->cylinders > b->cylinders ? a->cylinders : b->cylinders;
	int sides = a->sides > b->sides ? a->sides : b->sides;
	int cylinder, side, i, j;
	/* A Didaktik disk says itself how many tracks it has, and Fuse opens
	   only those; its FORMAT makes 40 on an 80 track disk unless told
	   otherwise. The file holds the others too. */
	if ((b->type == DISK_D40 || b->type == DISK_D80) && b->cylinders < a->cylinders)
		cylinders = b->cylinders;
	for (cylinder = 0; cylinder < cylinders; cylinder++)
		for (side = 0; side < sides; side++) {
			static struct sectors in_a, in_b;
			char matched[MOST_SECTORS] = {0};
			struct scan sa, sb;
			scan_start(&sa, a, cylinder, side);
			scan_start(&sb, b, cylinder, side);
			find_sectors(&sa, &in_a);
			find_sectors(&sb, &in_b);
			if (in_a.n != in_b.n)
				return FALSE;
			for (i = 0; i < in_a.n; i++) {
				for (j = 0; j < in_b.n; j++)
					if (!matched[j]
					    && same_sector(&sa, in_a.id[i], in_a.data[i],
					                   &sb, in_b.id[j], in_b.data[j]))
						break;
				if (j == in_b.n)
					return FALSE;
				matched[j] = 1;
			}
		}
	return TRUE;
}

static int reads_back(const disk_t *d, const char *path)
{
	disk_t copy;
	int same, error, auto_load = settings_current.auto_load;
	memset(&copy, 0, sizeof copy);
	copy.flag = d->flag;
	/* With auto_load, Fuse adds a boot program to a TR-DOS disk without one
	   as it opens it: the copy would differ from what was written. */
	settings_current.auto_load = 0;
	error = disk_open(&copy, path, 0, 0);
	settings_current.auto_load = auto_load;
	if (error != DISK_OK)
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
