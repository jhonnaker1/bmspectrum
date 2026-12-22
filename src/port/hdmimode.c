/*
 * hdmimode.c - 50 or 60 Hz on the Pi Zero, 2 and 3.
 *
 * There the firmware sets the video mode, from hdmi_mode in config.txt. A
 * Spectrum scrolls smoothly only at 50 Hz, which not every display takes. So
 * the menu changes hdmi_mode and restarts, and the next start asks whether
 * there is a picture: with no answer, the mode before is put back. The
 * hdmi_trial setting holds that mode until there is an answer.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../host.h"
#include "bmspectrum.h"
#include "osd.h"

#define ANSWER_SECONDS 20

/* The modes of hdmi_group=1 that differ only in the rate. */
static const struct { int hz60, hz50; } pairs[] = {
	{4, 19},     /* 1280x720 */
	{16, 31},    /* 1920x1080 */
};

/* A line NAME=number in the LENGTH bytes at TEXT, not commented out: its
   number, with where the digits are in *AT and *DIGITS. -1 if there isn't
   exactly one. */
static int find_number(const char *text, size_t length, const char *name,
                       size_t *at, size_t *digits)
{
	size_t name_length = strlen(name), i = 0;
	int found = -1;
	while (i < length) {
		size_t end = i, n = i + name_length;
		while (end < length && text[end] != '\n')
			end++;
		if (n < end && memcmp(text + i, name, name_length) == 0) {
			size_t d = n;
			int value = 0;
			while (d < end && d - n < 4 && text[d] >= '0' && text[d] <= '9')
				value = value * 10 + (text[d++] - '0');
			if (d == n || found >= 0 || (d < end && text[d] != '\r' && text[d] != ' '))
				return -1;
			found = value;
			*at = n;
			*digits = d - n;
		}
		i = end + 1;
	}
	return found;
}

/* config.txt's hdmi_mode, if it is one of PAIRS; else -1. */
static int read_mode(void)
{
	char path[600];
	size_t length = 0, at, digits, i;
	int mode = -1;
	unsigned char *text;
	bmspectrum_sd_path(path, sizeof path, "config.txt");
	text = bmspectrum_read_file(path, &length);
	if (text == NULL)
		return -1;
	if (find_number((char *) text, length, "hdmi_group=", &at, &digits) == 1)
		mode = find_number((char *) text, length, "hdmi_mode=", &at, &digits);
	free(text);
	for (i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
		if (mode == pairs[i].hz60 || mode == pairs[i].hz50)
			return mode;
	return -1;
}

static int write_mode(int mode)
{
	char path[600], temp[616], number[12];
	size_t length = 0, at, digits, n;
	unsigned char *text, *changed = NULL;
	int ok = FALSE;
	bmspectrum_sd_path(path, sizeof path, "config.txt");
	snprintf(temp, sizeof temp, "%s.new", path);
	snprintf(number, sizeof number, "%d", mode);
	n = strlen(number);
	text = bmspectrum_read_file(path, &length);
	if (text != NULL && find_number((char *) text, length, "hdmi_mode=", &at, &digits) >= 0
	    && (changed = malloc(length + n)) != NULL) {
		memcpy(changed, text, at);
		memcpy(changed + at, number, n);
		memcpy(changed + at + n, text + at + digits, length - at - digits);
		ok = bmspectrum_write_file(temp, changed, length - digits + n)
		     && bmspectrum_replace_file(temp, path, TRUE);
	}
	free(changed);
	free(text);
	return ok;
}

int bmspectrum_hdmi_rate(void)
{
	int mode = read_mode();
	size_t i;
	for (i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
		if (mode == pairs[i].hz50)
			return 50;
	return mode < 0 ? 0 : 60;
}

static int set_trial(const char *mode)
{
	return host_option_set("hdmi_trial", mode) && host_options_save();
}

int bmspectrum_set_hdmi_rate(int hz)
{
	int mode = read_mode(), wanted = -1;
	char before[12];
	size_t i;
	for (i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
		if (mode == pairs[i].hz50 || mode == pairs[i].hz60)
			wanted = hz == 50 ? pairs[i].hz50 : pairs[i].hz60;
	if (wanted < 0)
		return FALSE;
	/* Every display takes 60 Hz: only 50 is tried out. The setting goes
	   first, so that there is no start at 50 Hz without the question. */
	snprintf(before, sizeof before, "%d", mode);
	if (hz == 50 && !set_trial(before))
		return FALSE;
	if (!write_mode(wanted)) {
		if (hz == 50)
			set_trial("");
		return FALSE;
	}
	host_log(hz == 50 ? "BMSpectrum: config.txt set to 50 Hz"
	                  : "BMSpectrum: config.txt set to 60 Hz");
	return TRUE;
}

void bmspectrum_hdmi_trial(void)
{
	int before = host_option_int("hdmi_trial", 0), left, shown = -1, keep = FALSE;
	double until;
	if (before <= 0)
		return;
	if (read_mode() < 0 || read_mode() == before) {
		set_trial("");      /* changed by hand since */
		return;
	}
	osd_open();
	until = host_time() + ANSWER_SECONDS;
	while (!keep && (left = (int) (until - host_time() + 0.99)) > 0) {
		if (left != shown) {
			char text[200];
			snprintf(text, sizeof text,
			         "The display now runs at 50 Hz.\n\n"
			         "Press Enter (or A on a gamepad) to\n"
			         "keep it.\n\n"
			         "Otherwise it goes back to 60 Hz in\n"
			         "%d second%s.", left, left == 1 ? "" : "s");
			osd_show_text("Refresh Rate", text, "Enter: keep 50 Hz");
			shown = left;
		}
		keep = osd_poll_key(TRUE) == OSD_KEY_ENTER;
	}
	osd_close();
	if (keep) {
		host_log("BMSpectrum: 50 Hz kept");
		set_trial("");
	} else if (write_mode(before)) {
		host_log("BMSpectrum: no answer: back to 60 Hz");
		set_trial("");
		bmspectrum_request_power(0);
	} else
		host_log("BMSpectrum: can't change config.txt back");
}
