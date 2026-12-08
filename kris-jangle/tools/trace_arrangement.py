#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Trace the arrangement the app actually schedules, note by note.

The host build prints one ARRTRACE line for every event sc_tick() plays when
FM1B_ARR_TRACE is set: its pitch, voice class, velocity, written length, the
voice slot used, and the note that slot displaced (if any). This is the runtime
half of the Step-1 harness; check_arrays.py is the static half.

    python3 tools/trace_arrangement.py songs/jingle-bells.txt
    python3 tools/trace_arrangement.py songs/carol-of-the-bells.txt --ms 8000
    python3 tools/trace_arrangement.py songs/deck-the-halls.txt --check

The trace is written as CSV to build/tests/arrangement/<song>.csv, and the
lead notes are compared with the strongest note at each onset in the MIDI.
--check fails on a missing or failed run; --strict also fails on mismatches
(the known bug makes those expected until Step 2).
"""
import argparse
import os
import pathlib
import subprocess
import sys
import tempfile

BASE = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(BASE / "tools"))
import audition  # noqa: E402  (tools/ is not a package)
import check_arrays as check  # noqa: E402

HOST = BASE / "build/host/kris-jangle_host"
FIELDS = ("idx", "p", "w", "v", "l", "slot", "steal", "sw")
CLASS = ("lead", "chord", "bass")


def parse(stdout):
    events = []
    for line in stdout.splitlines():
        if not line.startswith("ARRTRACE "):
            continue
        event = {}
        for word in line.split()[1:]:
            key, _, value = word.partition("=")
            try:
                event[key] = int(value)
            except ValueError:
                pass
        if all(key in event for key in FIELDS):
            events.append(event)
    return events


def script_for(song, slot, ms):
    frames = audition.sysex_frames(audition.fields(song), slot)
    lines = ["wait 800"] + ["sysex " + " ".join(f"{b:02X}" for b in f) for f in frames]
    lines += ["tap SEQ", "wait 60"]
    turn = 1 if slot > 1 else -1          # sc_rec starts on Deck (slot 1)
    for _ in range(abs(slot - 1)):
        lines += [f"turn PRESET {turn}", "wait 20"]
    lines += ["tap PLAY", f"wait {ms}"]
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("song", type=pathlib.Path, help="a songs/*.txt file")
    ap.add_argument("--slot", type=int, default=1, help="carol slot 0..3 (default: 1, Deck the Halls)")
    ap.add_argument("--ms", type=int, default=6000, help="milliseconds of playback to trace")
    ap.add_argument("--out", type=pathlib.Path, help="CSV path (default: build/tests/arrangement/<song>.csv)")
    ap.add_argument("--check", action="store_true", help="fail on a missing or failed run")
    ap.add_argument("--strict", action="store_true", help="fail if the lead notes do not match the MIDI")
    a = ap.parse_args()
    if not HOST.exists():
        sys.exit(f"{HOST} is missing; run: tools/build.py kris-jangle --host")
    if not 0 <= a.slot < 4:
        sys.exit("--slot must be 0..3")
    out = a.out or BASE / "build/tests/arrangement" / (a.song.stem + ".csv")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        sf = pathlib.Path(td) / "script.txt"
        sf.write_text(script_for(a.song, a.slot, a.ms))
        env = dict(os.environ, FM1B_ARR_TRACE="1")
        r = subprocess.run([str(HOST), str(sf), str(out.parent)],
                           capture_output=True, text=True, env=env)
    failed = r.returncode or "EXPECTATIONS FAILED" in r.stdout
    events = parse(r.stdout)
    if not events:
        sys.exit("no ARRTRACE lines: was the host built with the trace?\n" + r.stdout + r.stderr)

    with out.open("w") as f:
        f.write(",".join(FIELDS) + "\n")
        for e in events:
            f.write(",".join(str(e[k]) for k in FIELDS) + "\n")

    steals = [e for e in events if e["steal"] >= 0]
    high = [e for e in events if e["w"] == 0 and e["p"] >= check.HIGH]
    leads = [e["p"] for e in events if e["w"] == 0]
    name = check.gen.ORDER[a.slot][0]
    rule = check.rule_leads(name) or check.expected_leads(name)
    expected = [p for _, p in rule]
    highest = [p for _, p in check.top_leads(name)]
    paired = list(zip(leads, expected))
    mismatch = [i for i, (got, want) in enumerate(paired) if got != want]

    print(f"{out}  ({len(events)} events, {len(steals)} steals"
          f" = {len(steals) / (a.ms / 1000.0):.1f}/s)")
    if steals:
        victims, classes = {}, {}
        for e in steals:
            victims[e["steal"]] = victims.get(e["steal"], 0) + 1
            cls = CLASS[e["sw"]] if 0 <= e["sw"] < len(CLASS) else str(e["sw"])
            classes[cls] = classes.get(cls, 0) + 1
        print("  stolen classes: " + ", ".join(f"{c}: {n}" for c, n in classes.items()))
        print("  stolen pitches: " + ", ".join(f"{p}x{n}" for p, n in
                                               sorted(victims.items(), key=lambda kv: -kv[1])[:12]))
    if high:
        print(f"  high lead notes (>= {check.HIGH}): "
              + ", ".join(f"[{e['idx']}]{e['p']}" for e in high[:12]))
    if expected:
        print(f"  notes sounded, app : {' '.join(str(x) for x in leads[:32])}")
        print(f"  melody rule     : {' '.join(str(x) for x in expected)}")
        print(f"  MIDI highest    : {' '.join(str(x) for x in highest)}")
        print(f"  off the onset's loudest: {len(mismatch)} of {len(paired)}"
              " (faithful playback sounds every note, not just the loudest)")

    if failed:
        print(r.stdout + r.stderr, file=sys.stderr)
        return 1
    if a.strict and mismatch:
        print(f"FAIL {len(mismatch)} onsets sound no note that is their loudest", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
