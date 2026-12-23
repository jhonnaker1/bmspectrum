/*
 * diskio_test.c - tests src/port/diskio.c on the PC (run_tests.sh).
 *
 *   diskio_test FOLDER
 *
 * Reads and writes a hard disk image in FOLDER through libspectrum's file
 * functions, as its ide.c does, and compares each read, and the file at the
 * end, with a copy in memory. The system's read() and write() can be made to
 * fail, and are counted.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <unistd.h>

static int fail_writes;         /* the next so many */
static int short_writes;        /* only half of each is taken */
static unsigned n_reads, n_writes;

static ssize_t test_read(int fd, void *data, size_t size)
{
	n_reads++;
	return read(fd, data, size);
}

static ssize_t test_write(int fd, const void *data, size_t size)
{
	n_writes++;
	if (fail_writes > 0) {
		fail_writes--;
		return -1;
	}
	return write(fd, data, short_writes && size > 1 ? size / 2 : size);
}

#define read test_read
#define write test_write
#include "../../src/port/diskio.c"
#undef read
#undef write

#define SECTORS 4096

static double now;
double host_time(void) { return now += 0.0001; }
void host_log(const char *message) { printf("%s\n", message); }

static const libspectrum_fs_operations *fs = &libspectrum_fs;
static char path[1000];
static uint8_t model[1024 + SECTORS * 512], buffer[sizeof model];
static size_t model_size;
static int failed;

static void check(int ok, const char *what)
{
	if (!ok) {
		printf("FAILED: %s\n", what);
		failed = 1;
	}
}

static unsigned random_number(unsigned below)
{
	static uint32_t x = 2463534242u;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return x % below;
}

static libspectrum_fs_handle *start(size_t header)
{
	libspectrum_fs_handle *h = NULL;
	size_t i;
	FILE *f = fopen(path, "wb");
	model_size = header + SECTORS * 512;
	for (i = 0; i < model_size; i++)
		model[i] = (uint8_t) random_number(256);
	memcpy(model, "RS-IDE\x1a", 7);
	check(f != NULL && fwrite(model, 1, model_size, f) == model_size && fclose(f) == 0,
	      "the image is made");
	check(fs->open(path, LIBSPECTRUM_FS_READ_WRITE, &h) == 0 && images != NULL,
	      "the image opens as one");
	n_reads = n_writes = 0;
	return h;
}

static int same_as_file(void)
{
	FILE *f = fopen(path, "rb");
	size_t n = fread(buffer, 1, sizeof buffer, f);
	fclose(f);
	return n == model_size && memcmp(buffer, model, n) == 0;
}

static int read_sector(libspectrum_fs_handle *h, size_t at, size_t size)
{
	uint8_t data[2048];
	return fs->seek(h, (int64_t) at, LIBSPECTRUM_FS_START) == 0
	       && fs->read_exact(h, data, size) == 0 && memcmp(data, model + at, size) == 0;
}

static int write_sector(libspectrum_fs_handle *h, size_t at, size_t size)
{
	uint8_t data[2048];
	size_t i;
	for (i = 0; i < size; i++)
		data[i] = (uint8_t) random_number(256);
	if (fs->seek(h, (int64_t) at, LIBSPECTRUM_FS_START) != 0 || fs->write_exact(h, data, size) != 0)
		return 0;
	memcpy(model + at, data, size);
	return 1;
}

/* Random reads and writes, some near one another, with writes that fail. */
static void test_random(size_t header, size_t sector)
{
	libspectrum_fs_handle *h = start(header);
	size_t count = (model_size - header) / sector, at = 0;
	int i, ok = 1;
	for (i = 0; i < 200000 && ok; i++) {
		at = random_number(8) != 0 ? (at + 1) % count : random_number((unsigned) count);
		switch (random_number(100)) {
		case 0: fail_writes = (int) random_number(3); diskio_flush(); break;
		case 1: diskio_tick(); break;
		case 2: short_writes = !short_writes; break;
		case 3: ok = read_sector(h, header + at * sector / 2, 2000 % (model_size - header - at * sector / 2)); break;
		case 4:
			/* Across two sectors: what waits has to be written first. */
			fail_writes = 0;
			ok = at + 1 == count || write_sector(h, header + at * sector + 10, sector);
			break;
		default:
			if (random_number(3) == 0) {
				fail_writes = 0;
				ok = write_sector(h, header + at * sector, sector);
			} else
				ok = read_sector(h, header + at * sector, sector);
		}
	}
	check(ok, "random reads and writes give what they should");
	fail_writes = short_writes = 0;
	check(fs->close(h) == 0 && images == NULL, "the image closes");
	check(same_as_file(), "the file is what it should be after random writes");
}

/* 482 sectors in the order libspectrum commits them (241 hash buckets). */
static void test_commit(void)
{
	libspectrum_fs_handle *h = start(534);
	int i, ok = 1;
	for (i = 0; i < 241; i++)
		ok = ok && write_sector(h, 534 + (size_t) i * 512, 512)
		     && write_sector(h, 534 + (size_t) (i + 241) * 512, 512);
	check(ok && n_writes == 0 && diskio_waiting(), "a commit waits");
	check(read_sector(h, 534 + 100 * 512, 512), "a read sees what waits");
	check(diskio_flush() && !diskio_waiting() && n_writes == 4, "482 sectors are 4 writes");
	check(same_as_file(), "they are in the file");
	n_reads = 0;
	for (i = 1000; i < 2000; i++)
		ok = ok && read_sector(h, 534 + (size_t) i * 512, 512);
	check(ok && n_reads <= 20, "1000 sectors in a row are 20 reads or fewer");
	fs->close(h);
}

static void test_failures(void)
{
	libspectrum_fs_handle *h = start(534);
	int64_t length;
	int i, ok = 1;
	for (i = 0; i < 300; i++)
		ok = ok && write_sector(h, 534 + (size_t) i * 2 * 512, 512);
	fail_writes = 1;
	check(ok && !diskio_flush() && diskio_waiting(), "a failed write is told, and kept");
	for (i = 0; i < 600; i++)
		ok = ok && read_sector(h, 534 + (size_t) i * 512, 512);
	check(ok, "what couldn't be written is still read");
	check(diskio_flush() && !diskio_waiting() && same_as_file(), "the next flush writes it");

	/* More than there is room for, on a card that takes nothing. */
	fail_writes = 1000000;
	for (i = 0; i < MAX_WAITING; i++)
		ok = ok && write_sector(h, 534 + (size_t) i * 512, 512);
	check(ok && !write_sector(h, 534 + (size_t) i * 512, 512), "when full, a write fails");
	fail_writes = 0;
	check(write_sector(h, 534 + (size_t) i * 512, 512) && diskio_flush() && same_as_file(),
	      "and works again once the card does");

	/* A read past the end, and a write that makes the file longer. */
	check(fs->seek(h, (int64_t) model_size, LIBSPECTRUM_FS_START) == 0
	      && fs->read_exact(h, buffer, 512) != 0, "a read past the end fails");
	check(write_sector(h, model_size - 100, 200), "the image can grow");
	model_size += 100;
	check(fs->length(h, &length) == 0 && length == (int64_t) model_size && same_as_file(),
	      "a longer image is written at once");

	/* Written when it is closed, or the loss told. */
	ok = write_sector(h, 534, 512);
	check(ok && fs->close(h) == 0 && same_as_file(), "closing writes what waits");
	check(fs->open(path, LIBSPECTRUM_FS_READ_WRITE, &h) == 0 && write_sector(h, 534, 512),
	      "the image opens again");
	fail_writes = 1;
	check(fs->close(h) != 0 && images == NULL, "a loss at closing is told");
	fail_writes = 0;
}

/* Anything else is the C library's. */
static void test_other_files(void)
{
	libspectrum_fs_handle *h;
	int64_t n = 0;
	int yes = 0;
	size_t i;
	for (i = 0; i < sizeof model; i++)
		model[i] = (uint8_t) random_number(256);
	model_size = 819200;
	check(fs->open(path, LIBSPECTRUM_FS_WRITE, &h) == 0
	      && fs->write_exact(h, model, model_size) == 0 && fs->close(h) == 0 && same_as_file(),
	      "a floppy disk's file is written");
	check(fs->open(path, LIBSPECTRUM_FS_READ, &h) == 0 && fs->length(h, &n) == 0
	      && n == (int64_t) model_size && fs->read_exact(h, buffer, model_size) == 0
	      && memcmp(buffer, model, model_size) == 0 && fs->close(h) == 0, "and read");
	check(fs->open(path, LIBSPECTRUM_FS_READ_WRITE, &h) == 0 && images == NULL
	      && write_sector(h, 1000, 10) && read_sector(h, 990, 100)
	      && fs->tell(h, &n) == 0 && n == 1090 && fs->close(h) == 0 && same_as_file(),
	      "a file changed that isn't a hard disk image");
	check(fs->open(path, LIBSPECTRUM_FS_APPEND, &h) == 0
	      && fs->write_exact(h, model + model_size, 5) == 0 && fs->close(h) == 0, "appended to");
	model_size += 5;
	check(same_as_file(), "at its end");
	check(fs->exists(path, &yes) == 0 && yes && fs->writable(path, &yes) == 0 && yes
	      && fs->unlink(path) == 0 && fs->exists(path, &yes) == 0 && !yes,
	      "a file is there, and then isn't");
	check(fs->open(path, LIBSPECTRUM_FS_READ_WRITE, &h) != 0
	      && fs->open(path, LIBSPECTRUM_FS_READ, &h) != 0, "one that isn't there doesn't open");
}

int main(int argc, char **argv)
{
	if (argc != 2)
		return 2;
	snprintf(path, sizeof path, "%s/diskio.hdf", argv[1]);
	check(diskio_install(), "libspectrum takes the functions");
	test_random(534, 512);
	test_random(128, 512);
	test_random(128, 256);
	test_commit();
	test_failures();
	test_other_files();
	return failed;
}
