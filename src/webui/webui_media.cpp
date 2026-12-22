//
// webui_media.cpp - the web UI's media endpoints: what is in the
// machine's drives, microdrives, tape recorder and hard disk, and inserting
// and ejecting.
//
// BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
// Copyright (C) 2026 aminch <https://github.com/aminch>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//
// Adapted from BMC64's src/webui/webui_fs.cpp (WebUiFsDriveUnit,
// WebUiFsDriveAttach, AppendTo, AppendImageFields, WebUiFsDrivesJson,
// WebUiFsCartJson): drives D1: to D8: instead of 8 to 11, with their
// state, and switching one off; the cartridge's type; the cassette; the
// hard disk; the record comes from the emulator through
// src/port/media_request.h.
//
// Modified for BMSpectrum: the drives the Spectrum has now, by name, its
// microdrives, tape, cartridges and hard disk, through src/port/web_requests.h; one
// function for every request.
//

#include "webui_media.h"
#include "webui.h"

#if BMC64_WEBUI

#include "webui_fs.h"
#include "webui_http.h"

#include <circle/sched/scheduler.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <stdio.h>
#include <string.h>

#include "../port/web_requests.h"

// Implemented in src/network.cpp.
extern "C" const char *circle_get_disk_volume(void);

namespace {

// How long GET /api/status waits for the emulator's record: it answers at
// the end of its frame. After that the last record is used.
const unsigned WEBUI_MEDIA_WAIT_MS = 250;

// Large: kept off the task's stack. One request is handled at a time.
struct bmspectrum_media s_media;

// Appends text to out[*used..size). FALSE if it doesn't fit.
boolean AppendTo(const char *text, char *out, unsigned size, unsigned *used) {
  int n = snprintf(out + *used, size - *used, "%s", text);
  if (n < 0 || (unsigned) n >= size - *used) return FALSE;
  *used += (unsigned) n;
  return TRUE;
}

// Appends "vol":"SD","path":"/disks/x.dsk" for a path as the emulator
// holds it ("SD:/disks/x.dsk"; one with no volume is on the card), or empty
// strings for "".
boolean AppendImageFields(const char *name, char *out, unsigned size,
                          unsigned *used) {
  char vol[24] = "";
  const char *path = name;
  const char *colon = strchr(name, ':');
  const char *slash = strchr(name, '/');
  if (colon != 0 && (slash == 0 || colon < slash) &&
      (unsigned) (colon - name) < sizeof(vol)) {
    memcpy(vol, name, (unsigned) (colon - name));
    vol[colon - name] = '\0';
    path = colon + 1;
  } else if (name[0] != '\0') {
    strncpy(vol, circle_get_disk_volume(), sizeof(vol) - 1);
    vol[sizeof(vol) - 1] = '\0';
  }
  return AppendTo("\"vol\":", out, size, used) &&
         WebUiFsJsonString(vol, out, size, used) &&
         AppendTo(",\"path\":", out, size, used) &&
         WebUiFsJsonString(path, out, size, used);
}

// The unit query parameter, or -1 if it is missing or not a number.
int Unit(const char *query) {
  char text[4];
  if (!webhttp::QueryParam(query, "unit", text, sizeof(text)) || text[0] == '\0') {
    return -1;
  }
  int unit = 0;
  for (const char *p = text; *p != '\0'; p++) {
    if (*p < '0' || *p > '9') return -1;
    unit = unit * 10 + (*p - '0');
  }
  return unit;
}

// Appends one drive of a list.
boolean AppendDrive(boolean first, int unit, const char *name, boolean loaded,
                    const char *path, char *out, unsigned size,
                    unsigned *used) {
  char text[48];
  snprintf(text, sizeof(text), "%s{\"unit\":%d,\"loaded\":%s,\"name\":",
           first ? "" : ",", unit, loaded ? "true" : "false");
  return AppendTo(text, out, size, used) &&
         WebUiFsJsonString(name, out, size, used) &&
         AppendTo(",", out, size, used) &&
         AppendImageFields(path, out, size, used) &&
         AppendTo("}", out, size, used);
}

// Answers a request the emulator was given: 202, or 503 if its queue was
// full.
void SendQueued(CSocket *socket, int queued) {
  if (!queued) {
    webhttp::SendText(socket, 503, "Service Unavailable",
                      "too many media requests waiting\n");
    return;
  }
  const char *ok = "{\"ok\":true}";
  webhttp::SendResponse(socket, 202, "Accepted", "application/json", ok,
                        (unsigned) strlen(ok));
}

}  // namespace

int WebUiMediaJson(char *out, unsigned size) {
  unsigned ticket = bmspectrum_request_media();
  const u64 start = CTimer::GetClockTicks64();
  while (!bmspectrum_media_get(ticket, &s_media) &&
         CTimer::GetClockTicks64() - start < WEBUI_MEDIA_WAIT_MS * (CLOCKHZ / 1000)) {
    CScheduler::Get()->MsSleep(2);
  }

  unsigned used = 0;
  if (!AppendTo("\"drives\":[", out, size, &used)) return -1;
  for (int i = 0; i < s_media.drives; i++) {
    if (!AppendDrive(i == 0, s_media.drive[i].unit, s_media.drive[i].name,
                     s_media.drive[i].loaded != 0, s_media.drive[i].path, out,
                     size, &used)) {
      return -1;
    }
  }
  if (!AppendTo("],\"microdrives\":[", out, size, &used)) return -1;
  for (int i = 0; i < s_media.microdrives; i++) {
    char name[24];
    snprintf(name, sizeof(name), "Microdrive %d", i + 1);
    if (!AppendDrive(i == 0, i, name, s_media.microdrive[i][0] != '\0',
                     s_media.microdrive[i], out, size, &used)) {
      return -1;
    }
  }
  // Only those in: most machines never have one.
  if (!AppendTo("],\"cartridges\":[", out, size, &used)) return -1;
  boolean first = TRUE;
  for (int i = 0; i < BMSPECTRUM_MEDIA_CARTRIDGES; i++) {
    if (!s_media.cartridge[i].loaded) continue;
    if (!AppendDrive(first, i, s_media.cartridge[i].name, TRUE,
                     s_media.cartridge[i].path, out, size, &used)) {
      return -1;
    }
    first = FALSE;
  }
  if (!AppendTo("],\"tape\":{\"loaded\":", out, size, &used) ||
      !AppendTo(s_media.tape_present ? "true," : "false,", out, size, &used) ||
      !AppendImageFields(s_media.tape, out, size, &used) ||
      !AppendTo("},\"hard_disk\":{\"interface\":", out, size, &used) ||
      !WebUiFsJsonString(s_media.hard_disk_interface, out, size, &used) ||
      !AppendTo(",", out, size, &used) ||
      !AppendImageFields(s_media.hard_disk, out, size, &used) ||
      !AppendTo("}", out, size, &used)) {
    return -1;
  }
  return (int) used;
}

boolean WebUiMediaIsTarget(const char *target) {
  static const char *const targets[] = {
      "/api/drive/attach",      "/api/drive/detach", "/api/microdrive/attach",
      "/api/microdrive/detach", "/api/tape/attach",  "/api/tape/detach",
      "/api/hard-disk/attach",  "/api/hard-disk/detach",
      "/api/cartridge/detach"};
  for (const char *t : targets) {
    if (strcmp(target, t) == 0) return TRUE;
  }
  return FALSE;
}

void WebUiMediaRequest(CSocket *socket, const char *target, const char *query) {
  const boolean attach = strstr(target, "/attach") != 0;
  const boolean drive = strncmp(target, "/api/drive/", 11) == 0;
  const boolean microdrive = strncmp(target, "/api/microdrive/", 16) == 0;
  const boolean tape = strncmp(target, "/api/tape/", 10) == 0;
  const boolean cartridge = strncmp(target, "/api/cartridge/", 15) == 0;
  const int unit = Unit(query);
  if ((drive || microdrive || cartridge) && unit < 0) {
    webhttp::SendText(socket, 400, "Bad Request", "missing unit\n");
    return;
  }
  // Whether the machine has the drive, and can use the file, is for the
  // emulator to see; /api/status then shows what went in.
  if (attach) {
    char volume_path[BMSPECTRUM_MEDIA_PATH_MAX];
    if (!WebUiFsResolveFile(socket, query, volume_path, sizeof(volume_path))) {
      return;
    }
    SendQueued(socket,
               drive        ? bmspectrum_request_disk_insert(unit, volume_path)
               : microdrive ? bmspectrum_request_microdrive_insert(unit, volume_path)
               : tape       ? bmspectrum_request_tape_insert(volume_path)
                            : bmspectrum_request_hard_disk_insert(volume_path));
    return;
  }
  SendQueued(socket, drive        ? bmspectrum_request_disk_eject(unit)
                     : microdrive ? bmspectrum_request_microdrive_eject(unit)
                     : cartridge  ? bmspectrum_request_cartridge_eject(unit)
                     : tape       ? bmspectrum_request_tape_eject()
                                  : bmspectrum_request_hard_disk_eject());
}

#endif  // BMC64_WEBUI
