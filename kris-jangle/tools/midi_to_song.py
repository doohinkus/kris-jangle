#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Compile the carols' score readings into the app's data.

Every carol arrives the same way now: a printed-score PDF is read by homr
into art/<song>.musicxml (the committed source of truth, provenance in
art/OMR.md), rendered onto the app's grid by tools/musicxml_to_midi.py
into art/<song>.mid, and this tool turns the MIDI into the headers. The
game's 32-note lead and bass are the score's own notes (origin "score");
no hand-keyed transcriptions remain.

Outputs song_data.h, chord_data.h, arrangement_data.h and readable copies in
songs/*.txt. Run --check to verify every output is current.

    python3 tools/midi_to_song.py
    python3 tools/midi_to_song.py --check

The carol plays the MIDI as written; no drum groove is compiled in.
"""
import argparse
import pathlib
import sys

import mido

BASE = pathlib.Path(__file__).resolve().parent.parent
ART = BASE / "art"
SONGS = BASE / "songs"
STEP = 128                            # ticks per eighth (MIDI division 256)
GRID = 64                             # the record plays sixteenths: STEP 64
MAX_CHORD = 5
MAX_ARR = 600
ORDER = [
    ("jingle-bells", "jingle-bells.mid", "score"),
    ("deck-the-halls", "deck-the-halls.mid", "score"),
    ("carol-of-the-bells", "carol-of-the-bells.mid", "score"),
    ("o-christmas-tree", "o-christmas-tree.mid", "score"),
]
NAMES = ["JINGLE BELLS", "DECK THE HALLS", "CAROL OF BELLS", "O CHRISTMAS TREE"]
# The LEVEL CLEAR flourish is each carol's own hook, as the score wrote it:
# Jingle Bells' refrain starts at bar 17 ("jingle bells, jingle bells,
# jingle all-"); the other three are their hooks from bar 1. Eighths from
# the start, into the melody's onsets.
CLEAR_START = {"jingle-bells": 128}
# The game's 32-note lead may skip score repetitions: per carol, the
# eighth-note windows its lead draws onsets from (open-ended last). Carol
# of the Bells is one cell twelve times before the tune moves -- the game
# keeps two statements, then jumps to the climbing bars 13-16 and the
# high bells from 17; 32 notes land inside bar 18. The record is always
# the whole score.
LEAD_WINDOWS = {"carol-of-the-bells": [(0, 12), (72, None)]}
CLEAR_LEN = 8


def midi_notes(path):
    mid = mido.MidiFile(str(path))
    t, on, out = 0, {}, []
    for msg in mid.merged_track:
        t += msg.time
        if msg.type == "note_on" and msg.velocity > 0:
            on.setdefault(msg.note, []).append((t, msg.velocity))   # a queue:
        elif msg.type == "note_off" or (msg.type == "note_on" and msg.velocity == 0):
            q = on.get(msg.note)                                    # the same
            if q:
                start, vel = q.pop(0)                               # pitch can
                out.append((start, t - start, msg.note, vel))       # overlap itself
    return sorted(out)


def midi_sixteenth_ms(path):
    """One sixteenth in milliseconds at the MIDI's own opening tempo.

    The file may mark more tempos later (Deck the Halls ritards to 90); the
    app plays one straight grid, so the opening tempo is the song's speed."""
    mid = mido.MidiFile(str(path))
    for msg in mid.merged_track:
        if msg.type == "set_tempo":
            return max(20, min(400, round(msg.tempo / 1000 / 4)))
    return 90


def read_text(name):
    path = SONGS / (name + ".txt")
    mel, bass = [], []
    for raw in path.read_text().splitlines():
        line = raw.split("#", 1)[0].strip()
        key, _, value = line.partition(" ")
        if key in ("notes", "bass"):
            for word in value.replace("|", " ").split():
                p, d = (int(x) for x in word.split(":"))
                (mel if key == "notes" else bass).append((p, d))
    if len(mel) != 32 or len(bass) != 8:
        raise ValueError(f"{path}: expected 32 notes and 8 bass")
    return mel, bass


def eighths(ticks):
    return max(1, min(8, (ticks + STEP // 2) // STEP))


def cell(rows, indent="    "):
    return [indent + "{" + ", ".join(str(v) for v in row) + "}," for row in rows]


def build():
    data, texts = [], []
    for ci, (name, midi, origin) in enumerate(ORDER):
        ns = midi_notes(ART / midi)
        e_ms = midi_sixteenth_ms(ART / midi)
        groups = {}
        for n in ns:
            groups.setdefault(n[0], []).append(n)
        if origin == "midi":
            strongest = {}
            for n in ns:
                if n[3] >= 67 and n[2] >= 62:
                    old = strongest.get(n[0])
                    if old is None or (n[3], n[2]) > (old[3], old[2]):
                        strongest[n[0]] = n
            lead_events = sorted(strongest.values())[:32]
            if len(lead_events) < 32:
                raise ValueError(f"{midi}: only {len(lead_events)} lead notes")
            lead = [(n[2], eighths(n[1])) for n in lead_events]
            lead_ticks = [n[0] for n in lead_events]
            bass = []
            for tick in lead_ticks[:8]:
                low = [n for n in ns if n[0] <= tick and n[2] <= 52]
                bass.append((low[-1][2], 4) if low else (48, 4))
        elif origin == "score":
            # the game's 32-note lead: the score's top voice at each onset,
            # drawn from LEAD_WINDOWS (default the whole song) so a score
            # built on a repeated cell can send the player to its moving
            # parts; the demo's bass is the lowest note sounding with each
            lead_events = []
            wins = LEAD_WINDOWS.get(name, [(0, None)])
            for tick in sorted(groups):
                e = tick // STEP
                if not any(a <= e and (b is None or e < b) for a, b in wins):
                    continue
                lead_events.append(max(groups[tick], key=lambda n: n[2]))
                if len(lead_events) == 32:
                    break
            if len(lead_events) < 32:
                raise ValueError(f"{midi}: only {len(lead_events)} score notes")
            lead = [(n[2], eighths(n[1])) for n in lead_events]
            lead_ticks = [n[0] for n in lead_events]
            bass = []
            for tick in lead_ticks[:8]:
                low = [n for n in ns if n[0] <= tick and n[2] <= 52]
                bass.append((low[-1][2], 4) if low else (48, 4))
        else:
            lead, bass = read_text(name)
            lead_ticks = []
            pos = 0
            for p, _ in lead:
                for j in range(pos, len(ns)):
                    if ns[j][2] == p:
                        lead_ticks.append(ns[j][0])
                        pos = j + 1
                        break
                else:
                    lead_ticks.append(-1)

        # the notes that sound with each of the 32 lead onsets
        cn, cp, cv, cl = [], [], [], []
        for (pitch, _), tick in zip(lead, lead_ticks):
            others = [n for n in groups.get(tick, []) if n[2] != pitch]
            others.sort(key=lambda n: (-n[3], -n[2]))
            others = others[:MAX_CHORD]
            cn.append(len(others))
            for table, field in ((cp, 2), (cv, 3)):
                table.append([n[field] for n in others] + [0] * (MAX_CHORD - len(others)))
            cl.append([eighths(n[1]) for n in others] + [0] * (MAX_CHORD - len(others)))

        # the LEVEL CLEAR flourish: this carol's hook -- CLEAR_START eighths
        # in, the melody's next 8 onsets with their written lengths and the
        # two loudest notes that sound with each
        hook = [t for t in sorted(groups) if t >= CLEAR_START.get(name, 0) * STEP][:CLEAR_LEN]
        if len(hook) < CLEAR_LEN:
            raise ValueError(f"{midi}: only {len(hook)} onsets for the clear phrase")
        cl_p, cl_l, cl_n, cl_c = [], [], [], []
        for t in hook:
            top = max(groups[t], key=lambda n: n[2])
            cl_p.append(top[2])
            cl_l.append(eighths(top[1]))
            others = sorted([n for n in groups[t] if n[2] != top[2]], key=lambda n: -n[2])[:2]
            cl_n.append(len(others))
            cl_c.append([n[2] for n in others] + [0] * (2 - len(others)))

        # the entire arrangement: delta sixteenths from the previous event —
        # the grid is sixteenths so dots and eighths survive the conversion
        lead_at = set(lead_ticks)
        if origin == "score":
            # a beginner score's melody is its top voice at every onset, not
            # just the 32 the game teaches: those notes are the LEAD for the
            # mix (vmix 0.75); everything else accompanies (0.42, bass 0.55)
            melody = {tick: max(n[2] for n in g) for tick, g in groups.items()}
        at, arr_p, arr_len, arr_vel, arr_voice = [], [], [], [], []
        prev = 0
        for n in ns[:MAX_ARR]:
            q = (n[0] + GRID // 2) // GRID          # onset, quantised
            at.append(q - prev)
            prev = q
            arr_p.append(n[2])
            arr_len.append(max(1, (n[1] + GRID // 2) // GRID))
            arr_vel.append(n[3])
            tick, _, pitch, vel = n
            if origin == "score":
                arr_voice.append(0 if melody.get(tick) == pitch and pitch > 52
                                 else 2 if pitch <= 52 else 1)
            else:
                arr_voice.append(0 if tick in lead_at and vel >= 67 and pitch >= 62
                                 else 2 if pitch <= 52 else 1)
        data.append(dict(notes=[p for p, _ in lead], dur=[d for _, d in lead], bass=bass,
                         cn=cn, cp=cp, cv=cv, cl=cl, e=e_ms,
                         hp=cl_p, hl=cl_l, hn=cl_n, hc=cl_c,
                         an=len(at), at=at, ap=arr_p, al=arr_len, av=arr_vel, aw=arr_voice))
        arr_hex = " ".join(f"{t:02X}{p:02X}{l:02X}{v:02X}{w}" for t, p, l, v, w in
                           zip(at, arr_p, arr_len, arr_vel, arr_voice))
        texts.append("\n".join([
            f"# GENERATED by tools/midi_to_song.py from art/{midi}. Edit the MIDI, not this file.",
            f"name {NAMES[ci]}",
            "notes " + " ".join(f"{p}:{d}" for p, d in lead),
            "bass " + " ".join(f"{p}:{d}" for p, d in bass),
            "clear " + " ".join(f"{p}:{d}" for p, d in zip(cl_p, cl_l)),
            "arr " + arr_hex,
        ]) + "\n")

    def header(body):
        return "\n".join([
            "/* SPDX-License-Identifier: MPL-2.0",
            " * Copyright (C) 2026 Charles Vestal */",
            "/* GENERATED by tools/midi_to_song.py from the .MID files in art/.",
            " * Do not edit: edit a MIDI and re-run the generator. */",
            "#pragma once", "#include <stdint.h>", "", *body, "",
        ])

    song = header(["#define SONG_N 4u", "#define SONG_LEN 32u", "#define SONG_BASS_N 8u", "",
                  "static const uint8_t SONG_NOTES[SONG_N][8][4] = {"]
                  + [",\n".join(["    {" + ", ".join("{" + ", ".join(str(v) for v in d["notes"][p * 4:p * 4 + 4])
                                                + "}" for p in range(8)) + "}" for d in data]) + "};",
                     "static const uint8_t SONG_DUR[SONG_N][SONG_LEN] = {",
                     ",\n".join("    {" + ", ".join(str(v) for v in d["dur"]) + "}" for d in data) + "};",
                     "static const uint8_t SONG_BASS[SONG_N][SONG_BASS_N][2] = {",
                     ",\n".join("    {" + ", ".join(f"{{{p}, {nn}}}" for p, nn in d["bass"]) + "}" for d in data) + "};",
                     "static const uint8_t SONG_CLEAR_P[SONG_N][8] = {",
                     ",\n".join("    {" + ", ".join(str(v) for v in d["hp"]) + "}" for d in data) + "};",
                     "static const uint8_t SONG_CLEAR_L[SONG_N][8] = {",
                     ",\n".join("    {" + ", ".join(str(v) for v in d["hl"]) + "}" for d in data) + "};",
                     "static const uint8_t SONG_CLEAR_N[SONG_N][8] = {",
                     ",\n".join("    {" + ", ".join(str(v) for v in d["hn"]) + "}" for d in data) + "};",
                     "static const uint8_t SONG_CLEAR_C[SONG_N][8][2] = {",
                     ",\n".join("    {" + ", ".join(f"{{{c[0]}, {c[1]}}}" for c in d["hc"]) + "}" for d in data) + "};"])
    chord = header(["#define CHORD_NCAROLS 4u", "#define CHORD_NSONG 32u", f"#define CHORD_MAX {MAX_CHORD}u", "",
                    "static const uint8_t CHORD_N[CHORD_NCAROLS][CHORD_NSONG] = {",
                    ",\n".join("    {" + ", ".join(str(v) for v in d["cn"]) + "}" for d in data) + "};",
                    "static const uint8_t CHORD_P[CHORD_NCAROLS][CHORD_NSONG][CHORD_MAX] = {",
                    ",\n".join("  {\n" + "\n".join(cell(d["cp"])) + "\n  }" for d in data) + "};",
                    "static const uint8_t CHORD_V[CHORD_NCAROLS][CHORD_NSONG][CHORD_MAX] = {",
                    ",\n".join("  {\n" + "\n".join(cell(d["cv"])) + "\n  }" for d in data) + "};",
                    "static const uint8_t CHORD_L[CHORD_NCAROLS][CHORD_NSONG][CHORD_MAX] = {",
                    ",\n".join("  {\n" + "\n".join(cell(d["cl"])) + "\n  }" for d in data) + "};"])
    arr = header(["#define ARR_NCAROLS 4u", f"#define ARR_MAX {MAX_ARR}u",
                  "#define ARR_CHUNK 55u   /* events per SysEx frame (a frame holds at most 640 bytes) */", "",
                  "static const uint16_t ARR_N[ARR_NCAROLS] = {" + ", ".join(str(d["an"]) for d in data) + "};",
                  "static const uint8_t ARR_DT[ARR_NCAROLS][ARR_MAX] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["at"]) + "}" for d in data) + "};",
                  "static const uint8_t ARR_P[ARR_NCAROLS][ARR_MAX] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["ap"]) + "}" for d in data) + "};",
                  "static const uint8_t ARR_L[ARR_NCAROLS][ARR_MAX] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["al"]) + "}" for d in data) + "};",
                  "static const uint8_t ARR_V[ARR_NCAROLS][ARR_MAX] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["av"]) + "}" for d in data) + "};",
                  "static const uint8_t ARR_W[ARR_NCAROLS][ARR_MAX] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["aw"]) + "}" for d in data) + "};",
                  "",
                  "/* one sixteenth in milliseconds at each carol's own MIDI tempo"
                  " (tools/midi_to_song.py); the record plays a sixteenth grid */",
                  "static const uint16_t ARR_SIXTEENTH_MS[ARR_NCAROLS] = {" +
                  ", ".join(str(d["e"]) for d in data) + "};"])
    return ({"song_data.h": song, "chord_data.h": chord, "arrangement_data.h": arr},
            {name: text for (name, _, _), text in zip(ORDER, texts)})


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", action="store_true", help="fail if a generated file is stale")
    args = ap.parse_args()
    headers, texts = build()
    files = {BASE / name: text for name, text in headers.items()}
    files.update({SONGS / (name + ".txt"): text for name, text in texts.items()})
    stale = [p for p, text in files.items() if not p.exists() or p.read_text() != text]
    if args.check:
        if stale:
            print("FAIL stale: " + ", ".join(str(p.relative_to(BASE)) for p in stale), file=sys.stderr)
            return 1
        print("  ok song, chord and arrangement data match the MIDIs")
        return 0
    for path, text in files.items():
        path.write_text(text)
        print("wrote", path.relative_to(BASE))
    return 0


if __name__ == "__main__":
    sys.exit(main())
