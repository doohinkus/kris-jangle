#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Prove each record plays the tune it is named after.

Every carol arrives from a committed `art/<song>.musicxml` -- homr's
reading of a printed score (provenance in art/OMR.md) -- so every carol
gets the same two checks against that one source of truth:

**v2, the gate**: EVERY note of the score -- exact pitch, onset within a
sixteenth, duration within a sixteenth -- against the device data, with
no transposition, octave or offset search: the same pipeline produced
both sides, so an honest pass is exact and silent corruption is
impossible.

**melody, the sub-report**: the score's own top line, matched the old
way (onsets tolerant of transposition and offset) and, with --audio,
rendered through the host and asked of Goertzel whether the pitch
actually sounds and leads the mix -- a melody buried under the
accompaniment fails there, which data alone never catches.

    python3 tools/fidelity.py              # all four, data
    python3 tools/fidelity.py --audio      # also render and measure the sound
    python3 tools/fidelity.py --strict     # nonzero exit under the threshold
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

# References: every carol arrives from a committed score reading --
# art/<song>.musicxml, homr's notation of the printed PDF (see
# art/OMR.md). The device data is checked against EVERY note of it --
# pitch, onset and duration, all voices whole -- on the app's own
# sixteenth grid (the full_check below); each score's melody line,
# derived from the same file, remains as a sub-report for the old
# onset/contour/audio matchers. No hand-written melody tables remain.
MUSICXML_REFS = {
    "jingle-bells": "jingle-bells.musicxml",
    "deck-the-halls": "deck-the-halls.musicxml",
    "carol-of-the-bells": "carol-of-the-bells.musicxml",
    "o-christmas-tree": "o-christmas-tree.musicxml",
}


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


def _melody_ref(ref16):
    """The score's own melody as the old matcher wants it: at each onset,
    its highest note, rounded to the eighth grid, collapsed to pitch
    changes. A sub-report now -- the tune the ear tracks, not the gate."""
    by_onset = {}
    for t, p, l in ref16:
        if t not in by_onset or p > by_onset[t][0]:
            by_onset[t] = (p, l)
    seq, prev = [], None
    for t in sorted(by_onset):
        p, l = by_onset[t]
        if p != prev:
            seq.append(((t + 1) // 2, p, max(1, (l + 1) // 2)))
            prev = p
    return seq


REFS = {name: [("melody", _melody_ref(_musicxml_ref(f)))]
        for name, f in MUSICXML_REFS.items()}
SLOT = {"jingle-bells": 0, "deck-the-halls": 1, "carol-of-the-bells": 2, "o-christmas-tree": 3}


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
    # the record rides the ALGO tempo now; pin it to 1x (the written tempo,
    # which audio_check's onset math assumes): fresh settings start at 1.5x
    # and the cycle is 1x -> 1.25x -> 1.5x, so one forward turn lands on 1x.
    steps = ["wait 800", "tap EDIT", "wait 60",
             "turn ALGO 1", "wait 40",
             "expect tempo 0", "tap PLAY", "wait 60", "tap SEQ", "wait 60"]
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
