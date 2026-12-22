/*
 * web_requests.c - the web UI's media and screen capture requests, done by
 * the emulator between frames.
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
 * Source: BMA800XL's src/port/webui_requests.c (the media queue and record,
 * and the screen capture's states). The queue of media requests follows
 * BMC64's emu_media_interrupt() (third_party/common/ui.c).
 *
 * Modified for BMSpectrum: its drives, microdrives, tape, cartridges and hard disk; the
 * reboot, power off, hard reset and autostart requests stay in platform.c.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "bmspectrum.h"
#include "osd.h"
#include "peripherals.h"
#include "web_requests.h"

/* ---- Screen captures ------------------------------------------------------ */

enum {
	CAPTURE_IDLE, CAPTURE_QUEUED, CAPTURE_SAVING, CAPTURE_SAVED,
	CAPTURE_FAILED, CAPTURE_ABANDONED
};
static int web_capture_state;
static char web_capture_name[BMSPECTRUM_CAPTURE_FILENAME_MAX];

static int change_capture_state(int from, int to)
{
	return __atomic_compare_exchange_n(&web_capture_state, &from, to, 0,
	                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int bmspectrum_request_screen_capture(void)
{
	return change_capture_state(CAPTURE_IDLE, CAPTURE_QUEUED);
}

enum bmspectrum_capture_result bmspectrum_screen_capture_result(
	char name[BMSPECTRUM_CAPTURE_FILENAME_MAX], int timeout)
{
	for (;;) {
		int state = __atomic_load_n(&web_capture_state, __ATOMIC_ACQUIRE);
		if (state == CAPTURE_SAVED || state == CAPTURE_FAILED) {
			if (state == CAPTURE_SAVED)
				strcpy(name, web_capture_name);
			__atomic_store_n(&web_capture_state, CAPTURE_IDLE, __ATOMIC_RELEASE);
			return state == CAPTURE_SAVED ? BMSPECTRUM_CAPTURE_SAVED : BMSPECTRUM_CAPTURE_FAILED;
		}
		if (!timeout)
			return BMSPECTRUM_CAPTURE_PENDING;
		if (state == CAPTURE_IDLE || state == CAPTURE_ABANDONED ||
		    (state == CAPTURE_QUEUED && change_capture_state(state, CAPTURE_IDLE)) ||
		    (state == CAPTURE_SAVING && change_capture_state(state, CAPTURE_ABANDONED)))
			return BMSPECTRUM_CAPTURE_TIMED_OUT;
	}
}

int bmspectrum_web_capture_waiting(void)
{
	return __atomic_load_n(&web_capture_state, __ATOMIC_ACQUIRE) == CAPTURE_QUEUED;
}

int bmspectrum_web_capture_start(void)
{
	return change_capture_state(CAPTURE_QUEUED, CAPTURE_SAVING);
}

void bmspectrum_web_capture_done(int saved, const char *name)
{
	if (saved)
		snprintf(web_capture_name, sizeof(web_capture_name), "%s", name);
	/* Given up by the web UI: ready for the next one. */
	if (!change_capture_state(CAPTURE_SAVING, saved ? CAPTURE_SAVED : CAPTURE_FAILED))
		__atomic_store_n(&web_capture_state, CAPTURE_IDLE, __ATOMIC_RELEASE);
}

/* ---- Media ---------------------------------------------------------------- */

enum {
	MEDIA_DISK_INSERT, MEDIA_DISK_EJECT, MEDIA_MDR_INSERT, MEDIA_MDR_EJECT, MEDIA_TAPE_INSERT,
	MEDIA_TAPE_EJECT, MEDIA_HD_INSERT, MEDIA_HD_EJECT, MEDIA_CART_EJECT
};

struct media_request {
	int what;
	int unit;
	char path[BMSPECTRUM_MEDIA_PATH_MAX];
};

/* A ring of requests with one writer, the web UI (a Circle task), and one
   reader, the emulator. The counters only go up. */
static struct media_request media_queue[BMSPECTRUM_MEDIA_QUEUE];
static unsigned media_queued;
static unsigned media_done;

/* What is in the machine, brought up to date by the emulator when the web
   UI asks, copied out under media_lock by the web UI. Tickets count the
   refreshes asked for and done; they only go up. */
static struct bmspectrum_media media_shown;
static int media_lock;
static unsigned media_wanted;
static unsigned media_filled;

static int queue_media(int what, int unit, const char *path)
{
	unsigned queued = __atomic_load_n(&media_queued, __ATOMIC_RELAXED);
	struct media_request *request;

	if (path != NULL && strlen(path) >= sizeof(request->path))
		return FALSE;
	if (queued - __atomic_load_n(&media_done, __ATOMIC_ACQUIRE) >= BMSPECTRUM_MEDIA_QUEUE)
		return FALSE;
	request = &media_queue[queued % BMSPECTRUM_MEDIA_QUEUE];
	request->what = what;
	request->unit = unit;
	snprintf(request->path, sizeof(request->path), "%s", path != NULL ? path : "");
	__atomic_store_n(&media_queued, queued + 1, __ATOMIC_RELEASE);
	return TRUE;
}

int bmspectrum_request_disk_insert(int unit, const char *path)
{
	return queue_media(MEDIA_DISK_INSERT, unit, path);
}

int bmspectrum_request_disk_eject(int unit)
{
	return queue_media(MEDIA_DISK_EJECT, unit, NULL);
}

int bmspectrum_request_microdrive_insert(int unit, const char *path)
{
	return queue_media(MEDIA_MDR_INSERT, unit, path);
}

int bmspectrum_request_microdrive_eject(int unit)
{
	return queue_media(MEDIA_MDR_EJECT, unit, NULL);
}

int bmspectrum_request_tape_insert(const char *path)
{
	return queue_media(MEDIA_TAPE_INSERT, 0, path);
}

int bmspectrum_request_tape_eject(void)
{
	return queue_media(MEDIA_TAPE_EJECT, 0, NULL);
}

int bmspectrum_request_cartridge_eject(int unit)
{
	return queue_media(MEDIA_CART_EJECT, unit, NULL);
}

int bmspectrum_request_hard_disk_insert(const char *path)
{
	return queue_media(MEDIA_HD_INSERT, 0, path);
}

int bmspectrum_request_hard_disk_eject(void)
{
	return queue_media(MEDIA_HD_EJECT, 0, NULL);
}

static void lock_media(void)
{
	while (__atomic_exchange_n(&media_lock, 1, __ATOMIC_ACQUIRE))
		;
}

static void unlock_media(void)
{
	__atomic_store_n(&media_lock, 0, __ATOMIC_RELEASE);
}

unsigned bmspectrum_request_media(void)
{
	return __atomic_add_fetch(&media_wanted, 1, __ATOMIC_ACQ_REL);
}

int bmspectrum_media_get(unsigned ticket, struct bmspectrum_media *media)
{
	int filled = (int) (__atomic_load_n(&media_filled, __ATOMIC_ACQUIRE) - ticket) >= 0;
	lock_media();
	*media = media_shown;
	unlock_media();
	return filled;
}

/* A copy is made off to the side, and the lock only held to put it in. */
static void update_media(void)
{
	static struct bmspectrum_media now;
	bmspectrum_media_read(&now);
	if (memcmp(&now, &media_shown, sizeof(now)) != 0) {
		lock_media();
		media_shown = now;
		unlock_media();
	}
}

static void log_media(const char *what, const char *path)
{
	char text[BMSPECTRUM_MEDIA_PATH_MAX + 80];
	snprintf(text, sizeof text, "Web UI: %s %s", what, path);
	host_log(text);
}

/* Fuse tells nobody else when a file is no good. */
static void check_media(int ok, const char *path)
{
	const char *slash = strrchr(path, '/');
	char text[BMSPECTRUM_MEDIA_PATH_MAX + 40];
	if (ok)
		return;
	log_media("can't use", path);
	snprintf(text, sizeof text, "Can't use %s", slash != NULL ? slash + 1 : path);
	osd_notify(text);
}

/* The drive or microdrive UNIT is one the machine has now. */
static int have_unit(const struct bmspectrum_media *now, int microdrive, int unit)
{
	int i;
	if (microdrive)
		return unit >= 0 && unit < now->microdrives;
	for (i = 0; i < now->drives; i++)
		if (now->drive[i].unit == unit)
			return TRUE;
	return FALSE;
}

static void do_media_request(const struct media_request *request)
{
	static struct bmspectrum_media now;
	int unit = request->unit, i;
	int controller = unit / BMSPECTRUM_MEDIA_SLOTS, slot = unit % BMSPECTRUM_MEDIA_SLOTS;
	const char *path = request->path;

	bmspectrum_media_read(&now);
	switch (request->what) {
	case MEDIA_DISK_INSERT:
		log_media("insert disk", path);
		check_media(have_unit(&now, FALSE, unit)
		            && bmspectrum_insert_disk(controller, slot, path), path);
		break;
	case MEDIA_DISK_EJECT:
		log_media("eject disk", "");
		if (have_unit(&now, FALSE, unit))
			bmspectrum_eject_disk(controller, slot);
		break;
	case MEDIA_MDR_INSERT:
		log_media("insert microdrive cartridge", path);
		/* Not the same file in two drives. */
		for (i = 0; i < now.microdrives; i++)
			if (i != unit && strcmp(now.microdrive[i], path) == 0)
				bmspectrum_eject_microdrive(i);
		check_media(have_unit(&now, TRUE, unit)
		            && bmspectrum_insert_microdrive(unit, path), path);
		break;
	case MEDIA_MDR_EJECT:
		log_media("eject microdrive cartridge", "");
		if (have_unit(&now, TRUE, unit))
			bmspectrum_eject_microdrive(unit);
		break;
	case MEDIA_TAPE_INSERT:
		log_media("insert tape", path);
		check_media(bmspectrum_insert_tape(path), path);
		break;
	case MEDIA_TAPE_EJECT:
		log_media("eject tape", "");
		bmspectrum_eject_tape();
		break;
	case MEDIA_CART_EJECT:
		log_media("eject cartridge", "");
		bmspectrum_eject_cartridge(unit);
		break;
	case MEDIA_HD_INSERT:
		log_media("hard disk image", path);
		check_media(now.hard_disk_interface[0] != '\0'
		            && bmspectrum_choose_hard_disk(path), path);
		break;
	case MEDIA_HD_EJECT:
		log_media("eject hard disk image", "");
		if (now.hard_disk_interface[0] != '\0')
			bmspectrum_forget_hard_disk();
		break;
	}
}

void bmspectrum_web_requests(void)
{
	unsigned done = media_done;
	unsigned wanted;

	while (done != __atomic_load_n(&media_queued, __ATOMIC_ACQUIRE)) {
		do_media_request(&media_queue[done % BMSPECTRUM_MEDIA_QUEUE]);
		__atomic_store_n(&media_done, ++done, __ATOMIC_RELEASE);
	}
	wanted = __atomic_load_n(&media_wanted, __ATOMIC_ACQUIRE);
	if (wanted != media_filled) {
		update_media();
		__atomic_store_n(&media_filled, wanted, __ATOMIC_RELEASE);
	}
}
