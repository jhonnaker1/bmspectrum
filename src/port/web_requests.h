/*
 * web_requests.h - the web UI's media and screen capture requests, done by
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
 * Sources: BMA800XL's src/port/media_request.h and
 * src/port/screen_capture_request.h. The queue of media requests follows
 * BMC64's emu_media_interrupt() (third_party/common/ui.c).
 *
 * Modified for BMSpectrum: the drives the Spectrum has, its microdrives,
 * tape, cartridges and hard disk, in one header.
 */

#ifndef BMSPECTRUM_WEB_REQUESTS_H
#define BMSPECTRUM_WEB_REQUESTS_H

#include "screen_capture_name.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BMSPECTRUM_MEDIA_DRIVES 8        /* listed at most */
#define BMSPECTRUM_MEDIA_SLOTS 4         /* a disk interface has at most */
#define BMSPECTRUM_MEDIA_MICRODRIVES 2   /* as the menu has */
#define BMSPECTRUM_MEDIA_CARTRIDGES 2    /* Interface 2 and the Timex dock */
#define BMSPECTRUM_MEDIA_PATH_MAX 512
/* Requests that can wait at once. */
#define BMSPECTRUM_MEDIA_QUEUE 4

/* What is in the machine. Paths are as Fuse has them; "" when nothing is
   in, or it has no file. Large: keep it out of a task's stack. */
struct bmspectrum_media {
	int drives;                  /* the machine has now */
	struct bmspectrum_media_drive {
		int unit;            /* interface * BMSPECTRUM_MEDIA_SLOTS + slot */
		int loaded;
		char name[32];       /* "+3 Disk A" */
		char path[BMSPECTRUM_MEDIA_PATH_MAX];
	} drive[BMSPECTRUM_MEDIA_DRIVES];
	int microdrives;             /* 0 without an Interface 1 */
	char microdrive[BMSPECTRUM_MEDIA_MICRODRIVES][BMSPECTRUM_MEDIA_PATH_MAX];
	int tape_present;
	char tape[BMSPECTRUM_MEDIA_PATH_MAX];
	/* A cartridge that a snapshot brought has no file. */
	struct bmspectrum_media_cartridge {
		int loaded;
		char name[16];       /* where it goes: "Interface 2" */
		char path[BMSPECTRUM_MEDIA_PATH_MAX];
	} cartridge[BMSPECTRUM_MEDIA_CARTRIDGES];
	/* The hard disk interface fitted, or "", and its image. */
	char hard_disk_interface[48];
	char hard_disk[BMSPECTRUM_MEDIA_PATH_MAX];
};

/* Asks the emulator to bring the record of what is in the machine up to
   date, at the end of its current frame or at once while a menu is open.
   Returns a ticket for bmspectrum_media_get(). Several callers may ask at
   once. */
unsigned bmspectrum_request_media(void);

/* Copies the record. Returns TRUE if it was brought up to date after
   TICKET was asked for, FALSE if that hasn't happened yet: the caller
   waits and tries again, or after a timeout uses the older copy. */
int bmspectrum_media_get(unsigned ticket, struct bmspectrum_media *media);

/* Each queues a request and returns FALSE if BMSPECTRUM_MEDIA_QUEUE are
   already waiting. They are done in the order sent, also while a menu is
   open, without closing it. UNIT is a drive's in struct bmspectrum_media, or
   a microdrive or cartridge from 0. Whether a file could be used is only seen in
   bmspectrum_media_get() afterwards, and in the log. */
int bmspectrum_request_disk_insert(int unit, const char *path);
int bmspectrum_request_disk_eject(int unit);
int bmspectrum_request_microdrive_insert(int unit, const char *path);
int bmspectrum_request_microdrive_eject(int unit);
int bmspectrum_request_tape_insert(const char *path);
int bmspectrum_request_tape_eject(void);
/* Resets the Spectrum. */
int bmspectrum_request_cartridge_eject(int unit);
/* Kept for the next boot, as in the menu. Ignored while no hard disk
   interface is fitted. */
int bmspectrum_request_hard_disk_insert(const char *path);
int bmspectrum_request_hard_disk_eject(void);

#define BMSPECTRUM_CAPTURE_FILENAME_MAX \
	(BMSPECTRUM_CAPTURE_NUMBER_WIDTH + 1 + BMSPECTRUM_CAPTURE_LABEL_MAX + 4)

enum bmspectrum_capture_result {
	BMSPECTRUM_CAPTURE_PENDING, BMSPECTRUM_CAPTURE_SAVED, BMSPECTRUM_CAPTURE_FAILED,
	BMSPECTRUM_CAPTURE_TIMED_OUT
};

/* A screen capture of the next frame. FALSE if one is already waiting.
   Only the caller that queued it may collect its result. */
int bmspectrum_request_screen_capture(void);
/* The result, and the file's name in /screencaptures when saved. With
   TIMEOUT, a capture not yet done is given up. */
enum bmspectrum_capture_result bmspectrum_screen_capture_result(
	char name[BMSPECTRUM_CAPTURE_FILENAME_MAX], int timeout);

/* For the emulator. */

/* Does the waiting media requests, and brings the record up to date if
   asked: after each frame, and while a menu waits for a key. */
void bmspectrum_web_requests(void);
/* TRUE if a screen capture is waiting: menus close for it. */
int bmspectrum_web_capture_waiting(void);
/* Takes the waiting capture, if there is one (TRUE), and gives its result
   afterwards. */
int bmspectrum_web_capture_start(void);
void bmspectrum_web_capture_done(int saved, const char *name);

#ifdef __cplusplus
}
#endif

#endif
