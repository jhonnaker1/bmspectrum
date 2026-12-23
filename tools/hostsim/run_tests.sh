#!/bin/bash
#
# run_tests.sh
#
# BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
# Copyright (C) 2026 aminch <https://github.com/aminch>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# Modified for BMSpectrum.
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh
#   BMSPECTRUM_SOFTWARE=~/spectrum tools/hostsim/run_tests.sh
#
# The tests use the ROMs BMSpectrum ships (sdcard/roms) and files made by
# make_spectrum_tests.py: a BASIC program on tape (.tap, .tzx) and 48K
# snapshots (.sna, .z80, .sp, .szx), some in archives (.zip, .gz). What the Spectrum shows is read from its screen
# memory (the simulator's dump command) as text (spectext.py); sound is
# recorded and its pitch measured (tone.py).
#
# With BMSPECTRUM_SOFTWARE set to a folder of Spectrum software, some of
# each kind of file in it are loaded too: each must open, and change the
# picture. Their screenshots are left in out/software/ to look at.
#
# With BMSPECTRUM_ROMS set to a folder of ROMs that BMSpectrum doesn't ship,
# under the names in docs/ROMS.txt or as MAME's zips (extra_roms.py), the
# interfaces that need them are tested. The folder is only read.
#
# Output, including screenshots (.ppm), goes to tools/hostsim/out/.
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=$HERE/out
SIM=$HERE/build/bmspectrum_sim
ROMS=$ROOT/sdcard/roms
FILES=$OUT/files

make -s -C "$HERE" -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 2)" || exit 1

rm -rf "$OUT"
mkdir -p "$FILES"
python3 -I "$HERE/make_spectrum_tests.py" "$FILES" "$ROMS/48.rom" || exit 1
EXTRA=$OUT/extra_roms
if [ -n "${BMSPECTRUM_ROMS:-}" ]; then
    mkdir -p "$EXTRA"
    python3 -I "$HERE/extra_roms.py" "$BMSPECTRUM_ROMS" "$EXTRA" || exit 1
fi

FAILED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }

# run NAME CMDLINE SCRIPT [REFRESH]: runs the simulator in out/NAME, a
# stand-in SD card with copies of the ROMs (never links: nothing must be
# written into sdcard/roms) and the test files. ENV, if set, is added to
# the simulator's environment.
ENV=
run() {
    local name=$1 cmdline=$2 script=$3 refresh=${4:-60}
    mkdir -p "$OUT/$name/roms"
    cp "$ROMS"/*.rom "$OUT/$name/roms/"
    cp "$FILES"/* "$OUT/$name/"
    (cd "$OUT/$name" && printf "$script" | env $ENV BMSPECTRUM_REFRESH=$refresh \
        BMSPECTRUM_CMDLINE="root=. $cmdline" "$SIM" > log.txt 2>&1)
}

# keys START STEP USAGE...: the script lines pressing each key (a USB HID
# usage) in turn, STEP frames apart, each held for 3 frames.
keys() {
    local frame=$1 step=$2 u
    shift 2
    for u in "$@"; do
        printf '%d key %d 1\\n%d key %d 0\\n' "$frame" "$u" $((frame + 3)) "$u"
        frame=$((frame + step))
    done
}
K_ENTER=40; K_ESC=41; K_DOWN=81; K_UP=82; K_F10=67; K_F11=68; K_F12=69; K_LSHIFT=225

# screen NAME FILE: the text on the Spectrum's screen dumped to FILE
screen() {
    python3 -I "$HERE/spectext.py" "$OUT/$1/$2" "$ROMS/48.rom" 2>/dev/null
}

# check_screen NAME FILE REGEX MESSAGE: the screen dumped to FILE shows REGEX
check_screen() {
    if screen "$1" "$2" | grep -Eq "$3"; then
        pass "$1: $4"
    else
        fail "$1" "$4 (out/$1/$2 shows: $(screen "$1" "$2" | grep -v '^$' | tr '\n' '|'))"
    fi
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
    fi
}

# setting NAME LINE: the run's bmspectrum.cfg has LINE
setting() {
    tr -d '\r' < "$OUT/$1/bmspectrum.cfg" 2>/dev/null | grep -qx -- "$2"
}

# check_no_log NAME REGEX MESSAGE: the log must not contain REGEX
check_no_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        fail "$1" "$3 (see out/$1/log.txt)"
    else
        pass "$1: $3"
    fi
}

# check_audio NAME: no underruns (the sound output never ran dry)
check_audio() {
    if grep -q "audio underrun" "$OUT/$1/log.txt"; then
        fail "$1" "audio underrun (see out/$1/log.txt)"
    else
        pass "$1: no audio underruns"
    fi
}

# check_sound NAME: sound reached the output
check_sound() {
    local changes=$(grep "changing samples" "$OUT/$1/log.txt" | tail -1 | sed 's/.*changing samples \([0-9]*\).*/\1/')
    if [ "${changes:-0}" -gt 0 ]; then
        pass "$1: sound output"
    else
        fail "$1" "no sound reached the output"
    fi
}

# check_tone NAME HZ MESSAGE: the recorded sound (out/NAME/sound.wav) is a
# tone of HZ, within 3% (the sound is stretched up to 2% to keep in step)
check_tone() {
    local result
    result=$(python3 -I "$HERE/tone.py" "$OUT/$1/sound.wav" 2>/dev/null)
    if python3 -I -c "import sys; f = float(sys.argv[1]); sys.exit(0 if abs(f - $2) <= 0.03 * $2 else 1)" \
        "${result%% *}" 2>/dev/null; then
        pass "$1: $3 (${result%% *} Hz)"
    else
        fail "$1" "$3: wanted $2 Hz, measured '$result' (Hz, RMS)"
    fi
}

# unchanged NAME FILE: FILE is as it was made
unchanged() { cmp -s "$FILES/$2" "$OUT/$1/$2"; }

DUMP='dump 16384 6912'
# 128 BASIC from the 128's start-up menu (the second item).
BASIC128="$(keys 200 10 $K_DOWN $K_ENTER)"

# side_by_side COMMAND...: runs each at the same time as the others, as many at
# a time as there are fast cores, then shows their results in order.
JOBS=$(sysctl -n hw.perflevel0.physicalcpu 2>/dev/null || nproc 2>/dev/null || echo 2)
side_by_side() {
    local command log
    for command in "$@"; do
        while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do sleep 0.1; done
        { $command; echo "END"; } > "$OUT/${command// /_}.txt" 2>&1 &
    done
    wait
    for command in "$@"; do
        log="$OUT/${command// /_}.txt"
        grep -v '^END$' "$log"
        FAILED=$((FAILED + $(grep -c '^FAIL' "$log")))
        [ "$(tail -1 "$log")" = END ] || fail "$command" "stopped before its end"
    done
}

# The sections, each a function.
SECTIONS=()

SECTIONS+=(section_each_machine_starts)
section_each_machine_starts() {
echo "Each machine starts"
boot() {
    local machine=$1 regex=$2
    run "boot-$machine" "machine=$machine" "400 $DUMP boot.scr\n401 quit\n"
    check_no_log "boot-$machine" "ROMs not found|did not start" "the $machine's ROMs were found"
    [ -n "$regex" ] && check_screen "boot-$machine" boot.scr "$regex" "the $machine shows its start-up screen"
}
boot 16 "© 1982 Sinclair Research Ltd"
boot 48 "© 1982 Sinclair Research Ltd"
boot 48_ntsc "© 1982 Sinclair Research Ltd"
boot 128 "© 1986 Sinclair Research Ltd"
boot plus2 "©1986, ©1982 Amstrad"
boot plus2a "Amstrad Plc"
boot plus3 "Drives A:, B: and M: available"
boot plus3e "Logical drives"
boot se ""
boot 2048 "© 1982 Sinclair Research Ltd"
boot 2068 "© 1983 Ti.ex"
boot ts2068 "© 1983 Ti.ex"
check_log boot-se "machine 50\.08 Hz" "the SE runs"
check_log boot-48 "machine 50\.08 Hz, timer paced" "a 48K on a 60 Hz display is paced by the clock"
check_log boot-48_ntsc "machine 59\.6[0-9] Hz, synchronised to the display" "an NTSC 48K is locked to a 60 Hz display"
check_log boot-ts2068 "machine 60\.1[0-9] Hz, synchronised" "the TS2068 is locked to a 60 Hz display"

run boot-50hz "machine=48" "300 audio\n301 quit\n" 50
check_log boot-50hz "machine 50\.08 Hz, synchronised to the display" "a 48K is locked to a 50 Hz display"
check_audio boot-50hz
}

SECTIONS+=(section_missing_roms)
section_missing_roms() {
echo "Missing ROMs"
run noroms "machine=pentagon" "$(keys 200 10 $K_ENTER)450 $DUMP after.scr\n451 quit\n"
check_log noroms "ROMs not found for the pentagon: 128p-0.rom, 128p-1.rom, trdos.rom" \
    "a machine without its ROMs is reported"
check_screen noroms after.scr "© 1982 Sinclair Research Ltd" "a 48K starts instead"
mkdir -p "$OUT/empty" && (cd "$OUT/empty" && printf '100 quit\n' | \
    BMSPECTRUM_CMDLINE="root=." "$SIM" > log.txt 2>&1)
check_log empty "ROMs not found: 48.rom" "with no ROMs at all, it says which are missing"
}

SECTIONS+=(section_typing)
section_typing() {
echo "Typing"
# P, then " (Symbol Shift+P): the same Spectrum key, which its ROM takes
# again only after a pause.
run type48 "machine=48" "200 type p2+2\\\\n\n300 type p\n320 type \"A\"+\"B\"\\\\n\n450 $DUMP a.scr\n451 quit\n"
check_screen type48 a.scr "^4$" "PRINT 2+2 gives 4 (Shift+= typed +)"
check_screen type48 a.scr "^AB$" "Shift+' types \" (PRINT \"A\"+\"B\")"
run type128 "machine=128" "${BASIC128}260 type print 10*(3+4)\\\\n\n450 $DUMP a.scr\n451 quit\n"
check_screen type128 a.scr "^70$" "128 BASIC: PRINT 10*(3+4) gives 70"
run typedoff "machine=48 typed_keys=0" "200 type p\n220 type \"A\"\\\\n\n350 $DUMP a.scr\n351 quit\n"
if screen typedoff a.scr | grep -q '^A$'; then
    fail typedoff "typed_keys=0 still typed \" with Shift+'"
else
    pass "typedoff: typed_keys=0 leaves Shift as Caps Shift"
fi
}

SECTIONS+=(section_tapes)
section_tapes() {
echo "Tapes"
run tap "machine=48" "200 run test.tap\n500 $DUMP a.scr\n501 audio\n502 quit\n"
check_screen tap a.scr "^TAPE OK$" "a .tap loads and runs by itself"
check_log tap "opened test.tap" "Fuse opened it"
check_audio tap
run tzx "machine=128" "200 run test.tzx\n600 $DUMP a.scr\n601 quit\n"
check_screen tzx a.scr "^TAPE OK$" "a .tzx loads and runs by itself on a 128"
ENV="BMSPECTRUM_SIM_WAV=sound.wav" run realload "machine=48 fastload=0 traps=0" \
    "200 run test.tap\n1400 $DUMP a.scr\n1401 audio\n1402 quit\n"
check_screen realload a.scr "^TAPE OK$" "with fast loading and traps off, the ROM loads it in real time"
check_audio realload
check_sound realload
# Fuse plays the tape quietly, as a real Spectrum's speaker picks it up.
if [ "$(python3 -I "$HERE/tone.py" "$OUT/realload/sound.wav" | cut -d' ' -f2)" -gt 100 ]; then
    pass "realload: the tape is heard loading"
else
    fail realload "no loading sound"
fi
}

SECTIONS+=(section_snapshots)
section_snapshots() {
echo "Snapshots"
run snap "machine=48" "200 run test.sna\n260 $DUMP sna.scr\n270 run test.z80\n330 $DUMP z80.scr\n331 quit\n"
check_screen snap sna.scr "^SNA OK$" "a .sna snapshot runs"
check_screen snap z80.scr "^Z80 OK$" "a .z80 snapshot runs"
# libspectrum (1.9.0, and still) puts a .sp 16K too high; gen_fuse.sh corrects it.
run snapsp "machine=48" "200 run test.sp\n260 $DUMP sp.scr\n261 quit\n"
check_screen snapsp sp.scr "^SP OK$" "a .sp snapshot runs"
}

SECTIONS+=(section_compressed_files_zlib)
section_compressed_files_zlib() {
echo "Compressed files (zlib)"
run zlib "machine=48" "200 run test.szx\n260 $DUMP szx.scr\n270 run test.zip\n330 $DUMP zip.scr\n340 run test.tap.gz\n640 $DUMP gz.scr\n641 quit\n"
check_screen zlib szx.scr "^SZX OK$" "a .szx with compressed memory runs"
check_screen zlib zip.scr "^ZIP OK$" "a snapshot in a .zip runs"
check_screen zlib gz.scr "^TAPE OK$" "a gzipped tape loads and runs"
run snap128 "machine=128" "200 run test.sna\n260 $DUMP sna.scr\n261 quit\n"
check_screen snap128 sna.scr "^SNA OK$" "a 48K snapshot opened on a 128 runs"
}

SECTIONS+=(section_saving_to_disk)
section_saving_to_disk() {
echo "Saving to disk"
# savedisk NAME FILE SCRIPT: opens FILE on a +3, resets it (the disk stays
# in), chooses +3 BASIC, types a program, and saves it to the disk.
savedisk() {
    run "$1" "machine=plus3" "200 run $2\n$(keys 600 10 $K_F10)$(keys 900 15 $K_DOWN $K_ENTER)1000 type 10 print 6*7\\\\n\n1200 type save \"a:x\"\\\\n\n$3"
}
savedisk disk blank.dsk "1500 $DUMP a.scr\n1800 quit\n"
check_log disk "Saved blank.dsk" "a disk saved to is written to its file by itself"
if unchanged disk blank.dsk; then
    fail disk "blank.dsk hasn't changed"
elif ! cmp -s "$FILES/blank.dsk" "$OUT/disk/blank.dsk.bak"; then
    fail disk "blank.dsk.bak isn't the disk as it was"
elif ls "$OUT/disk/" | grep -q saving; then
    fail disk "a temporary file is left"
else
    pass "disk: the disk as it was is kept as .bak, and nothing else is left"
fi
# With a .bak already there, that one stays.
mkdir -p "$OUT/diskagain" && echo "first" > "$OUT/diskagain/blank.dsk.bak"
savedisk diskagain blank.dsk "1800 quit\n"
if ! unchanged diskagain blank.dsk && cmp -s "$OUT/disk/blank.dsk" "$OUT/diskagain/blank.dsk" \
    && [ "$(cat "$OUT/diskagain/blank.dsk.bak")" = first ]; then
    pass "diskagain: a disk saved again leaves the first .bak"
else
    fail diskagain "the disk wasn't saved, or its .bak was replaced"
fi
# Another start, with the disk the last one wrote.
mkdir -p "$OUT/diskload/roms" && cp "$ROMS"/*.rom "$OUT/diskload/roms/" && cp "$OUT/disk/blank.dsk" "$OUT/diskload/saved.dsk"
(cd "$OUT/diskload" && printf "200 run saved.dsk\n$(keys 600 10 $K_F10)$(keys 900 15 $K_DOWN $K_ENTER)1000 type load \"a:x\"\\\\n\n1500 type \\\\n\n1600 type run\\\\n\n1750 $DUMP a.scr\n1800 quit\n" | \
    BMSPECTRUM_CMDLINE="root=. machine=plus3" "$SIM" > log.txt 2>&1)
check_screen diskload a.scr "^42$" "the program saved loads from it, and runs"
if ls "$OUT/diskload" | grep -q bak; then
    fail diskload "a disk only read was written"
else
    pass "diskload: a disk only read isn't written"
fi
# The Spectrum has written to the disk by frame 1410 or so; a reboot, a machine change and another
# file each come before the two seconds are up.
for how in "reboot:1450 webui reboot\n" "file:1450 run test.sna\n" "shutdown:1450 key 102 1\n1453 key 102 0\n"; do
    savedisk "disk${how%%:*}" blank.dsk "${how#*:}1600 quit\n"
    if ! unchanged "disk${how%%:*}" blank.dsk && grep -A9 -E "Web UI: starting test.sna|Rebooting|Shutting down" "$OUT/disk${how%%:*}/log.txt" | grep -q "Saved blank.dsk"; then
        pass "disk${how%%:*}: a changed disk is saved first"
    else
        fail "disk${how%%:*}" "the change was lost, or saved too soon for this test"
    fi
done
# Disks that can't be saved: the Spectrum is told so, and their files stay.
for disk in odd deleted; do
    savedisk "disk$disk" $disk.dsk "1500 $DUMP a.scr\n1800 quit\n"
    check_screen "disk$disk" a.scr "Disk is write protected" "a disk that a .dsk can't hold as Fuse writes it is write protected"
    if unchanged "disk$disk" $disk.dsk; then pass "disk$disk: its file is untouched"; else fail "disk$disk" "its file changed"; fi
done
savedisk diskzip diskzip.zip "1500 $DUMP a.scr\n1800 quit\n"
check_screen diskzip a.scr "Disk is write protected" "a disk in a .zip is write protected"
# A stick pulled out with a change not yet saved.
mkdir -p "$OUT/diskusb/usb" && cp "$FILES/blank.dsk" "$OUT/diskusb/usb/"
ENV="BMSPECTRUM_USB=1" savedisk diskusb usb/blank.dsk "1450 usb 1 0\n1600 quit\n"
check_log diskusb "Not saved: .*blank.dsk: its USB stick was removed" "a stick pulled out too soon: its disk is ejected"
if cmp -s "$FILES/blank.dsk" "$OUT/diskusb/usb/blank.dsk"; then pass "diskusb: its file is untouched"; else fail diskusb "its file changed"; fi
}

SECTIONS+=(section_saving_to_tape)
section_saving_to_tape() {
echo "Saving to tape"
# savetape NAME FILE SCRIPT: opens FILE (if any) on a 48K, then types a
# program (P is PRINT) and saves it to tape (S is SAVE; Enter starts it).
savetape() {
    run "$1" "machine=48" "${2:+200 run $2\n}900 type 10 p 6*7\\\\n\n1050 type s \"x\"\\\\n\n1150 type \\\\n\n$3"
}
# added NAME FILE: FILE is longer than it was, and begins as it did
added() {
    local size=$(wc -c < "$FILES/$2")
    [ "$(wc -c < "$OUT/$1/$2")" -gt "$size" ] && head -c "$size" "$OUT/$1/$2" | cmp -s - "$FILES/$2"
}
savetape tape "" "1500 quit\n"
check_log tape "Saved to tape .*tapes/saved-1.tap" "with no tape in, SAVE makes a new one"
# Another start: it loads and runs, and a second program goes after it.
mkdir -p "$OUT/tapeload/tapes"
cp "$OUT/tape/tapes/saved-1.tap" "$OUT/tapeload/tapes/" 2>/dev/null
run tapeload "machine=48" "200 run tapes/saved-1.tap\n700 type r\\\\n\n800 $DUMP a.scr\n900 type s \"y\"\\\\n\n1000 type \\\\n\n1400 quit\n"
check_screen tapeload a.scr "^42$" "the program saved loads from it, and runs"
if cmp -s <(cat "$OUT/tape/tapes/saved-1.tap" "$OUT/tape/tapes/saved-1.tap" | wc -c) <(wc -c < "$OUT/tapeload/tapes/saved-1.tap") \
    && cmp -s "$OUT/tape/tapes/saved-1.tap" "$OUT/tapeload/tapes/saved-1.tap.bak"; then
    pass "tapeload: a second program goes on the same tape, and .bak is the first"
else
    fail tapeload "the second program isn't on the tape, or its .bak is wrong"
fi
for file in test.tap test.tzx; do
    name=tape${file#test.}
    savetape "$name" $file "1500 quit\n"
    if added "$name" $file && cmp -s "$FILES/$file" "$OUT/$name/$file.bak" && [ ! -d "$OUT/$name/tapes" ]; then
        pass "$name: SAVE adds to the end of the $file that is in"
    else
        fail "$name" "$file wasn't added to, or its .bak is wrong"
    fi
done
savetape tapegz test.tap.gz "1500 quit\n"
check_log tapegz "Saved to tape .*tapes/saved-1.tap" "with an archive in, SAVE makes a new tape"
if unchanged tapegz test.tap.gz; then pass "tapegz: the archive is untouched"; else fail tapegz "the archive changed"; fi
# Before the two seconds are up: a reboot, and another tape put in.
for how in "reboot:1250 webui reboot\n" "file:1250 run test.tzx\n"; do
    name=tape${how%%:*}
    savetape "$name" test.tap "${how#*:}1400 quit\n"
    if added "$name" test.tap && unchanged "$name" test.tzx; then
        pass "$name: what was saved is kept, on the tape that was in"
    else
        fail "$name" "what was saved is lost, or on the wrong tape"
    fi
done
# The tape's USB stick is pulled out: the SD card has it instead.
mkdir -p "$OUT/tapeusb/usb" && cp "$FILES/test.tap" "$OUT/tapeusb/usb/"
ENV="BMSPECTRUM_USB=1" savetape tapeusb usb/test.tap "1250 usb 1 0\n1500 quit\n"
check_log tapeusb "Saved to tape .*tapes/saved-1.tap" "a stick pulled out too soon: what was saved goes to the SD card"
if cmp -s "$FILES/test.tap" "$OUT/tapeusb/usb/test.tap"; then pass "tapeusb: its file is untouched"; else fail tapeusb "its file changed"; fi
# A file that is read only stays as it is.
mkdir -p "$OUT/tapero/tapes" && cp "$FILES/test.tap" "$OUT/tapero/tapes/ro.tap" && chmod a-w "$OUT/tapero/tapes/ro.tap"
savetape tapero tapes/ro.tap "1500 quit\n"
check_log tapero "Saved to tape .*tapes/saved-1.tap" "with a read only tape in, SAVE makes a new one"
}

SECTIONS+=(section_recording_a_tape)
section_recording_a_tape() {
echo "Recording a tape"
# saver.z80 saves with a routine of its own when Space is pressed. Record is
# the fifth item in the Tape menu.
K_SPACE=44
TORECORD="$K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER"
RECORD="100 run saver.z80\n$(keys 200 10 $K_F12 $K_DOWN $K_DOWN $K_ENTER $TORECORD)"
run record "machine=48" "${RECORD}400 key $K_SPACE 1\n405 key $K_SPACE 0\n600 shot rec.ppm\n1500 key $K_F12 1\n1503 key $K_F12 0\n$(keys 1510 10 $K_ENTER $TORECORD $K_ESC $K_ESC)1700 quit\n"
check_log record "Recorded .*tapes/recorded-1.tzx" "what a program saves in its own way is recorded"
mkdir -p "$OUT/recordload" && cp "$OUT/record/tapes/recorded-1.tzx" "$OUT/recordload/" 2>/dev/null
run recordload "machine=48" "200 run recorded-1.tzx\n1500 $DUMP a.scr\n1501 quit\n"
check_screen recordload a.scr "^TAPE OK$" "the recording loads and runs"
# Stopped by a reboot, and by a reset; and with nothing saved.
for how in "reboot:1500 webui reboot\n" "reset:1500 key $K_F10 1\n1503 key $K_F10 0\n"; do
    name=record${how%%:*}
    run "$name" "machine=48" "${RECORD}400 key $K_SPACE 1\n405 key $K_SPACE 0\n${how#*:}1700 quit\n"
    check_log "$name" "Recorded .*tapes/recorded-1.tzx" "a ${how%%:*} stops the recording, and keeps it"
done
run recordnone "machine=48" "$(keys 200 10 $K_F12 $K_DOWN $K_DOWN $K_ENTER $TORECORD)500 type p1\\\\n\n700 key $K_F12 1\n703 key $K_F12 0\n$(keys 710 10 $K_ENTER $TORECORD $K_ESC $K_ESC)900 type s\"x\"\\\\n\n1000 type \\\\n\n1400 quit\n"
check_log recordnone "Nothing was recorded" "a recording with nothing saved makes no tape"
check_log recordnone "Saved to tape .*tapes/saved-1.tap" "after a recording, SAVE is saved at once again"
}

SECTIONS+=(section_saving_snapshots)
section_saving_snapshots() {
echo "Saving snapshots"
# savesnap NAME MACHINE KEYS PROGRAM RUN: types PROGRAM on MACHINE (KEYS get
# it to BASIC) and saves a snapshot from the menu, with the name it offers.
# Another start, as a 48K, opens it and types RUN.
SNAPKEYS="$K_F12 $K_DOWN $K_ENTER"
savesnap() {
    run "$1" "machine=$2" "${3}700 type $4\\\\n\n$(keys 1000 15 $SNAPKEYS $K_ENTER)1100 audio\n1101 quit\n"
    mkdir -p "$OUT/$1/load/roms" && cp "$ROMS"/*.rom "$OUT/$1/load/roms/"
    (cd "$OUT/$1/load" && printf "200 run ../snapshots/snapshot-1.szx\n300 type $5\\\\n\n500 $DUMP a.scr\n501 quit\n" | \
        BMSPECTRUM_CMDLINE="root=. machine=48" "$SIM" > log.txt 2>&1)
    check_screen "$1/load" a.scr "^42$" "a $2 snapshot goes on where it was"
}
TOBASIC="$(keys 500 15 $K_DOWN $K_ENTER)"
savesnap snapsave48 48 "" "10 p 6*7" r
check_audio snapsave48
savesnap snapsave128 128 "$TOBASIC" "10 print 6*7" run
savesnap snapsaveplus3 plus3 "$TOBASIC" "10 print 6*7" run
savesnap snapsave2068 2068 "" "10 p 6*7" r
# The name: from what was opened, the next free; / isn't taken; and one that
# is there is replaced only after a Yes (No is where the question starts).
# The menu opens again on the item last chosen.
K_DELETE=76; K_A=4; K_SLASH=56
run snapname "machine=48" "100 run test.sna\n$(keys 300 15 $SNAPKEYS $K_ENTER)$(keys 400 15 $K_F12 $K_ENTER $K_ENTER)$(keys 500 15 $K_F12 $K_ENTER $K_SLASH $K_ENTER $K_ENTER $K_DELETE $K_A $K_ENTER)700 quit\n"
if [ "$(ls "$OUT/snapname/snapshots" 2>/dev/null | tr '\n' ' ')" = "a.szx test-1.szx test-2.szx " ]; then
    pass "snapname: named after the program, numbered, or as typed"
else
    fail snapname "snapshots/ has: $(ls "$OUT/snapname/snapshots" 2>/dev/null | tr '\n' ' ')"
fi
for answer in no yes; do
    name=snapreplace$answer
    mkdir -p "$OUT/$name/snapshots" && echo old > "$OUT/$name/snapshots/a.szx"
    up=; [ $answer = yes ] && up=$K_UP
    run "$name" "machine=48" "$(keys 300 15 $SNAPKEYS $K_DELETE $K_A $K_ENTER $up $K_ENTER)600 quit\n"
    old=no; [ "$(head -c 3 "$OUT/$name/snapshots/a.szx")" = old ] && old=yes
    if [ $old != $answer ] && [ "$(ls "$OUT/$name/snapshots")" = a.szx ]; then
        pass "$name: one with that name is replaced only if the answer is Yes"
    else
        fail "$name" "answer $answer, but the old one is there: $old"
    fi
done
# snapshots/ can't be written: it says so, and leaves nothing behind.
mkdir -p "$OUT/snapfail/snapshots" && chmod a-w "$OUT/snapfail/snapshots"
run snapfail "machine=48" "$(keys 300 15 $SNAPKEYS $K_ENTER)500 quit\n"
chmod u+w "$OUT/snapfail/snapshots"
check_log snapfail "Can't save snapshot" "a snapshot that can't be written is reported"
}

SECTIONS+=(section_sound)
section_sound() {
echo "Sound"
ENV="BMSPECTRUM_SIM_WAV=sound.wav" run beep "machine=128" "${BASIC128}260 type beep 1,0\\\\n\n450 audio\n451 quit\n"
check_tone beep 261.6 "BEEP 1,0 is middle C"
check_audio beep
check_sound beep
ENV="BMSPECTRUM_SIM_WAV=sound.wav" run ay "machine=128" "${BASIC128}260 type play \"c\"\\\\n\n450 quit\n"
check_tone ay 261.6 "PLAY \"c\" (the AY chip) is middle C"
ENV="BMSPECTRUM_SIM_WAV=sound.wav" run volume0 "machine=128 volume=0" "${BASIC128}260 type play \"c\"\\\\n\n450 quit\n"
if [ "$(python3 -I "$HERE/tone.py" "$OUT/volume0/sound.wav")" = "0 0" ]; then
    pass "volume0: volume=0 is silent"
else
    fail volume0 "sound with volume=0"
fi
}

SECTIONS+=(section_joysticks)
section_joysticks() {
echo "Joysticks"
# joystick NAME CMDLINE PORT STATES...: in 128 BASIC, PRINT IN PORT with the
# first gamepad (or "gpio:BITS", the GPIO joystick) set to each state.
joystick() {
    local name=$1 cmdline=$2 port=$3 frame=260 script=$BASIC128 i=0 state
    shift 3
    for state in "$@"; do
        case $state in
            gpio:*) script="${script}${frame} gpio 0 ${state#gpio:}\n${frame} pad 0 0\n" ;;
            *) script="${script}${frame} pad 0 ${state}\n${frame} gpio 0 0\n" ;;
        esac
        script="${script}$((frame + 5)) type print in ${port}\\\\n\n$((frame + 100)) $DUMP s$i.scr\n"
        frame=$((frame + 110)); i=$((i + 1))
    done
    run "$name" "machine=128 $cmdline" "${script}${frame} quit\n"
}
# value NAME I: the last number PRINT IN printed before dump I
value() {
    screen "$1" "s$2.scr" | grep -E '^[0-9]+$' | tail -1
}
joystick kempston "" 31 0 32768 16384 8192 4096 1 2 gpio:4 gpio:16
got="$(for i in 0 1 2 3 4 5 6 7 8; do value kempston $i; done | tr '\n' ' ')"
if [ "$got" = "0 1 2 4 8 16 16 2 16 " ]; then
    pass "kempston: right, left, down, up, A, B and the GPIO joystick read as a Kempston joystick"
else
    fail kempston "IN 31 read: $got (wanted 0 1 2 4 8 16 16 2 16)"
fi
# Sinclair 1 is the keys 6 to 0, so a joystick held would type into a
# command: a program prints IN 61438 at the top of the screen instead.
run sinclair "machine=128 joy1=sinclair1" "${BASIC128}260 type 10 print at 0,0;in 61438: goto 10\\\\n\n560 type run\\\\n\n650 $DUMP s0.scr\n660 pad 0 16384\n700 $DUMP s1.scr\n710 pad 0 1\n750 $DUMP s2.scr\n751 quit\n"
got="$(for i in 0 1 2; do screen sinclair s$i.scr | head -1; done | tr '\n' ' ')"
if python3 -I -c "import sys; a, b, c = map(int, sys.argv[1:4]); sys.exit(0 if a - b == 16 and a - c == 1 else 1)" $got 2>/dev/null; then
    pass "sinclair: as Sinclair 1, left is 6 and fire is 0 ($got)"
else
    fail sinclair "IN 61438 read: $got (left should clear 16, fire 1)"
fi
joystick nopad "joy1_pad=-1" 31 16384
got=$(value nopad 0)
if [ "$got" = "0" ]; then
    pass "nopad: joy1_pad=-1 leaves the gamepad out"
else
    fail nopad "IN 31 read $got"
fi
}

SECTIONS+=(section_peripherals)
section_peripherals() {
echo "Peripherals"
# basic NAME CMDLINE LINE...: types each LINE into 128 BASIC, with time to
# take it, and dumps the screen to a.scr after the last.
basic() {
    local name=$1 cmdline=$2 script=$BASIC128 frame=300 line
    shift 2
    for line in "$@"; do
        script="${script}${frame} type ${line}\\\\n\n"
        frame=$((frame + 150 + 6 * ${#line}))
    done
    run "$name" "machine=128 $cmdline" "${script}${frame} $DUMP a.scr\n$((frame + 150)) quit\n"
}
PRINTMOUSE="type print in 64479;in 65503;in 64223\\\\n\n"
run mouse "machine=128 mouse=1" "${BASIC128}300 mouse 10 0 1\n310 ${PRINTMOUSE}700 $DUMP a.scr\n701 quit\n"
check_screen mouse a.scr "^100253$" "a Kempston mouse moved right, its left button down"
run mousedown "machine=128 mouse=1" "${BASIC128}300 mouse 10 0 1\n305 mouse 5 20 0\n310 ${PRINTMOUSE}700 $DUMP a.scr\n701 quit\n"
check_screen mousedown a.scr "^15236255$" "then on, and down, the button let go"
# A snapshot of a kind that says nothing of them leaves both plugged in.
run snapports "machine=128 mouse=1 mouse_speed=50 mouse_swap=1" "200 run ports.sna\n300 pad 0 32768\n301 mouse 20 10 1\n330 dump 36864 4 a.bin\n331 quit\n"
got=" $(od -An -tu1 "$OUT/snapports/a.bin" 2>/dev/null | xargs)"
if [ "$got" = " 1 10 251 254" ]; then
    pass "snapports: after a snapshot the joystick and mouse are there, at half speed with the buttons swapped"
else
    fail snapports "joystick, X, Y and buttons:$got (wanted 1 10 251 254)"
fi
basic printer "printer=1" 'lprint "hello printer"'
if grep -q "hello printer" "$OUT/printer/printer/printer.txt" 2>/dev/null; then
    pass "printer: a 128's LPRINT goes to printer/printer.txt"
else
    fail printer "printer.txt: $(cat "$OUT/printer/printer/printer.txt" 2>&1 | head -3)"
fi
# A ZX Printer, on a 48K: LPRINT is extended mode (Tab), then C.
K_TAB=43; K_C=6
run zxprinter "machine=48 printer=1" "$(keys 200 15 $K_TAB $K_C)250 type \"abc\"\\\\n\n600 quit\n"
if grep -q "abc" "$OUT/zxprinter/printer/printer.txt" 2>/dev/null \
    && [ "$(head -c 17 "$OUT/zxprinter/printer/zxprinter.pbm" | tr -d '\n ')" = P42568 ]; then
    pass "zxprinter: a 48K's LPRINT goes to the ZX Printer, as a picture and as text"
else
    fail zxprinter "printer/ has: $(ls "$OUT/zxprinter/printer" 2>/dev/null | tr '\n' ' ')"
fi
run noprinter "machine=48" "$(keys 200 15 $K_TAB $K_C)250 type \"abc\"\\\\n\n600 quit\n"
if [ -n "$(find "$OUT/noprinter" -name 'print*' -o -name '*.pbm')" ]; then
    fail noprinter "something was printed"
else
    pass "noprinter: with no printer, nothing is written"
fi
# A Melodik gives a 48K an AY chip: tone A at 1773400 / 16 / 252 = 439.8 Hz.
ENV="BMSPECTRUM_SIM_WAV=sound.wav" run melodik "machine=48 sound_box=melodik" "200 quit\n"
check_log melodik "Melodik .* fitted" "a Melodik is fitted to a 48K"
# Simple 8-bit IDE: sector 1 written by OUTs to its registers.
basic hdf "hard_disk=simpleide hard_disk_image=disk.hdf" "10 out 57071,1: out 57327,1: out 61167,0: out 61423,0: out 65263,224: out 65519,48" \
    "20 for i=0 to 255: out 52975,i: next i" "run"
python3 -I - "$OUT/hdf/disk.hdf" <<'END' && pass "hdf: a sector written to a hard disk is in its image" || fail hdf "the sector isn't in disk.hdf"
import sys
d = open(sys.argv[1], 'rb').read()[128 + 512:][:512]
sys.exit(0 if bytes(range(256)) in (d[:256], d[0::2]) else 1)
END
if grep -q "keeps its own file functions" "$OUT/hdf/log.txt"; then
    fail hdf "libspectrum didn't take diskio.c's file functions"
else
    pass "hdf: libspectrum uses diskio.c's file functions"
fi
mkdir -p "$OUT/diskio"
if "$HERE/build/diskio_test" "$OUT/diskio" > "$OUT/diskio/log.txt" 2>&1; then
    pass "diskio: hard disk images read and written in big pieces hold what they should"
else
    fail diskio "$(grep -v '^BMSpectrum' "$OUT/diskio/log.txt" | head -3 | tr '\n' '|')"
fi
run hdfnone "machine=48" "200 run disk.hdf\n300 quit\n"
check_log hdfnone "can't open disk.hdf: Choose a Hard Disk interface" "a hard disk image without an interface says so"
# The interfaces with ROMs that come with BMSpectrum, and one without.
run disciple "machine=48 disk_interface=disciple" "$(keys 200 10 $K_F10)500 $DUMP a.scr\n501 quit\n"
check_log disciple "DISCiPLE fitted" "a DISCiPLE is fitted"
check_screen disciple a.scr "© 1982 Sinclair Research Ltd" "and the 48K starts with it"
run nodisk "machine=48 disk_interface=opus" "300 $DUMP a.scr\n301 quit\n"
check_log nodisk "Opus Discovery not fitted: no opus.rom" "an interface without its ROM is reported"
check_screen nodisk a.scr "© 1982 Sinclair Research Ltd" "and the 48K starts without it"
run mdrnone "machine=48" "200 run x.mdr\n300 quit\n"
check_log mdrnone "can't open x.mdr: A microdrive needs if1-2.rom" "a microdrive cartridge without Interface 1's ROM says so"
# From the menu: Peripherals, Disk Interface, DISCiPLE; the Spectrum resets.
TOPERIPH="$K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER"
run menuperiph "machine=48" "200 type p2+2\\\\n\n$(keys 300 15 $TOPERIPH $K_ENTER $K_DOWN $K_DOWN $K_ENTER)500 shot menu.ppm\n$(keys 510 15 $K_ESC $K_ESC)800 $DUMP a.scr\n801 quit\n"
check_screen menuperiph a.scr "© 1982 Sinclair Research Ltd" "choosing a disk interface resets the Spectrum"
if setting menuperiph 'disk_interface=disciple'; then
    pass "menuperiph: the choice is saved in bmspectrum.cfg"
else
    fail menuperiph "bmspectrum.cfg: $(cat "$OUT/menuperiph/bmspectrum.cfg" 2>/dev/null | tr '\n' ' ')"
fi
}

SECTIONS+=(section_resets)
section_resets() {
echo "Resets"
run reset "machine=48" "200 type p2+2\\\\n\n$(keys 300 10 $K_F10)500 $DUMP soft.scr\n510 type p2+2\\\\n\n600 key $K_LSHIFT 1\n$(keys 601 10 $K_F10)615 key $K_LSHIFT 0\n800 $DUMP hard.scr\n810 type p2+2\\\\n\n900 webui coldstart\n1100 $DUMP web.scr\n1101 quit\n"
check_screen reset soft.scr "© 1982 Sinclair Research Ltd" "F10 resets"
check_screen reset hard.scr "© 1982 Sinclair Research Ltd" "Shift+F10 resets"
check_screen reset web.scr "© 1982 Sinclair Research Ltd" "the web UI's cold start resets"
check_log reset "Web UI: hard reset" "the web UI's request was done"
}

SECTIONS+=(section_full_speed)
section_full_speed() {
echo "Full speed"
# FRAMES (23672) counts the Spectrum's frames: far more of them at full speed,
# which is timed for a tenth as long, being so much more to emulate.
run speed "machine=48" "200 dump 23672 3 a.bin\n500 dump 23672 3 b.bin\n$(keys 510 10 $K_F11)520 dump 23672 3 c.bin\n550 dump 23672 3 d.bin\n551 quit\n"
frames() { python3 -I -c "import sys; a = open(sys.argv[1], 'rb').read(); b = open(sys.argv[2], 'rb').read(); print(int.from_bytes(b, 'little') - int.from_bytes(a, 'little'))" "$OUT/speed/$1" "$OUT/speed/$2"; }
normal=$(frames a.bin b.bin); fast=$(frames c.bin d.bin)
if [ "$normal" -ge 240 ] && [ "$normal" -le 260 ]; then
    pass "speed: 300 frames of a 60 Hz display are 250 of the Spectrum's ($normal)"
else
    fail speed "300 display frames ran $normal Spectrum frames, not about 250"
fi
if [ $((fast * 10)) -gt $((normal * 2)) ]; then
    pass "speed: F11 runs it at full speed ($fast frames in a tenth of the time)"
else
    fail speed "F11: $fast frames against $normal"
fi
}

SECTIONS+=(section_the_menu)
section_the_menu() {
echo "The menu"
# The main menu opens on Open a File; below it are Save Snapshot, Tape and Machine.
run menuopen "machine=48" "$(keys 200 15 $K_F12 $K_ENTER 23 $K_ENTER)400 $DUMP a.scr\n401 audio\n402 quit\n"
check_screen menuopen a.scr "^SNA OK$" "Open a File opens a snapshot (T jumps to test.sna)"
check_audio menuopen
run menutape "machine=48" "$(keys 200 15 $K_F12 $K_DOWN $K_DOWN $K_ENTER $K_ENTER 23 $K_ENTER $K_ESC $K_ESC)400 type j\"\"\\\\n\n700 $DUMP a.scr\n701 quit\n"
check_screen menutape a.scr "^TAPE OK$" "Tape, Insert a Tape, then LOAD \"\" loads it"
run menumachine "machine=48" "$(keys 200 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_ENTER)600 $DUMP a.scr\n601 quit\n"
check_screen menumachine a.scr "© 1986 Sinclair Research Ltd" "Machine changes a 48K to a 128"
if setting menumachine 'machine=128'; then
    pass "menumachine: the choice is saved in bmspectrum.cfg"
else
    fail menumachine "bmspectrum.cfg: $(cat "$OUT/menumachine/bmspectrum.cfg" 2>/dev/null | tr '\n' ' ')"
fi
# The menu names the machine that runs: a 48K, when the one set has no ROMs
# or a snapshot brought it. Choosing it then sets it.
run menufallback "machine=pentagon" "100 key 40 1\n103 key 40 0\n$(keys 300 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_ENTER)500 quit\n"
if setting menufallback 'machine=48'; then
    pass "menufallback: Machine starts on the 48K running in place of a Pentagon"
else
    fail menufallback "bmspectrum.cfg: $(cat "$OUT/menufallback/bmspectrum.cfg" 2>/dev/null | tr '\n' ' ')"
fi
# Network, Time Zone: eight below UTC is India's UTC+5:30.
D7="$K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN"
run timezone "machine=48" "$(keys 200 10 $K_F12 $D7 $K_DOWN $K_DOWN $K_ENTER $D7 $K_ENTER $D7 $K_DOWN $K_ENTER)600 quit\n"
if setting timezone 'timezone=330'; then
    pass "timezone: UTC+5:30 is saved as 330 minutes"
else
    fail timezone "bmspectrum.cfg: $(cat "$OUT/timezone/bmspectrum.cfg" 2>/dev/null | tr '\n' ' ')"
fi
# Network, Sync Time Now (eight below Network): the clock line, seen in two
# pictures of the page, changes by itself as the lookup starts and ends.
ENV="BMSPECTRUM_IP=192.168.1.50" run clock "machine=48 network=wifi" "$(keys 200 10 $K_F12 $D7 $K_DOWN $K_DOWN $K_ENTER $D7 $K_DOWN)400 shot before.ppm\n$(keys 410 10 $K_ENTER)450 shot syncing.ppm\n700 shot after.ppm\n701 quit\n"
if [ -s "$OUT/clock/syncing.ppm" ] && ! cmp -s "$OUT/clock/before.ppm" "$OUT/clock/syncing.ppm" \
    && ! cmp -s "$OUT/clock/syncing.ppm" "$OUT/clock/after.ppm"; then
    pass "clock: Sync Time Now shows on the Network page, which is brought up to date"
else
    fail clock "the Network page's clock didn't change (see out/clock/)"
fi
run menuwait "machine=48" "$(keys 200 10 $K_F12)800 audio\n801 quit\n"
check_audio menuwait
}

SECTIONS+=(section_the_refresh_rate_pi_zero_2_and_3)
section_the_refresh_rate_pi_zero_2_and_3() {
echo "The refresh rate (Pi Zero, 2 and 3)"
CONFIG=$HERE/../../sdcard/config.txt
# rate NAME DISPLAY SCRIPT: with the card's config.txt; DISPLAY says whether
# the display takes 50 Hz. Refresh Rate is the fourth item under Video.
rate() {
    mkdir -p "$OUT/$1"
    [ -f "$OUT/$1/config.txt" ] || cp "$CONFIG" "$OUT/$1/config.txt"
    ENV="BMSPECTRUM_50HZ=$2" run "$1" "machine=48" "$3"
}
mode() { grep '^hdmi_mode=' "$OUT/$1/config.txt"; }
TORATE="$K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_DOWN $K_ENTER"
rate rate50 yes "$(keys 200 15 $TORATE $K_UP $K_ENTER $K_UP $K_ENTER)900 quit\n"
if [ "$(mode rate50)" = hdmi_mode=19 ] && [ "$(diff "$CONFIG" "$OUT/rate50/config.txt" | grep -c '^>')" = 1 ] \
    && cmp -s "$CONFIG" "$OUT/rate50/config.txt.bak" && grep -q "reboot requested" "$OUT/rate50/log.txt"; then
    pass "rate50: 50 Hz changes only hdmi_mode in config.txt, and restarts"
else
    fail rate50 "config.txt has $(mode rate50) (see out/rate50/log.txt)"
fi
# The next start asks. No answer: back to 60 Hz. Enter: 50 Hz stays.
for answer in none enter; do
    name=rate$answer
    mkdir -p "$OUT/$name" && cp "$OUT/rate50/config.txt" "$OUT/rate50/bmspectrum.cfg" "$OUT/$name/"
    press=; [ $answer = enter ] && press="$(keys 300 15 $K_ENTER)"
    rate $name yes "${press}2000 quit\n"
done
if [ "$(mode ratenone)" = hdmi_mode=4 ] && grep -q "reboot requested" "$OUT/ratenone/log.txt" \
    && ! grep -q '^hdmi_trial=4' "$OUT/ratenone/bmspectrum.cfg"; then
    pass "ratenone: with no answer it goes back to 60 Hz and restarts"
else
    fail ratenone "config.txt has $(mode ratenone) (see out/ratenone/log.txt)"
fi
if [ "$(mode rateenter)" = hdmi_mode=19 ] && ! grep -q "reboot requested" "$OUT/rateenter/log.txt" \
    && ! grep -q '^hdmi_trial=4' "$OUT/rateenter/bmspectrum.cfg"; then
    pass "rateenter: Enter keeps 50 Hz"
else
    fail rateenter "config.txt has $(mode rateenter) (see out/rateenter/log.txt)"
fi
# A display that doesn't list 50 Hz: asked first, starting on No.
rate rateno no "$(keys 200 15 $TORATE $K_UP $K_ENTER $K_ENTER)900 quit\n"
if [ "$(mode rateno)" = hdmi_mode=4 ]; then
    pass "rateno: a display that doesn't list 50 Hz: nothing changes without a Yes"
else
    fail rateno "config.txt has $(mode rateno)"
fi
# A mode of the user's own isn't touched.
mkdir -p "$OUT/rateown" && sed 's/^hdmi_mode=4/hdmi_mode=34/' "$CONFIG" > "$OUT/rateown/config.txt"
rate rateown yes "$(keys 200 15 $TORATE $K_UP $K_ENTER $K_UP $K_ENTER)900 quit\n"
if [ "$(mode rateown)" = hdmi_mode=34 ]; then
    pass "rateown: an hdmi_mode of your own stays"
else
    fail rateown "config.txt has $(mode rateown)"
fi
}

SECTIONS+=(section_rotation)
section_rotation() {
echo "Rotation"
run rotate "machine=48 rotate=90" "100 quit\n"
check_log rotate "view 240x320" "rotate=90 shows the picture on its side"
}

SECTIONS+=(section_screen_captures)
section_screen_captures() {
echo "Screen captures"
# check_capture NAME FILE: the capture FILE is the picture in shown.ppm
check_capture() {
    local size
    if size=$(python3 -I "$HERE/check_png.py" "$OUT/$1/screencaptures/$2" "$OUT/capture/shown.ppm" 2>&1); then
        pass "$1: $2 is the picture ($size)"
    else
        fail "$1" "$size"
    fi
}
# F9, Print Screen and the web UI: numbered files named after what was
# opened, going on from the highest number there, without the notice of the
# one before.
mkdir -p "$OUT/capture/screencaptures"
touch "$OUT/capture/screencaptures/000007-old.png"
cp "$FILES/test.tap" "$OUT/capture/My Game (1983).tap"
run capture "machine=48" "20 webui tape My Game (1983).tap\n200 shot shown.ppm\n201 key 66 1\n202 key 66 0\n210 key 70 1\n211 key 70 0\n215 shot notice.ppm\n220 webui capture\n300 quit\n"
for n in 000008 000009 000010; do check_capture capture $n-my-game-1983.png; done
if cmp -s "$OUT/capture/shown.ppm" "$OUT/capture/notice.ppm"; then
    fail capture "no notice is shown"
else
    pass "capture: a notice says it was saved"
fi
check_log capture "capture 000010-my-game-1983.png" "the web UI is told the file's name"
# Turned on its side, the capture is still upright; and with a menu open, one
# from the web UI closes it and shows the Spectrum's screen.
run captureturn "machine=48 rotate=90" "200 key 66 1\n201 key 66 0\n300 quit\n"
check_capture captureturn 000001-spectrum.png
run capturemenu "machine=48" "$(keys 200 10 $K_F12)230 webui capture\n300 quit\n"
check_capture capturemenu 000001-spectrum.png
}

SECTIONS+=(section_the_web_uis_media)
section_the_web_uis_media() {
echo "The web UI's media requests"
mkdir -p "$OUT/media" "$OUT/mediamenu"
for d in media mediamenu; do cp "$FILES/test.tap" "$OUT/$d/My Game (1983).tap"; done
cp "$FILES/blank.dsk" "$OUT/media/two.dsk"
cp "$FILES/blank.dsk" "$OUT/media/three.dsk"
# In; the same disk in the other drive, which takes it out of the first; a
# file that isn't there, and a drive the machine hasn't; then out.
run media "machine=plus3 hard_disk=simpleide" "200 webui disk 0 blank.dsk\n201 webui disk 1 two.dsk\n202 webui tape My Game (1983).tap\n203 webui hd disk.hdf\n205 webui media\n210 webui disk 1 blank.dsk\n212 webui media\n220 webui disk 0 none.dsk\n221 webui disk 9 two.dsk\n222 webui media\n230 webui eject disk 1\n231 webui eject tape\n232 webui eject hd\n235 webui media\n240 webui eject tape\n240 webui eject tape\n240 webui eject tape\n240 webui eject tape\n240 webui eject disk 0\n300 quit\n"
check_log media "frame 20[5-9]: media 0:\+3 Disk A=\[blank.dsk\]\+ 1:\+3 Disk B=\[two.dsk\]\+ tape=\[My Game \(1983\).tap\]\+ hd=\[disk.hdf\]" "disks, a tape and a hard disk go in"
check_log media "frame 21[2-9]: media 0:\+3 Disk A=\[\] 1:\+3 Disk B=\[blank.dsk\]\+" "a disk is never in two drives"
check_log media "frame 22[2-9]: media 0:\+3 Disk A=\[\] 1:\+3 Disk B=\[blank.dsk\]\+" "a file that isn't there leaves the drive empty"
check_log media "Web UI: can't use two.dsk" "a drive the machine hasn't is refused"
check_log media "frame 23[5-9]: media 0:\+3 Disk A=\[\] 1:\+3 Disk B=\[\] tape=\[\] hd=\[\] interface=\[.+\]" "and all of them come out"
check_log media "refused: webui eject disk 0" "a full queue refuses"
if setting media 'hard_disk_image='; then
    pass "media: ejecting the hard disk is kept for the next boot"
else
    fail media "bmspectrum.cfg: $(tr '\n' ' ' < "$OUT/media/bmspectrum.cfg" 2>/dev/null)"
fi
# With the Tape menu open, which stays open.
run mediamenu "machine=48" "20 webui tape My Game (1983).tap\n$(keys 200 10 $K_F12 $K_DOWN $K_DOWN $K_ENTER)260 webui eject tape\n262 webui media\n270 shot page.ppm\n$(keys 280 10 $K_ESC $K_ESC)320 shot after.ppm\n321 quit\n"
check_log mediamenu "frame 26[2-9]: media tape=\[\] hd=\[\] interface=\[\]" "a tape comes out while a menu is open, and a 48K has no drives"
if cmp -s "$OUT/mediamenu/page.ppm" "$OUT/mediamenu/after.ppm"; then
    fail mediamenu "the menu closed"
else
    pass "mediamenu: and the menu stays open"
fi
# What was written to a disk is saved when it is ejected at once.
run mediasave "machine=plus3" "200 webui disk 0 blank.dsk\n$(keys 300 15 $K_DOWN $K_ENTER)500 type 10 print 6*7\\\\n\n700 type save \"a:x\"\\\\n\n1000 webui eject disk 0\n1010 quit\n"
if unchanged mediasave blank.dsk; then
    fail mediasave "blank.dsk hasn't changed"
else
    pass "mediasave: a disk written to is saved before it is ejected"
fi
}

SECTIONS+=(section_cartridges)
section_cartridges() {
echo "Cartridges"
# Eject Cartridge is in the main menu, below Tape, only while one is in; it
# asks first (Yes is above No).
EJECT="$K_F12 $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_UP $K_ENTER"
run cartif2 "machine=48" "100 run cart.rom\n300 $DUMP in.scr\n301 webui media\n$(keys 310 10 $EJECT)335 shot menu.ppm\n600 $DUMP out.scr\n601 webui media\n620 quit\n"
check_screen cartif2 in.scr "CART OK in Interface 2" "an Interface 2 cartridge starts"
check_log cartif2 "frame 30[1-9]: media cart0:Interface 2=\[.*cart.rom\] tape" "and is listed for the web UI"
check_screen cartif2 out.scr "1982 Sinclair Research" "Eject Cartridge brings the Spectrum's own ROM back"
check_log cartif2 "frame 60[1-9]: media tape" "and it is no longer listed"
run cartdock "machine=2068" "100 run cart.dck\n400 $DUMP in.scr\n401 webui media\n$(keys 410 10 $EJECT)800 $DUMP out.scr\n801 webui media\n820 quit\n"
check_screen cartdock in.scr "^DOCK OK" "a Timex cartridge starts"
check_log cartdock "frame 40[1-9]: media cart1:Timex dock=\[.*cart.dck\] tape" "and is listed for the web UI"
check_screen cartdock out.scr "Timex|Sinclair" "Eject Cartridge brings the Timex back"
check_log cartdock "frame 80[1-9]: media tape" "and it is no longer listed"
# From the web UI, with a menu open too; and with nothing in, nothing happens.
run cartweb "machine=48" "100 run cart.rom\n$(keys 300 10 $K_F12)320 webui eject cart 0\n321 webui media\n$(keys 330 10 $K_ESC)600 $DUMP out.scr\n610 type p6*7\\\\n\n800 webui eject cart 0\n801 webui eject cart 1\n802 webui eject cart 7\n850 $DUMP b.scr\n860 quit\n"
check_log cartweb "frame 32[1-9]: media tape" "the web UI ejects it"
check_screen cartweb out.scr "1982 Sinclair Research" "which resets the Spectrum"
check_screen cartweb b.scr "^42" "ejecting from an empty slot doesn't"
}

SECTIONS+=(section_profiles)
section_profiles() {
echo "Profiles"
P=$OUT/profiles
K_P=19; K_N=17; K_D=7; K_T=23; K_F=9; K_R=21
mkdir -p "$P"
printf 'machine=128\nwebui=0\nvolume=60\n' > "$P/bmspectrum.cfg"
cp "$P/bmspectrum.cfg" "$P/before.cfg"
# boot N SCRIPT: a boot of the card in out/profiles, its log in logN.txt.
boot() { run profiles "" "$2"; cp "$P/log.txt" "$P/log$1.txt"; }
# Menu, P twice (Peripherals, Profiles), N(ew from Current Settings), a name.
boot 1 "$(keys 120 10 $K_F12 $K_P $K_P $K_ENTER)165 shot menu.ppm\n$(keys 170 10 $K_N $K_ENTER)200 type My Game\n$(keys 300 10 $K_ENTER)500 quit\n"
if grep -q "reboot requested" "$P/log1.txt" && grep -q "^profile=my-game" "$P/profiles/active.txt" 2>/dev/null &&
   grep -qi "^name=My Game" "$P/profiles/my-game/profile.txt"; then
    pass "profiles: a new one is made and rebooted into"
else
    fail profiles "no new profile (see out/profiles/log1.txt)"
fi
if setting profiles/profiles/my-game volume=60 && setting profiles/profiles/my-game machine=128 &&
   ! grep -q "^webui" "$P/profiles/my-game/bmspectrum.cfg" && cmp -s "$P/bmspectrum.cfg" "$P/before.cfg"; then
    pass "profiles: it has the settings, without the shared ones, and Main's are untouched"
else
    fail profiles "wrong settings in the new profile or in Main's bmspectrum.cfg"
fi
# In the profile: Tape, Fast Loading off; then its page in Select Profile.
boot 2 "$(keys 120 10 $K_F12 $K_T $K_ENTER $K_F $K_ENTER $K_ESC $K_P $K_P)205 shot main.ppm\n$(keys 210 10 $K_ENTER $K_ENTER)235 shot select.ppm\n$(keys 240 10 $K_DOWN $K_ENTER)265 shot page.ppm\n270 quit\n"
if setting profiles/profiles/my-game fastload=0 && cmp -s "$P/bmspectrum.cfg" "$P/before.cfg"; then
    pass "profiles: a setting changed in it is only its own"
else
    fail profiles "fastload isn't only in the profile (see out/profiles/log2.txt)"
fi
# R(ename Profile), over the old name; its folder keeps its name.
boot 5 "$(keys 120 10 $K_F12 $K_P $K_P $K_ENTER $K_R $K_ENTER 42 42 42 42 42 42 42)260 type Arcade\n290 shot rename.ppm\n$(keys 300 10 $K_ENTER)330 quit\n"
if grep -q "^name=Arcade" "$P/profiles/my-game/profile.txt" && setting profiles/profiles/my-game fastload=0; then
    pass "profiles: renamed, and it keeps its settings"
else
    fail profiles "not renamed (see out/profiles/log5.txt)"
fi
# Select Profile, Main (the first), Switch and Reboot (above Back).
boot 3 "$(keys 120 10 $K_F12 $K_P $K_P $K_ENTER $K_ENTER $K_ENTER $K_UP)195 shot switch.ppm\n$(keys 200 10 $K_ENTER)400 quit\n"
if grep -q "reboot requested" "$P/log3.txt" && grep -q "^profile=main" "$P/profiles/active.txt"; then
    pass "profiles: switching back to Main"
else
    fail profiles "didn't switch to Main (see out/profiles/log3.txt)"
fi
# D(elete Profile), the profile, Delete This Profile, Yes (above No).
boot 4 "$(keys 120 10 $K_F12 $K_P $K_P $K_ENTER $K_D $K_ENTER $K_ENTER $K_UP $K_ENTER $K_UP)225 shot delete.ppm\n$(keys 230 10 $K_ENTER)280 quit\n"
if [ -d "$P/profiles" ] && [ ! -e "$P/profiles/my-game" ] && cmp -s "$P/bmspectrum.cfg" "$P/before.cfg"; then
    pass "profiles: deleted, and Main's settings are still untouched"
else
    fail profiles "not deleted (see out/profiles/log4.txt)"
fi
}

SECTIONS+=(section_web_server)
section_web_server() {
echo "The web UI's server"
local W=$OUT/webserver url got header='X-BMSpectrum-Web: 1'
local port; port=$(python3 -I -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
url=http://127.0.0.1:$port
mkdir -p "$W/profiles/games" "$W/profiles/other"
printf 'machine=128\n' > "$W/bmspectrum.cfg"
printf 'name=Games\n' > "$W/profiles/games/profile.txt"
printf 'machine=48\n' > "$W/profiles/games/bmspectrum.cfg"
printf 'name=Other\n' > "$W/profiles/other/profile.txt"
printf 'mine\n' > "$W/profiles/other/my own file.txt"
# start: a boot of that card, until the server answers. It ends by itself
# if a test doesn't end it.
start() {
    ENV="BMSPECTRUM_WEB=$port BMSPECTRUM_WEB_PIN=${1:-}" run webserver "" "60000 quit\n" &
    local i
    for i in $(seq 100); do
        curl -s -o /dev/null -m 2 $url/ && return
        sleep 0.1
    done
}
# get PATH and post PATH [CURL OPTIONS]: the reply, then its status code
get() { curl -s -m 10 -w ' %{http_code}' "$url$1"; }
post() { local path=$1; shift; curl -s -m 10 -w ' %{http_code}' -X POST -H "$header" "$@" "$url$path"; }
# expect GOT PATTERN MESSAGE
expect() { if [[ $1 == $2 ]]; then pass "webserver: $3"; else fail webserver "$3 (got: ${1:0:300})"; fi; }
start
expect "$(get /)" '*</html>* 200' "sends the page"
expect "$(get /api/status)" '*"machine":"Spectrum 128K"*200' "and what is running"
expect "$(get /api/profiles)" '*"running":"main"*"name":"Games"*"machine":"Spectrum 48K"*200' "lists the profiles"
expect "$(post '/api/profiles/rename?id=games&name=Arcade%20%26%20%22Fun%22')" '*"ok":true* 200' "renames one"
expect "$(get /api/profiles)" '*"name":"Arcade & \\"Fun\\""*' "whose new name is listed"
expect "$(post '/api/profiles/rename?id=main&name=x')" '* 403' "but not Main"
expect "$(post '/api/profiles/rename?id=gone&name=x')" '* 404' "or one that isn't there"
expect "$(curl -s -m 10 -w ' %{http_code}' -X POST "$url/api/profiles/delete?id=games")" '* 403' "refuses other sites' pages"
expect "$(post '/api/fs/save?vol=SD&path=/profiles/games/bmspectrum.cfg' --data-binary $'machine=plus3\nmultiface=1\n')" '*"ok":true* 200' "saves a profile's settings"
expect "$(get /api/profiles)" '*"machine":"Spectrum +3"*"fitted":"Multiface"*' "which show in its summary"
expect "$(cat "$W/profiles/games/bmspectrum.cfg.bak")" 'machine=48' "and keeps the old ones as .bak"
expect "$(post '/api/profiles/delete?id=main')" '* 403' "doesn't delete Main"
expect "$(post '/api/profiles/switch?id=games')" '*"ok":true* 202' "switches to a profile"
wait
start
expect "$(get /api/status)" '*"machine":"Spectrum +3"*' "which runs after the reboot"
expect "$(post '/api/profiles/delete?id=games')" '* 409' "and can't be deleted then"
expect "$(post '/api/profiles/delete?id=other')" '* 500' "a folder with other files in it stays"
expect "$(cat "$W/profiles/other/my own file.txt")" mine "with those files"
post '/api/profiles/switch?id=main' > /dev/null
wait
start 1234
expect "$(get /api/status)" '* 401' "asks for the PIN"
url=http://any:1234@127.0.0.1:$port
expect "$(post '/api/profiles/delete?id=games')" '*"ok":true* 200' "deletes a profile"
if [ ! -e "$W/profiles/games" ]; then
    pass "webserver: with its folder and its .bak"
else
    fail webserver "the deleted profile's folder is still there"
fi
expect "$(post /api/shutdown)" '* 202' "and powers off"
wait
check_log webserver "power off requested" "which the emulator does"
}

SECTIONS+=(section_your_own_roms)
section_your_own_roms() {
[ -n "${BMSPECTRUM_ROMS:-}" ] || return 0
echo "Interfaces with ROMs from $BMSPECTRUM_ROMS"
# have ROM...: they were found there
have() { local r; for r in "$@"; do [ -f "$EXTRA/$r" ] || { echo "SKIP  no $r"; return 1; }; done; }
# with NAME CMDLINE SCRIPT: as run, with those ROMs too
with() {
    mkdir -p "$OUT/$1/roms"
    cp "$EXTRA"/*.rom "$OUT/$1/roms/"
    run "$@"
}
# slowly FRAME TEXT: types TEXT a key every 8 frames: 48 BASIC loses keys
# that come faster while it speaks or lists. ^ is Enter; ~ is extended mode.
slowly() {
    local frame=$1 text=$2 i ch
    for ((i = 0; i < ${#text}; i++)); do
        ch=${text:i:1}
        case $ch in
            '^') keys $frame 1 $K_ENTER; frame=$((frame + 20)) ;;
            '~') keys $frame 1 43 ;;
            *) printf '%d type %s\\n' $frame "$ch" ;;
        esac
        frame=$((frame + 8))
    done
}
# format FRAME: 48 BASIC's FORMAT, extended mode then symbol shift and 0
format() {
    keys $1 1 43
    printf '%d key 224 1\\n%d key 39 1\\n%d key 39 0\\n%d key 224 0\\n' $(($1 + 15)) $(($1 + 18)) $(($1 + 21)) $(($1 + 24))
}
# saved_loads NAME FILE CMDLINE SCRIPT: the disk FILE that test NAME saved, in
# another run, which SCRIPT makes load and run the program on it. (On a 128
# it is saved to run by itself: its editor loses keys typed after a report.)
saved_loads() {
    mkdir -p "$OUT/$1load"
    cp "$OUT/$1/$2" "$OUT/$1load/saved-$2"
    with "$1load" "$3" "$4"
    check_screen "$1load" a.scr "^saved ok" "and another run loads it"
}

if have trdos.rom; then
    # The disk has no boot program: Fuse adds one as it opens it, which must
    # not stop it being saved.
    with trdos "machine=48 disk_interface=beta128" "210 webui disk 4 blank.trd\n$(slowly 300 'y^')$(slowly 400 '10p"saved ok"^')$(slowly 600 't~l15616^')$(slowly 800 's"zz"^')1800 quit\n"
    check_log trdos "Saved blank.trd" "TR-DOS saves to a disk with no boot program"
    TRLOAD="210 webui disk 4 saved-blank.trd\n$(slowly 300 'j"zz"^')$(slowly 900 'y^')$(slowly 1000 'r^')1300 $DUMP a.scr\n1301 quit\n"
    saved_loads trdos blank.trd "machine=48 disk_interface=beta128" "$TRLOAD"
    # TR-DOS labels both sides of a disk it formats as side 0.
    with trdosformat "machine=48 disk_interface=beta128" "210 webui disk 4 blank.trd\n$(format 300)$(slowly 340 '"test"^')7000 $DUMP f.scr\n$(slowly 7100 'y^')$(slowly 7200 '10p"saved ok"^')$(slowly 7400 't~l15616^')$(slowly 7600 's"zz"^')8600 quit\n"
    check_screen trdosformat f.scr "^2544/2544" "TR-DOS formats a disk"
    saved_loads trdosformat blank.trd "machine=48 disk_interface=beta128" "$TRLOAD"
fi
if have opus.rom; then
    with opus "machine=128 disk_interface=opus" "100 webui disk 12 blank.opd\n${BASIC128}$(slowly 500 'format "m";1;"test"^')$(slowly 3510 '^10 print "saved ok"^')$(slowly 3900 'save *"m";1;"zz" line 10^')5000 quit\n"
    check_log opus "Saved blank.opd" "an Opus Discovery formats a disk, and saves to it"
    saved_loads opus blank.opd "machine=128 disk_interface=opus" "100 webui disk 12 saved-blank.opd\n${BASIC128}$(slowly 500 'load *"m";1;"zz"^')1700 $DUMP a.scr\n1701 quit\n"
fi
if have didaktik80.rom; then
    # Its FORMAT makes 40 tracks of the 80, and labels the second side 2.
    with didaktik "machine=48 disk_interface=didaktik80" "100 webui disk 20 blank.d80\n$(format 300)$(slowly 340 '"a:test"^')$(slowly 700 'p')6500 $DUMP f.scr\n$(slowly 6600 '^10p"saved ok"^')$(slowly 7000 's*"zz"^')8500 quit\n"
    check_screen didaktik f.scr "^Formatted 706 good blocks" "a Didaktik 80 formats a disk"
    # Its button saves what is running as SNAPSHOT00.
    mkdir -p "$OUT/didaktiksnap" "$OUT/didaktiksnapload"
    cp "$OUT/didaktik/blank.d80" "$OUT/didaktiksnap/snap.d80"
    with didaktiksnap "machine=48 disk_interface=didaktik80" "100 webui disk 20 snap.d80\n$(slowly 300 '10p"snapped"^20g10^r^')$(keys 1000 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER)1900 quit\n"
    cp "$OUT/didaktiksnap/snap.d80" "$OUT/didaktiksnapload/"
    with didaktiksnapload "machine=48 disk_interface=didaktik80" "100 webui disk 20 snap.d80\n$(slowly 300 'j*"SNAPSHOT00"^')900 $DUMP a.scr\n901 quit\n"
    check_screen didaktiksnapload a.scr "^snapped" "its button saves a snapshot, which another run loads"
    saved_loads didaktik blank.d80 "machine=48 disk_interface=didaktik80" "100 webui disk 20 saved-blank.d80\n$(slowly 300 'j*"zz"^')$(slowly 900 'r^')1300 $DUMP a.scr\n1301 quit\n"
fi
if have if1-2.rom; then
    # New Cartridge in the menu, FORMAT and SAVE; then it goes in from the
    # web UI. ("p would be one key press: they are the same key.)
    with cartridge "machine=128 interface1=1" "$(keys 100 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_ENTER $K_ENTER $K_ESC $K_ESC)$(keys 400 10 $K_DOWN $K_ENTER)$(slowly 500 'format "m";1;"test"^')$(slowly 1700 '^10 print "saved ok"^')$(slowly 2100 'save *"m";1;"zz" line 10^')4000 quit\n"
    check_log cartridge "Saved .*disks/microdrive-1.mdr" "a new microdrive cartridge is formatted and saved to"
    cp "$OUT/cartridge/disks/microdrive-1.mdr" "$OUT/cartridge/cart.mdr" 2>/dev/null
    saved_loads cartridge cart.mdr "machine=128 interface1=1" "100 webui mdr 0 saved-cart.mdr\n${BASIC128}$(slowly 500 'load *"m";1;"zz"^')3000 $DUMP a.scr\n3001 quit\n"
fi
# The Multiface's button, in Peripherals: its menu, and R to return.
multiface() {
    with mf$1 "machine=$1 multiface=1" "$(keys 300 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER)700 $DUMP a.scr\n710 type r\n900 $DUMP b.scr\n901 quit\n"
    check_screen mf$1 a.scr "^MULTIFACE $2 " "its button brings up its menu on a $1"
    if screen mf$1 b.scr | grep -q MULTIFACE; then
        fail mf$1 "R didn't return to the Spectrum"
    else
        check_screen mf$1 b.scr "©.*(Sinclair|Amstrad)" "and the Spectrum goes on after it"
    fi
}
# Its S saves a running program to tape, which another run loads: it goes on.
# On a +3 the program needs the Multiface, on since its button was pressed
# in that run, so the tape goes in with no reset.
multiface_saves() {
    local basic='10p"saved ok"^20g10^r^' before=
    [ $1 != 48 ] && basic='10 print "saved ok"^^20 goto 10^^run^' before=$BASIC128
    local button="$K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER"
    with mfsave$1 "machine=$1 multiface=1" "$before$(slowly 350 "$basic")$(keys 1000 15 $button)1300 type s\n$(slowly 1400 'test^')$(slowly 1610 't^')5000 quit\n"
    check_log mfsave$1 "Saved to tape .*saved-1.tap" "saves a running program to tape"
    mkdir -p "$OUT/mfload$1"
    cp "$OUT/mfsave$1/tapes/saved-1.tap" "$OUT/mfload$1/mf.tap"
    if [ $1 = plus3 ]; then
        with mfload$1 "machine=$1 multiface=1" "100 webui tape mf.tap\n$(keys 300 15 $button)610 type r\n$(keys 700 1 $K_ENTER)3000 $DUMP a.scr\n3001 quit\n"
    else
        with mfload$1 "machine=$1" "100 run mf.tap\n2700 $DUMP a.scr\n2701 quit\n"
    fi
    check_screen mfload$1 a.scr "^saved ok" "and another run loads it, and it goes on"
}
have mf1.rom && multiface 48 1 && multiface_saves 48
have mf128.rom && multiface 128 128 && multiface_saves 128
have mf3.rom && multiface plus3 3 && multiface_saves plus3
if have uspeech.rom sp0256-al2.rom; then
    # A program that waits two seconds, so that the keys are heard no more,
    # and speaks.
    ENV="BMSPECTRUM_SIM_WAV=sound.wav" with uspeech "machine=48 sound_box=uspeech" "190 $DUMP a.scr\n$(slowly 200 '10 m100^20 ls$="hello world"^r^')1000 quit\n"
    check_screen uspeech a.scr "CURRAH" "a uSpeech starts"
    if python3 -I - "$OUT/uspeech/sound.wav" <<'END'
import array, sys, wave
w = wave.open(sys.argv[1])
rate = w.getframerate() * w.getnchannels()
a = array.array('h', w.readframes(w.getnframes()))
# Tenths of a second with sound, in the last speech after a second's silence.
loud = [max(a[i:i + rate // 10]) - min(a[i:i + rate // 10]) > 500 for i in range(0, len(a), rate // 10)]
while loud and not loud[-1]:
    loud.pop()
text = ''.join('#' if x else '.' for x in loud)
print('sound:', text)
sys.exit(0 if '.' * 10 in text and text.rstrip('#') != text and text.split('.' * 10)[-1].count('#') >= 5 else 1)
END
    then pass "uspeech: and speaks"; else fail uspeech "it didn't speak"; fi
fi
}

side_by_side "${SECTIONS[@]}"

# ---- Software from a collection -------------------------------------------------

if [ -n "${BMSPECTRUM_SOFTWARE:-}" ] && [ -d "$BMSPECTRUM_SOFTWARE" ]; then
    echo "Software from $BMSPECTRUM_SOFTWARE"
    # The +D disks (file names on standard input) that carry G+DOS (a file
    # named +SYS...) and so start with RUN; the others need a system disk
    # loaded first.
    with_gdos() {
        python3 -I -c '
import sys
for path in sys.stdin.read().splitlines():
    with open(path, "rb") as f:
        directory = f.read(4 * 10 * 512)
    names = [directory[i + 1:i + 11].upper() for i in range(0, len(directory), 256) if directory[i]]
    if any(n.startswith(b"+SYS") or n.startswith(b"SYS") for n in names):
        print(path)'
    }
    # For each kind of file: how many to try, and the machine to try them on.
    soft() {
        local ext=$1 count=$2 machine=$3 i=0 f name extra
        while IFS= read -r f; do
            i=$((i + 1))
            name=software/$ext-$i
            mkdir -p "$OUT/$name/roms"
            cp "$ROMS"/*.rom "$OUT/$name/roms/"
            cp "$f" "$OUT/$name/program.$ext"
            echo "$f" > "$OUT/$name/source.txt"
            # A +D disk starts when RUN is typed, as on the real +D.
            extra=
            [ "$ext" = mgt ] && extra="400 type r\\\\n\n"
            (cd "$OUT/$name" && printf "150 $DUMP before.scr\n160 run program.$ext\n${extra}1600 $DUMP after.scr\n1601 shot after.ppm\n1602 quit\n" | \
                BMSPECTRUM_CMDLINE="root=. machine=$machine" "$SIM" > log.txt 2>&1)
            if ! grep -q "opened program.$ext" "$OUT/$name/log.txt"; then
                fail "$name" "Fuse didn't open $(basename "$f")"
            elif grep -q "Fuse error" "$OUT/$name/log.txt"; then
                fail "$name" "$(basename "$f"): $(grep 'Fuse error' "$OUT/$name/log.txt" | head -1)"
            elif cmp -s "$OUT/$name/before.scr" "$OUT/$name/after.scr"; then
                fail "$name" "$(basename "$f"): the screen didn't change"
            else
                pass "$name: $(basename "$f")"
            fi
        done < <(find "$BMSPECTRUM_SOFTWARE" -type f -iname "*.$ext" 2>/dev/null | sort | \
                 if [ "$ext" = mgt ]; then with_gdos; else awk 'NR % 97 == 1'; fi | head -"$count")
    }
    microdrive() {
    # A microdrive, with Interface 1's ROM if the collection has it: New
    # Cartridge in the menu, FORMAT and SAVE; then another run loads it.
    # ("p would be one key press: they are the same key.)
    IF1=$(find "$BMSPECTRUM_SOFTWARE" -type f -name if1-2.rom 2>/dev/null | head -1)
    if [ -n "$IF1" ]; then
        mkdir -p "$OUT/microdrive/roms" "$OUT/microdriveload/roms"
        cp "$IF1" "$OUT/microdrive/roms/"; cp "$IF1" "$OUT/microdriveload/roms/"
        run microdrive "machine=128 interface1=1" "$(keys 100 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_ENTER $K_ENTER $K_ESC $K_ESC)$(keys 400 10 $K_DOWN $K_ENTER)500 type format \"m\";1;\"test\"\\\\n\n1500 type \\\\n\n1600 type 10 print \"microdrive ok\"\\\\n\n1900 type save *\"m\";1;\"test\"\\\\n\n3500 $DUMP a.scr\n3501 quit\n"
        check_log microdrive "Saved .*disks/microdrive-1.mdr" "a new cartridge is formatted and saved to the card"
        cp "$OUT/microdrive/disks/microdrive-1.mdr" "$OUT/microdriveload/" 2>/dev/null
        run microdriveload "machine=128" "100 run microdrive-1.mdr\n$(keys 500 10 $K_DOWN $K_ENTER)600 type load *\"m\";1;\"test\"\\\\n\n2400 type \\\\n\n2500 type run\\\\n\n2700 $DUMP a.scr\n2701 quit\n"
        check_screen microdriveload a.scr "^microdrive ok$" "opening it fits Interface 1, and the program loads"
    fi
    }
    russian() {
    # The Pentagon and the Scorpion, with TR-DOS from BMSPECTRUM_ROMS and
    # their ROMs from the collection, where each machine's are in one file.
    local set=$OUT/russian_roms pentagon scorpion m f i name
    pentagon=$(find "$BMSPECTRUM_SOFTWARE" -type f -size 64 -name 'Pentagon 128K (*(ES).rom' 2>/dev/null | head -1)
    scorpion=$(find "$BMSPECTRUM_SOFTWARE" -type f -size 128 -name 'Scorpion ZS-256 TURBO+ v2.9*(RU).rom' 2>/dev/null | sort | tail -1)
    if [ -z "$pentagon" ] || [ -z "$scorpion" ] || [ ! -f "$EXTRA/trdos.rom" ]; then
        echo "SKIP  no Pentagon, Scorpion or TR-DOS ROMs"
        return
    fi
    mkdir -p "$set"
    cp "$EXTRA/trdos.rom" "$set/"
    for i in 0 1; do dd if="$pentagon" of="$set/128p-$i.rom" bs=16384 skip=$i count=1 2>/dev/null; done
    for i in 0 1 2 3; do dd if="$scorpion" of="$set/256s-$i.rom" bs=16384 skip=$i count=1 2>/dev/null; done
    for m in pentagon scorpion; do
        mkdir -p "$OUT/$m/roms"
        cp "$set"/*.rom "$OUT/$m/roms/"
        run $m "machine=$m" "500 $DUMP a.scr\n501 quit\n"
        check_screen $m a.scr "TR-DOS" "starts, with TR-DOS in its menu"
        i=0
        while IFS= read -r f; do
            i=$((i + 1))
            name=software/$m-$i
            mkdir -p "$OUT/$name/roms"
            cp "$set"/*.rom "$OUT/$name/roms/"
            cp "$f" "$OUT/$name/program.trd"
            echo "$f" > "$OUT/$name/source.txt"
            run "$name" "machine=$m" "200 $DUMP before.scr\n210 run program.trd\n3000 $DUMP after.scr\n3001 shot after.ppm\n3002 quit\n"
            if grep -q "opened program.trd" "$OUT/$name/log.txt" && ! grep -q "Fuse error" "$OUT/$name/log.txt" &&
               ! cmp -s "$OUT/$name/before.scr" "$OUT/$name/after.scr"; then
                pass "$name: $(basename "$f")"
            else
                fail "$name" "$(basename "$f") didn't start"
            fi
        done < <(find "$BMSPECTRUM_SOFTWARE" -type f -iname "*$m*.trd" 2>/dev/null | sort | head -3)
    done
    }
    side_by_side microdrive russian "soft tap 4 48" "soft tzx 4 128" "soft z80 4 48" "soft sna 2 48" "soft szx 2 128" "soft sp 2 48" "soft pzx 2 48" "soft csw 2 48" "soft dsk 3 plus3" "soft mgt 1 48"
fi

echo
if [ $FAILED -eq 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
fi
exit $((FAILED > 0))
