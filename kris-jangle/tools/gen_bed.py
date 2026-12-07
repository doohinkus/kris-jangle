#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Compile the background carol's text track into a C header.

The FM-1 has no music file reader, so the track is turned into small arrays
here, at build time, and committed as a C header (like qr_data.h and
chord_data.h). The app plays it with its own synth voices, quietly, on the
screens where the game waits for the player.

The text format is Kris Jangle's own, in the spirit of the NOTE:STEPS idea our
reference used; no code or arrangement was taken from that GPL project.

Usage: python3 tools/gen_bed.py          (from the app's directory)
Writes: bed_data.h
        python3 tools/gen_bed.py --check checks that bed_data.h is up to date
"""
import argparse
import pathlib
import re
import sys

BASE = pathlib.Path(__file__).resolve().parent.parent
TRACK = BASE / "tracks" / "silent-night.txt"
HEADER = BASE / "bed_data.h"

PC = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
NOTE_RE = re.compile(r"^([A-Ga-g])([#b]?)(-?\d+)$")
CHORD_RE = re.compile(r"^([A-Ga-g])([#b]?)(maj7|m7|m|7)?$")
QUALITY = {"": (0, 4, 7), "m": (0, 3, 7), "7": (0, 4, 7, 10),
           "m7": (0, 3, 7, 10), "maj7": (0, 4, 7, 11)}


def midi(text):
    """a track note like G4 or A#3 as a MIDI number; '-' is BED_REST"""
    if text == "-":
        return 255
    m = NOTE_RE.match(text)
    if not m:
        raise ValueError(f"bad note {text!r}")
    name, accidental, octave = m.groups()
    n = 12 * (int(octave) + 1) + PC[name.upper()]
    if accidental == "#":
        n += 1
    elif accidental == "b":
        n -= 1
    if not 36 <= n <= 96:
        raise ValueError(f"note {text!r} is outside MIDI 36..96")
    return n


def chord_notes(text):
    """a chord like Am as three MIDI notes in the piano's middle octave"""
    m = CHORD_RE.match(text)
    if not m:
        raise ValueError(f"bad chord {text!r}")
    name, accidental, quality = m.groups()
    root = 60 + PC[name.upper()] + (1 if accidental == "#" else -1 if accidental == "b" else 0)
    return [root + iv for iv in QUALITY[quality or ""][:3]]


def parse(path):
    """read the header fields and the tune/bass/chord/percussion lines"""
    meta, lines = {}, {}
    for lineno, raw in enumerate(path.read_text().splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        words = line.split(None, 1)
        if len(words) != 2:
            raise SystemExit(f"line {lineno}: {words[0]!r} needs a value")
        key, value = words
        if key in ("name", "tempo", "beats", "bars", "fade_in", "fade_out", "pause"):
            if key in meta:
                raise SystemExit(f"line {lineno}: {key} appears twice")
            meta[key] = value
        elif key in ("tune", "bass", "chords"):
            if key in lines:
                raise SystemExit(f"line {lineno}: {key} appears twice")
            notes = []
            for word in value.replace("|", " ").split():
                label, sep, steps = word.partition(":")
                if not sep or not steps.isdigit() or int(steps) < 1 or int(steps) > 255:
                    raise SystemExit(f"line {lineno}: {word!r} is not a NOTE:STEPS entry")
                try:
                    notes.append((chord_notes(label) if key == "chords" else midi(label),
                                  int(steps)))
                except ValueError as err:
                    raise SystemExit(f"line {lineno}: {err}")
            lines[key] = notes
        elif key in ("kick", "shaker"):
            if key in lines:
                raise SystemExit(f"line {lineno}: {key} appears twice")
            lines[key] = value.replace("|", "")
        else:
            raise SystemExit(f"line {lineno}: unknown field {key!r}")
    for key in ("name", "tempo", "beats", "bars", "fade_in", "fade_out", "pause",
                "tune", "bass", "chords", "kick", "shaker"):
        if key not in meta and key not in lines:
            raise SystemExit(f"{path}: missing {key}")
    for key in ("tempo", "beats", "bars", "fade_in", "fade_out", "pause"):
        if not meta[key].isdigit():
            raise SystemExit(f"{key} must be a whole number, got {meta[key]!r}")
    if any(int(meta[k]) > 10000 for k in ("fade_in", "fade_out", "pause")):
        raise SystemExit("fade_in, fade_out and pause must be at most 10000 ms")
    if any(int(meta[k]) == 0 for k in ("fade_in", "fade_out")):
        raise SystemExit("fade_in and fade_out must be at least 1 ms")
    tempo, beats, bars = (int(meta[k]) for k in ("tempo", "beats", "bars"))
    if not 30 <= tempo <= 240 or not 1 <= beats <= 16 or not 1 <= bars <= 64:
        raise SystemExit("tempo 30..240, beats 1..16, bars 1..64")
    total = beats * bars
    for key in ("tune", "bass", "chords"):
        steps = sum(length for _, length in lines[key])
        if steps != total:
            raise SystemExit(f"{key} lasts {steps} eighths, not {total}")
    for key in ("kick", "shaker"):
        raw = lines[key]
        if len(raw) != total:
            raise SystemExit(f"{key} has {len(raw)} steps, not {total}")
        hits = []
        for ch in raw:
            if ch == ".":
                hits.append(0)
            elif ch.isdigit() and "1" <= ch <= "9":
                hits.append(int(ch))
            else:
                raise SystemExit(f"{key}: {ch!r} is not '.' or a hit 1..9")
        lines[key] = hits
    return meta, lines, tempo, beats, bars


def build():
    meta, lines, tempo, beats, bars = parse(TRACK)
    step_ms = (60000 + tempo) // (2 * tempo)      # one eighth-note, rounded
    out = [
        "/* SPDX-License-Identifier: MPL-2.0",
        " * Copyright (C) 2026 Charles Vestal */",
        "/* GENERATED by tools/gen_bed.py from tracks/silent-night.txt.",
        " * A quiet arrangement of a public-domain carol for the waiting screens.",
        " * Edit the text and re-run the generator; do not edit this header. */",
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"#define BED_NAME \"{meta['name']}\"",
        f"#define BED_STEP_MS {step_ms}u             /* an eighth at {tempo} BPM */",
        f"#define BED_BARS {bars}u",
        f"#define BED_STEPS {beats * bars}u",
        f"#define BED_FADE_IN_MS {meta['fade_in']}u",
        f"#define BED_FADE_OUT_MS {meta['fade_out']}u",
        f"#define BED_PAUSE_MS {meta['pause']}u",
        f"#define BED_REST 255u",
    ]
    for key in ("tune", "bass", "chords"):
        out.append(f"#define BED_{key.upper()}_N {len(lines[key])}u")
    out.append("")
    for key in ("tune", "bass", "chords"):
        width = 4 if key == "chords" else 2   # three notes and their length in eighths
        out.append(f"static const uint8_t BED_{key.upper()}[BED_{key.upper()}_N][{width}] = {{")
        for i, entry in enumerate(lines[key]):
            notes = entry[0] if key == "chords" else (entry[0],)
            cells = ", ".join(str(n) for n in notes) + f", {entry[1]}"
            comma = "," if i + 1 < len(lines[key]) else ""
            out.append(f"    {{{cells}}}{comma}")
        out.append("};")
        out.append("")
    for key in ("kick", "shaker"):
        out.append(f"static const uint8_t BED_{key.upper()}[BED_STEPS] = {{")
        for i in range(0, len(lines[key]), 12):
            comma = "," if i + 12 < len(lines[key]) else ""
            out.append("    " + ", ".join(str(v) for v in lines[key][i:i + 12]) + comma)
        out.append("};")
        out.append("")
    return "\n".join(out), meta, lines, tempo, beats, bars, step_ms


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", action="store_true", help="fail if the header is stale")
    args = ap.parse_args()
    text, meta, lines, tempo, beats, bars, step_ms = build()
    if args.check:
        if not HEADER.exists() or HEADER.read_text() != text:
            print(f"FAIL {HEADER.name} is stale; run python3 tools/gen_bed.py", file=sys.stderr)
            return 1
        print(f"  ok {HEADER.name} is up to date ({meta['name']}, {bars} bars)")
        return 0
    HEADER.write_text(text)
    print(f"{meta['name']}: {bars} bars of {beats} eighths, {tempo} BPM "
          f"({step_ms} ms an eighth, ~{step_ms * beats * bars / 1000:.1f} s a loop)")
    for key in ("tune", "bass"):
        print(f"{key}: " + " ".join(
            f"{'-' if n == 255 else n}:{length}" for n, length in lines[key]))
    print("chords: " + " ".join(
        f"{','.join(str(n) for n in notes)}:{length}" for notes, length in lines["chords"]))
    for key in ("kick", "shaker"):
        print(f"{key}: " + "".join(str(v) if v else "." for v in lines[key]))
    print(f"wrote {HEADER.relative_to(BASE)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
