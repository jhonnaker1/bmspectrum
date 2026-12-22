/*
 * noscaler.c - in place of Fuse's picture scalers (ui/scaler/).
 *
 * Fuse's own user interfaces enlarge the picture with these; BMSpectrum
 * draws it once (bmspectrum_ui.c) and the display code scales it (src/av).
 * Fuse's PAL TV scalers alone keep 192 MB of tables, far more than a kernel
 * may have (--kernel-max-size in make_all.sh): the Pi would halt at start.
 * What the rest of Fuse calls is here, with "normal" the only scaler.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "config.h"

#include "ui/scaler/scaler.h"

scaler_type current_scaler = SCALER_NORMAL;

/* The scaler named in Fuse's settings: whatever it is, there is only one. */
int scaler_select_id(const char *scaler_mode)
{
	(void) scaler_mode;
	return 0;
}

int scaler_select_scaler(scaler_type scaler)
{
	return scaler != SCALER_NORMAL;
}

int scaler_is_supported(scaler_type scaler)
{
	return scaler == SCALER_NORMAL;
}

const char *scaler_name(scaler_type scaler)
{
	(void) scaler;
	return "Normal";
}
