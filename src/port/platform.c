/*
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
 * Modified for BMSpectrum.
 *
 * platform.c - Fuse on the Circle kernel services in src/host.h.
 *
 * Fuse is run through its host interface (fuse-host.h): BMSpectrum starts
 * it with the machine chosen, hands it the ROMs from the SD card's roms
 * folder, and runs it a frame at a time from the main loop here. Fuse
 * draws through its user interface hooks (bmspectrum_ui.c) into a picture
 * buffer, which is copied (or turned) into the frame buffer each frame; it
 * plays sound through its sound_lowlevel_* hooks, here. The keyboard goes
 * to Fuse as its own key codes (keymap.c), which Fuse maps to the
 * Spectrum's keys; joysticks are in joystick.c, the menu in menu.c and
 * osd.c.
 *
 * Timing: when the display refreshes at (close to) the Spectrum's frame
 * rate, 50 Hz, every frame is shown on its own display refresh and the
 * emulator waits for vertical blank: scrolling is then perfectly smooth.
 * Otherwise the emulation is paced by a timer. Either way the sound is kept
 * in step by stretching or squeezing it a little.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "fuse-host.h"
#include "fuse-host-input.h"
#include "fuse-host-media.h"

#include "../host.h"
#include "bmspectrum.h"
#include "bmspectrum_ui.h"
#include "diskio.h"
#include "peripherals.h"
#include "web_requests.h"
#include "fusecfg.h"
#include "osd.h"

/* Fuse's sound hooks (its sound.h, which needs its config.h). */
int sound_lowlevel_init(const char *device, int *freqptr, int *stereoptr);
void sound_lowlevel_end(void);
void sound_lowlevel_frame(libspectrum_signed_word *data, int len);

static void say(const char *format, ...)
{
	char text[320];
	va_list ap;
	va_start(ap, format);
	vsnprintf(text, sizeof text, format, ap);
	va_end(ap);
	host_log(text);
}

/* ---- Settings ---------------------------------------------------------------- */

const char *bmspectrum_sd_root(void)
{
	return host_option("root", "/");
}

void bmspectrum_sd_path(char *path, size_t size, const char *name)
{
	const char *root = bmspectrum_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s", root, len > 0 && root[len - 1] != '/' ? "/" : "", name);
}

static int option_on(const char *name, int default_value)
{
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

/* ---- Video ------------------------------------------------------------------- */

/* The frame buffer holds Fuse's largest picture: a Timex machine's 640x480
   (twice the Spectrum's 320x240, border included). */
#define FB_W 640
#define FB_H 480

/* The frame buffer shown (the menu draws in it too), FB_W wide and fb_rows
   high: FB_H, or FB_W if the picture can be turned on its side. */
static uint16_t *fb_pixels;
static int fb_pitch_px;
static int fb_rows = FB_H;

/* Fuse draws only what changed, so its picture is kept in a buffer of its
   own (FB_W x FB_H) and copied into the frame buffer each frame, turned
   if the picture is (rotate: 0, 90, 180 or 270 degrees clockwise); 90 and
   270 need the frame buffer square (FB_W x FB_W), and so a reboot to
   change to or from. */
static uint16_t *pic_pixels;
static int rotation;
static int pic_w = 320, pic_h = 240;  /* the picture Fuse draws */
static int osd_view;                  /* the menu is showing */

static double refresh_rate = 60.0;    /* measured display refresh, Hz */
static double machine_rate = 0.0;     /* emulated frame rate, Hz */
static int vsync_lock;
static int turbo;

uint16_t *bmspectrum_framebuffer(int *pitch_px)
{
	*pitch_px = fb_pitch_px;
	return fb_pixels;
}

static int sideways(void)
{
	return rotation == 90 || rotation == 270;
}

/* The picture as shown, turned: W x H in the frame buffer. */
static void shown_size(int *w, int *h)
{
	*w = sideways() ? pic_h : pic_w;
	*h = sideways() ? pic_w : pic_h;
}

static void apply_view(void)
{
	double aspect = (4.0 / 3.0) * host_option_double("aspect", 1.0);
	int w, h;
	shown_size(&w, &h);
	if (osd_view)
		host_video_set_view(0, 0, 640, 240, 4.0 / 3.0);
	else
		host_video_set_view(0, 0, w, h, sideways() ? 1.0 / aspect : aspect);
}

/* Fuse's picture into the frame buffer, turned. */
static void copy_picture(void)
{
	const uint16_t *src = pic_pixels;
	uint16_t *dst = fb_pixels;
	int w = pic_w, h = pic_h, dp = fb_pitch_px, x, y;
	for (y = 0; y < h; y++) {
		const uint16_t *s = src + y * FB_W;
		switch (rotation) {
		case 0:
			memcpy(dst + y * dp, s, (size_t) w * 2);
			break;
		case 90:        /* (x, y) to (h - 1 - y, x) */
			for (x = 0; x < w; x++)
				dst[x * dp + (h - 1 - y)] = s[x];
			break;
		case 180:       /* to (w - 1 - x, h - 1 - y) */
			for (x = 0; x < w; x++)
				dst[(h - 1 - y) * dp + (w - 1 - x)] = s[x];
			break;
		default:        /* 270: to (y, w - 1 - x) */
			for (x = 0; x < w; x++)
				dst[(w - 1 - x) * dp + y] = s[x];
			break;
		}
	}
}

void bmspectrum_osd_view(int on)
{
	osd_view = on;
	apply_view();
}

static void clear_framebuffer(void)
{
	int y;
	for (y = 0; y < fb_rows; y++)
		memset(fb_pixels + y * fb_pitch_px, 0, FB_W * 2);
}

int bmspectrum_rotation(void)
{
	return rotation;
}

/* Turns the picture DEGREES clockwise (0, 90, 180, 270). Returns FALSE if
   that needs a reboot (on its side, the frame buffer must be square). */
int bmspectrum_set_rotation(int degrees)
{
	int side = degrees == 90 || degrees == 270;
	if (degrees != 0 && degrees != 90 && degrees != 180 && degrees != 270)
		degrees = 0;
	if (side && fb_rows < FB_W)
		return FALSE;
	rotation = degrees;
	osd_overlay_portrait(side);
	clear_framebuffer();
	apply_view();
	return TRUE;
}

/* From bmspectrum_ui.c: another machine, perhaps another size. */
void bmspectrum_picture_changed(void)
{
	bmspectrum_ui_picture_size(&pic_w, &pic_h);
	if (fb_pixels != NULL) {
		clear_framebuffer();
		apply_view();
	}
}

/* Times a few vertical blanks to find the display's refresh rate. */
static void measure_refresh_rate(void)
{
	enum { SKIP = 3, COUNT = 20 };
	double start = 0.0, rate;
	int i;
	for (i = 0; i < SKIP + COUNT; i++) {
		host_video_present(TRUE);
		if (i == SKIP - 1)
			start = host_time();
	}
	rate = COUNT / (host_time() - start);
	if (rate > 20.0 && rate < 250.0)
		refresh_rate = rate;
	say("BMSpectrum: display refresh rate %.3f Hz", refresh_rate);
}

/* The first decision is logged, and every change after it. */
static int sync_decided;

static void update_sync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	int lock;
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		lock = FALSE;
	else if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		lock = TRUE;
	else {
		/* A 50 Hz display for a 50 Hz Spectrum (60 Hz for the Timex
		   2068); anything else would run it noticeably fast or slow. */
		double ratio = machine_rate > 0.0 ? refresh_rate / machine_rate : 0.0;
		lock = ratio > 0.98 && ratio < 1.02;
	}
	if (lock != vsync_lock || !sync_decided) {
		sync_decided = TRUE;
		say("BMSpectrum: display %.2f Hz, machine %.2f Hz, %s", refresh_rate,
		    machine_rate, lock ? "synchronised to the display" : "timer paced");
	}
	vsync_lock = lock;
}

/* The machine's frame rate, after a machine is chosen. */
static void track_machine_rate(void)
{
	double rate = bmspectrum_ui_frame_rate();
	if (rate <= 0.0 || rate == machine_rate)
		return;
	machine_rate = rate;
	/* Where the host can set the video mode (the Pi 4 and 5), run the
	   display at the machine's rate, then time it. */
	if (host_display_match_rate(rate))
		measure_refresh_rate();
	update_sync_mode();
}

/* ---- Load ------------------------------------------------------------------ */

static void reset_pacing(void);

/* How long each frame takes to emulate and draw, against the display's
   refresh. Locked to the display, a frame that takes longer than one
   refresh waits for the next, which would halve the speed (and starve the
   sound) on a Pi too slow for what it's asked: then BMSpectrum stops
   waiting for the display and paces by the clock instead, as fast as the
   Pi can, until frames fit again. */
static double frame_start;        /* when the last present returned */
static double paced_sleep;        /* time spent sleeping in pace() since */
static double load_avg;           /* smoothed frame time / refresh period */
static int overloaded;
static double stats_start, stats_sum, stats_max;
static unsigned stats_frames, stats_late;
static double last_present;

static int display_paces(void)
{
	return vsync_lock && !overloaded;
}

int bmspectrum_overloaded(void)
{
	return overloaded;
}

void bmspectrum_load(int *average, int *maximum)
{
	*average = (int) (load_avg * 100.0 + 0.5);
	*maximum = (int) (stats_max * 100.0 + 0.5);
}

static void measure_load(double now)
{
	double period = 1.0 / refresh_rate;
	double work = now - frame_start - paced_sleep;
	double load;
	paced_sleep = 0.0;
	if (frame_start == 0.0 || work < 0.0 || work > 0.25)
		return;  /* the first frame, or after the menu or a pause */
	load = work / period;
	load_avg += (load - load_avg) * 0.05;
	stats_sum += load;
	if (load > stats_max)
		stats_max = load;
	stats_frames++;
	if (load > 1.0)
		stats_late++;

	if (vsync_lock && !overloaded && load_avg > 0.97) {
		overloaded = TRUE;
		reset_pacing();
		say("BMSpectrum: frames take %.1f ms, longer than the display's %.1f ms: "
		    "timer paced until they fit", load_avg * period * 1000.0, period * 1000.0);
	} else if (overloaded && (!vsync_lock || load_avg < 0.85)) {
		overloaded = FALSE;
		say("BMSpectrum: frames fit the display again (%.1f ms), synchronised to it",
		    load_avg * period * 1000.0);
	}

	/* Every 30 seconds in the log: how busy the Pi is. */
	if (stats_start == 0.0)
		stats_start = now;
	if (now - stats_start >= 30.0 && stats_frames > 0) {
		say("BMSpectrum: load %.0f%% of a frame on average, %.0f%% at most, "
		    "%u of %u frames late%s", stats_sum * 100.0 / stats_frames,
		    stats_max * 100.0, stats_late, stats_frames,
		    overloaded ? " (timer paced)" : "");
		stats_start = now;
		stats_sum = stats_max = 0.0;
		stats_frames = stats_late = 0;
	}
}

/* ---- Showing a frame ------------------------------------------------------- */

/* While the tape plays: "Tape" at the bottom left of the picture. */
static int tape_shown;

void bmspectrum_status(int item, int state)
{
	/* Fuse's UI_STATUSBAR_ITEM_TAPE is 4, _MICRODRIVE 1, and
	   UI_STATUSBAR_STATE_ACTIVE 2 (ui/ui.h); bmspectrum_ui.c passes them
	   on as they are. */
	if (item == 4)
		tape_shown = state == 2;
	else if (item == 1)
		bmspectrum_microdrive_running(state == 2);
}

static int fast_frames;   /* a tape loading fast: no pacing */

static void show_frame(void)
{
	double now;
	int w, h;
	if (osd_view)
		return;
	/* Upright, and before anything is drawn over it. */
	bmspectrum_capture_frame(pic_pixels, FB_W, pic_w, pic_h);
	copy_picture();
	shown_size(&w, &h);
	if (bmspectrum_tape_recording())
		osd_draw_disk_status(fb_pixels, fb_pitch_px, w, h, "Recording", TRUE, FALSE);
	else if (tape_shown)
		osd_draw_disk_status(fb_pixels, fb_pitch_px, w, h, "Tape", TRUE, FALSE);
	osd_draw_notification(fb_pixels, fb_pitch_px, w, h);
	now = host_time();
	if (turbo || fast_frames) {
		/* Show a frame now and then (every 40 ms, or every 10th
		   frame at most); the rest of the time emulate. */
		static int skipped;
		if (now - last_present < 0.04 && ++skipped < 10) {
			host_yield();
			return;
		}
		skipped = 0;
		host_video_present(FALSE);
		frame_start = 0.0;
	} else {
		measure_load(now);
		host_video_present(display_paces());
		frame_start = host_time();
	}
	last_present = now;
}

double bmspectrum_refresh_rate(void)
{
	return refresh_rate;
}

double bmspectrum_machine_rate(void)
{
	return machine_rate;
}

int bmspectrum_vsync_locked(void)
{
	return vsync_lock;
}

void bmspectrum_video_settings_changed(void)
{
	update_sync_mode();
	apply_view();
}

static void open_sound(void);

/* The display's resolution setting changed (the Pi 5): the mode is set
   again (from BMA800XL). */
void bmspectrum_display_mode_changed(void)
{
	if (machine_rate > 0.0 && host_display_match_rate(machine_rate))
		measure_refresh_rate();
	update_sync_mode();
	open_sound();
	apply_view();
}

int bmspectrum_turbo(void)
{
	return turbo;
}

/* ---- Sound ------------------------------------------------------------------- */

#define AO_RATE 44100
/* The most samples Fuse makes in a frame: 44100 / 50, with room to
   spare (the Timex 2068 runs at 60 Hz, fewer). */
#define AO_FRAGMENT 1024

static unsigned ao_rate;          /* 0 if there's no sound */
static int ao_volume = 70;        /* % (volume) */
/* Fuse made sound this frame: it doesn't while it loads a tape fast
   (fastload), when the frames are run as fast as they can be. */
static int ao_had_sound;
static unsigned ao_latency;       /* frames */
static int ao_corrections;
static const int16_t silence[1024];

static void open_sound(void)
{
	unsigned ms = (unsigned) host_option_int("audio_buffer_ms", 60);
	/* The Pi 5's HDMI sound plays 32 ms blocks and pads a short one with
	   silence, so it breaks up below 40 ms, and the Pi 4's below 32 ms
	   (BMA800XL 1.4.7). */
#if defined(RASPPI) && RASPPI >= 5
	const unsigned least = 40;
#elif defined(RASPPI) && RASPPI == 4
	const unsigned least = 32;
#else
	const unsigned least = 20;
#endif
	if (ms < least)
		ms = least;
	if (ms > 500)
		ms = 500;
	ao_volume = host_option_int("volume", 70);
	if (ao_volume < 0)
		ao_volume = 0;
	if (ao_volume > 100)
		ao_volume = 100;
	ao_rate = host_sound_open(AO_RATE, 1, AO_RATE * ms / 1000);
	/* The output may run at another rate (48 kHz HDMI on the Pi 4 and
	   5): Fuse then makes its sound at that rate, and the buffer is
	   counted in its frames. */
	ao_latency = (ao_rate ? ao_rate : AO_RATE) * ms / 1000;
	if (ao_rate == 0)
		say("BMSpectrum: no sound");
}

void bmspectrum_sound_settings_changed(void)
{
	open_sound();
}

/* Keeps the sound output fed while the emulation isn't running. */
static void feed_silence(void)
{
	unsigned frames;
	if (ao_rate == 0)
		return;
	frames = host_sound_free_frames();
	/* Keep it about half full, ready for when the emulation goes on. */
	if (frames > ao_latency / 2) {
		frames -= ao_latency / 2;
		while (frames > 0) {
			unsigned n = frames > 1024 ? 1024 : frames;
			host_sound_write(silence, n);
			frames -= n;
		}
	}
}

/* N samples resampled to WANT (linear interpolation, in 16.16 fixed
   point) into OUT. */
static void resample(const int16_t *in, unsigned n, int16_t *out, unsigned want)
{
	unsigned i;
	for (i = 0; i < want; i++) {
		uint32_t pos = want > 1 ? (uint32_t) (((uint64_t) i * (n - 1) << 16) / (want - 1)) : 0;
		unsigned j = pos >> 16;
		int frac = (int) (pos & 0xffff);
		int a = in[j];
		int b = j + 1 < n ? in[j + 1] : a;
		out[i] = (int16_t) (a + (((b - a) * frac) >> 16));
	}
}

/* A frame's sound from Fuse. The emulation runs at the display's pace or a
   timer's, never quite the sound output's, so the buffer is kept about half
   full: each fragment is squeezed or stretched a little, the more the
   further the buffer is from half full, up to 2%. That covers all the
   frame lock allows (it locks within 2%: a Spectrum's 50.08 Hz on a 50 Hz
   display is 0.2% fast), far too little to hear; dropping whole samples
   instead, or what doesn't fit, clicks. */
static void play_fragment(const int16_t *samples, unsigned n)
{
	static int16_t buf[AO_FRAGMENT * 2 + 1];
	static double carry;   /* the fraction of a sample left over */
	unsigned free_frames, used, want;
	if (ao_rate == 0)
		return;
	free_frames = host_sound_free_frames();
	used = free_frames < ao_latency ? ao_latency - free_frames : 0;

	if (turbo) {
		/* Far too much sound: play what fits. */
		if (n > free_frames)
			n = free_frames;
		if (n > 0)
			host_sound_write(samples, n);
		return;
	}
	if (n < 2 || n > AO_FRAGMENT)
		return;
	if (used < ao_latency / 4) {
		/* Running dry: the emptier it is (the emulation slower than
		   real time: a Pi too slow for it), the fragment stretched to up
		   to twice its length, lower in pitch, rather than gaps. */
		unsigned quarter = ao_latency / 4;
		want = n + 1 + n * (quarter - used) / quarter;
		if (want > AO_FRAGMENT * 2 + 1)
			want = AO_FRAGMENT * 2 + 1;
		carry = 0.0;
	} else {
		double half = ao_latency / 2.0;
		double error = (half - used) / half;   /* 1 empty, -1 full */
		double exact;
		if (error > 1.0)
			error = 1.0;
		if (error < -1.0)
			error = -1.0;
		exact = n * (1.0 + 0.02 * error) + carry;
		want = (unsigned) exact;
		carry = exact - want;
	}
	if (want != n) {
		resample(samples, n, buf, want);
		ao_corrections += (int) want - (int) n;
		samples = buf;
		n = want;
	}
	if (n > free_frames) {
		/* No room at all (the emulation got far ahead): drop it. */
		n = free_frames;
	}
	if (n > 0)
		host_sound_write(samples, n);
}

/* Fuse's sound output. It always opens, even with no sound on the Pi:
   with sound off, Fuse's timer would pace the emulation itself, sleeping,
   and BMSpectrum paces it here. Mono (stereo_ay none). */
int sound_lowlevel_init(const char *device, int *freqptr, int *stereoptr)
{
	(void) device;
	*freqptr = ao_rate ? (int) ao_rate : AO_RATE;
	*stereoptr = 0;
	return 0;
}

void sound_lowlevel_end(void)
{
}

void sound_lowlevel_frame(libspectrum_signed_word *data, int len)
{
	static int16_t scaled[AO_FRAGMENT];
	ao_had_sound = TRUE;
	while (len > 0) {
		int n = len > AO_FRAGMENT ? AO_FRAGMENT : len, i;
		/* The volume setting, scaled as a square: 50% sounds about half
		   as loud. */
		int gain = ao_volume * ao_volume;   /* of 10000 */
		for (i = 0; i < n; i++)
			scaled[i] = (int16_t) ((int32_t) data[i] * gain / 10000);
		play_fragment(scaled, (unsigned) n);
		data += n;
		len -= n;
	}
}

/* ---- ROMs -------------------------------------------------------------------- */

/* Fuse asks for each ROM by its file name ("48.rom", "128-0.rom"); they're
   read from the roms folder on the SD card. */
static char missing_roms[256];

static void add_missing(const char *name)
{
	size_t len = strlen(missing_roms);
	if (strstr(missing_roms, name) != NULL)
		return;
	snprintf(missing_roms + len, sizeof missing_roms - len, "%s%s",
	         len > 0 ? ", " : "", name);
}

static void release_rom(void *context)
{
	free(context);
}

static int acquire_rom(void *context, const char *name, fuse_host_rom *rom)
{
	char path[512], file[300];
	FILE *f;
	long size;
	unsigned char *data;
	(void) context;
	memset(rom, 0, sizeof *rom);
	snprintf(file, sizeof file, "roms/%s", name);
	bmspectrum_sd_path(path, sizeof path, file);
	f = fopen(path, "rb");
	if (f == NULL) {
		say("BMSpectrum: no ROM %s", path);
		add_missing(name);
		return 1;
	}
	data = NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && size <= 65536
	    && fseek(f, 0, SEEK_SET) == 0 && (data = malloc((size_t) size)) != NULL
	    && fread(data, 1, (size_t) size, f) == (size_t) size) {
		fclose(f);
		rom->data = data;
		rom->length = (size_t) size;
		rom->context = data;
		rom->release = release_rom;
		return 0;
	}
	fclose(f);
	free(data);
	say("BMSpectrum: can't read ROM %s", path);
	add_missing(name);
	return 1;
}

const char *bmspectrum_missing_roms(void)
{
	return missing_roms[0] != '\0' ? missing_roms : NULL;
}

const char *bmspectrum_machine_description(void)
{
	return bmspectrum_ui_machine_name();
}

int bmspectrum_copy_memory(size_t start, size_t length, uint8_t *out)
{
	return fuse_host_copy_memory(start, length, out) == FUSE_HOST_OPERATION_OK;
}

/* ---- Files ------------------------------------------------------------------- */

/* Fuse's questions while a file opens, answered as BMSpectrum's users
   would want without being asked: a changed hard disk is written back to
   its file, both sides of a disk are loaded, and a snapshot's joystick is
   joystick 1. Changed tapes (tapes.c) and disks (disks.c) were saved
   before; a disk that couldn't be is let go, as
   Fuse's own saving could spoil its file. */
static fuse_host_operation_result answer_open(fuse_open_request *request)
{
	static const fuse_host_joystick joystick1 = FUSE_HOST_JOYSTICK_1;
	fuse_media_decision_id id = request->id;
	switch (request->question) {
	case FUSE_OPEN_SAVE_TAPE:
		return fuse_host_answer_tape_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL);
	case FUSE_OPEN_SAVE_FLOPPY:
		return fuse_host_answer_disk_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL, request);
	case FUSE_OPEN_MERGE_FLOPPY:
		return fuse_host_answer_disk_merge(id, 1);
	case FUSE_OPEN_MAP_JOYSTICK:
		return fuse_host_answer_snapshot_joystick(id, &joystick1, request);
	case FUSE_OPEN_SAVE_MASS_STORAGE:
		return fuse_host_answer_mass_storage_eject(id, FUSE_MEDIA_DECISION_SAVE);
	case FUSE_OPEN_RZX_EXTERNAL_SNAPSHOT:
		return fuse_host_answer_rzx_external_snapshot(id, NULL, request);
	default:
		return FUSE_HOST_OPERATION_FAILED;
	}
}

/* Opens a tape, snapshot, disk or cartridge as Fuse's File, Open does: a
   tape loads itself (auto_load). */
int bmspectrum_open_file(const char *path)
{
	fuse_open_request request;
	fuse_host_operation_result result;
	int questions = 0, had_tape;
	const char *dot = strrchr(path, '.');
	char unzipped[512], why[240];
	/* A .zip: what is in it, chosen by name (see unzip.c). */
	if (dot != NULL && strcasecmp(dot, ".zip") == 0) {
		if (!bmspectrum_unzip(path, unzipped, sizeof unzipped)) {
			say("BMSpectrum: nothing in %s to open", path);
			return FALSE;
		}
		say("BMSpectrum: unzipped %s", unzipped);
		return bmspectrum_open_file(unzipped);
	}
	had_tape = bmspectrum_tape_present();
	bmspectrum_save_disks();
	bmspectrum_tape_opening();
	/* A +D disk needs the +D fitted, and so on. */
	if (!bmspectrum_fit_for_file(path, why, sizeof why)) {
		say("BMSpectrum: can't open %s: %s", path, why);
		osd_notify(why);
		return FALSE;
	}
	memset(&request, 0, sizeof request);
	result = fuse_host_open_file(path, &request);
	while (result == FUSE_HOST_OPERATION_NEEDS_DECISION && questions++ < 8) {
		say("BMSpectrum: %s: Fuse asks question %d", path, (int) request.question);
		result = answer_open(&request);
	}
	if (result != FUSE_HOST_OPERATION_OK) {
		say("BMSpectrum: can't open %s (%d)", path, (int) result);
		return FALSE;
	}
	say("BMSpectrum: opened %s", path);
	bmspectrum_peripherals_opened();
	bmspectrum_disk_opened(path);
	bmspectrum_tape_opened(path);
	bmspectrum_snapshot_opened(path);
	bmspectrum_menu_opened(path, had_tape);
	return TRUE;
}

int bmspectrum_insert_disk(int controller, int slot, const char *path)
{
	fuse_open_request request;
	fuse_host_operation_result result;
	int questions = 0;
	bmspectrum_save_disks();
	/* The same file in two drives: each would save over the other. */
	bmspectrum_eject_disks_from(path);
	memset(&request, 0, sizeof request);
	result = fuse_host_insert_disk_file(controller, slot, path, &request);
	while (result == FUSE_HOST_OPERATION_NEEDS_DECISION && questions++ < 8)
		result = answer_open(&request);
	if (result != FUSE_HOST_OPERATION_OK) {
		say("BMSpectrum: can't insert %s (%d)", path, (int) result);
		return FALSE;
	}
	say("BMSpectrum: inserted %s", path);
	bmspectrum_disk_opened(path);
	bmspectrum_snapshot_opened(path);
	return TRUE;
}

void bmspectrum_eject_disk(int controller, int slot)
{
	fuse_open_request next;
	fuse_media_decision_id id = 0;
	bmspectrum_save_disks();
	memset(&next, 0, sizeof next);
	/* One that couldn't be saved is let go, as in answer_open(). */
	if (fuse_host_eject_disk(controller, slot, &id) == FUSE_HOST_OPERATION_NEEDS_DECISION)
		fuse_host_answer_disk_eject(id, FUSE_MEDIA_DECISION_DISCARD, NULL, &next);
}

/* Fuse writes files as they change, and the SD card's file system caches
   what it can. Since the Pi can be switched off at any time, push
   everything out to the card now and then. */
static void sync_files(void)
{
	int fd;
	fflush(NULL);
	for (fd = 3; fd < 20; fd++)
		fsync(fd);
}

/* ---- Requests from the web UI ------------------------------------------ */

/* The web UI's server runs as a Circle task, which only runs when the
   emulator yields, so these are only ever set between emulation steps. */
static volatile int request_power = -1;   /* 0 reboot, 1 power off */
static volatile int request_coldstart = FALSE;
static volatile int request_autostart = FALSE;
static char autostart_path[512];

void bmspectrum_request_power(int power_off)
{
	request_power = power_off ? 1 : 0;
}

/* Called by the web UI. */
void bmspectrum_request_coldstart(void)
{
	request_coldstart = TRUE;
}

/* Name kept from BMC64, whose web UI code calls it. */
void emu_autostart_interrupt(const char *path)
{
	snprintf(autostart_path, sizeof(autostart_path), "%s", path);
	request_autostart = TRUE;
}

int bmspectrum_pending_requests(void)
{
	return request_power >= 0 || request_coldstart || request_autostart
	       || bmspectrum_web_capture_waiting();
}

static void handle_requests(void)
{
	bmspectrum_web_requests();
	if (request_autostart) {
		request_autostart = FALSE;
		say("Web UI: starting %s", autostart_path);
		bmspectrum_open_file(autostart_path);
	}
	if (request_coldstart) {
		request_coldstart = FALSE;
		say("Web UI: hard reset");
		bmspectrum_reset(TRUE);
	}
	if (request_power >= 0) {
		int power_off = request_power;
		request_power = -1;
		say("%s", power_off ? "Shutting down" : "Rebooting");
		bmspectrum_save_disks();
		bmspectrum_stop_recording();
		bmspectrum_save_tape();
		sync_files();
		host_tcp_close_all();
		if (power_off)
			host_power_off();
		else
			host_reboot();
	}
}

/* ---- Menus waiting -------------------------------------------------------- */

static double last_sync_time;

void bmspectrum_idle(void)
{
	double now = host_time();
	feed_silence();
	if (now - last_sync_time >= 1.0) {
		last_sync_time = now;
		bmspectrum_check_usb_sticks();
		bmspectrum_disks_tick();
		bmspectrum_tape_tick();
		sync_files();
	}
	/* Media requests are done without closing the menus. */
	bmspectrum_web_requests();
	if (request_power >= 0)
		handle_requests();
}

/* ---- Timer pacing ----------------------------------------------------------- */

/* Emulated time since the last resync, and the real time it started. */
static double paced_emulated;
static double paced_start;

static void reset_pacing(void)
{
	paced_emulated = 0.0;
	paced_start = host_time();
}

/* After a frame: wait until real time catches up with it. */
static void pace(void)
{
	double ahead;
	if (machine_rate > 0.0)
		paced_emulated += 1.0 / machine_rate;
	if (display_paces() || turbo || fast_frames) {
		/* The display does the pacing (or nothing does). */
		paced_emulated = 0.0;
		paced_start = host_time();
		return;
	}
	ahead = paced_emulated - (host_time() - paced_start);
	if (ahead > 0.001) {
		host_sleep_us((unsigned) (ahead * 1000000.0));
		paced_sleep += ahead;
	} else if (ahead < -0.25) {
		/* Fell well behind (loading, a slow moment): don't race to
		   catch up. */
		paced_emulated = 0.0;
		paced_start = host_time();
	}
}

void bmspectrum_set_turbo(int on)
{
	turbo = on;
	osd_notify(on ? "Full speed" : "Normal speed");
	reset_pacing();
}

/* ---- Input --------------------------------------------------------------- */

static int open_menu;
static int pad_last_menu[HOST_PADS];

static void process_input(void)
{
	int usage, pressed, pad;
	while (host_key_event(&usage, &pressed)) {
		/* The power key: Shut Down. The Pi 400's keyboard sends it for
		   Fn+F10 while the Pi is running. */
		if (usage == USAGE_POWER) {
			if (pressed)
				bmspectrum_request_power(1);
			continue;
		}
		if (usage == KEY_MENU) {
			if (pressed)
				open_menu = TRUE;
			continue;
		}
		if (usage == KEY_TURBO) {
			if (pressed)
				bmspectrum_set_turbo(!turbo);
			continue;
		}
		if (usage == KEY_CAPTURE || usage == USAGE_PRINT_SCREEN) {
			if (pressed)
				bmspectrum_capture_key();
			continue;
		}
		if (usage == KEY_RESET) {
			if (pressed) {
				if (host_key_modifiers() & 0x22) {
					osd_notify("Hard reset");
					bmspectrum_reset(TRUE);
				} else {
					osd_notify("Reset");
					bmspectrum_reset(FALSE);
				}
			}
			continue;
		}
		bmspectrum_key_event(usage, pressed);
	}

	/* Gamepad Home, or Select and Start together, open the menu. */
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad);
		int menu;
		if (state < 0)
			state = 0;
		menu = (state & HOST_PAD_HOME)
		       || ((state & HOST_PAD_SELECT) && (state & HOST_PAD_START));
		if (menu && !pad_last_menu[pad])
			open_menu = TRUE;
		pad_last_menu[pad] = menu;
	}
	bmspectrum_joysticks_frame();
	bmspectrum_mouse_frame();
}

/* ---- Main loop --------------------------------------------------------------- */

/* Shows the web UI's address once the network is up. */
static void show_network_address(void)
{
	static int shown;
	char address[32];
	if (shown || !option_on("webui", TRUE))
		return;
	if (host_network_address(address, sizeof(address))) {
		char text[64];
		snprintf(text, sizeof(text), "Web UI: http://%s/", address);
		osd_notify(text);
		shown = TRUE;
	}
}

static void fatal(const char *text)
{
	say("%s", text);
	osd_open();
	osd_message(text, FALSE);
	for (;;) {
		bmspectrum_idle();
		host_video_present(TRUE);
	}
}

#ifndef BMSPECTRUM_VERSION
#define BMSPECTRUM_VERSION "dev"
#endif

/* How long the start-up screen stays, at least. */
#define SPLASH_SECONDS 1.5

static void show_splash(void)
{
	char version[64];
	snprintf(version, sizeof version, "Version %s", BMSPECTRUM_VERSION);
	osd_splash(version, "Starting the Spectrum...");
	host_video_present(TRUE);
}

/* The machine chosen (machine=, Fuse's names for them), if its ROMs are
   there; if not, a 48K, and NOTICE says why. */
static const char *chosen_machine(char *notice, size_t size)
{
	static char machine[32];
	char missing[160];
	snprintf(machine, sizeof machine, "%s", host_option("machine", "48"));
	notice[0] = '\0';
	if (strcmp(machine, "48") != 0 && !bmspectrum_machine_roms(machine, missing, sizeof missing)) {
		if (strcmp(missing, "?") == 0)
			snprintf(notice, size, "There's no machine \"%s\": a 48K instead.", machine);
		else
			snprintf(notice, size, "ROMs not found for the %s: %s\n\n"
			         "Copy them into the roms folder on the SD card (see ROMS.txt "
			         "there). A 48K instead.", machine, missing);
		say("BMSpectrum: %s", notice);
		snprintf(machine, sizeof machine, "48");
	}
	return machine;
}

/* Fuse's messages (a file it can't read, say): to the log, and errors on
   the screen too. Called on the main loop's own thread. */
static void fuse_diagnostic(void *context, fuse_diagnostic_level level, const char *message)
{
	static const char *const levels[] = {"info", "warning", "error"};
	(void) context;
	say("Fuse %s: %s", levels[level <= FUSE_DIAGNOSTIC_ERROR ? level : FUSE_DIAGNOSTIC_ERROR],
	    message);
	if (level == FUSE_DIAGNOSTIC_ERROR)
		osd_notify(message);
}

static int start_fuse(const char *machine)
{
	static const fuse_host_resources resources = { NULL, acquire_rom };
	static const fuse_host_callbacks callbacks = { .diagnostic = fuse_diagnostic };
	fuse_host_config *config = fuse_host_config_alloc();
	fuse_init_result result;
	if (config == NULL)
		return FALSE;
	if (!diskio_install())
		say("BMSpectrum: libspectrum keeps its own file functions");
	fuse_host_config_set_machine(config, machine);
	fuse_host_config_set_sound(config, 1);
	fuse_host_config_set_auto_load(config, 1);
	result = fuse_host_prepare(config, &resources, &callbacks);
	fuse_host_config_free(config);
	if (result != FUSE_INIT_READY) {
		say("BMSpectrum: Fuse did not start (%d)", (int) result);
		return FALSE;
	}
	return TRUE;
}

/* Fuse didn't start: says why, and waits (for a reboot from the web UI or
   the power key). */
static void start_failed(void)
{
	char text[512];
	const char *missing = bmspectrum_missing_roms();
	if (missing != NULL)
		snprintf(text, sizeof text,
		         "ROMs not found: %s\n\n"
		         "Copy the Spectrum ROM files into the roms folder "
		         "on the SD card (see ROMS.txt there), then restart.",
		         missing);
	else
		snprintf(text, sizeof text,
		         "Fuse did not start. The log (see the User Guide) says why.");
	fatal(text);
}

void bmspectrum_main(void)
{
	int pitch;
	double last_second, splash_until = 0.0;
	const char *value;

	/* Square if the picture is to be turned on its side (rotate=90 or
	   270): it is then FB_W high. */
	{
		int r = host_option_int("rotate", 0);
		fb_rows = r == 90 || r == 270 ? FB_W : FB_H;
	}
	if (host_video_init(FB_W, fb_rows, &fb_pixels, &pitch) != 0) {
		say("BMSpectrum: no display");
		for (;;)
			host_sleep_us(1000000);
	}
	fb_pitch_px = pitch / 2;
	pic_pixels = calloc((size_t) FB_W * FB_H, sizeof *pic_pixels);
	if (pic_pixels == NULL) {
		say("BMSpectrum: no memory for the picture");
		for (;;)
			host_sleep_us(1000000);
	}
	bmspectrum_ui_set_buffer(pic_pixels, FB_W, FB_W, FB_H);
	clear_framebuffer();
	bmspectrum_set_rotation(host_option_int("rotate", 0));
	apply_view();
	measure_refresh_rate();
	open_sound();

	/* The start-up screen, kept for a moment; splash=0 leaves it out. */
	if (host_option_int("splash", 1)) {
		show_splash();
		splash_until = host_time() + SPLASH_SECONDS;
	}

	{
		char notice[320];
		const char *machine = chosen_machine(notice, sizeof notice);
		if (!start_fuse(machine))
			start_failed();
		if (notice[0] != '\0')
			osd_message(notice, TRUE);
	}
	bmspectrum_apply_settings();
	bmspectrum_start_peripherals();
	track_machine_rate();

	if (splash_until > 0.0) {
		while (host_time() < splash_until) {
			bmspectrum_idle();
			host_video_present(TRUE);
		}
		bmspectrum_osd_view(FALSE);
	}

	if (host_display_50hz() != HOST_50HZ_NOT_HERE)
		bmspectrum_hdmi_trial();

	/* A tape, snapshot or disk to start: autostart=/games/x.tzx */
	value = host_option("autostart", NULL);
	if (value != NULL && *value != '\0')
		bmspectrum_open_file(value);

	reset_pacing();
	last_second = host_time();

	for (;;) {
		double now;
		fuse_run_result run;

		process_input();
		if (open_menu) {
			open_menu = FALSE;
			fuse_host_release_all();
			bmspectrum_joysticks_released();
			bmspectrum_mouse_released();
			bmspectrum_keys_released();
			bmspectrum_menu();
			/* Keys held when the menu closed must not stick. */
			fuse_host_release_all();
			bmspectrum_joysticks_released();
			bmspectrum_mouse_released();
			bmspectrum_keys_released();
			track_machine_rate();
			reset_pacing();
		}

		ao_had_sound = FALSE;
		run = fuse_run_frame();
		bmspectrum_tape_frame();
		fast_frames = !ao_had_sound;
		if (fast_frames)
			feed_silence();
		if (run == FUSE_RUN_EXITING || run == FUSE_RUN_NOT_READY)
			fatal("Fuse stopped. The log (see the User Guide) says why.");
		track_machine_rate();
		if (bmspectrum_ui_frame_done())
			show_frame();
		pace();

		now = host_time();
		if (now - last_second >= 1.0) {
			last_second = now;
			bmspectrum_check_usb_sticks();
			bmspectrum_disks_tick();
			bmspectrum_tape_tick();
			sync_files();
			show_network_address();
			ao_corrections = 0;
		}
		handle_requests();
	}
}
