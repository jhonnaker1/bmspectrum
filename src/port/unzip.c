/*
 * unzip.c - opens what is in a .zip archive.
 *
 * libspectrum can open a .zip itself, but it knows what it unpacked only
 * by its contents, under the archive's name: a Game.zip holding Game.tap
 * isn't recognised, since a .tap (like a .z80, .sna or .sp) has no header
 * to know it by. So BMSpectrum unpacks the archive with libspectrum's zip
 * reader, choosing the first file in it Fuse can load by its name, writes
 * it to unzipped/ on the SD card under that name, and opens that.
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

#include <libspectrum.h>
#include "../../third_party/libspectrum/zip.h"

#include "bmspectrum.h"
#include "diskio.h"

/* The largest archive, and file in it, BMSpectrum unpacks. */
#define MAX_ZIP_SIZE (16 * 1024 * 1024)

static unsigned char *read_whole_file(const char *path, size_t *length)
{
	FILE *f = diskio_fopen(path, "rb");
	unsigned char *buffer = NULL;
	long size;
	if (f == NULL)
		return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && size <= MAX_ZIP_SIZE
	    && fseek(f, 0, SEEK_SET) == 0 && (buffer = malloc((size_t) size)) != NULL) {
		if (fread(buffer, 1, (size_t) size, f) == (size_t) size) {
			*length = (size_t) size;
		} else {
			free(buffer);
			buffer = NULL;
		}
	}
	fclose(f);
	return buffer;
}

/* A file Fuse would load (a tape, snapshot, disk, cartridge...), judged by
   its name. */
static int loadable(const char *name)
{
	libspectrum_id_t type;
	libspectrum_class_t class;
	const char *dot = strrchr(name, '.');
	/* There are two kinds of .dsk, which only the contents tell apart. */
	if (dot != NULL && strcasecmp(dot, ".dsk") == 0)
		return TRUE;
	if (libspectrum_identify_file_raw(&type, name, NULL, 0) != LIBSPECTRUM_ERROR_NONE
	    || libspectrum_identify_class(&class, type) != LIBSPECTRUM_ERROR_NONE)
		return FALSE;
	return class != LIBSPECTRUM_CLASS_UNKNOWN && class != LIBSPECTRUM_CLASS_COMPRESSED
	       && class != LIBSPECTRUM_CLASS_AUXILIARY;
}

int bmspectrum_unzip(const char *zip_path, char *out_path, size_t size)
{
	size_t zip_length = 0, length = 0;
	unsigned char *zip_data = read_whole_file(zip_path, &zip_length);
	libspectrum_byte *data = NULL;
	struct libspectrum_zip *zip;
	zip_stat info;
	int found = FALSE, written = FALSE;
	FILE *f;

	if (zip_data == NULL)
		return FALSE;
	zip = libspectrum_zip_open(zip_data, zip_length);
	if (zip != NULL) {
		while (!found && libspectrum_zip_next(zip, &info) == 0) {
			/* The name without its folders (libspectrum takes off those
			   with /; some archives use a backslash). */
			const char *name = info.filename;
			const char *backslash = strrchr(name, '\\');
			if (backslash != NULL)
				name = backslash + 1;
			if (info.is_dir || info.size == 0 || !loadable(name))
				continue;
			found = libspectrum_zip_read(zip, &data, &length, MAX_ZIP_SIZE)
			        == LIBSPECTRUM_ERROR_NONE;
			if (found) {
				char folder[512];
				bmspectrum_sd_path(folder, sizeof folder, "unzipped");
				mkdir(folder, 0777);
				snprintf(out_path, size, "%s/%s", folder, name);
			}
		}
		libspectrum_zip_close(zip);
	}
	free(zip_data);
	if (!found)
		return FALSE;
	f = fopen(out_path, "wb");
	if (f != NULL) {
		written = fwrite(data, 1, length, f) == length;
		written = fclose(f) == 0 && written;
	}
	libspectrum_free(data);
	return written;
}
