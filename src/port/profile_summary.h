/*
 * profile_summary.h - what a profile sets up, from its bmspectrum.cfg.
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
 * Source: BMA800XL's src/port/profile_summary.h.
 *
 * Modified for BMSpectrum: a Spectrum setup; from BMCoco 0.5.16.
 */

#ifndef BMSPECTRUM_PROFILE_SUMMARY_H
#define BMSPECTRUM_PROFILE_SUMMARY_H

#ifdef __cplusplus
extern "C" {
#endif

/* Texts are "" when the profile doesn't set them. */
typedef struct {
	char machine[64];
	char disk[32];             /* the disk interface */
	char hard_disk[32];        /* the hard disk interface, and its image: */
	char hard_disk_image[64];  /* the file's name, without the folder */
	char fitted[64];           /* "Interface 1, Multiface, Mouse" */
	char sound[32];            /* the sound interface */
	char joysticks[64];        /* "Kempston, Cursor" */
	char rotation[16];
	char autostart[64];
} ProfileSummary;

/* Reads profile ID's ("main" for Main) settings file. */
void bmspectrum_profile_summary(const char *id, ProfileSummary *s);

#ifdef __cplusplus
}
#endif

#endif
