#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Turn a score-reader's MusicXML (homr) into one of our art/*.mid files.

This is the route the carols come in by now: a printed-score PDF goes
through homr, its MusicXML is committed as the song's source of truth, and
this tool renders it onto the app's timing grid as a format-1 MIDI at
256 ticks per quarter -- the shape tools/midi_to_song.py reads.

    python3 tools/musicxml_to_midi.py art/jingle-bells.musicxml \
            --out art/jingle-bells.mid --bpm 105

Everything the score says is kept: dotted durations, chords (they stack at
one onset), ties (merged into the first note), rests (kept as gaps), and
every voice of every part (emitted whole and simultaneous -- never one
hand picked out of the others). Pitches are transposed by one semitone
step chosen to fit the playable window (41..77 by default: the piano
sample's range without the ±36 clamp biting); the choice is printed.
Only the first tempo of the score is used, or --bpm when it has none.
"""
import argparse
import pathlib
import sys
import xml.etree.ElementTree as ET

BASE = pathlib.Path(__file__).resolve().parent.parent
TPQN = 256                                  # what midi_to_song.py expects
STEP_NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def vlq(n):
    """A MIDI variable-length quantity."""
    n = max(0, n)                             # a score that backs up past 0 stays legal
    out = bytes([n & 0x7F])
    n >>= 7
    while n:
        out = bytes([(n & 0x7F) | 0x80]) + out
        n >>= 7
    return out


def track(events):
    body = b"".join(vlq(t) + d for t, d in events)
    return b"MTrk" + len(body).to_bytes(4, "big") + body


def parse_parts(root):
    """[(part name, [(onset_tick, dur_ticks, midi, vel)])] in score order."""
    ids = {sp.get("id"): sp.findtext("part-name") for sp in root.findall("part-list/score-part")}
    parts = []
    for part in root.findall("part"):
        name = (ids.get(part.get("id")) or part.get("id") or "?").strip()
        tick_div = None         # MusicXML divisions per quarter note
        warned = False
        transpose = 0
        pos = 0
        notes = []
        tied = {}             # pitch -> the note awaiting its tie continuation
        last = None           # the previous sounding note, for <chord/>
        for m in part.findall("measure"):
            for ch in m:            # document order: backup/forward sit among the notes
                if ch.tag == "attributes":
                    d = ch.findtext("divisions")
                    if d:
                        tick_div = int(d)
                        if TPQN % tick_div and not warned:
                            warned = True
                            print(f"  note {name}: divisions={tick_div} does not divide "
                                  f"{TPQN}; durations round to the nearest tick", file=sys.stderr)
                    t = ch.find("transpose")
                    if t is not None and t.findtext("chromatic"):
                        transpose += int(t.findtext("chromatic"))
                    continue
                if ch.tag == "backup" and tick_div:
                    pos -= int(ch.findtext("duration") or 0) * TPQN // tick_div
                    continue
                if ch.tag == "forward" and tick_div:
                    pos += int(ch.findtext("duration") or 0) * TPQN // tick_div
                    continue
                if ch.tag != "note":
                    continue
                n = ch
                dur = int(n.findtext("duration") or 0)
                if tick_div is None:
                    sys.exit(f"{name}: measure {m.get('number')} has no <divisions>")
                dur = dur * TPQN // tick_div    # quarters divide exactly at 256 tpqn
                chord = n.find("chord") is not None
                onset = last[0] if chord and last is not None else pos
                if n.find("rest") is not None or n.find("pitch") is None:
                    pos = onset + dur         # rests stay rests
                    last = None
                    continue
                p = n.find("pitch")
                midi = STEP_NAMES[p.findtext("step")] + int(p.findtext("octave")) * 12 + 12
                if p.findtext("alter"):
                    midi += int(float(p.findtext("alter")))
                if n.findtext("octave-change"):
                    midi += int(float(n.findtext("octave-change"))) * 12
                midi += transpose
                vel = int(float(n.findtext("velocity") or 96))
                ties = [t.get("type") for t in n.findall("tie")]
                held = tied.get(midi) if not chord else None
                if held is not None and "stop" in ties:
                    held[1] = onset + dur - held[0]   # the tie merges into it
                    if "start" not in ties:
                        del tied[midi]
                    last = held
                    pos = onset + dur
                    continue
                note = [onset, dur, midi, vel]
                notes.append(note)
                if "start" in ties and not chord:
                    tied[midi] = note         # continues across the barline
                if not chord:
                    last = note
                    pos = onset + dur
        parts.append((name, notes))
    return parts


def choose_shift(parts, lo, hi):
    """The semitone step that fits the score in the window, 0 when it fits."""
    ns = [n for _, notes in parts for n in notes]
    if not ns:
        return 0
    span = max(n[2] for n in ns) - min(n[2] for n in ns)
    if span > hi - lo:
        return 0                              # nothing shifts; clamp handles it
    best = None
    for s in range(-(hi - lo), hi - lo + 1):
        bad = sum(1 for n in ns if not lo <= n[2] + s <= hi)
        key = (bad, abs(s), s < 0)            # fewest out, then closest to written
        if best is None or key < best[0]:
            best = (key, s)
        if bad == 0 and s == 0:
            break
    return best[1]


def write_midi(parts, path, bpm, lo, hi):
    shift = choose_shift(parts, lo, hi)
    total = 0
    end = 0
    tracks = []
    for name, notes in parts:
        notes = [[o, d, min(hi, max(lo, p + shift)), v] for o, d, p, v in notes
                 if d > 0]
        # a pitch that re-onsets before its previous note ends (two voices,
        # same bar): cut the old one short rather than self-overlap
        notes.sort()
        for i, n in enumerate(notes):
            for m in notes[i + 1:]:
                if m[2] == n[2]:
                    if m[0] < n[0] + n[1]:
                        n[1] = m[0] - n[0]
                    break
        evs = [(0, b"\xFF\x03" + bytes([len(name.encode())]) + name.encode()),
               (0, bytes([0xC0, 0]))]        # every part plays the piano sample
        for o, d, p, v in notes:
            evs.append((o, bytes([0x90, p, v])))
            evs.append((o + d, bytes([0x90, p, 0])))   # note_on 0: ends everywhere
        evs.sort(key=lambda e: e[0])
        fixed, prev = [], 0
        for t, d in evs:
            fixed.append((t - prev, d))
            prev = t
        fixed.append((0, b"\xFF\x2F\x00"))
        tracks.append(track(fixed))
        total += len(notes)
        end = max([end] + [o + d for o, d, _, _ in notes])
    tempo = round(60_000_000 / bpm)
    meta = track([(0, bytes([0xFF, 0x51, 0x03]) + tempo.to_bytes(3, "big")),
                  (0, b"\xFF\x58\x04\x04\x02\x18\x08"),
                  (0, b"\xFF\x2F\x00")])
    header = (b"MThd" + (6).to_bytes(4, "big") + (1).to_bytes(2, "big")
              + (len(tracks) + 1).to_bytes(2, "big") + TPQN.to_bytes(2, "big"))
    path.write_bytes(header + meta + b"".join(tracks))
    quarters = end / TPQN
    print(f"{path.relative_to(BASE) if path.is_relative_to(BASE) else path}: "
          f"{total} notes, {len(tracks)} part(s), {quarters:.0f} quarters "
          f"({quarters * 60000 / bpm / 1000:.1f} s) at {bpm:g} BPM, "
          f"transpose {shift:+d} (window {lo}..{hi})")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("musicxml", type=pathlib.Path)
    ap.add_argument("--out", type=pathlib.Path, required=True, help="the .mid to write")
    ap.add_argument("--bpm", type=float, help="override the score's tempo")
    ap.add_argument("--lo", type=int, default=41, help="lowest playable MIDI note")
    ap.add_argument("--hi", type=int, default=77, help="highest playable MIDI note")
    a = ap.parse_args()
    root = ET.parse(a.musicxml).getroot()
    parts = parse_parts(root)
    if not any(n for _, n in parts):
        sys.exit(f"{a.musicxml}: no pitched notes found")
    bpm = a.bpm
    if bpm is None:
        t = next((s.get("tempo") for s in root.iter("sound") if s.get("tempo")), None)
        if t is None:
            t = root.findtext(".//metronome/per-minute")
        bpm = float(t) if t else 0
    if not bpm:
        sys.exit(f"{a.musicxml}: the score carries no tempo; pass --bpm")
    write_midi(parts, a.out, bpm, a.lo, a.hi)
    return 0


if __name__ == "__main__":
    sys.exit(main())
