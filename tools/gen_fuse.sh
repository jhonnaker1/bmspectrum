#!/bin/bash
#
# gen_fuse.sh - makes the source files Fuse and libspectrum generate as
# they build, into OUT (OUT/libspectrum and OUT/fuse).
#
#   tools/gen_fuse.sh build/fuse-gen
#
# Fuse's own makefiles make these with Perl, bison and flex; BMSpectrum
# builds Fuse with its own makefile (src/port/fuse.mk), and the same
# generated files serve the Pi and the PC simulator. The rules are Fuse's
# and libspectrum's (Makefile.am), run with BMSpectrum's config.h files
# (src/port/config). make-perl, a small program that writes part of
# libspectrum.h, is built for this computer, not the Pi: what it writes
# depends only on the config.h, not on the computer.
#
# This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
# Raspberry Pi. See LICENSE for licensing details.

set -euo pipefail

if [ $# -ne 1 ]; then
	echo "usage: $0 OUTDIR" >&2
	exit 1
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$1"
OUT=$(cd "$1" && pwd)
FUSE=$ROOT/third_party/fuse
LIBSPECTRUM=$ROOT/third_party/libspectrum
CONFIG=$ROOT/src/port/config
PERL=${PERL:-perl}
HOSTCC=${HOSTCC:-cc}

if [ ! -f "$FUSE/fuse.c" ] || [ ! -f "$LIBSPECTRUM/libspectrum.c" ]; then
	echo "$0: the Fuse and libspectrum submodules are missing:" >&2
	echo "  git submodule update --init third_party/fuse third_party/libspectrum" >&2
	exit 1
fi

# Writes the output of a command to FILE, only if it changed (so that make
# doesn't rebuild what didn't change).
emit() {
	local file=$1
	shift
	mkdir -p "$(dirname "$file")"
	"$@" > "$file.tmp"
	if [ -f "$file" ] && cmp -s "$file" "$file.tmp"; then
		rm -f "$file.tmp"
	else
		mv "$file.tmp" "$file"
	fi
}

# ---- libspectrum ----------------------------------------------------------

L=$OUT/libspectrum
mkdir -p "$L"
"$HOSTCC" -I "$CONFIG/libspectrum" -o "$L/make-perl" "$LIBSPECTRUM/make-perl.c"
{ "$L/make-perl"; cat "$LIBSPECTRUM/generate.pl.in"; } > "$L/generate.pl"
emit "$L/libspectrum.h" \
	"$PERL" -p "$L/generate.pl" "$LIBSPECTRUM" "$LIBSPECTRUM/libspectrum.h.in"
emit "$L/snap_accessors.c" \
	"$PERL" "$LIBSPECTRUM/accessor.pl" "$LIBSPECTRUM/snap_accessors.txt"
emit "$L/tape_accessors.c" \
	"$PERL" "$LIBSPECTRUM/tape_accessors.pl" "$LIBSPECTRUM/tape_accessors.txt"
emit "$L/tape_set.c" \
	"$PERL" "$LIBSPECTRUM/tape_set.pl" "$LIBSPECTRUM/tape_accessors.txt"

# sp.c, corrected: libspectrum's .sp reader (1.9.0, and since .sp support
# was added) copies the memory to memory[start] in a buffer that starts at
# 0x4000, so every .sp snapshot is put 16K too high and written 16K past
# the buffer's end. The copy built goes to memory[start - 0x4000], and a
# start below 0x4000 is refused. third_party/libspectrum stays as it is.
sp_fixed() {
	"$PERL" -0pe '
		s{\n([ \t]*)memcpy\( &memory\[ start \], buffer, memory_length \);}
		 {\n$1if( start < 0x4000 ) {\n$1  libspectrum_print_error( LIBSPECTRUM_ERROR_CORRUPT,\n$1    "libspectrum_sp_read: memory dump starts below 0x4000" );\n$1  libspectrum_free( memory );\n$1  return LIBSPECTRUM_ERROR_CORRUPT;\n$1}\n$1memcpy( &memory[ start - 0x4000 ], buffer, memory_length );  /* BMSpectrum */}
		 or die "sp.c: the line to correct was not found\n";
	' "$LIBSPECTRUM/sp.c"
}
emit "$L/sp.c" sp_fixed
grep -q 'start - 0x4000' "$L/sp.c" || { echo "gen_fuse.sh: sp.c not corrected" >&2; exit 1; }

# ---- Fuse ---------------------------------------------------------------------

F=$OUT/fuse
mkdir -p "$F/z80" "$F/ui/null" "$F/debugger"

emit "$F/settings.c" \
	"$PERL" -I "$FUSE/perl" "$FUSE/settings.pl" "$FUSE/settings.dat" "$FUSE/ui/options.dat"
emit "$F/settings.h" \
	"$PERL" -I "$FUSE/perl" "$FUSE/settings-header.pl" "$FUSE/settings.dat"

options() {
	"$PERL" "$FUSE/perl/cpp-perl.pl" "$CONFIG/fuse/config.h" "$FUSE/ui/options.dat" \
		| "$PERL" -I "$FUSE/perl" "$1" -
}
emit "$F/options.h" options "$FUSE/ui/null/options-header.pl"
emit "$F/ui/null/options.c" options "$FUSE/ui/null/options.pl"

for name in opcodes_base:opcodes_base z80_cb:opcodes_cb z80_ddfd:opcodes_ddfd \
            z80_ddfdcb:opcodes_ddfdcb z80_ed:opcodes_ed; do
	emit "$F/z80/${name%%:*}.c" \
		"$PERL" -I "$FUSE/perl" "$FUSE/z80/z80.pl" "$FUSE/z80/${name#*:}.dat"
done

# The menus' characters (src/port/osd.c): ASCII from Fuse's own font, 8 by 8
# pixels, as a C table.
osd_font() {
	"$PERL" -e '
		my %g; my $code;
		while (<>) {
			chomp;
			if (/^\[U\+([[:xdigit:]]{4})\]$/) { $code = hex $1; $g{$code} = []; next; }
			next unless defined $code && /^[.0]+$/;
			push @{$g{$code}}, $_ if @{$g{$code}} < 8;
		}
		print "/* Made by tools/gen_fuse.sh from Fuse'"'"'s ui/widget/fuse.font.sbf. */\n";
		print "static const unsigned char osd_font[96][8] = {\n";
		for my $c (0x20 .. 0x7f) {
			my @rows = @{$g{$c} || []};
			my @bytes = map {
				my $r = $_ < @rows ? $rows[$_] : "";
				$r = substr($r . ("." x 8), 0, 8);
				$r =~ tr/.0/01/;
				sprintf "0x%02x", oct("0b$r");
			} 0 .. 7;
			printf "\t{%s}, /* 0x%02x */\n", join(", ", @bytes), $c;
		}
		print "};\n";
	' "$FUSE/ui/widget/fuse.font.sbf"
}
emit "$F/osd_font.h" osd_font

# The debugger's command language (bison -y -d and flex, as configure
# chose). They name their own outputs, so they are made in a scratch
# folder and then copied.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
(
	cd "$work"
	mkdir debugger
	bison -y -d -o debugger/commandy.c "$FUSE/debugger/commandy.y"
	flex -o debugger/commandl.c "$FUSE/debugger/commandl.l"
)
for f in commandy.c commandy.h commandl.c; do
	emit "$F/debugger/$f" cat "$work/debugger/$f"
done
