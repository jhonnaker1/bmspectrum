/*
 * screen_capture.c - saves the Spectrum's picture as a PNG file.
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
 * Source: BMA800XL's src/port/screen_capture.c (the numbered files in
 * /screencaptures). File names: screen_capture_name.c.
 *
 * Modified for BMSpectrum: Fuse's picture, border and all, 640x480 for every
 * machine (a 320x240 one's pixels twice each way), by a small PNG writer on
 * zlib's deflate in place of libpng; Print Screen and F9; the "Saved"
 * notice.
 */

#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "zlib.h"

#include "../host.h"
#include "bmspectrum.h"
#include "osd.h"
#include "screen_capture_name.h"
#include "web_requests.h"

static void say(const char *format, ...)
{
	char text[700];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof text, format, args);
	va_end(args);
	host_log(text);
}

/* ---- A PNG file ------------------------------------------------------------ */

struct png_out {
	FILE *f;
	int ok;
};

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t) (v >> 24);
	p[1] = (uint8_t) (v >> 16);
	p[2] = (uint8_t) (v >> 8);
	p[3] = (uint8_t) v;
}

static void png_chunk(struct png_out *out, const char *type, const uint8_t *data, uint32_t length)
{
	uint8_t head[8], tail[4];
	uLong crc = crc32(0L, (const Bytef *) type, 4);
	if (length > 0)
		crc = crc32(crc, data, length);
	put32(head, length);
	memcpy(head + 4, type, 4);
	put32(tail, (uint32_t) crc);
	if (fwrite(head, 1, 8, out->f) != 8
	    || (length > 0 && fwrite(data, 1, length, out->f) != length)
	    || fwrite(tail, 1, 4, out->f) != 4)
		out->ok = FALSE;
}

#define PNG_OUT_CHUNK 16384

/* Compresses what's in the stream, with FLUSH, into IDAT chunks. */
static int png_deflate(struct png_out *out, z_stream *z, uint8_t *buffer, int flush)
{
	int result;
	do {
		z->next_out = buffer;
		z->avail_out = PNG_OUT_CHUNK;
		result = deflate(z, flush);
		if (result == Z_STREAM_ERROR)
			return FALSE;
		if (z->avail_out < PNG_OUT_CHUNK)
			png_chunk(out, "IDAT", buffer, PNG_OUT_CHUNK - z->avail_out);
	} while (z->avail_out == 0 || (flush == Z_FINISH && result != Z_STREAM_END));
	return out->ok;
}

/* A line of the RGB565 picture as 8 bit RGB, each pixel SCALE times. */
static void line_rgb(const uint16_t *src, int w, int scale, uint8_t *dest)
{
	int x, copy;
	for (x = 0; x < w; x++) {
		unsigned c = src[x];
		unsigned red = c >> 11, green = (c >> 5) & 0x3f, blue = c & 0x1f;
		for (copy = 0; copy < scale; copy++) {
			*dest++ = (uint8_t) ((red << 3) | (red >> 2));
			*dest++ = (uint8_t) ((green << 2) | (green >> 4));
			*dest++ = (uint8_t) ((blue << 3) | (blue >> 2));
		}
	}
}

static int write_png(FILE *f, const uint16_t *pixels, int pitch, int w, int h)
{
	static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
	const int scale = w <= 320 ? 2 : 1;
	const int width = w * scale, height = h * scale;
	struct png_out out = {f, TRUE};
	uint8_t header[13];
	uint8_t *row = malloc(1 + (size_t) width * 3);
	uint8_t *buffer = malloc(PNG_OUT_CHUNK);
	z_stream z;
	int y, copy;

	if (row == NULL || buffer == NULL || width <= 0 || height <= 0) {
		free(row);
		free(buffer);
		return FALSE;
	}
	memset(&z, 0, sizeof(z));
	if (deflateInit(&z, Z_DEFAULT_COMPRESSION) != Z_OK) {
		free(row);
		free(buffer);
		return FALSE;
	}

	if (fwrite(signature, 1, 8, f) != 8)
		out.ok = FALSE;
	put32(header, (uint32_t) width);
	put32(header + 4, (uint32_t) height);
	header[8] = 8;   /* bits per sample */
	header[9] = 2;   /* RGB */
	header[10] = 0;  /* deflate */
	header[11] = 0;  /* adaptive filters */
	header[12] = 0;  /* not interlaced */
	png_chunk(&out, "IHDR", header, 13);

	row[0] = 0;      /* no filter */
	for (y = 0; y < h && out.ok; y++) {
		line_rgb(pixels + y * pitch, w, scale, row + 1);
		for (copy = 0; copy < scale && out.ok; copy++) {
			z.next_in = row;
			z.avail_in = 1 + (uInt) width * 3;
			if (!png_deflate(&out, &z, buffer, Z_NO_FLUSH))
				out.ok = FALSE;
		}
	}
	if (out.ok && !png_deflate(&out, &z, buffer, Z_FINISH))
		out.ok = FALSE;
	deflateEnd(&z);
	if (out.ok)
		png_chunk(&out, "IEND", NULL, 0);
	free(row);
	free(buffer);
	return out.ok;
}

/* ---- Numbered files in /screencaptures ------------------------------------- */

static unsigned next_capture_number(const char *path)
{
	DIR *dir = opendir(path);
	struct dirent *entry;
	unsigned highest = 0;

	if (dir == NULL) {
		say("Cannot open screen capture folder %s: %s", path, strerror(errno));
		return 0;
	}
	while ((entry = readdir(dir)) != NULL) {
		unsigned number = bmspectrum_capture_number(entry->d_name);
		if (number > highest)
			highest = number;
	}
	closedir(dir);
	return highest + 1;
}

static int save_capture(const uint16_t *pixels, int pitch, int w, int h,
                        char name[BMSPECTRUM_CAPTURE_FILENAME_MAX])
{
	static unsigned next_number;
	const char *root = bmspectrum_sd_root();
	size_t root_len = strlen(root);
	char label[BMSPECTRUM_CAPTURE_LABEL_MAX];
	char dir[300], path[400], program[128];
	FILE *f;
	int written, closed;

	/* It has no type to leave out, but can have a dot of its own. */
	snprintf(program, sizeof(program), "%s.", bmspectrum_program_name());
	bmspectrum_capture_label(program, label);
	snprintf(dir, sizeof(dir), "%s%sscreencaptures", root,
	         root_len > 0 && root[root_len - 1] == '/' ? "" : "/");
	if (mkdir(dir, 0777) != 0 && errno != EEXIST) {
		say("Cannot create screen capture folder %s: %s", dir, strerror(errno));
		return FALSE;
	}
	if (next_number == 0) {
		next_number = next_capture_number(dir);
		if (next_number == 0)
			return FALSE;
	}
	/* The next free number: a file may have been copied in since. */
	for (;;) {
		struct stat st;
		if (next_number > BMSPECTRUM_CAPTURE_NUMBER_MAX) {
			say("Screen capture numbering exhausted in %s", dir);
			return FALSE;
		}
		snprintf(name, BMSPECTRUM_CAPTURE_FILENAME_MAX, "%0*u-%s.png",
		         BMSPECTRUM_CAPTURE_NUMBER_WIDTH, next_number, label);
		snprintf(path, sizeof(path), "%s/%s", dir, name);
		if (stat(path, &st) != 0)
			break;
		next_number++;
	}
	f = fopen(path, "wb");
	if (f == NULL) {
		say("Cannot create screen capture %s: %s", path, strerror(errno));
		return FALSE;
	}
	written = write_png(f, pixels, pitch, w, h);
	closed = fclose(f);
	if (written && closed == 0) {
		next_number++;
		say("Screen capture saved: %s", path);
		return TRUE;
	}
	say("Cannot write screen capture %s", path);
	unlink(path);
	return FALSE;
}

/* ---- When ------------------------------------------------------------------ */

static int key_capture;

void bmspectrum_capture_key(void)
{
	key_capture = TRUE;
}

void bmspectrum_capture_frame(const uint16_t *pixels, int pitch, int w, int h)
{
	static char notice[16 + BMSPECTRUM_CAPTURE_FILENAME_MAX];
	char name[BMSPECTRUM_CAPTURE_FILENAME_MAX];
	int web = bmspectrum_web_capture_start();
	int saved;

	if (!web && !key_capture)
		return;
	key_capture = FALSE;
	saved = save_capture(pixels, pitch, w, h, name);
	if (web)
		bmspectrum_web_capture_done(saved, name);
	if (saved)
		snprintf(notice, sizeof(notice), "Saved: %s", name);
	osd_notify(saved ? notice : "Screen capture failed");
}
