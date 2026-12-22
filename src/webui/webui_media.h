//
// webui_media.h - the web UI's media endpoints: what is in the Atari's
// drives, cartridge slot and cassette recorder, and inserting and ejecting.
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
// Sources: BMC64's src/webui/webui_fs.h (WebUiFsDriveAttach,
// WebUiFsDrivesJson, WebUiFsCartJson).
//
// Modified for BMSpectrum: the drives the Spectrum has, its microdrives, tape
// and hard disk.
//

#ifndef _webui_media_h
#define _webui_media_h

#include <circle/types.h>

class CSocket;

// Writes the "drives", "microdrives", "tape" and "hard_disk" fields for GET
// /api/status (without the surrounding braces). Asks the emulator for an
// up-to-date record and waits for it briefly. Returns the length, or -1 if
// it doesn't fit.
int WebUiMediaJson(char *out, unsigned size);

// Answers a POST to TARGET if it is one of these, and returns TRUE:
//   /api/drive/attach?unit=N&vol=SD&path=/dir/file.dsk  (N as in "drives")
//   /api/drive/detach?unit=N
//   /api/microdrive/attach?unit=0..1&vol=SD&path=/dir/file.mdr
//   /api/microdrive/detach?unit=0..1
//   /api/tape/attach?vol=SD&path=/dir/file.tap
//   /api/tape/detach
//   /api/hard-disk/attach?vol=SD&path=/dir/file.hdf
//   /api/hard-disk/detach
boolean WebUiMediaIsTarget(const char *target);
void WebUiMediaRequest(CSocket *socket, const char *target, const char *query);

#endif
