/*
 * screen_capture_name.h - labels derived from media filenames.
 * Source: BMA800XL's screen capture filename convention.
 *
 * Modified for BMSpectrum: BMSpectrum's names.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BMSPECTRUM_SCREEN_CAPTURE_NAME_H
#define BMSPECTRUM_SCREEN_CAPTURE_NAME_H

#define BMSPECTRUM_CAPTURE_LABEL_MAX 64
#define BMSPECTRUM_CAPTURE_NUMBER_WIDTH 6
#define BMSPECTRUM_CAPTURE_NUMBER_MAX 999999U

void bmspectrum_capture_label(const char *path, char label[BMSPECTRUM_CAPTURE_LABEL_MAX]);
/* Returns zero for names outside the numbered PNG convention. */
unsigned bmspectrum_capture_number(const char *name);

#endif
