/*
 * snapshots.c - Save Snapshot: the running program, saved to go on with
 * later.
 *
 * Fuse writes it, always as a .szx: the other types leave parts of some
 * machines out. As with disks (disks.c), it is written to a new file and
 * read back before it takes the place of an older one of that name.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <libspectrum.h>
#include "fuse-host.h"
#include "fuse-host-media.h"

#include "../host.h"
#include "bmspectrum.h"
#include "diskio.h"
#include "osd.h"

#define PATH_SIZE 600
#define BASE_LENGTH 28

/* What was opened last, without its folder and type: "Manic Miner". */
static char program[BASE_LENGTH + 1];

const char *bmspectrum_program_name(void)
{
	return program;
}

void bmspectrum_snapshot_opened(const char *path)
{
	const char *slash = strrchr(path, '/');
	char name[PATH_SIZE], *dot, *dash;
	snprintf(name, sizeof name, "%s", slash != NULL ? slash + 1 : path);
	dot = strrchr(name, '.');
	if (dot != NULL && strcasecmp(dot, ".gz") == 0) {
		*dot = '\0';
		dot = strrchr(name, '.');
	}
	if (dot != NULL && dot != name) {
		/* One saved here before: "Manic Miner-2.szx" */
		int saved = strcasecmp(dot, ".szx") == 0;
		*dot = '\0';
		dash = strrchr(name, '-');
		if (saved && dash != NULL && dash != name && dash[1] != '\0'
		    && strspn(dash + 1, "0123456789") == strlen(dash + 1))
			*dash = '\0';
	}
	snprintf(program, sizeof program, "%.*s", BASE_LENGTH, name);
}

/* The file for a snapshot called NAME. */
static void snapshot_path(char *path, size_t size, const char *name)
{
	char relative[OSD_COLS + 96];
	snprintf(relative, sizeof relative, "snapshots/%s.szx", name);
	bmspectrum_sd_path(path, size, relative);
}

void bmspectrum_snapshot_name(char *name, size_t size)
{
	char path[PATH_SIZE];
	struct stat st;
	int n;
	for (n = 1; n < 10000; n++) {
		snprintf(name, size, "%s-%d", program[0] ? program : "snapshot", n);
		snapshot_path(path, sizeof path, name);
		if (stat(path, &st) != 0)
			break;
	}
}

int bmspectrum_snapshot_name_ok(const char *name)
{
	size_t length = strlen(name);
	const char *c;
	for (c = name; *c != '\0'; c++)
		if ((unsigned char) *c < ' ' || strchr("\\/:*?\"<>|", *c) != NULL)
			return FALSE;
	/* FAT drops a dot or space at the end. */
	return length > 0 && name[0] != '.' && name[0] != ' '
	       && name[length - 1] != '.' && name[length - 1] != ' ';
}

int bmspectrum_snapshot_exists(const char *name)
{
	char path[PATH_SIZE];
	struct stat st;
	snapshot_path(path, sizeof path, name);
	return stat(path, &st) == 0;
}

/* The snapshot at PATH is whole: libspectrum reads it, and it holds the
   memory the Spectrum has now. */
static int reads_back(const char *path)
{
	static const int fixed_pages[2] = {5, 2};   /* at 0x4000 and 0x8000 */
	libspectrum_snap *snap;
	unsigned char *data = NULL;
	uint8_t *memory = malloc(0x4000);
	long size = 0;
	int ok = FALSE, i;
	FILE *f = diskio_fopen(path, "rb");
	if (f != NULL) {
		if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0
		    && fseek(f, 0, SEEK_SET) == 0 && (data = malloc((size_t) size)) != NULL)
			ok = fread(data, 1, (size_t) size, f) == (size_t) size;
		fclose(f);
	}
	snap = libspectrum_snap_alloc();
	ok = ok && memory != NULL
	     && libspectrum_snap_read(snap, data, (size_t) size, LIBSPECTRUM_ID_SNAPSHOT_SZX,
	                              NULL) == LIBSPECTRUM_ERROR_NONE;
	/* A 16K has nothing in the second. On a +3 all of the memory can be
	   switched, so there it is enough that it reads. */
	for (i = 0; ok && i < 2; i++) {
		const libspectrum_byte *page = libspectrum_snap_pages(snap, fixed_pages[i]);
		int machine = libspectrum_snap_machine(snap);
		if (!(libspectrum_machine_capabilities(machine)
		      & (LIBSPECTRUM_MACHINE_CAPABILITY_PLUS3_MEMORY
		         | LIBSPECTRUM_MACHINE_CAPABILITY_SCORP_MEMORY
		         | LIBSPECTRUM_MACHINE_CAPABILITY_PENT1024_MEMORY
		         | LIBSPECTRUM_MACHINE_CAPABILITY_TIMEX_MEMORY
		         | LIBSPECTRUM_MACHINE_CAPABILITY_TIMEX_DOCK
		         | LIBSPECTRUM_MACHINE_CAPABILITY_SE_MEMORY))
		    && (i == 0 || machine != LIBSPECTRUM_MACHINE_16))
			ok = page != NULL && bmspectrum_copy_memory(0x4000u + 0x4000u * (unsigned) i,
			                                            0x4000, memory)
			     && memcmp(page, memory, 0x4000) == 0;
	}
	libspectrum_snap_free(snap);
	free(memory);
	free(data);
	return ok;
}

int bmspectrum_save_snapshot(const char *name)
{
	char folder[PATH_SIZE], path[PATH_SIZE], temp[PATH_SIZE + 16], text[PATH_SIZE + 64];
	struct stat st;
	int ok;
	bmspectrum_sd_path(folder, sizeof folder, "snapshots");
	mkdir(folder, 0777);
	snapshot_path(path, sizeof path, name);
	snprintf(temp, sizeof temp, "%s.saving.szx", path);
	ok = fuse_host_save_snapshot_file(temp) == FUSE_HOST_OPERATION_OK && reads_back(temp);
	if (!ok)
		remove(temp);
	else if (stat(path, &st) == 0)
		ok = bmspectrum_replace_file(temp, path, FALSE);
	else if (rename(temp, path) != 0) {
		remove(temp);
		ok = FALSE;
	}
	snprintf(text, sizeof text, "BMSpectrum: %s %s",
	         ok ? "Saved snapshot" : "Can't save snapshot", path);
	host_log(text);
	if (ok) {
		snprintf(text, sizeof text, "Saved %s.szx", name);
		osd_notify(text);
	}
	return ok;
}
