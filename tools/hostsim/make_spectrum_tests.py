#!/usr/bin/env python3
#
# make_spectrum_tests.py OUTDIR ROM48
#
# Makes the Spectrum files run_tests.sh loads, all of them BMSpectrum's
# own (no one else's software is needed to test):
#
#   test.tap, test.tzx   a BASIC program, 10 PRINT "TAPE OK", saved to run
#                        from line 10, as a .tap and as a .tzx
#   test.sna, test.z80,  48K snapshots of a machine code loop with
#   test.sp, test.szx    "SNA OK", "Z80 OK", "SP OK" or "SZX OK" on the
#                        screen (drawn with the ROM's own characters, from
#                        ROM48); the .szx's memory is compressed (zlib)
#   test.zip             a .z80 snapshot in a .zip archive, as zipped.z80,
#                        with its screen saying "ZIP OK" (libspectrum knows
#                        what is in an archive by its contents, so not a
#                        .sna or .sp: they have no header)
#   test.tap.gz          test.tap, compressed with gzip
#   blank.dsk            an empty, formatted +3 disk
#   odd.dsk              the same with a track of 8 sectors, not 9, which
#                        Fuse can read but not write as a .dsk
#   blank.trd            an empty TR-DOS disk, blank.opd an Opus one and
#                        blank.d80 a Didaktik one, those two not formatted
#   deleted.dsk          the same as blank.dsk with a "deleted" mark on a
#                        sector, which Fuse writes to a .dsk without saying
#                        that it leaves the mark out
#   diskzip.zip          blank.dsk in a .zip archive
#
# This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

import gzip
import io
import os
import struct
import sys
import zipfile
import zlib


def checksum(data):
    x = 0
    for b in data:
        x ^= b
    return x


def tap_block(flag, data):
    """A block as a .tap has it: length, flag, data, checksum."""
    body = bytes([flag]) + data
    body += bytes([checksum(body)])
    return struct.pack('<H', len(body)) + body


def basic_program():
    """10 PRINT "TAPE OK" """
    line = bytes([0xf5]) + b'"TAPE OK"' + b'\r'      # PRINT is token 0xF5
    return struct.pack('>H', 10) + struct.pack('<H', len(line)) + line


def tape_blocks():
    program = basic_program()
    header = (bytes([0]) + b'bmtest'.ljust(10) + struct.pack('<H', len(program))
              + struct.pack('<H', 10) + struct.pack('<H', len(program)))
    return [(0x00, header), (0xff, program)]


def write_tap(path):
    with open(path, 'wb') as f:
        for flag, data in tape_blocks():
            f.write(tap_block(flag, data))


def write_tzx(path):
    out = b'ZXTape!\x1a' + bytes([1, 20])
    for flag, data in tape_blocks():
        block = tap_block(flag, data)[2:]
        # Standard speed data block: a second's pause after it.
        out += bytes([0x10]) + struct.pack('<HH', 1000, len(block)) + block
    with open(path, 'wb') as f:
        f.write(out)


def screen_with_text(rom, text):
    """48K of RAM from 0x4000: TEXT at the top left of the screen, black on
    white, and DI; JR $ at 0x8000 with its address on a stack at 0xFF00."""
    ram = bytearray(49152)
    for col, ch in enumerate(text):
        glyph = rom[0x3d00 + (ord(ch) - 0x20) * 8:][:8]
        for line in range(8):
            ram[(line << 8) | col] = glyph[line]      # row 0: 0x4000 + line*256
    for i in range(768):
        ram[0x1800 + i] = 0x38                           # attributes: white paper
    ram[0x8000 - 0x4000:0x8000 - 0x4000 + 3] = bytes([0xf3, 0x18, 0xfe])
    ram[0xff00 - 0x4000:0xff00 - 0x4000 + 2] = struct.pack('<H', 0x8000)
    return ram


def write_sna(path, rom):
    ram = screen_with_text(rom, 'SNA OK')
    header = bytes([0x3f]) + bytes(8) + bytes(10) + bytes([0, 0]) + bytes(2) \
        + struct.pack('<H', 0xff00) + bytes([1, 7])
    assert len(header) == 27
    with open(path, 'wb') as f:
        f.write(header + ram)


def z80_bytes(rom, text):
    ram = screen_with_text(rom, text)
    header = bytearray(30)
    struct.pack_into('<H', header, 6, 0x8001)        # PC: at the JR $
    struct.pack_into('<H', header, 8, 0xff00)        # SP
    header[10] = 0x3f                                # I
    header[12] = 7 << 1                              # border white, not compressed
    header[29] = 1                                   # IM 1
    return bytes(header) + ram


def write_z80(path, rom):
    with open(path, 'wb') as f:
        f.write(z80_bytes(rom, 'Z80 OK'))


def write_sp(path, rom):
    """A .sp snapshot: 49152 bytes from 0x4000, running at the JR $."""
    ram = screen_with_text(rom, 'SP OK')
    header = b'SP' + struct.pack('<HH', len(ram), 0x4000) + bytes(20) \
        + bytes([0, 0x3f]) + struct.pack('<HH', 0xff00, 0x8001) + bytes(2) \
        + bytes([7, 0]) + struct.pack('<H', 0)       # border white, DI, IM 1
    assert len(header) == 38
    with open(path, 'wb') as f:
        f.write(header + ram)


def write_szx(path, rom):
    """A 48K .szx (ZX-State 1.4) with its RAM pages compressed."""
    ram = screen_with_text(rom, 'SZX OK')

    def chunk(name, data):
        return name + struct.pack('<I', len(data)) + data

    z80r = struct.pack('<8H', 0, 0, 0, 0, 0, 0, 0, 0)            # AF..HL'
    z80r += struct.pack('<4H', 0, 0, 0xff00, 0x8001)             # IX IY SP PC
    z80r += bytes([0x3f, 0, 0, 0, 1])                            # I R IFF1 IFF2 IM
    z80r += struct.pack('<IBBH', 0, 0, 0, 0)                     # cycles, hold, flags, MEMPTR
    assert len(z80r) == 37
    spcr = bytes([7, 0, 0, 7]) + bytes(4)                        # border white
    out = b'ZXST' + bytes([1, 4, 1, 0]) + chunk(b'Z80R', z80r) + chunk(b'SPCR', spcr)
    for page, base in ((5, 0x4000), (2, 0x8000), (0, 0xc000)):
        data = zlib.compress(bytes(ram[base - 0x4000:base]), 9)
        out += chunk(b'RAMP', struct.pack('<HB', 1, page) + data)
    with open(path, 'wb') as f:
        f.write(out)


def write_zip(path, rom):
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('zipped.z80', z80_bytes(rom, 'ZIP OK'))


def write_tap_gz(path, tap_path):
    with open(tap_path, 'rb') as f, open(path, 'wb') as out:
        out.write(gzip.compress(f.read(), mtime=0))


def write_dsk(path, odd_track=None, deleted=False):
    """A +3 disk: 40 tracks of 9 sectors of 512 bytes, all 0xe5 (empty).
    An extended .dsk, whose tracks can differ, if ODD_TRACK has 8 or one
    sector is marked DELETED."""
    extended = odd_track is not None or deleted
    tracks, sizes = [], []
    for track in range(40):
        sectors = 8 if track == odd_track else 9
        head = b'Track-Info\r\n'.ljust(16, b'\0') + bytes([track, 0, 0, 0, 2, sectors, 0x2a, 0xe5])
        for sector in range(1, sectors + 1):
            head += bytes([track, 0, sector, 2, 0, 0x40 if deleted and (track, sector) == (30, 1) else 0])
            head += struct.pack('<H', 512 if extended else 0)
        data = head.ljust(256, b'\0') + b'\xe5' * (512 * sectors)
        tracks.append(data)
        sizes.append(len(data) >> 8)
    if not extended:
        info = b'MV - CPCEMU Disk-File\r\nDisk-Info\r\n'.ljust(48, b'\0') + struct.pack('<BBH', 40, 1, 0x1300)
    else:
        info = b'EXTENDED CPC DSK File\r\nDisk-Info\r\n'.ljust(48, b'\0') + bytes([40, 1, 0, 0]) + bytes(sizes)
    with open(path, 'wb') as f:
        f.write(info.ljust(256, b'\0') + b''.join(tracks))


def write_saver(path, rom):
    """A 48K .z80 that saves tape_blocks() with a routine of its own when
    Space is pressed: the ROM's (0x04c2 to 0x053e), copied to 0x9000, where
    Fuse's tape traps don't see it."""
    start, end = 0x04c2, 0x053f
    routine = bytearray(rom[start:end])
    for i in range(len(routine) - 2):
        target = routine[i + 1] | routine[i + 2] << 8
        if routine[i] in (0xc3, 0xc2, 0xf2) and start <= target < end:      # JP, JP NZ, JP P
            struct.pack_into('<H', routine, i + 1, target - start + 0x9000)
    # Its first instruction has it return through SA/LD-RET: just return.
    assert routine[0] == 0x21 and routine[3] == 0xe5
    routine[0:4] = bytes(4)
    code = bytes([0xf3])                                         # DI
    code += bytes([0x3e, 0x7f, 0xdb, 0xfe, 0x1f, 0x38, 0xf9])    # until Space is pressed
    code += bytes([0x3e, 0x7f, 0xdb, 0xfe, 0x1f, 0x30, 0xf9])    # and let go
    ram = screen_with_text(rom, 'SAVER')
    at = 0xa000
    for flag, data in tape_blocks():
        ram[at - 0x4000:at - 0x4000 + len(data)] = data
        code += bytes([0xdd, 0x21]) + struct.pack('<H', at)      # LD IX,data
        code += bytes([0x11]) + struct.pack('<H', len(data))     # LD DE,length
        code += bytes([0x3e, flag, 0xcd, 0x00, 0x90])            # LD A,flag: CALL 0x9000
        code += bytes([0x01, 0, 0, 0x0b, 0x78, 0xb1, 0x20, 0xfb])  # a pause
        at += 0x100
    code += bytes([0x18, 0xfe])                                  # JR $
    ram[0x8000 - 0x4000:0x8000 - 0x4000 + len(code)] = code
    ram[0x9000 - 0x4000:0x9000 - 0x4000 + len(routine)] = routine
    header = bytearray(z80_bytes(rom, '')[:30])
    struct.pack_into('<H', header, 6, 0x8000)
    with open(path, 'wb') as f:
        f.write(bytes(header) + ram)


def write_ports(path, rom):
    """A .sna (which says nothing of joysticks) that keeps what it reads from the Kempston joystick and
    mouse at 0x9000: the joystick, the mouse's X, its Y and its buttons."""
    ram = screen_with_text(rom, 'PORTS')
    code = b''
    for i, port in enumerate((0x001f, 0xfbdf, 0xffdf, 0xfadf)):
        code += bytes([0x01]) + struct.pack('<H', port)          # LD BC,port
        code += bytes([0xed, 0x78, 0x32]) + struct.pack('<H', 0x9000 + i)  # IN A,(C): LD (),A
    code += bytes([0x18, 256 - len(code) - 2])                   # JR to the start
    code = bytes([0xf3]) + code                                  # DI
    ram[0x8000 - 0x4000:0x8000 - 0x4000 + len(code)] = code
    struct.pack_into('<H', ram, 0xff00 - 0x4000, 0x8000)         # PC, on the stack
    header = bytes([0x3f]) + bytes(22) + struct.pack('<H', 0xff00) + bytes([1, 7])
    with open(path, 'wb') as f:
        f.write(header + ram)


def write_hdf(path):
    """A 1 MB hard disk image (.hdf 1.0), empty."""
    cylinders, heads, sectors = 64, 2, 16
    identity = bytearray(106)
    struct.pack_into('<H', identity, 2, cylinders)
    struct.pack_into('<H', identity, 6, heads)
    struct.pack_into('<H', identity, 12, sectors)
    header = b'RS-IDE\x1a\x10\x00' + struct.pack('<H', 128) + bytes(11) + identity
    with open(path, 'wb') as f:
        f.write(header.ljust(128, b'\0') + bytes(cylinders * heads * sectors * 512))


def write_blank_images(out):
    trd = bytearray(80 * 2 * 16 * 256)
    info = 8 * 256      # sector 9: the disk's description
    trd[info + 225:info + 232] = bytes([0, 1, 0x16, 0, 0xf0, 0x09, 0x10])
    trd[info + 234:info + 243] = b' ' * 9
    trd[info + 245:info + 253] = b'blank   '
    d80 = bytearray(80 * 2 * 9 * 512)
    d80[0xb1:0xb4] = bytes([0x18, 80, 9])       # two sides, tracks, sectors
    for name, data in (('trd', trd), ('d80', d80), ('opd', bytes(40 * 18 * 256))):
        with open(os.path.join(out, 'blank.' + name), 'wb') as f:
            f.write(data)


def write_cartridges(out, rom):
    """cart.rom, an Interface 2 cartridge: the 48K's own ROM with another
    start-up message. cart.dck, for a Timex dock: one that writes on the
    screen, in chunk 0 (0000-1FFF)."""
    old, new = b'1982 Sinclair Research', b'CART OK in Interface 2'
    assert rom.count(old) == 1 and len(old) == len(new)
    with open(os.path.join(out, 'cart.rom'), 'wb') as f:
        f.write(rom.replace(old, new))

    text, start, data = b'DOCK OK', 0x100, 0x200
    # An LROS cartridge's header: its type, start address and the chunks it
    # uses, a 0 bit for each.
    chunk = bytearray(0x2000)
    chunk[0:5] = bytes([0, 1, start & 0xff, start >> 8, 0xfe])
    code = bytearray([0xf3])                                   # di
    for line in range(8):
        glyphs = bytes(rom[0x3d00 + (ch - 0x20) * 8 + line] for ch in text)
        source, target = data + line * len(text), 0x4000 + (line << 8)
        chunk[source:source + len(text)] = glyphs
        code += bytes([0x21, source & 0xff, source >> 8,       # ld hl,source
                       0x11, target & 0xff, target >> 8,       # ld de,target
                       0x01, len(text), 0, 0xed, 0xb0])        # ld bc,n: ldir
    code += bytes([0x18, 0xfe])                                # jr $
    chunk[start:start + len(code)] = code
    with open(os.path.join(out, 'cart.dck'), 'wb') as f:
        f.write(bytes([0, 2, 0, 0, 0, 0, 0, 0, 0]) + chunk)


def main():
    out, rom_path = sys.argv[1], sys.argv[2]
    rom = open(rom_path, 'rb').read()
    os.makedirs(out, exist_ok=True)
    write_tap(os.path.join(out, 'test.tap'))
    write_tzx(os.path.join(out, 'test.tzx'))
    write_sna(os.path.join(out, 'test.sna'), rom)
    write_z80(os.path.join(out, 'test.z80'), rom)
    write_sp(os.path.join(out, 'test.sp'), rom)
    write_szx(os.path.join(out, 'test.szx'), rom)
    write_saver(os.path.join(out, 'saver.z80'), rom)
    write_ports(os.path.join(out, 'ports.sna'), rom)
    write_hdf(os.path.join(out, 'disk.hdf'))
    write_cartridges(out, rom)
    write_zip(os.path.join(out, 'test.zip'), rom)
    write_tap_gz(os.path.join(out, 'test.tap.gz'), os.path.join(out, 'test.tap'))
    write_dsk(os.path.join(out, 'blank.dsk'))
    write_blank_images(out)
    write_dsk(os.path.join(out, 'odd.dsk'), odd_track=30)
    write_dsk(os.path.join(out, 'deleted.dsk'), deleted=True)
    with zipfile.ZipFile(os.path.join(out, 'diskzip.zip'), 'w', zipfile.ZIP_DEFLATED) as z:
        z.write(os.path.join(out, 'blank.dsk'), 'inzip.dsk')


if __name__ == '__main__':
    main()
