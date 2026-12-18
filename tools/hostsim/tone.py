#!/usr/bin/env python3
#
# tone.py WAV
#
# The pitch of the loudest tone in a 16-bit mono WAV (the simulator's
# BMSPECTRUM_SIM_WAV): in its loudest half second, the frequency found by
# autocorrelation, and how loud it is (RMS). Prints "FREQ RMS", or "0 0"
# for silence.
#
# This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

import struct
import sys
import wave


def main():
    w = wave.open(sys.argv[1], 'rb')
    rate = w.getframerate()
    data = w.readframes(w.getnframes())
    samples = struct.unpack('<%dh' % (len(data) // 2), data)
    win = rate // 2
    best, best_rms = 0, 0.0
    for start in range(0, max(1, len(samples) - win), win // 4):
        chunk = samples[start:start + win]
        mean = sum(chunk) / max(1, len(chunk))
        rms = (sum((s - mean) ** 2 for s in chunk) / max(1, len(chunk))) ** 0.5
        if rms > best_rms:
            best, best_rms = start, rms
    if best_rms < 50:
        print('0 0')
        return
    chunk = samples[best:best + win]
    mean = sum(chunk) / len(chunk)
    x = [s - mean for s in chunk]
    n = len(x) // 2
    # Lags for 50 Hz to 2 kHz; the first strong peak is the period.
    lo, hi = rate // 2000, rate // 50
    scores = []
    for lag in range(lo, hi):
        scores.append(sum(x[i] * x[i + lag] for i in range(0, n, 2)))
    peak = max(scores)
    lag = next(lo + i for i, sc in enumerate(scores)
               if sc > 0.9 * peak and (i == 0 or sc >= scores[i - 1])
               and (i + 1 == len(scores) or sc >= scores[i + 1]))
    print('%.1f %.0f' % (rate / lag, best_rms))


if __name__ == '__main__':
    main()
