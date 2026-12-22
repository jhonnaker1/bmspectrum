#!/usr/bin/env python3
"""Copies ROMs that BMSpectrum doesn't ship from a folder of the user's own
into the tests' folder, under the names BMSpectrum looks for.

    extra_roms.py FOLDER DEST

FOLDER holds them under those names already (opus.rom), or as MAME has them
(spectrum_opus.zip). FOLDER is only read. Those not found are left out.
"""

import os
import sys
import zipfile

# BMSpectrum's name, its size, MAME's zip, and the file inside it
ROMS = [
    ('if1-2.rom', 0x2000, 'spectrum_intf1', 'if1-2.rom'),
    ('trdos.rom', 0x4000, 'spectrum_beta128', 'trd503.rom'),
    ('opus.rom', 0x2000, 'spectrum_opus', 'opus-22.rom'),
    # MAME's is padded to 16 KB; Fuse wants the 14 KB that is used.
    ('didaktik80.rom', 0x3800, 'spectrum_d80', 'mdos10.bin'),
    ('mf1.rom', 0x2000, 'spectrum_mface1', 'mf1_21_e4.rom'),
    ('mf128.rom', 0x2000, 'spectrum_mface128', 'mf128_36_3c.rom'),
    ('mf3.rom', 0x2000, 'spectrum_mface3', 'mf3_50_13.rom'),
    ('uspeech.rom', 0x800, 'spectrum_uspeech', 'currah.rom'),
    ('sp0256-al2.rom', 0x800, 'spectrum_uspeech', 'sp0256a-al2.bin'),
]


def main():
    folder, dest = sys.argv[1:3]
    for name, size, archive, member in ROMS:
        data = None
        try:
            with open(os.path.join(folder, name), 'rb') as f:
                data = f.read()
        except OSError:
            try:
                with zipfile.ZipFile(os.path.join(folder, archive + '.zip')) as z:
                    data = z.read(member)
            except (OSError, KeyError, zipfile.BadZipFile):
                pass
        if data is not None and len(data) >= size:
            with open(os.path.join(dest, name), 'wb') as f:
                f.write(data[:size])


if __name__ == '__main__':
    main()
