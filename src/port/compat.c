/*
 * compat.c - Fuse's operating system services, for the Pi.
 *
 * Fuse keeps what differs between systems in compat/ (compat.h); its Unix
 * versions (compat/unix) want a home folder, the time of day and uname(),
 * which a bare metal Pi hasn't. These are BMSpectrum's: everything is on
 * the SD card (bmspectrum_sd_root), and the clock is the host's. The PC
 * simulator uses Fuse's Unix versions instead.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "compat.h"

#include "bmspectrum.h"
#include "../host.h"

/* ---- Files ------------------------------------------------------------------ */

const char *compat_get_temp_path(void)
{
	return bmspectrum_sd_root();
}

const char *compat_get_config_path(void)
{
	return bmspectrum_sd_root();
}

const char *compat_get_fallback_config_path(void)
{
	return bmspectrum_sd_root();
}

int compat_is_absolute_path(const char *path)
{
	return path[0] == '/';
}

/* Where Fuse looks for its own files (ROMs, mostly supplied by
   platform.c's ROM provider anyway): roms/, lib/ or ui/widget/ on the
   card. */
int compat_get_next_path(path_context *ctx)
{
	const char *segment;
	if (ctx->state++ != 0)
		return 0;
	switch (ctx->type) {
	case UTILS_AUXILIARY_LIB: segment = "lib"; break;
	case UTILS_AUXILIARY_ROM: segment = "roms"; break;
	case UTILS_AUXILIARY_WIDGET: segment = "ui/widget"; break;
	default: return 0;
	}
	bmspectrum_sd_path(ctx->path, sizeof ctx->path, segment);
	return 1;
}

compat_dir compat_opendir(const char *path)
{
	return opendir(path);
}

compat_dir_result_t compat_readdir(compat_dir directory, char *name, size_t length)
{
	struct dirent *entry;
	errno = 0;
	entry = readdir(directory);
	if (entry == NULL)
		return errno == 0 ? COMPAT_DIR_RESULT_END : COMPAT_DIR_RESULT_ERROR;
	snprintf(name, length, "%s", entry->d_name);
	return COMPAT_DIR_RESULT_OK;
}

int compat_closedir(compat_dir directory)
{
	return closedir(directory);
}

int compat_osname(char *buffer, size_t length)
{
	snprintf(buffer, length, "BMSpectrum (Circle, Raspberry Pi)");
	return 0;
}

/* ---- Time ------------------------------------------------------------------- */

double compat_timer_get_time(void)
{
	return host_time();
}

void compat_timer_sleep(int ms)
{
	if (ms > 0)
		host_sleep_us((unsigned) ms * 1000u);
}

long long compat_monotonic_time_us(void)
{
	return (long long) (host_time() * 1e6);
}
