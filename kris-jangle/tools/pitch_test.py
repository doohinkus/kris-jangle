#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Measure the piano's pitch on isolated notes, through the real app.

A dense arrangement has several notes in every analysis window, so it cannot
tell a wrong pitch from a different note. This plays one key at a time, records
a short WAV, and measures its fundamental against equal temperament.

    python3 tools/pitch_test.py

The host writes 16-bit stereo WAVs at 44.1 kHz; no dependencies beyond the
standard library. The key for a note is note - 53 (app.c's key map).
"""
import argparse
import array
import math
import pathlib
import subprocess
import sys
import tempfile
import wave

BASE = pathlib.Path(__file__).resolve().parent.parent
HOST = BASE / "build/host/kris-jangle_host"
OUT = BASE / "build/tests/pitch"
NOTES = (60, 64, 67, 72, 76, 79)          # C4, E4, G4, C5, E5, G5


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12.0)


def goertzel(block, rate, f):
    c = 2 * math.cos(2 * math.pi * f / rate)
    q1 = q2 = 0.0
    mean = sum(block) / len(block)
    for x in block:
        q0 = x - mean + c * q1 - q2
        q2, q1 = q1, q0
    return q1 * q1 + q2 * q2 - c * q1 * q2


def inharmonic(path, note, start=0.06, win=3072, span=8000.0):
    """The strongest peak above the note that is no harmonic of it: what a clip
    read faster than its own rate leaves behind. A fold lands between the
    partials, so a harsh note shows a big inharmonic peak where a clean one
    shows only the clip's own noise. Measured above the fundamental, because
    the Silent Night bed's notes are below it.
    -> (frequency, level in dB below the fundamental's peak) or None."""
    with wave.open(str(path), "rb") as w:
        rate, ch = w.getframerate(), w.getnchannels()
        raw = array.array("h")
        raw.frombytes(w.readframes(w.getnframes()))
    if sys.byteorder != "little":
        raw.byteswap()
    samples = [raw[i] for i in range(0, len(raw), ch)]
    s = int(start * rate)
    block = samples[s:s + win]
    if len(block) < win // 2:
        return None
    f0 = hz(note)
    top = min(span, rate / 2.0 * 0.95)
    step = 10
    ref = max(goertzel(block, rate, f0 * 2 ** (c / 1200.0)) for c in range(-60, 61, 5))
    scan = [float(i) for i in range(max(step, int(f0 * 1.15 / step) * step), int(top), step)]
    p = [goertzel(block, rate, f) for f in scan]
    worst, worst_p = None, -1.0
    for i, (f, vp) in enumerate(zip(scan, p)):
        if vp <= 0.0:
            continue
        near = min(abs(1200.0 * math.log2(f / (k * f0))) for k in range(1, 11) if k * f0 < top)
        if near <= 60.0:                       # a partial, or its skirt: not a fold
            continue
        left = p[i - 1] if i else vp
        right = p[i + 1] if i + 1 < len(p) else vp
        if vp < left or vp < right:
            continue
        if vp > worst_p:
            worst, worst_p = f, vp
    if worst is None:
        return (0.0, -200.0)
    db = 10.0 * math.log10(max(worst_p, 1e-9) / max(ref, 1e-9))
    return (worst, db)


def measure(path, target, start=0.04, win=8192, step=5):
    """Goertzel around target, +/- 150 cents, and a broad peak list."""
    with wave.open(str(path), "rb") as w:
        rate, ch = w.getframerate(), w.getnchannels()
        raw = array.array("h")
        raw.frombytes(w.readframes(w.getnframes()))
    if sys.byteorder != "little":
        raw.byteswap()
    samples = [raw[i] for i in range(0, len(raw), ch)]
    s = int(start * rate)
    block = samples[s:s + win]
    if len(block) < win // 2:
        return None, []
    mean = sum(block) / len(block)

    def power(f):
        c = 2 * math.cos(2 * math.pi * f / rate)
        q1 = q2 = 0.0
        for x in block:
            q0 = x - mean + c * q1 - q2
            q2, q1 = q1, q0
        return q1 * q1 + q2 * q2 - c * q1 * q2

    near = [(power(target * 2 ** (cents / 1200.0)), cents)
            for cents in range(-150, 151, step)]
    vp, cents = max(near)
    broad = [(f, power(f)) for f in range(100, 2000, 2)]
    broad.sort(key=lambda kv: -kv[1])
    peaks = [(f, math.sqrt(v) / len(block)) for f, v in broad[:4]]
    return (target * 2 ** (cents / 1200.0), math.sqrt(max(vp, 0.0)) / len(block), cents), peaks


def arrangement_run(note, ms):
    """Play one arrangement note through Santa Clause, in slot 0, and measure it."""
    token = f"00{note:02X}04640"                 # dt 0, pitch, len 4 eighths, vel 100, voice 0
    frame = [0xF0, 0x7D, 0x53, 2, 0, 0, 1] + [ord(c) for c in token] + [0xF7]
    lines = ["wait 7500", "sysex " + " ".join(f"{b:02X}" for b in frame),
             "tap SEQ", "wait 60", "turn PRESET -1", "wait 60", "tap PLAY",
             "wait 400", f"wav arr{note}.wav", f"wait {ms}", "wavstop"]
    with tempfile.TemporaryDirectory() as td:
        sf = pathlib.Path(td) / "script.txt"
        sf.write_text("\n".join(lines) + "\n")
        r = subprocess.run([str(HOST), str(sf), str(OUT)], capture_output=True, text=True)
    if r.returncode or "EXPECTATIONS FAILED" in r.stdout:
        print(r.stdout + r.stderr, file=sys.stderr)
        return False
    got, _ = measure(OUT / f"arr{note}.wav", hz(note), start=0.30)  # after the FM strike dies down
    if got is None:
        print(f"  {note}: no WAV", file=sys.stderr)
        return False
    f, amp, cents = got
    inh = inharmonic(OUT / f"arr{note}.wav", note, start=0.10)
    print(f"  arr {note:3d}  {hz(note):8.1f}  {f:8.1f}  {cents:+6.0f}c  {amp:5.0f}"
          + (f"   fold: {inh[0]:.0f} Hz at {inh[1]:+.1f} dB" if inh else ""))
    return abs(cents) <= 25


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ms", type=int, default=600, help="WAV length per note")
    ap.add_argument("--arr", action="store_true", help="measure a one-note MIDI arrangement, not the player")
    ap.add_argument("--check", action="store_true", help="fail if C4 or E5 is more than 25 cents off")
    args = ap.parse_args()
    if not HOST.exists():
        sys.exit(f"{HOST} is missing; run: tools/build.py kris-jangle --host")
    OUT.mkdir(parents=True, exist_ok=True)
    if args.arr:
        ok = True
        for note in (60, 76):
            ok = arrangement_run(note, args.ms) and ok
        return 0 if ok else 1
    if args.check:
        lines = ["wait 7500"]                 # Santa's boot clip is ~7 s
        for note in (60, 76):
            key = note - 53
            lines += [f"key {key} down", "wait 30", f"wav n{note}.wav",
                      f"wait {args.ms}", "wavstop", f"key {key} up", "wait 100"]
        with tempfile.TemporaryDirectory() as td:
            sf = pathlib.Path(td) / "script.txt"
            sf.write_text("\n".join(lines) + "\n")
            r = subprocess.run([str(HOST), str(sf), str(OUT)], capture_output=True, text=True)
        if r.returncode or "EXPECTATIONS FAILED" in r.stdout:
            print(r.stdout + r.stderr, file=sys.stderr)
            return 1
        for note in (60, 76):
            got, _ = measure(OUT / f"n{note}.wav", hz(note))
            if got is None or abs(got[2]) > 25:
                print(f"FAIL MIDI {note}: {'no WAV' if got is None else f'{got[2]:+.0f} cents'}",
                      file=sys.stderr)
                return 1
        print("  ok piano plays C4 and E5 within 25 cents")
        return 0

    print("note  expected   measured    error   amp   other peaks (Hz)")
    for note in NOTES:
        key = note - 53
        if not 0 <= key < 24:
            print(f"  {note}: no key in 0..23")
            continue
        name = f"n{note}.wav"
        script = "\n".join([
            "wait 7500",                      # Santa's boot clip is ~7 s: let it finish
            f"key {key} down",
            "wait 30",
            f"wav {name}",
            f"wait {args.ms}",
            "wavstop",
            f"key {key} up",
            "wait 100",
        ]) + "\n"
        with tempfile.TemporaryDirectory() as td:
            sf = pathlib.Path(td) / "script.txt"
            sf.write_text(script)
            r = subprocess.run([str(HOST), str(sf), str(OUT)], capture_output=True, text=True)
        if r.returncode or "EXPECTATIONS FAILED" in r.stdout:
            print(f"  {note}: host failed\n{r.stdout}\n{r.stderr}")
            continue
        got, peaks = measure(OUT / name, hz(note))
        if got is None:
            print(f"  {note}: short WAV")
            continue
        f, amp, cents = got
        print(f"  {note:3d}  {hz(note):8.1f}  {f:8.1f}  {cents:+6.0f}c  {amp:5.0f}  "
              + " ".join(f"{p}({a:.0f})" for p, a in peaks))
        print(f"       file: {OUT / name}   (use --arr for the fold: the bed sounds under these)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
