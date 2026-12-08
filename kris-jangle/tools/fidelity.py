#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Prove each record plays the tune it is named after.

Two tiers. A carol with a committed `art/<song>.musicxml` (the score it
came from) gets the **v2 whole-score check**: every note of the score --
exact pitch, onset within a sixteenth, duration within a sixteenth --
against the device data, with no transposition, octave or offset search,
because the same honest pipeline produced both sides. The other carols get
the melody search: a reference melody written from traditional
public-domain scores (ABC sources named beside each ref), matched by note
onsets, tolerant of transposition/octave/offset -- it answers the question
the slot labels can't be trusted on: is this tune actually in this record?
The bug that hid here for months -- a Jingle Bells file whose music was The
Coventry Carol -- scores near zero either way.

    python3 tools/fidelity.py              # all four, data
    python3 tools/fidelity.py --audio      # also render and measure the sound
    python3 tools/fidelity.py --strict     # nonzero exit under the threshold

--audio renders each matched carol through the host and, at the matched
onsets, asks Goertzel whether the pitch sounds and sits near the top of
the spectrum -- a melody buried under the accompaniment fails there,
which data alone never catches.
"""
import pathlib
import re
import subprocess
import sys

BASE = pathlib.Path(__file__).resolve().parent.parent
SONGS = BASE / "songs"
HEADER = BASE / "arrangement_data.h"
HOST = BASE / "build/host/kris-jangle_host"
OUT = BASE / "build/tests/fidelity"
THRESHOLD = 0.80          # fraction of reference notes that must be found
AUDIO_HEARD = 0.70        # ...and actually sound
AUDIO_TOP = 0.40          # ...and lead the spectrum at least this often

# References: (eighth, MIDI, length in eighths). Written from the scores,
# one period each; octave placement per the ABC's own register.

# Jingle Bells: reference = the homr reading of Jingle_Bells_C_Major.pdf,
# committed as art/jingle-bells.musicxml -- the score the record now comes
# from. The expected note list is read straight from it (all voices whole),
# on the app's own sixteenth grid, so this is the fidelity v2 check: every
# note, onset and duration, not just a melody line.
MUSICXML_REFS = {"jingle-bells": "jingle-bells.musicxml"}


def _musicxml_ref(fname):
    import xml.etree.ElementTree as ET
    sys.path.insert(0, str(BASE / "tools"))
    import musicxml_to_midi as mx
    root = ET.parse(BASE / "art" / fname).getroot()
    parts = mx.parse_parts(root)
    shift = mx.choose_shift(parts, 41, 77)
    ev = []
    for _, notes in parts:
        ev += [(o // 64, min(77, max(41, p + shift)), max(1, d // 64))
               for o, d, p, _ in notes]
    return sorted(ev)


JB_FULL = [(t // 2, p, (l + 1) // 2) for t, p, l in _musicxml_ref(MUSICXML_REFS["jingle-bells"])]

# Deck the Halls, trad. (ABC "Deck the Halls [D]", Thornton Rose 2001 via
# trillian.mit.edu; 16 bars; F# and C# are the key signature).
DECK_A = [(0, 69, 3), (3, 67, 1), (4, 66, 2), (6, 64, 2),
          (8, 62, 2), (10, 64, 2), (12, 66, 2), (14, 62, 2),
          (16, 64, 1), (17, 66, 1), (18, 67, 1), (19, 64, 1), (20, 66, 3), (23, 64, 1),
          (24, 62, 2), (26, 61, 2), (28, 62, 4)]
DECK = (DECK_A + [(t + 32, p, d) for t, p, d in DECK_A] +
        [(64, 64, 3), (67, 66, 1), (68, 67, 2), (70, 64, 2),
         (72, 66, 3), (75, 67, 1), (76, 69, 2), (78, 64, 2),
         (80, 66, 1), (81, 68, 1), (82, 69, 2), (84, 71, 1), (85, 73, 1), (86, 74, 2),
         (88, 73, 2), (90, 71, 2), (92, 69, 4),
         (96, 69, 3), (99, 67, 1), (100, 66, 2), (102, 64, 2),
         (104, 62, 2), (106, 64, 2), (108, 66, 2), (110, 62, 2),
         (112, 71, 1), (113, 71, 1), (114, 71, 1), (115, 71, 1), (116, 69, 3), (119, 67, 1),
         (120, 66, 2), (122, 64, 2), (124, 62, 4)])

# O Christmas Tree, trad. German (ABC "O Christmas Tree [G]", Thornton Rose /
# John Chambers, trillian.mit.edu; F# is the key signature).
OTREE = [(0, 67, 2),
         (2, 67, 1), (3, 67, 1), (4, 67, 2), (6, 69, 2),
         (8, 71, 1), (9, 71, 1), (10, 71, 3), (13, 71, 1),
         (14, 72, 1), (15, 71, 1), (16, 72, 2), (18, 76, 2),
         (20, 74, 2), (22, 72, 4),
         (28, 76, 2),
         (30, 76, 1), (31, 71, 1), (32, 76, 3), (35, 74, 1),
         (36, 74, 1), (37, 72, 1), (38, 72, 3), (41, 72, 1),
         (42, 72, 1), (43, 69, 1), (44, 74, 3), (47, 74, 1),
         (48, 74, 1), (49, 71, 1), (50, 71, 4),
         (56, 76, 2),
         (58, 67, 1), (59, 67, 1), (60, 67, 2), (62, 69, 2),
         (64, 71, 1), (65, 71, 1), (66, 71, 3), (69, 71, 1),
         (70, 72, 1), (71, 71, 1), (72, 72, 2), (74, 76, 2),
         (76, 74, 2), (78, 72, 4)]

# Ding Dong Merrily on High, trad. French 16th c. (ABC K:G after Lester's
# tune-a-day 2012, from the laymusic.org score): A section twice, B section.
MERRILY_A = ([(0, 67, 2), (2, 67, 2), (4, 69, 1), (5, 67, 1), (6, 66, 1), (7, 64, 1),
              (8, 62, 6), (14, 62, 2),
              (16, 64, 2), (18, 67, 2), (20, 67, 2), (22, 66, 2),
              (24, 67, 4), (28, 67, 4)])
MERRILY = (MERRILY_A + [(t + 32, p, d) for t, p, d in MERRILY_A] +
           [(64, 79, 3), (67, 78, 1), (68, 77, 1), (69, 78, 1), (70, 79, 1), (71, 77, 1),
            (72, 78, 3), (75, 77, 1), (76, 75, 1), (77, 76, 1), (78, 77, 1), (79, 74, 1),
            (80, 76, 3), (83, 75, 1), (84, 74, 1), (85, 75, 1), (86, 76, 1), (87, 74, 1),
            (88, 75, 3), (91, 74, 1), (92, 73, 1), (93, 74, 1), (94, 75, 1), (95, 73, 1),
            (96, 74, 3), (99, 73, 1), (100, 72, 2), (102, 72, 2),
            (104, 72, 2), (106, 75, 2), (108, 75, 2), (110, 74, 2),
            (112, 75, 4), (116, 75, 4)])

REFS = {
    "jingle-bells": [("full song", JB_FULL)],
    "deck-the-halls": [("16 bars", DECK)],
    "merrily-on-high": [("A", MERRILY_A), ("B", MERRILY)],
    "o-christmas-tree": [("period", OTREE)],
}
SLOT = {"jingle-bells": 0, "deck-the-halls": 1, "merrily-on-high": 2, "o-christmas-tree": 3}


def load_events16(name):
    """[(sixteenth, pitch, len)] straight from the generated arr line: the
    record's own grid, nothing rounded."""
    arr = [l.split(" ", 1)[1] for l in (SONGS / (name + ".txt")).read_text().splitlines()
           if l.startswith("arr ")]
    if not arr:
        return []
    t, ev = 0, []
    for tok in arr[0].split():
        t += int(tok[0:2], 16)
        ev.append((t, int(tok[2:4], 16), max(1, int(tok[4:6], 16))))
    return ev


def load_events(name):
    """[(eighths, pitch, len)] for every event of the ROM arrangement. The
    arr is on the sixteenth grid; positions round back to eighths for the
    older references -- full_check below works on the raw sixteenths."""
    return [((t + 1) // 2, p, max(1, (l + 1) // 2)) for t, p, l in load_events16(name)]


def sounding_top(ev):
    """What the ear tracks: at each eighth, the highest note still sounding.
    Searching every note anywhere lets any dense piano piece "contain" any
    tune; the top sounding voice is where the melody actually is."""
    if not ev:
        return []
    span = max(t + l for t, _, l in ev)
    top = [None] * (span + 1)
    for t, p, l in ev:
        for d in range(t, min(t + l, span + 1)):
            if top[d] is None or p > top[d]:
                top[d] = p
    return top


def melody_seq(ev):
    """The top voice collapsed to its note changes: [(eighth, pitch)]."""
    seq, prev = [], None
    top = sounding_top(ev)
    for t, p in enumerate(top):
        if p is not None and p != prev:
            seq.append((t, p))
            prev = p
    return seq


def eighth_ms():
    """Per-carol eighth length, straight from the generated header: the
    table itself is now the sixteenth (ARR_SIXTEENTH_MS), doubled here."""
    m = re.search(r"ARR_SIXTEENTH_MS\[ARR_NCAROLS\] = \{([^}]*)\}", HEADER.read_text())
    return [2 * int(x) for x in m.group(1).split(",")] if m else [250] * 4


def onset_match(ev, ref, window=1):
    """The primary test: a note of the right pitch STARTS within +-window
    eighths of each reference place, for some transposition and start.
    Onsets, not the top voice and not sustains: piano parts put the tune in
    middle voices (sustains and tops both lie), but nothing else starts
    where the melody starts. Measured: the true songs score 94..100%, the
    Coventry Carol impersonating Jingle Bells scores 46%."""
    starts = {}
    for t, p, _ in ev:
        starts.setdefault(t, set()).add(p)
    span = max(t for t, _, _ in ev)
    ref_len = max(t for t, _, _ in ref) + 1
    best, misses = (0.0, 0, 0), []
    for tr in list(range(-24, 25, 12)) + list(range(-5, 6)):
        for off in range(0, max(1, span - ref_len + 3), 2):
            hit, miss = 0, []
            for rt, rp, _ in ref:
                if any(rp + tr in starts.get(rt + off + d, ()) for d in range(-window, window + 1)):
                    hit += 1
                else:
                    miss.append((rt + off, rp + tr))
            if hit > best[0] * len(ref):
                best = (hit / len(ref), off, tr)
                misses = miss
    return (*best, misses[:8])


def top_voice(seq):
    """Dict eighth -> pitch of the top sounding voice at each eighth."""
    return dict(seq)


def _top_lookup(seq):
    """A getter: the top voice at eighth d = its last change at or before d."""
    d = top_voice(seq)
    if not d:
        return lambda x: None
    span = max(d)
    filled = [None] * (span + 6)
    cur = None
    for i in range(span + 6):
        if i in d:
            cur = d[i]
        filled[i] = cur
    return lambda x: filled[x] if 0 <= x < len(filled) else None


def best_match(ev, ref, window=1):
    """Transposition (octaves included), any start: the fraction of the
    reference's notes the TOP sounding voice plays at that place, within
    +-window eighths. Matching against all notes instead would let any dense
    piano piece contain any tune -- the false positive that hid a whole carol
    inside a mislabelled file for months."""
    seq = melody_seq(ev)
    if not seq:
        return 0.0, 0, 0, []
    top = _top_lookup(seq)
    span = max(t for t, _ in seq)
    ref_len = max(t for t, _, _ in ref) + 1
    best, misses = (0.0, 0, 0), []
    for tr in list(range(-24, 25, 12)) + list(range(-5, 6)):
        for off in range(0, max(1, span - ref_len + 4 * window), 2):
            hit, miss = 0, []
            for rt, rp, _ in ref:
                if any(top(rt + off + d) == rp + tr for d in range(-window, window + 1)):
                    hit += 1
                else:
                    miss.append((rt + off, rp + tr))
            if hit > best[0] * len(ref):
                best = (hit / len(ref), off, tr)
                misses = miss
    return (*best, misses[:8])


def contour_match(ev, ref):
    """The top voice's interval contour against the tune's: an embellished
    performance of the right song scores high; a different tune does not."""
    seq = melody_seq(ev)
    if not seq or len(ref) < 4:
        return 0.0, 0, 0
    top = _top_lookup(seq)
    span = max(t for t, _ in seq)
    ref_len = max(t for t, _, _ in ref) + 1
    best, bo, bt = 0.0, 0, 0
    for tr in list(range(-24, 25, 12)) + list(range(-5, 6)):
        for off in range(0, max(1, span - ref_len + 5), 2):
            hit = tot = 0
            prev_want = prev_got = None
            for rt, rp, _ in ref:
                want = rp + tr
                got = None
                for d in (0, 1, -1, 2, -2):
                    cand = top(rt + off + d)
                    if cand is None:
                        continue
                    if prev_want is None:
                        got = cand
                        break
                    da, db = want - prev_want, cand - prev_got
                    if (da == db) or ((da > 0) == (db > 0) and abs(da - db) <= 1):
                        got = cand
                        break
                if got is not None:
                    hit += 1
                    prev_want, prev_got = want, got
                tot += 1
            if tot and hit / tot > best:
                best, bo, bt = hit / tot, off, tr
    return best, bo, bt


def render(name, slot, ms):
    OUT.mkdir(parents=True, exist_ok=True)
    wav = OUT / (name + ".wav")
    steps = ["wait 800", "tap SEQ", "wait 60"]
    for _ in range(slot - 1):
        steps += ["turn PRESET 1", "wait 40"]
    steps += ["tap PLAY", f"wav {wav.name}", f"wait {ms}", "wavstop", "tap PLAY"]
    if wav.exists():
        wav.unlink()
    sp = OUT / "fidelity-script.txt"
    sp.write_text("\n".join(steps) + "\n")
    subprocess.run([str(HOST), str(sp), str(OUT)], capture_output=True, text=True)
    return wav if wav.exists() else None


def audio_check(wav, ref, match, ms_per_eighth):
    """At sampled reference onsets: does the matched pitch sound, and does it
    lead the spectrum? Coarse by design -- it looks for buried melodies."""
    import wave
    import array
    import math
    _, off, tr = match[:3]
    with wave.open(str(wav)) as w:
        rate, ch, n = w.getframerate(), w.getnchannels(), w.getnframes()
        raw = array.array("h")
        raw.frombytes(w.readframes(n))
    if sys.byteorder != "little":
        raw.byteswap()
    s = [float(x) for x in raw[0::ch]]

    def hz(m):
        return 440.0 * 2 ** ((m - 69) / 12.0)

    def power(blk, f):
        c = 2 * math.cos(2 * math.pi * f / rate)
        q1 = q2 = 0.0
        for x in blk:
            q0 = x + c * q1 - q2
            q2, q1 = q1, q0
        return q1 * q1 + q2 * q2 - c * q1 * q2

    step = max(1, len(ref) // 24)
    heard = lead = tot = 0
    for rt, rp, _ in ref[::step]:
        want = rp + tr
        at_ms = (rt + off) * ms_per_eighth / 1000.0 + 0.8       # PLAY lands ~0.8 s in
        a = max(0, int(at_ms * rate))
        blk = s[a:a + 4096]
        if len(blk) < 2048:
            continue
        m = sum(blk) / len(blk)
        blk = [x - m for x in blk]
        p = max(power(blk, hz(want + c / 100.0)) for c in range(-40, 41, 5))
        top = max(power(blk, hz(n)) for n in range(40, 90))
        tot += 1
        if p > 1e6:
            heard += 1
        if p >= top * 0.25:
            lead += 1
    if not tot:
        return 0.0, 0.0
    return heard / tot, lead / tot


def full_check(ev, ref, tol=1):
    """The v2 gate: every note of the score, whole, on the device's own
    sixteenth grid. A note passes when one with its exact pitch starts
    within +-tol sixteenths of its written place, and its written length
    survives. No transposition or offset search: the same pipeline produced
    both sides, so the honest pass is exact and silence is impossible."""
    starts = {}
    for t, p, l in ev:
        starts.setdefault(t, []).append((p, l))
    on = dur = 0
    miss = []
    for rt, rp, rl in ref:
        cands = [(p, l) for t in range(rt - tol, rt + tol + 1)
                 for (p, l) in starts.get(t, ()) if p == rp]
        if cands:
            on += 1
            if any(abs(l - rl) <= tol for _, l in cands):
                dur += 1
        else:
            miss.append((rt, rp, rl))
    n = max(1, len(ref))
    return on / n, dur / n, miss


def main():
    audio = "--audio" in sys.argv
    strict = "--strict" in sys.argv
    eighths = eighth_ms()
    fails = 0
    for name, refs in REFS.items():
        ev = load_events(name)
        if not ev:
            print(f"{name}: no arrangement data")
            fails += 1
            continue
        print(f"{name}: {len(ev)} events, {max(t for t, _, _ in ev)} eighths, "
              f"{eighths[SLOT[name]]} ms per eighth")
        if name in MUSICXML_REFS:
            ref16 = _musicxml_ref(MUSICXML_REFS[name])
            fo, fd, fmiss = full_check(load_events16(name), ref16)
            ok = fo >= THRESHOLD and fd >= THRESHOLD
            print(f"  {'ok  ' if ok else 'FAIL'} score v2: {len(ref16)} notes whole,"
                  f" onsets {fo * 100:.0f}%  durations {fd * 100:.0f}%")
            if not ok:
                fails += 1
                print(f"       misses (sixteenth, midi, len): {fmiss[:8]}")
        for label, ref in refs:
            frac, off, tr, miss = onset_match(ev, ref)
            cont = contour_match(ev, ref)[0]
            verdict = ("exact" if frac >= THRESHOLD else
                       "PARTIAL" if frac >= 0.65 else "WRONG")
            ok = verdict == "exact"
            print(f"  {'ok  ' if ok else 'FAIL'} {label}: onsets {frac * 100:3.0f}%  "
                  f"contour {cont * 100:3.0f}%  -> {verdict}"
                  + (f"  (at eighth {off}, {tr:+d})" if ok else ""))
            if not ok:
                fails += 1
                print(f"       misses (eighth, midi): {miss}")
            elif audio and verdict == "exact":
                ms = min(70000, (max(t for t, _, _ in ref) + off + 8) * eighths[SLOT[name]])
                wav = render(name, SLOT[name], ms)
                if wav is None:
                    print("       audio: render failed")
                    fails += 1
                    continue
                h, l = audio_check(wav, ref, (frac, off, tr), eighths[SLOT[name]])
                ok = h >= AUDIO_HEARD and l >= AUDIO_TOP
                print(f"  {'ok  ' if ok else 'FAIL'} {label}: audio {h * 100:.0f}% sounds,"
                      f" {l * 100:.0f}% leads the mix  ({wav.name})")
                if not ok:
                    fails += 1
    print("fidelity: " + ("PASS" if not fails else f"{fails} FAIL"))
    return 1 if fails and strict else 0


if __name__ == "__main__":
    sys.exit(main())
