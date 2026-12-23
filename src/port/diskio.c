/*
 * diskio.c - Fuse's and libspectrum's files, read and written in big pieces.
 *
 * The emulator waits for the SD card (or USB stick) whenever a file is read
 * or written, a card takes 2 to 3 ms for each write, however small, and the
 * C library's own buffer is 512 bytes. libspectrum opens every file of
 * Fuse's through a table of functions that a program can replace
 * (libspectrum_fs_install()); these are BMSpectrum's. After BMApple2's
 * imgfile.c and BMNeXT's diskcache.c.
 *
 * Hard disk images (.hdf), which libspectrum reads and writes a sector at a
 * time:
 *
 * - libspectrum keeps changed sectors in memory until drives.c has them
 *   committed, once a second, and then writes them in no useful order. They
 *   are gathered here, up to MAX_WAITING of them, and diskio_flush(), which
 *   drives.c calls next, writes them in the order they have in the file,
 *   those that follow one another together.
 * - What can't be written stays here, is what a read returns, and is tried
 *   again at the next flush. It is lost only if the image is closed.
 * - A read fetches FETCH_MIN at first, and twice as much each time the
 *   Spectrum reads on past what was fetched, up to READ_SIZE. Fetches start
 *   at a multiple of 512 bytes, which an .hdf's sectors usually don't:
 *   FatFs then reads straight into the buffer.
 *
 * Any other file goes through the C library with a bigger buffer.
 *
 * All of it runs on the emulator's core.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <libspectrum.h>

#include "../host.h"
#include "diskio.h"

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

#define FILE_BUFFER  (32 * 1024)

#define BLOCK        512
#define MAX_WAITING  1024
#define WRITE_SIZE   (64 * 1024)
#define READ_SIZE    (32 * 1024)
#define FETCH_MIN    (4 * 1024)
#define READERS      4

#define REPORT_EVERY 30.0       /* seconds */

#define OK       LIBSPECTRUM_ERROR_NONE
#define IO_ERROR LIBSPECTRUM_ERROR_UNKNOWN
#define INVALID  LIBSPECTRUM_ERROR_INVALID

/* A write waiting: LENGTH bytes for OFFSET. */
struct block {
	int64_t offset;
	size_t length;
	uint8_t data[BLOCK];
};

/* What was read ahead: LENGTH bytes at START; the last fetch was of FETCH. */
struct reader {
	int64_t start;
	size_t length, fetch;
	unsigned used;
	int recent;             /* used since diskio_tick() */
	uint8_t data[READ_SIZE] __attribute__((aligned(64)));
};

struct image {
	struct image *next;
	int fd;
	int64_t size;
	/* No two of the blocks waiting overlap. */
	struct block *waiting;
	int n_waiting, room;
	struct reader readers[READERS];
	unsigned use_count;
	uint8_t gathered[WRITE_SIZE] __attribute__((aligned(64)));
};

/* An open file: one of the two. */
struct file {
	FILE *stream;
	struct image *image;
	int64_t position;       /* in the image */
};

static struct image *images;

/* For the log: what the Spectrum asked for, and what was done on the card. */
static struct times {
	unsigned count, pieces;
	double total, longest;
} times[2]; /* reads, writes */
static double last_report;

static void waited(int write, double start)
{
	struct times *t = &times[write];
	double took = host_time() - start;
	t->pieces++;
	t->total += took;
	if (took > t->longest)
		t->longest = took;
}

/* ---- The card ------------------------------------------------------------- */

static int go_to(struct image *im, int64_t offset)
{
	/* off_t has 32 bits on the 32-bit boards. */
	if ((int64_t) (off_t) offset != offset) {
		errno = EFBIG;
		return FALSE;
	}
	return lseek(im->fd, (off_t) offset, SEEK_SET) == (off_t) offset;
}

/* Reads up to SIZE bytes (fewer at the file's end). Returns how many, or
   -1 on an error. */
static int64_t card_read(struct image *im, int64_t offset, uint8_t *data, size_t size)
{
	size_t done = 0;
	double start = host_time();
	if (!go_to(im, offset))
		return -1;
	while (done < size) {
		ssize_t n = read(im->fd, data + done, size - done);
		if (n < 0)
			return -1;
		if (n == 0)
			break;
		done += (size_t) n;
	}
	waited(0, start);
	return (int64_t) done;
}

static int card_write(struct image *im, int64_t offset, const uint8_t *data, size_t size)
{
	size_t done = 0;
	double start = host_time();
	if (!go_to(im, offset))
		return FALSE;
	while (done < size) {
		ssize_t n = write(im->fd, data + done, size - done);
		if (n <= 0)
			return FALSE;
		done += (size_t) n;
	}
	waited(1, start);
	return TRUE;
}

/* ---- Writing hard disk images --------------------------------------------- */

static int by_offset(const void *a, const void *b)
{
	const struct block *x = a, *y = b;
	return x->offset < y->offset ? -1 : x->offset > y->offset;
}

static int flush_image(struct image *im)
{
	int done = 0;
	if (im->n_waiting == 0)
		return TRUE;
	qsort(im->waiting, (size_t) im->n_waiting, sizeof *im->waiting, by_offset);
	while (done < im->n_waiting) {
		int64_t start = im->waiting[done].offset;
		size_t length = 0;
		int i;
		for (i = done; i < im->n_waiting; i++) {
			const struct block *b = &im->waiting[i];
			if (b->offset != start + (int64_t) length || length + b->length > WRITE_SIZE)
				break;
			memcpy(im->gathered + length, b->data, b->length);
			length += b->length;
		}
		if (!card_write(im, start, im->gathered, length))
			break;
		done = i;
	}
	im->n_waiting -= done;
	memmove(im->waiting, im->waiting + done, (size_t) im->n_waiting * sizeof *im->waiting);
	return im->n_waiting == 0;
}

/* What was read ahead has to stay what the image holds. */
static void update_readers(struct image *im, int64_t offset, const uint8_t *data, size_t size)
{
	int i;
	for (i = 0; i < READERS; i++) {
		struct reader *r = &im->readers[i];
		int64_t from = offset > r->start ? offset : r->start;
		int64_t to = offset + (int64_t) size, end = r->start + (int64_t) r->length;
		if (to > end)
			to = end;
		if (from < to)
			memcpy(r->data + (from - r->start), data + (from - offset), (size_t) (to - from));
	}
}

/* Written at once: what is waiting, then this. */
static int put_now(struct image *im, int64_t offset, const uint8_t *data, size_t size)
{
	int i;
	if (!flush_image(im))
		return FALSE;
	/* Even if it fails, some of it may have been written. */
	for (i = 0; i < READERS; i++)
		im->readers[i].length = 0;
	if (!card_write(im, offset, data, size))
		return FALSE;
	if (offset + (int64_t) size > im->size)
		im->size = offset + (int64_t) size;
	return TRUE;
}

static int put(struct image *im, int64_t offset, const uint8_t *data, size_t size)
{
	struct block *b;
	int i;
	times[1].count++;
	/* One that makes the file longer isn't kept waiting: the card may be
	   full. */
	if (size > BLOCK || offset + (int64_t) size > im->size)
		return put_now(im, offset, data, size);
	for (i = 0; i < im->n_waiting; i++) {
		b = &im->waiting[i];
		if (offset >= b->offset + (int64_t) b->length || b->offset >= offset + (int64_t) size)
			continue;
		if (b->offset != offset || b->length != size)
			return put_now(im, offset, data, size);
		memcpy(b->data, data, size);
		update_readers(im, offset, data, size);
		return TRUE;
	}
	if (im->n_waiting == MAX_WAITING && !flush_image(im) && im->n_waiting == MAX_WAITING)
		return FALSE;
	if (im->n_waiting == im->room) {
		int room = im->room == 0 ? 64 : im->room * 2;
		b = realloc(im->waiting, (size_t) room * sizeof *b);
		if (b == NULL)
			return put_now(im, offset, data, size);
		im->waiting = b;
		im->room = room;
	}
	b = &im->waiting[im->n_waiting++];
	b->offset = offset;
	b->length = size;
	memcpy(b->data, data, size);
	update_readers(im, offset, data, size);
	return TRUE;
}

/* ---- Reading them --------------------------------------------------------- */

/* DATA was read from the card: puts in what is waiting to be written. */
static void add_waiting(const struct image *im, int64_t offset, uint8_t *data, size_t size)
{
	int i;
	for (i = 0; i < im->n_waiting; i++) {
		const struct block *b = &im->waiting[i];
		int64_t from = offset > b->offset ? offset : b->offset;
		int64_t to = offset + (int64_t) size, end = b->offset + (int64_t) b->length;
		if (to > end)
			to = end;
		if (from < to)
			memcpy(data + (from - offset), b->data + (from - b->offset), (size_t) (to - from));
	}
}

/* Returns how many bytes were read: fewer than SIZE at the file's end, -1 on
   an error. */
static int64_t get(struct image *im, int64_t offset, uint8_t *data, size_t size)
{
	struct reader *r = NULL;
	size_t fetch = FETCH_MIN, want;
	int64_t start, n;
	int i;
	times[0].count++;
	if (offset >= im->size)
		return 0;
	if ((int64_t) size > im->size - offset)
		size = (size_t) (im->size - offset);

	for (i = 0; i < READERS; i++) {
		struct reader *c = &im->readers[i];
		int64_t end = c->start + (int64_t) c->length;
		if (c->length == 0)
			continue;
		if (offset >= c->start && offset + (int64_t) size <= end) {
			memcpy(data, c->data + (offset - c->start), size);
			c->used = ++im->use_count;
			c->recent = TRUE;
			return (int64_t) size;
		}
		/* Reading on past its end: more this time, in its place. */
		if (offset > c->start && offset <= end) {
			r = c;
			fetch = c->fetch * 2 <= READ_SIZE ? c->fetch * 2 : READ_SIZE;
		}
	}
	if (r == NULL) {
		r = &im->readers[0];
		for (i = 0; i < READERS; i++) {
			if (im->readers[i].length == 0) {
				r = &im->readers[i];
				break;
			}
			if (im->readers[i].used < r->used)
				r = &im->readers[i];
		}
	}

	start = offset - offset % BLOCK;
	want = (size_t) (offset - start) + size;
	if (want > fetch)
		fetch = (want + BLOCK - 1) / BLOCK * BLOCK;
	n = -1;
	if (fetch <= READ_SIZE) {
		r->length = 0;
		n = card_read(im, start, r->data, fetch);
	}
	if (n < (int64_t) want) {
		/* Too big, or perhaps only what is after it can't be read. */
		n = card_read(im, offset, data, size);
		if (n > 0)
			add_waiting(im, offset, data, (size_t) n);
		return n;
	}
	add_waiting(im, start, r->data, (size_t) n);
	r->start = start;
	r->length = (size_t) n;
	r->fetch = fetch;
	r->used = ++im->use_count;
	r->recent = TRUE;
	memcpy(data, r->data + (offset - start), size);
	return (int64_t) size;
}

/* ---- Opening and closing them --------------------------------------------- */

/* The file at PATH as a hard disk image, or NULL if it isn't one. */
static struct image *open_image(const char *path)
{
	struct image *im;
	char signature[7];
	off_t size;
	int fd = open(path, O_RDWR);
	if (fd < 0)
		return NULL;
	if (read(fd, signature, sizeof signature) != (ssize_t) sizeof signature
	    || memcmp(signature, "RS-IDE\x1a", sizeof signature) != 0
	    || (size = lseek(fd, 0, SEEK_END)) < 0
	    || (im = calloc(1, sizeof *im)) == NULL) {
		close(fd);
		return NULL;
	}
	im->fd = fd;
	im->size = size;
	im->next = images;
	images = im;
	return im;
}

static int close_image(struct image *im)
{
	struct image **p;
	int ok = flush_image(im);
	if (!ok) {
		char text[100];
		snprintf(text, sizeof text, "BMSpectrum: Hard disk image closed: %d sectors lost",
		         im->n_waiting);
		host_log(text);
	}
	for (p = &images; *p != im; p = &(*p)->next)
		;
	*p = im->next;
	ok = close(im->fd) == 0 && ok;
	free(im->waiting);
	free(im);
	return ok;
}

int diskio_flush(void)
{
	struct image *im;
	int ok = TRUE;
	for (im = images; im != NULL; im = im->next)
		ok = flush_image(im) && ok;
	return ok;
}

int diskio_waiting(void)
{
	const struct image *im;
	for (im = images; im != NULL; im = im->next)
		if (im->n_waiting > 0)
			return TRUE;
	return FALSE;
}

void diskio_tick(void)
{
	struct image *im;
	double now = host_time();
	int i;
	/* An image may be changed by others (the web UI). */
	for (im = images; im != NULL; im = im->next)
		for (i = 0; i < READERS; i++) {
			if (!im->readers[i].recent)
				im->readers[i].length = 0;
			im->readers[i].recent = FALSE;
		}
	if (now - last_report < REPORT_EVERY)
		return;
	last_report = now;
	if (times[0].count > 0 || times[1].count > 0) {
		char text[200];
		snprintf(text, sizeof text,
		         "BMSpectrum: Hard disk: %u reads in %u pieces, %d ms (longest %.1f), "
		         "%u writes in %u pieces, %d ms (longest %.1f)",
		         times[0].count, times[0].pieces, (int) (times[0].total * 1000.0 + 0.5),
		         times[0].longest * 1000.0,
		         times[1].count, times[1].pieces, (int) (times[1].total * 1000.0 + 0.5),
		         times[1].longest * 1000.0);
		host_log(text);
		memset(times, 0, sizeof times);
	}
}

/* ---- libspectrum's file functions ------------------------------------------- */

FILE *diskio_fopen(const char *path, const char *mode)
{
	FILE *f = fopen(path, mode);
	/* Without the memory for it, the buffer stays small. */
	if (f != NULL)
		setvbuf(f, NULL, _IOFBF, FILE_BUFFER);
	return f;
}

static libspectrum_error fs_open(void *ctx, const char *name, libspectrum_fs_mode mode,
                                 void **handle)
{
	static const char *const modes[] = {"rb", "wb", "rb+", "ab"};
	struct file *f = calloc(1, sizeof *f);
	(void) ctx;
	*handle = NULL;
	if (f == NULL)
		return LIBSPECTRUM_ERROR_MEMORY;
	if (mode == LIBSPECTRUM_FS_READ_WRITE)
		f->image = open_image(name);
	if (f->image == NULL && (f->stream = diskio_fopen(name, modes[mode])) == NULL) {
		free(f);
		return IO_ERROR;
	}
	*handle = f;
	return OK;
}

static libspectrum_error fs_read(void *ctx, void *handle, void *buffer, size_t requested,
                                 size_t *transferred)
{
	struct file *f = handle;
	int64_t n;
	(void) ctx;
	*transferred = 0;
	if (f->image == NULL) {
		*transferred = fread(buffer, 1, requested, f->stream);
		return ferror(f->stream) ? IO_ERROR : OK;
	}
	n = get(f->image, f->position, buffer, requested);
	if (n < 0)
		return IO_ERROR;
	f->position += n;
	*transferred = (size_t) n;
	return OK;
}

static libspectrum_error fs_write(void *ctx, void *handle, const void *buffer, size_t requested,
                                  size_t *transferred)
{
	struct file *f = handle;
	(void) ctx;
	*transferred = 0;
	if (f->image == NULL) {
		*transferred = fwrite(buffer, 1, requested, f->stream);
		return ferror(f->stream) ? IO_ERROR : OK;
	}
	if (!put(f->image, f->position, buffer, requested))
		return IO_ERROR;
	f->position += (int64_t) requested;
	*transferred = requested;
	return OK;
}

static libspectrum_error fs_seek(void *ctx, void *handle, int64_t offset,
                                 libspectrum_fs_origin origin)
{
	static const int origins[] = {SEEK_SET, SEEK_CUR, SEEK_END};
	struct file *f = handle;
	(void) ctx;
	if ((int64_t) (off_t) offset != offset)
		return INVALID;
	if (f->image == NULL)
		return fseeko(f->stream, (off_t) offset, origins[origin]) ? IO_ERROR : OK;
	if (origin == LIBSPECTRUM_FS_CURRENT)
		offset += f->position;
	else if (origin == LIBSPECTRUM_FS_END)
		offset += f->image->size;
	if (offset < 0)
		return INVALID;
	f->position = offset;
	return OK;
}

static libspectrum_error fs_tell(void *ctx, void *handle, int64_t *position)
{
	struct file *f = handle;
	(void) ctx;
	*position = f->image != NULL ? f->position : (int64_t) ftello(f->stream);
	return *position < 0 ? IO_ERROR : OK;
}

static libspectrum_error fs_length(void *ctx, void *handle, int64_t *length)
{
	struct file *f = handle;
	int64_t saved, end;
	int back;
	(void) ctx;
	if (f->image != NULL) {
		*length = f->image->size;
		return OK;
	}
	saved = ftello(f->stream);
	if (saved < 0)
		return IO_ERROR;
	end = fseeko(f->stream, 0, SEEK_END) == 0 ? (int64_t) ftello(f->stream) : -1;
	back = fseeko(f->stream, (off_t) saved, SEEK_SET) == 0;
	if (end < 0 || !back)
		return IO_ERROR;
	*length = end;
	return OK;
}

static libspectrum_error fs_flush(void *ctx, void *handle)
{
	struct file *f = handle;
	(void) ctx;
	if (f->image != NULL)
		return flush_image(f->image) ? OK : IO_ERROR;
	return fflush(f->stream) ? IO_ERROR : OK;
}

static libspectrum_error fs_close(void *ctx, void *handle)
{
	struct file *f = handle;
	int ok;
	(void) ctx;
	ok = f->image != NULL ? close_image(f->image) : fclose(f->stream) == 0;
	free(f);
	return ok ? OK : IO_ERROR;
}

/* These three are as libspectrum's own. */

static libspectrum_error fs_exists(void *ctx, const char *name, int *exists)
{
	struct stat st;
	(void) ctx;
	*exists = stat(name, &st) == 0;
	return *exists || errno == ENOENT || errno == ENOTDIR ? OK : IO_ERROR;
}

static libspectrum_error fs_unlink(void *ctx, const char *name)
{
	(void) ctx;
	return unlink(name) ? IO_ERROR : OK;
}

static libspectrum_error fs_writable(void *ctx, const char *name, int *writable)
{
	struct stat st;
	(void) ctx;
	if (stat(name, &st) != 0)
		return IO_ERROR;
	*writable = access(name, W_OK) == 0;
	return *writable || errno == EACCES || errno == EROFS ? OK : IO_ERROR;
}

int diskio_install(void)
{
	static const libspectrum_fs_backend backend = {
		fs_open, fs_read, fs_write, fs_length, fs_seek, fs_tell, fs_flush, fs_close,
		fs_exists, fs_unlink, fs_writable
	};
	return libspectrum_fs_install(&backend, NULL) == OK;
}
