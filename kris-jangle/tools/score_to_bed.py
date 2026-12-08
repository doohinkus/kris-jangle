#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Derive the bed's tune and bass lines from the committed score reading.

The waiting screens' Silent Night keeps its melody and bass exactly as the
homr reading of the printed score wrote them (art/silent-night.musicxml);
this prints those two lines in tracks/silent-night.txt's NOTE:STEPS form.
The first eight bars are the loop -- one full period, ending on its own
half cadence. The tune is the score's highest sounding note at each onset
(with rests where the voice has none), an onset per column of eighths; the
bass is each bar's lowest sounding note, written an octave below the
score's left hand, which sits an octave above the bed's bass register.
The chords and percussion are arrangement by definition and stay in the
track file's own hands.

    python3 tools/score_to_bed.py            # prints the two lines
"""
import pathlib
import sys
import xml.etree.ElementTree as ET

BASE = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(BASE / "tools"))
import musicxml_to_midi as mx          # noqa: E402

NAMES = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]
# flats, never sharps: tracks/*.txt reads '#' as its comment marker
E = 128                                 # ticks per eighth at tpqn 256
BARS, BEATS = 8, 6                      # the loop: eight 3/4 bars of eighths
END = BARS * BEATS


def steps(p):
    return NAMES[p % 12] + str(p // 12 - 1)


def words(notes):
    """The tune line: top voice per onset, rests for its silences."""
    onsets = {}
    for o, d, p, _ in notes:
        e = o // E
        if e < END and (e not in onsets or p > onsets[e][0]):
            onsets[e] = (p, min(d // E, END - e))
    out, at = [], 0
    for i in sorted(onsets):
        if i < at:
            continue                    # a re-articulation inside a longer note
        p, d = onsets[i]
        if i > at:
            out.append(f"-:{i - at}")
        out.append(f"{steps(p)}:{d}")
        at = i + d
    if at < END:
        out.append(f"-:{END - at}")
    return " ".join(out)


def bass_line(notes):
    """The bass line: each bar's lowest sounding note, one octave down."""
    out = []
    for bar in range(BARS):
        sounding = [p for o, d, p, _ in notes if bar * BEATS <= o // E < (bar + 1) * BEATS]
        out.append(f"{steps(min(sounding) - 12)}:{BEATS}")
    return " ".join(out)


def main():
    root = ET.parse(BASE / "art" / "silent-night.musicxml").getroot()
    _, notes = mx.parse_parts(root)[0]
    notes = sorted(n for n in notes if n[0] // E < END)
    print("tune " + words(notes))
    print("bass " + bass_line(notes))


if __name__ == "__main__":
    main()
