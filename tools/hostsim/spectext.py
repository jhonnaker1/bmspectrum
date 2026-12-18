#!/usr/bin/env python3
#
# spectext.py SCREEN ROM48
#
# Prints the text on a Spectrum screen: SCREEN is 6144 (or 6912) bytes of
# its memory from 0x4000 (the simulator's "dump 16384 6912 FILE"), read
# as 24 lines of 32 characters by matching each 8x8 cell against the
# characters in ROM48's font (0x3D00), or their inverse (the cursor).
# A cell that matches none is "#"; trailing spaces are left off.
#
# This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

import sys


def main():
    screen = open(sys.argv[1], 'rb').read()
    rom = open(sys.argv[2], 'rb').read()
    glyphs = {}
    for code in range(0x20, 0x80):
        glyph = bytes(rom[0x3d00 + (code - 0x20) * 8:][:8])
        ch = '©' if code == 0x7f else chr(code)
        glyphs.setdefault(glyph, ch)
        glyphs.setdefault(bytes(b ^ 0xff for b in glyph), ch)
    for row in range(24):
        text = ''
        for col in range(32):
            base = ((row & 0x18) << 8) | ((row & 7) << 5) | col
            cell = bytes(screen[base | (line << 8)] for line in range(8))
            text += glyphs.get(cell, '#')
        print(text.rstrip())


if __name__ == '__main__':
    main()
