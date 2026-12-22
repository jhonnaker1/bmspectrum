/*
 * posix_extra.c - a POSIX function libspectrum and the port use that
 * circle-newlib lacks.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for
 * the Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

/* A simple version on top of stat(). */
int access(const char *path, int mode)
{
	struct stat st;
	if (stat(path, &st) != 0)
		return -1;
	if ((mode & W_OK) && !(st.st_mode & S_IWUSR)) {
		errno = EACCES;
		return -1;
	}
	return 0;
}
