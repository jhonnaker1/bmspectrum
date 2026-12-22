/*
 * webui_sim.h - runs the web UI's server (src/webui/) in the simulator.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef WEBUI_SIM_H
#define WEBUI_SIM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Starts it on PORT, for this PC only. PIN can be NULL. */
void webui_sim_start(int port, const char *pin);
/* The emulator's turn is over: lets the web UI's tasks run. */
void webui_sim_yield(void);

#ifdef __cplusplus
}
#endif

#endif
