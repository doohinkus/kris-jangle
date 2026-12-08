#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Hear an edited carol through the real app: edit, run this, hit play.

    python3 tools/audition.py songs/my-song.txt
    python3 tools/audition.py songs/my-song.txt --knobs 7,7,7

A generated songs/*.txt carries an "arr" line with every MIDI note: it is sent
as a full arrangement (opcode 2). A plain file with notes/bass is sent as a
32-note lead override (opcode 1). Both are RAM-only. Build the host once with:
tools/build.py kris-jangle --host
"""
import argparse
import pathlib
import subprocess
import sys
import tempfile

BASE = pathlib.Path(__file__).resolve().parent.parent
HOST = BASE / "build/host/kris-jangle_host"


def fields(path):
    out = {}
    for raw in path.read_text().splitlines():
        line = raw.split("#", 1)[0].strip()
        key, _, value = line.partition(" ")
        if key in ("notes", "bass", "arr"):
            out[key] = value.replace("|", " ").split()
    return out


def sysex_frames(f, slot):
    """The RAM-only SysEx frames that load a song file into a carol slot."""
    if "arr" in f:                       # a full arrangement: 55 events per frame
        events = " ".join(f["arr"]).split()
        parts = (len(events) + 54) // 55
        return [[0xF0, 0x7D, 0x53, 2, slot, part, parts]
                + [ord(c) for c in " ".join(events[part * 55:part * 55 + 55])]
                + [0xF7] for part in range(parts)]
    text = "notes " + " ".join(f["notes"]) + " bass " + " ".join(f["bass"])
    return [[0xF0, 0x7D, 0x53, 1, slot] + [ord(c) for c in text] + [0xF7]]


def wav_peaks(path, hop=0.25, win=2048, lo=40, hi=90, stride=4):
    """Strongest MIDI pitches in each window of a WAV, using Goertzel.

    The host writes 16-bit PCM at 44.1 kHz. Taking every fourth sample gives
    11 kHz, enough for these pitches, and keeps this dependency-free.
    """
    import array
    import math
    import wave
    with wave.open(str(path), "rb") as w:
        rate, ch = w.getframerate(), w.getnchannels()
        raw = array.array("h")
        raw.frombytes(w.readframes(w.getnframes()))
    if sys.byteorder != "little":
        raw.byteswap()
    fs = rate / stride
    samples = raw[0::stride]             # left channel of a stereo frame
    win = min(win, len(samples))
    if win < 128:
        return []
    pitches = list(range(lo, hi + 1))
    coeff = {p: 2 * math.cos(2 * math.pi * 440.0 * 2 ** ((p - 69) / 12.0) / fs)
             for p in pitches}
    out = []
    for start in range(0, len(samples) - win + 1, max(1, int(hop * fs))):
        block = samples[start:start + win]
        mean = sum(block) / win
        power = []
        for p in pitches:
            c = coeff[p]
            q1 = q2 = 0.0
            for x in block:
                q0 = x - mean + c * q1 - q2
                q2, q1 = q1, q0
            power.append((q1 * q1 + q2 * q2 - c * q1 * q2, p))
        power.sort(reverse=True)
        peak = max(power[0][0], 1.0)
        top = [(p, 10 * math.log10(max(v, 1.0) / peak)) for v, p in power[:3]]
        out.append((start / fs, top))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("song", type=pathlib.Path, help="a songs/*.txt file")
    ap.add_argument("--slot", type=int, default=1, help="carol slot 0..3 (default: 1, Deck the Halls)")
    ap.add_argument("--knobs", default="0,0,0", help="K1,K2,K3 levels 0..10 (0 = no effect), e.g. 7,7,7")
    ap.add_argument("--ms", type=int, default=6000, help="milliseconds of audio to capture")
    ap.add_argument("--out", type=pathlib.Path, help="where to put the WAV (default: build/tests/audition/)")
    ap.add_argument("--peaks", action="store_true", help="print the strongest pitches per window")
    a = ap.parse_args()
    if not HOST.exists():
        sys.exit(f"{HOST} is missing; run: tools/build.py kris-jangle --host")
    f = fields(a.song)
    if not 0 <= a.slot < 4:
        sys.exit("--slot must be 0..3")
    knobs = [int(x) for x in a.knobs.split(",")]
    if len(knobs) != 3 or any(not 0 <= k <= 10 for k in knobs):
        sys.exit("--knobs needs three levels, each 0..10")
    if "arr" not in f and (len(f.get("notes", [])) != 32 or len(f.get("bass", [])) != 8):
        sys.exit(f"{a.song}: need 32 notes and 8 bass, or an arr line")
    frames = sysex_frames(f, a.slot)
    out = a.out or BASE / "build/tests/audition" / (a.song.stem + ".wav")
    out.parent.mkdir(parents=True, exist_ok=True)
    script = ["wait 800"] + ["sysex " + " ".join(f"{b:02X}" for b in f) for f in frames] + ["tap SEQ", "wait 60"]
    turn = 1 if a.slot > 1 else -1          # sc_rec starts on Deck (slot 1)
    for _ in range(abs(a.slot - 1)):
        script += [f"turn PRESET {turn}", "wait 20"]
    for i, level in enumerate(knobs):
        for _ in range(level):            # level 0 is the off default: no turns
            script += [f"turn K{i + 1} 1", "wait 20"]
    script += ["tap PLAY", f"wav {out.name}", f"wait {a.ms}", "wavstop"]
    with tempfile.TemporaryDirectory() as td:
        sf = pathlib.Path(td) / "script.txt"
        sf.write_text("\n".join(script) + "\n")
        r = subprocess.run([str(HOST), str(sf), str(out.parent)], capture_output=True, text=True)
    if r.returncode or "EXPECTATIONS FAILED" in r.stdout:
        sys.exit(r.stdout + r.stderr)
    print(f"{out}\n  afplay {pathlib.Path(out).resolve().relative_to(BASE.parent)}")
    if a.peaks:
        for sec, top in wav_peaks(out):
            print(f"  {sec:5.2f}s  " + "  ".join(f"{p}:{db:5.1f}dB" for p, db in top))


if __name__ == "__main__":
    main()
