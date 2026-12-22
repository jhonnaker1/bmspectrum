/*
 * bmspectrum.h - shared declarations for BMSpectrum's port of Fuse.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMSPECTRUM_PORT_H_
#define BMSPECTRUM_PORT_H_

#include <stddef.h>
#include <stdint.h>

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

/* USB HID usage codes (keyboard page) that BMSpectrum itself uses. */
enum {
	USAGE_A = 0x04,
	USAGE_RETURN = 0x28, USAGE_ESCAPE = 0x29, USAGE_BACKSPACE = 0x2a,
	USAGE_TAB = 0x2b, USAGE_SPACE = 0x2c,
	USAGE_CAPS_LOCK = 0x39,
	USAGE_F1 = 0x3a, USAGE_F9 = 0x42, USAGE_F10 = 0x43, USAGE_F11 = 0x44, USAGE_F12 = 0x45,
	USAGE_PRINT_SCREEN = 0x46, USAGE_PAUSE = 0x48, USAGE_HOME = 0x4a, USAGE_PAGEUP = 0x4b,
	USAGE_DELETE = 0x4c, USAGE_END = 0x4d, USAGE_PAGEDOWN = 0x4e,
	USAGE_RIGHT = 0x4f, USAGE_LEFT = 0x50, USAGE_DOWN = 0x51, USAGE_UP = 0x52,
	USAGE_KP_ENTER = 0x58, USAGE_POWER = 0x66,
	USAGE_LCTRL = 0xe0, USAGE_LSHIFT = 0xe1, USAGE_LALT = 0xe2, USAGE_LGUI = 0xe3,
	USAGE_RCTRL = 0xe4, USAGE_RSHIFT = 0xe5, USAGE_RALT = 0xe6, USAGE_RGUI = 0xe7
};

/* Keys BMSpectrum keeps for itself; everything else goes to the Spectrum. */
#define KEY_MENU   USAGE_F12
#define KEY_TURBO  USAGE_F11
#define KEY_RESET  USAGE_F10
/* A screen capture: F9, or Print Screen on keyboards that have it. */
#define KEY_CAPTURE USAGE_F9

/* ---- platform.c ------------------------------------------------------------ */

void bmspectrum_main(void);
const char *bmspectrum_sd_root(void);
/* NAME (a path from the SD card's root) as a full path. */
void bmspectrum_sd_path(char *path, size_t size, const char *name);

/* The emulator's frame buffer, for the on-screen display. */
uint16_t *bmspectrum_framebuffer(int *pitch_px);
/* Shows the on-screen display's 640x240 area (TRUE) or the emulator's
   picture (FALSE). */
void bmspectrum_osd_view(int on);
/* The picture turned clockwise: 0, 90, 180 or 270 degrees (rotate). Set
   returns FALSE if the change needs a reboot (to or from 90 or 270). */
int bmspectrum_rotation(void);
int bmspectrum_set_rotation(int degrees);

/* Called while a menu waits: keeps sound fed and runs network requests. */
void bmspectrum_idle(void);

double bmspectrum_refresh_rate(void);
double bmspectrum_machine_rate(void);
int bmspectrum_vsync_locked(void);
/* TRUE while frames take longer than the display's refresh and the clock
   paces instead; and how long they take, in % of a refresh (the smoothed
   average, and the most in the last 30 seconds). */
int bmspectrum_overloaded(void);
void bmspectrum_load(int *average, int *maximum);
void bmspectrum_video_settings_changed(void);
/* The display's resolution setting changed (the Pi 5). */
void bmspectrum_display_mode_changed(void);
void bmspectrum_sound_settings_changed(void);

int bmspectrum_turbo(void);
void bmspectrum_set_turbo(int on);

/* The machine running, as Fuse describes it (for the web UI), or "". */
const char *bmspectrum_machine_description(void);
/* Names of the ROM files missing for the machine chosen, or NULL. */
const char *bmspectrum_missing_roms(void);

/* Opens a tape, snapshot, disk or cartridge, as Fuse's File, Open does. */
int bmspectrum_open_file(const char *path);
/* Puts the disk image at PATH in a drive (Fuse's fuse_disk_controller, and
   the slot from 0) without starting it, or takes a disk out, saved first. */
int bmspectrum_insert_disk(int controller, int slot, const char *path);
void bmspectrum_eject_disk(int controller, int slot);
/* unzip.c: unpacks the first file in the .zip at ZIP_PATH that Fuse can
   load into unzipped/ on the SD card, putting its path in OUT_PATH; FALSE
   if there's none, or it can't. */
int bmspectrum_unzip(const char *zip_path, char *out_path, size_t size);

/* ---- disks.c ----------------------------------------------------------------- */

/* Saves disks the Spectrum changed, once they have been left alone for two
   seconds: called every second. */
void bmspectrum_disks_tick(void);
/* Saves them now: before anything that would lose them. */
void bmspectrum_save_disks(void);
/* The file at PATH was opened: if it is a disk that couldn't be saved, it
   is write protected. */
void bmspectrum_disk_opened(const char *path);
/* Ejects disks whose files are under ROOT (a USB stick that is gone),
   without saving them. Returns how many. */
int bmspectrum_eject_disks_from(const char *root);
/* Puts the file TEMP in the place of the one at PATH, which is kept as .bak
   if KEEP and there is no .bak yet. */
int bmspectrum_replace_file(const char *temp, const char *path, int keep);

/* ---- tapes.c ----------------------------------------------------------------- */

/* Saves what the Spectrum saved to tape, two seconds after: called every
   second. */
void bmspectrum_tape_tick(void);
/* Saves it now. */
void bmspectrum_save_tape(void);
/* Around opening any file: if that puts a tape in, what is saved from then
   on goes into the file at PATH, if it can. */
void bmspectrum_tape_opening(void);
void bmspectrum_tape_opened(const char *path);
/* Records what the Spectrum sends to the tape socket, for programs with a
   saving routine of their own, until stopped; then it is a new tape in
   tapes/ on the SD card. Start returns FALSE if it can't. */
int bmspectrum_start_recording(void);
void bmspectrum_stop_recording(void);
int bmspectrum_tape_recording(void);
/* A frame was emulated: recordings stop by themselves in the end. */
void bmspectrum_tape_frame(void);
/* Where it goes, or "" for a new tape on the SD card. */
const char *bmspectrum_tape_file(void);
/* Its USB stick was pulled out. */
void bmspectrum_tape_file_gone(void);

/* A whole file in memory (free it), or NULL. */
unsigned char *bmspectrum_read_file(const char *path, size_t *length);
/* Writes a file and reads it back; if that fails, there is no such file. */
int bmspectrum_write_file(const char *path, const unsigned char *data, size_t length);

/* ---- hdmimode.c -------------------------------------------------------------- */

/* The rate config.txt sets the display to: 50 or 60, or 0 if it has a mode
   that BMSpectrum doesn't change. */
int bmspectrum_hdmi_rate(void);
/* Changes it, from the next boot. FALSE if it can't. */
int bmspectrum_set_hdmi_rate(int hz);
/* At start up: after a change to 50 Hz, asks whether there is a picture,
   and goes back to 60 Hz if nobody answers. */
void bmspectrum_hdmi_trial(void);

/* ---- snapshots.c ------------------------------------------------------------- */

/* A file was opened: snapshots saved from now on are named after it. */
void bmspectrum_snapshot_opened(const char *path);
/* That file's name, without its folder and type, or "". */
const char *bmspectrum_program_name(void);
/* A name for the next snapshot that isn't taken ("Manic Miner-1"). */
void bmspectrum_snapshot_name(char *name, size_t size);
/* TRUE if NAME can be a file's name; and if there is one called that. */
int bmspectrum_snapshot_name_ok(const char *name);
int bmspectrum_snapshot_exists(const char *name);
/* Saves the Spectrum as it is to snapshots/NAME.szx on the SD card. */
int bmspectrum_save_snapshot(const char *name);

/* ---- platform.c, again --------------------------------------------------------- */

/* Copies LENGTH bytes of the Spectrum's memory, as the Z80 sees it, from
   START. Returns 0 if it can't. */
int bmspectrum_copy_memory(size_t start, size_t length, uint8_t *out);

/* Reboot or power off, closing files first. */
void bmspectrum_request_power(int power_off);
/* Web UI requests waiting to be done; menus close for them. */
int bmspectrum_pending_requests(void);

/* ---- screen_capture.c -------------------------------------------------------- */

/* A PNG of the picture in screencaptures/, of the next frame. */
void bmspectrum_capture_key(void);
/* Each frame's check for one: PIXELS are the W x H picture (RGB565), PITCH
   pixels from line to line, before anything is drawn over it. */
void bmspectrum_capture_frame(const uint16_t *pixels, int pitch, int w, int h);

/* ---- keymap.c -------------------------------------------------------------- */

/* Fuse's key (input_key) for a USB HID usage code, or 0 (INPUT_KEY_NONE). */
int bmspectrum_input_key(int usage);
/* A key pressed or let go, to Fuse (typed characters with Shift). */
void bmspectrum_key_event(int usage, int pressed);
/* Fuse let go of every key (fuse_host_release_all). */
void bmspectrum_keys_released(void);

/* ---- joystick.c ------------------------------------------------------------ */

/* Gamepads and GPIO joysticks to Fuse's joysticks 1 and 2: called once a
   frame. */
void bmspectrum_joysticks_frame(void);
void bmspectrum_joystick_settings_changed(void);
/* Fuse let go of every button (fuse_host_release_all): pressed again if
   still held. */
void bmspectrum_joysticks_released(void);
/* Which gamepad (0-3, -1 none) feeds joystick N (0 or 1). */
int bmspectrum_joystick_pad(int n);

/* ---- menu.c ------------------------------------------------------------------ */

void bmspectrum_menu(void);
/* PATH was opened, by Open a File or the web UI. HAD_TAPE: a tape was in
   before. */
void bmspectrum_menu_opened(const char *path, int had_tape);
int bmspectrum_tape_present(void);
/* As the Tape menu's Insert a Tape and Eject; the web UI's too. */
int bmspectrum_insert_tape(const char *path);
void bmspectrum_eject_tape(void);
/* As Peripherals, Image: kept for the next boot. FALSE if Fuse can't open
   it. */
int bmspectrum_choose_hard_disk(const char *path);
void bmspectrum_forget_hard_disk(void);
/* What is in the machine (web_requests.h). */
struct bmspectrum_media;
void bmspectrum_media_read(struct bmspectrum_media *media);
/* Takes the cartridge out of slot N (as in struct bmspectrum_media), which
   resets the Spectrum. FALSE if there is none. */
int bmspectrum_eject_cartridge(int n);
/* What the menu calls machine ID (Fuse's), or ID itself if there is none. */
const char *bmspectrum_machine_name(const char *id);
/* The menu's Profiles page (menu_profiles.c). */
void bmspectrum_profiles_menu(void);
/* TRUE if the roms folder has every ROM machine ID (Fuse's) needs; if
   not, their names in MISSING. */
int bmspectrum_machine_roms(const char *id, char *missing, size_t size);
/* TRUE if the roms folder has every ROM in LIST (separated by spaces); if
   not, those it hasn't in MISSING. */
int bmspectrum_roms_present(const char *list, char *missing, size_t size);
/* Ejects the media on a USB stick pulled out; called once a second. */
void bmspectrum_check_usb_sticks(void);

#endif /* BMSPECTRUM_PORT_H_ */
