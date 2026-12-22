/*
 * tapes.c - keeps what the Spectrum saves to tape.
 *
 * With tape traps on (traps=, the default) Fuse takes each block that the
 * ROM's SAVE writes and adds it to the end of the tape it has in memory; it
 * tells ui_tape_browser_update(), which passes it on to here. About two
 * seconds after the last one, the new blocks are added to the end of the
 * tape's file. In a .tap or .tzx that changes nothing before them, so
 * Fuse's own tape writing, which converts the whole tape, isn't used.
 *
 * With no tape in, or one whose file can't be added to (another type, from
 * an archive, read only, on a USB stick that is gone), they go into a new
 * tape on the SD card: tapes/saved-1.tap, saved-2.tap and so on.
 *
 * As with disks (disks.c), a new file is written beside the old one and
 * checked before it takes its place, and the first old one is kept as .bak.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../host.h"
#include "bmspectrum.h"
#include "bmspectrum_ui.h"
#include "osd.h"

#define SAVE_DELAY 2.0          /* seconds without a new block */
#define PATH_SIZE 600
#define MAX_TAPE (32 << 20)     /* a bigger file isn't read */
#define MAX_BLOCK 65535         /* its length has 16 bits in both types */

/* The tape in use: the file saved to, or "" for a new one when needed. */
static char tape_path[PATH_SIZE];
static int tape_is_new;         /* made here since the start: no .bak */

/* Blocks not in the file yet, each as in a .tap: length (2 bytes), data. */
static unsigned char *pending;
static size_t pending_length;
static int pending_blocks;
static double last_block;

static void say(const char *what, const char *path)
{
	char text[PATH_SIZE + 80];
	snprintf(text, sizeof text, "BMSpectrum: %s%s%s", what, path[0] ? " " : "", path);
	host_log(text);
}

/* ---- The new file ------------------------------------------------------------ */

unsigned char *bmspectrum_read_file(const char *path, size_t *length)
{
	FILE *f = fopen(path, "rb");
	unsigned char *data = NULL;
	long size;
	if (f == NULL)
		return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 && size <= MAX_TAPE
	    && fseek(f, 0, SEEK_SET) == 0 && (data = malloc((size_t) size + 1)) != NULL) {
		*length = (size_t) size;
		if (fread(data, 1, *length, f) != *length) {
			free(data);
			data = NULL;
		}
	}
	fclose(f);
	return data;
}

/* The number of blocks in a tape, or -1 if libspectrum can't read it. */
static int count_blocks(const unsigned char *data, size_t length, libspectrum_id_t type)
{
	libspectrum_tape *tape;
	libspectrum_tape_iterator i;
	libspectrum_tape_block *block;
	int n = -1;
	if (length == 0)
		return 0;
	tape = libspectrum_tape_alloc();
	if (libspectrum_tape_read(tape, data, length, type, NULL) == LIBSPECTRUM_ERROR_NONE)
		for (n = 0, block = libspectrum_tape_iterator_init(&i, tape); block != NULL;
		     block = libspectrum_tape_iterator_next(&i))
			n++;
	libspectrum_tape_free(tape);
	return n;
}

int bmspectrum_write_file(const char *path, const unsigned char *data, size_t length)
{
	unsigned char *copy;
	size_t copy_length = 0;
	int ok;
	FILE *f = fopen(path, "wb");
	if (f == NULL)
		return FALSE;
	ok = fwrite(data, 1, length, f) == length;
	ok = fclose(f) == 0 && ok;
	if (ok) {
		copy = bmspectrum_read_file(path, &copy_length);
		ok = copy != NULL && copy_length == length && memcmp(copy, data, length) == 0;
		free(copy);
	}
	if (!ok)
		remove(path);
	return ok;
}

/* Adds the waiting blocks to the end of the tape at PATH. */
static int add_to_tape(const char *path)
{
	static const char tzx_signature[] = "ZXTape!\x1a";
	const char *dot = strrchr(path, '.');
	char temp[PATH_SIZE + 16];
	unsigned char *old, *data;
	size_t old_length = 0, length, at;
	libspectrum_id_t type;
	int before, ok = FALSE;

	if (dot == NULL || (strcasecmp(dot, ".tap") != 0 && strcasecmp(dot, ".tzx") != 0)
	    || access(path, W_OK) != 0 || (old = bmspectrum_read_file(path, &old_length)) == NULL)
		return FALSE;
	/* By its contents: some files are misnamed. */
	if (old_length >= 10 && memcmp(old, tzx_signature, 8) == 0)
		type = LIBSPECTRUM_ID_TAPE_TZX;
	else if (strcasecmp(dot, ".tap") == 0)
		type = LIBSPECTRUM_ID_TAPE_TAP;
	else {
		free(old);
		return FALSE;
	}
	/* A .tzx block has 3 bytes more: its type, and the pause after it. */
	data = malloc(old_length + pending_length + 3 * (size_t) pending_blocks);
	if (data != NULL) {
		memcpy(data, old, old_length);
		length = old_length;
		for (at = 0; at < pending_length;) {
			size_t n = 2u + pending[at] + 256u * pending[at + 1];
			if (type == LIBSPECTRUM_ID_TAPE_TZX) {
				data[length++] = 0x10;          /* standard speed data */
				data[length++] = 1000 & 0xff;   /* milliseconds */
				data[length++] = 1000 >> 8;
			}
			memcpy(data + length, pending + at, n);
			length += n;
			at += n;
		}
		snprintf(temp, sizeof temp, "%s.saving%s", path, dot);
		before = count_blocks(old, old_length, type);
		ok = before >= 0 && count_blocks(data, length, type) == before + pending_blocks
		     && bmspectrum_write_file(temp, data, length)
		     && bmspectrum_replace_file(temp, path, !tape_is_new);
		free(data);
	}
	free(old);
	return ok;
}

/* Puts the waiting blocks into a new tape on the SD card. */
static int make_tape(void)
{
	char folder[PATH_SIZE - 32], path[PATH_SIZE];
	struct stat st;
	int n;
	bmspectrum_sd_path(folder, sizeof folder, "tapes");
	mkdir(folder, 0777);
	for (n = 1; n < 10000; n++) {
		snprintf(path, sizeof path, "%s/saved-%d.tap", folder, n);
		if (stat(path, &st) != 0)
			break;
	}
	if (n == 10000 || !bmspectrum_write_file(path, pending, pending_length))
		return FALSE;
	snprintf(tape_path, sizeof tape_path, "%s", path);
	tape_is_new = TRUE;
	return TRUE;
}

/* ---- Called by the rest of the port -------------------------------------------- */

void bmspectrum_save_tape(void)
{
	char text[PATH_SIZE + 16];
	const char *slash;
	if (pending_blocks == 0)
		return;
	if ((tape_path[0] == '\0' || !add_to_tape(tape_path)) && !make_tape()) {
		/* Tried again when the Spectrum saves more. */
		last_block = 0;
		say("Can't save the tape", tape_path);
		osd_notify("Can't save the tape: is the SD card full?");
		return;
	}
	free(pending);
	pending = NULL;
	pending_length = 0;
	pending_blocks = 0;
	say("Saved to tape", tape_path);
	slash = strrchr(tape_path, '/');
	snprintf(text, sizeof text, "Saved to %s", slash != NULL ? slash + 1 : tape_path);
	osd_notify(text);
}

void bmspectrum_tape_tick(void)
{
	if (pending_blocks > 0 && last_block != 0 && host_time() - last_block >= SAVE_DELAY)
		bmspectrum_save_tape();
}

void bmspectrum_tape_block_saved(libspectrum_tape_block *block)
{
	size_t length;
	unsigned char *bigger;
	if (libspectrum_tape_block_type(block) != LIBSPECTRUM_TAPE_BLOCK_ROM)
		return;
	length = libspectrum_tape_block_data_length(block);
	bigger = length <= MAX_BLOCK ? realloc(pending, pending_length + 2 + length) : NULL;
	if (bigger == NULL) {
		say("A block is too long to save to tape", "");
		osd_notify("That is too long to save to tape");
		return;
	}
	pending = bigger;
	pending[pending_length] = length & 0xff;
	pending[pending_length + 1] = (unsigned char) (length >> 8);
	memcpy(pending + pending_length + 2, libspectrum_tape_block_data(block), length);
	pending_length += 2 + length;
	pending_blocks++;
	last_block = host_time();
}

static int changed;

void bmspectrum_tape_changed(void)
{
	bmspectrum_save_tape();       /* to the tape that was in */
	tape_path[0] = '\0';
	tape_is_new = FALSE;
	changed = TRUE;
}

void bmspectrum_tape_opening(void)
{
	bmspectrum_save_tape();       /* the same file may be opened again */
	changed = FALSE;
}

void bmspectrum_tape_opened(const char *path)
{
	char unzipped[PATH_SIZE];
	bmspectrum_sd_path(unzipped, sizeof unzipped, "unzipped/");
	if (changed && strncmp(path, unzipped, strlen(unzipped)) != 0
	    && strlen(path) < sizeof tape_path)
		strcpy(tape_path, path);
}

void bmspectrum_tape_file_gone(void)
{
	tape_path[0] = '\0';
	tape_is_new = FALSE;
}

const char *bmspectrum_tape_file(void)
{
	return tape_path;
}
