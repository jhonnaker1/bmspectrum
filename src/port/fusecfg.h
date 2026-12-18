/*
 * fusecfg.h - Fuse's settings from BMSpectrum's (fusecfg.c).
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_FUSECFG_H_
#define BMSPECTRUM_FUSECFG_H_

/* Puts the settings into the running Fuse; FALSE if it can't. */
int bmspectrum_apply_settings(void);
/* Fits the +D disk interface, for one of its disks, unless it (or the
   DISCiPLE) is fitted already; FALSE if it can't. */
int bmspectrum_enable_plusd(void);

/* Joystick N's (0 or 1) interface, a Fuse joystick_type_t; the menu's
   names for them (NULL at the end), and joy1=/joy2='s. */
int bmspectrum_joystick_type(int n);
const char *const *bmspectrum_joystick_type_names(void);
const char *bmspectrum_joystick_type_id(int type);

#endif
