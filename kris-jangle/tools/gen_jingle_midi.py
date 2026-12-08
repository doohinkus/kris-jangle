#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Build art/jingle-bells.mid from the printed-score MIDIs of the carol.

Sources: art/jingle-bells-verse.mid and art/jingle-bells-chorus.mid --
"The One Horse Open Sleigh" by James Lord Pierpont (1857, public domain),
rendered from the printed score by Hyacinth and published on Wikimedia
Commons (Jingle Bells verse Ab.mid, Jingle Bells chorus Ab.mid, 2014).
These carry the tune's real rhythm -- the reason every hand-keyed attempt
sounded wrong. The verse's "Voice" track and the chorus's top choir voice
are the melody; the piano tracks are the accompaniment, thinned to a beat
each so the loop stays inside the app's 600-event arrangement.

All is transposed A-flat down to C (pitch classes: -8 = +4), the sheet's
easy register; both files are already on the app's eighth grid (tpqn 256,
120 bpm) so nothing is quantised away.

Run from the carol's directory: python3 tools/gen_jingle_midi.py
"""
import collections
import pathlib

import mido

BASE = pathlib.Path(__file__).resolve().parent.parent
ART = BASE / "art"
OUT = ART / "jingle-bells.mid"
TR = -8               # A-flat major to C, octave down (same pitch classes as +4)
TPQN = 256
STEP = 128            # ticks per eighth -- both the source's and the app's


def track_notes(tr):
    t = 0
    ons = collections.defaultdict(list)
    seq = []
    for msg in tr:
        t += msg.time
        if msg.type not in ("note_on", "note_off"):
            continue
        if msg.type == "note_on" and msg.velocity > 0:
            ons[msg.note].append(t)
        elif msg.velocity == 0 and ons[msg.note]:
            s = ons[msg.note].pop(0)
            seq.append((s, t - s, msg.note))
    return seq


def voice_line(tr):
    """One voice per onset tick: the top (melody)."""
    seq = sorted(track_notes(tr))
    if not seq:
        return [], 0
    by = collections.defaultdict(list)
    for s, d, p in seq:
        by[s].append((p, d))
    first = min(s for s, _, _ in seq)
    out = []
    for s in sorted(by):
        top_p, top_d = max(by[s])
        e = round((s - first) / STEP)
        d = max(1, round(top_d / STEP))
        out.append((e, d, top_p + TR))
    return out, (max(s + d for s, d, _ in seq) - first) // STEP


def accomp_line(tr, offset, cap_bar=4):
    """The piano track, thinned: per bar, the lowest note (bass, beats 1 and
    3) and one chord pitch folded to the middle (stabs, beats 2 and 4)."""
    seq = track_notes(tr)
    if not seq:
        return []
    first = min(s for s, _, _ in seq)
    per = collections.defaultdict(list)
    for s, d, p in seq:
        e = (s - first) // STEP
        per[e // 8].append(p + TR)
    out = []
    for bar in range(cap_bar * 0, max(per) + 1):
        pool = per.get(bar)
        if not pool:
            continue
        lo = min(pool)
        out.append((offset + bar * 8, 2, fold(lo, 41, 52), 60))
        mid = sorted(p for p in pool if p > lo)
        if mid:
            p = fold(sum(mid) // len(mid), 53, 72)
            out.append((offset + bar * 8 + 2, 1, p, 46))
            out.append((offset + bar * 8 + 6, 1, p, 42))
    return out


def fold(p, lo, hi):
    while p < lo:
        p += 12
    while p > hi:
        p -= 12
    return p


def main():
    v = mido.MidiFile(str(ART / "jingle-bells-verse.mid"))
    c = mido.MidiFile(str(ART / "jingle-bells-chorus.mid"))
    v_mel, v_len = voice_line(v.tracks[1])              # the Voice track
    c_mel, c_len = voice_line(c.tracks[1])              # the choir's top voice
    notes = [(e, d, p, 95) for e, d, p in v_mel]
    notes += [(e + v_len, d, p, 95) for e, d, p in c_mel]
    notes += accomp_line(v.tracks[2], 0)
    notes += accomp_line(c.tracks[2], v_len)

    # keep it inside the app's arrangement cap
    notes = [n for n in notes if n[0] < 144]

    mid = mido.MidiFile(type=1, ticks_per_beat=TPQN)
    tempo = mido.MidiTrack()
    tempo.name = "Jingle Bells"
    tempo.append(mido.MetaMessage("set_tempo", tempo=round(60e6 / 120), time=0))
    tempo.append(mido.MetaMessage("time_signature", numerator=4, denominator=4))
    tempo.append(mido.MetaMessage("end_of_track", time=0))
    mid.tracks.append(tempo)
    piano = mido.MidiTrack()
    piano.name = "Piano"
    piano.append(mido.Message("program_change", program=0, time=0))
    ev = []
    for e, dur, pitch, vel in notes:
        ev.append((e * STEP, 1, pitch, vel))
        ev.append(((e + dur) * STEP, 0, pitch, 0))
    ev.sort(key=lambda x: (x[0], x[1]))
    pos = 0
    for tick, kind, pitch, vel in ev:
        piano.append(mido.Message("note_on" if kind else "note_off",
                                  note=pitch, velocity=vel if kind else 0, time=tick - pos))
        pos = tick
    piano.append(mido.MetaMessage("end_of_track", time=0))
    mid.tracks.append(piano)
    mid.save(str(OUT))
    print(f"verse melody {len(v_mel)}, chorus melody {len(c_mel)} (verse length {v_len}), "
          f"total events {len(notes)}, range {min(n[2] for n in notes)}..{max(n[2] for n in notes)}")


if __name__ == "__main__":
    main()
