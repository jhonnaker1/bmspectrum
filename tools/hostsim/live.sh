#!/bin/bash
#
# Runs BMSpectrum in the host simulator in real time, shown in a web page:
#
#   tools/hostsim/live.sh [ROM_DIRECTORY] [PORT]
#
# then open http://127.0.0.1:PORT/ (default port 8064); the web UI, as on the
# Pi, is at the next port (8065). ROM_DIRECTORY holds
# the Spectrum's ROMs; without it, the ones BMSpectrum ships (sdcard/roms)
# are used. The simulator's SD card is tools/hostsim/out/live: put tapes,
# snapshots and disks there (run_tests.sh empties tools/hostsim/out).
# Choosing Reboot (or Shut Down) in the menu starts it again. Ctrl+C stops
# it.
#
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROMS=${1:-$HERE/../../sdcard/roms}
ROMS=$(cd "$ROMS" && pwd) || exit 1
PORT=${2:-8064}
CARD=$HERE/out/live

make -s -C "$HERE" -j4 || exit 1

mkdir -p "$CARD"/{tapes,snapshots,disks}
rm -f "$CARD/roms"
ln -s "$ROMS" "$CARD/roms"

cd "$CARD" || exit 1
while true; do
    BMSPECTRUM_LIVE=$PORT BMSPECTRUM_WEB=$((PORT + 1)) BMSPECTRUM_CMDLINE="root=$CARD ${BMSPECTRUM_CMDLINE:-}" \
        "$HERE/build/bmspectrum_sim" < /dev/null
    status=$?
    [ $status -ne 0 ] && exit $status
    echo "[live] restarting"
    sleep 1
done
