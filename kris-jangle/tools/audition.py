#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Hear an edited song through the real app: edit, run this, hit play.

    python3 tools/audition.py songs/my-song.txt
    python3 tools/audition.py songs/my-song.txt --knobs 7,7,7 --slot 1

It loads the text into a carol slot with the same SysEx the browser uses, runs
the host simulator, and writes a WAV. No firmware rebuild or emulator needed.
Build the host once with: tools/build.py kris-jangle --host
"""
import argparse
import pathlib
import subprocess
import sys
import tempfile

BASE = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(BASE / "tools"))
from gen_songs import parse, ORDER  # noqa: E402

HOST = BASE / "build/host/kris-jangle_host"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("song", type=pathlib.Path, help="a songs/*.txt file")
    ap.add_argument("--slot", type=int, default=1, help="carol slot 0..3 (default: 1, Deck the Halls)")
    ap.add_argument("--knobs", default="1,1,1", help="K1,K2,K3 levels 1..10, e.g. 7,6,6")
    ap.add_argument("--ms", type=int, default=3000, help="seconds of audio * 1000")
    ap.add_argument("--out", type=pathlib.Path, help="where to put the WAV (default: build/tests/audition/)")
    a = ap.parse_args()
    if not HOST.exists():
        sys.exit(f"{HOST} is missing; run: tools/build.py kris-jangle --host")
    _, notes, bass = parse(a.song)
    if not 0 <= a.slot < len(ORDER):
        sys.exit(f"--slot must be 0..3")
    knobs = [int(x) for x in a.knobs.split(",")]
    if len(knobs) != 3 or any(not 1 <= k <= 10 for k in knobs):
        sys.exit("--knobs needs three levels, each 1..10")
    text = "notes " + " ".join(f"{n}:{d}" for n, d in notes) + " bass " + " ".join(f"{n}:{d}" for n, d in bass)
    frame = [0xF0, 0x7D, 0x53, 0x01, a.slot] + [ord(c) for c in text] + [0xF7]
    out = a.out or BASE / "build/tests/audition" / (a.song.stem + ".wav")
    out.parent.mkdir(parents=True, exist_ok=True)
    script = ["wait 800", "sysex " + " ".join(f"{b:02X}" for b in frame), "tap SEQ", "wait 60"]
    for _ in range(a.slot - 1):
        script += ["turn PRESET 1", "wait 20"]
    for i, level in enumerate(knobs):
        for _ in range(level - 1):          # level 1 is clean: no turns
            script += [f"turn K{i + 1} 1", "wait 20"]
    script += [f"wav {out.name}", "tap PLAY", f"wait {a.ms}", "wavstop"]
    with tempfile.TemporaryDirectory() as td:
        sf = pathlib.Path(td) / "script.txt"
        sf.write_text("\n".join(script) + "\n")
        r = subprocess.run([str(HOST), str(sf), str(out.parent)], capture_output=True, text=True)
    if "EXPECTATIONS FAILED" in r.stdout or r.returncode:
        sys.exit(r.stdout + r.stderr)
    print(f"{out}\n  afplay {pathlib.Path(out).resolve().relative_to(BASE.parent)}")


if __name__ == "__main__":
    main()
