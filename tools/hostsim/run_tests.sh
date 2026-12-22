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

DUMP='dump 16384 6912'
# 128 BASIC from the 128's start-up menu (the second item).
BASIC128="$(keys 200 10 $K_DOWN $K_ENTER)"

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

echo "Missing ROMs"
run noroms "machine=pentagon" "$(keys 200 10 $K_ENTER)450 $DUMP after.scr\n451 quit\n"
check_log noroms "ROMs not found for the pentagon: 128p-0.rom, 128p-1.rom, trdos.rom" \
    "a machine without its ROMs is reported"
check_screen noroms after.scr "© 1982 Sinclair Research Ltd" "a 48K starts instead"
mkdir -p "$OUT/empty" && (cd "$OUT/empty" && printf '100 quit\n' | \
    BMSPECTRUM_CMDLINE="root=." "$SIM" > log.txt 2>&1)
check_log empty "ROMs not found: 48.rom" "with no ROMs at all, it says which are missing"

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

echo "Snapshots"
run snap "machine=48" "200 run test.sna\n260 $DUMP sna.scr\n270 run test.z80\n330 $DUMP z80.scr\n331 quit\n"
check_screen snap sna.scr "^SNA OK$" "a .sna snapshot runs"
check_screen snap z80.scr "^Z80 OK$" "a .z80 snapshot runs"
# libspectrum 1.9.0 puts a .sp 16K too high; gen_fuse.sh corrects it.
run snapsp "machine=48" "200 run test.sp\n260 $DUMP sp.scr\n261 quit\n"
check_screen snapsp sp.scr "^SP OK$" "a .sp snapshot runs"

echo "Compressed files (zlib)"
run zlib "machine=48" "200 run test.szx\n260 $DUMP szx.scr\n270 run test.zip\n330 $DUMP zip.scr\n340 run test.tap.gz\n640 $DUMP gz.scr\n641 quit\n"
check_screen zlib szx.scr "^SZX OK$" "a .szx with compressed memory runs"
check_screen zlib zip.scr "^ZIP OK$" "a snapshot in a .zip runs"
check_screen zlib gz.scr "^TAPE OK$" "a gzipped tape loads and runs"
run snap128 "machine=128" "200 run test.sna\n260 $DUMP sna.scr\n261 quit\n"
check_screen snap128 sna.scr "^SNA OK$" "a 48K snapshot opened on a 128 runs"

echo "Saving to disk"
# savedisk NAME FILE SCRIPT: opens FILE on a +3, resets it (the disk stays
# in), chooses +3 BASIC, types a program, and saves it to the disk.
savedisk() {
    run "$1" "machine=plus3" "200 run $2\n$(keys 600 10 $K_F10)$(keys 900 15 $K_DOWN $K_ENTER)1000 type 10 print 6*7\\\\n\n1200 type save \"a:x\"\\\\n\n$3"
}
unchanged() { cmp -s "$FILES/$2" "$OUT/$1/$2"; }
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

echo "Resets"
run reset "machine=48" "200 type p2+2\\\\n\n$(keys 300 10 $K_F10)500 $DUMP soft.scr\n510 type p2+2\\\\n\n600 key $K_LSHIFT 1\n$(keys 601 10 $K_F10)615 key $K_LSHIFT 0\n800 $DUMP hard.scr\n810 type p2+2\\\\n\n900 webui coldstart\n1100 $DUMP web.scr\n1101 quit\n"
check_screen reset soft.scr "© 1982 Sinclair Research Ltd" "F10 resets"
check_screen reset hard.scr "© 1982 Sinclair Research Ltd" "Shift+F10 resets"
check_screen reset web.scr "© 1982 Sinclair Research Ltd" "the web UI's cold start resets"
check_log reset "Web UI: hard reset" "the web UI's request was done"

echo "Full speed"
# FRAMES (23672) counts the Spectrum's frames: far more of them at full speed.
run speed "machine=48" "200 dump 23672 2 a.bin\n500 dump 23672 2 b.bin\n$(keys 510 10 $K_F11)520 dump 23672 2 c.bin\n820 dump 23672 2 d.bin\n821 quit\n"
frames() { python3 -I -c "import sys; a = open(sys.argv[1], 'rb').read(); b = open(sys.argv[2], 'rb').read(); print((b[0] + 256 * b[1] - a[0] - 256 * a[1]) % 65536)" "$OUT/speed/$1" "$OUT/speed/$2"; }
normal=$(frames a.bin b.bin); fast=$(frames c.bin d.bin)
if [ "$normal" -ge 240 ] && [ "$normal" -le 260 ]; then
    pass "speed: 300 frames of a 60 Hz display are 250 of the Spectrum's ($normal)"
else
    fail speed "300 display frames ran $normal Spectrum frames, not about 250"
fi
if [ "$fast" -gt $((normal * 2)) ]; then
    pass "speed: F11 runs it at full speed ($fast frames)"
else
    fail speed "F11: $fast frames against $normal"
fi

echo "The menu"
# The main menu opens on Open a File; below it are Save Snapshot, Tape and Machine.
run menuopen "machine=48" "$(keys 200 15 $K_F12 $K_ENTER 23 $K_ENTER)400 $DUMP a.scr\n401 audio\n402 quit\n"
check_screen menuopen a.scr "^SNA OK$" "Open a File opens a snapshot (T jumps to test.sna)"
check_audio menuopen
run menutape "machine=48" "$(keys 200 15 $K_F12 $K_DOWN $K_DOWN $K_ENTER $K_ENTER 23 $K_ENTER $K_ESC $K_ESC)400 type j\"\"\\\\n\n700 $DUMP a.scr\n701 quit\n"
check_screen menutape a.scr "^TAPE OK$" "Tape, Insert a Tape, then LOAD \"\" loads it"
run menumachine "machine=48" "$(keys 200 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_ENTER)600 $DUMP a.scr\n601 quit\n"
check_screen menumachine a.scr "© 1986 Sinclair Research Ltd" "Machine changes a 48K to a 128"
if grep -q '^machine=128$' "$OUT/menumachine/bmspectrum.cfg" 2>/dev/null; then
    pass "menumachine: the choice is saved in bmspectrum.cfg"
else
    fail menumachine "bmspectrum.cfg: $(cat "$OUT/menumachine/bmspectrum.cfg" 2>/dev/null | tr '\n' ' ')"
fi
# The menu names the machine that runs: a 48K, when the one set has no ROMs
# or a snapshot brought it. Choosing it then sets it.
run menufallback "machine=pentagon" "100 key 40 1\n103 key 40 0\n$(keys 300 15 $K_F12 $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_ENTER)500 quit\n"
if grep -q '^machine=48$' "$OUT/menufallback/bmspectrum.cfg" 2>/dev/null; then
    pass "menufallback: Machine starts on the 48K running in place of a Pentagon"
else
    fail menufallback "bmspectrum.cfg: $(cat "$OUT/menufallback/bmspectrum.cfg" 2>/dev/null | tr '\n' ' ')"
fi
run menuwait "machine=48" "$(keys 200 10 $K_F12)800 audio\n801 quit\n"
check_audio menuwait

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
TORATE="$K_F12 $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_DOWN $K_ENTER $K_DOWN $K_DOWN $K_DOWN $K_ENTER"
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

echo "Rotation"
run rotate "machine=48 rotate=90" "100 quit\n"
check_log rotate "view 240x320" "rotate=90 shows the picture on its side"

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
    soft tap 4 48
    soft tzx 4 128
    soft z80 4 48
    soft sna 2 48
    soft szx 2 128
    soft sp 2 48
    soft pzx 2 48
    soft csw 2 48
    soft dsk 3 plus3
    soft mgt 1 48
fi

echo
if [ $FAILED -eq 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
fi
exit $((FAILED > 0))
