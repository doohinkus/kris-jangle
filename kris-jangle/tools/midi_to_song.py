#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Compile the carols' .MID arrangements into the app's data.

The files in art/ are the source of the accompaniment and of the full
arrangement Santa Clause plays. Jingle Bells' 32-note lead and bass are read
from its MIDI too; the other three keep their checked-in transcriptions,
matched against their MIDI as before.

Outputs song_data.h, chord_data.h, arrangement_data.h and readable copies in
songs/*.txt. Run --check to verify every output is current.

    python3 tools/midi_to_song.py
    python3 tools/midi_to_song.py --check
    python3 tools/midi_to_song.py --style art/ChristmasSwing1.S418.prs

A carol's beat is written below, or taken from a Yamaha arranger style with
--style: tools/yam_style.py reads the style's Main for where its drummer puts
the kick, the snare and the hat, and how swung they are. The style's own
sounds do not cross -- it carries none.
"""
import argparse
import pathlib
import sys

import mido

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import yam_style                                 # the same reader tools/../tests/sty_test.py proves

BASE = pathlib.Path(__file__).resolve().parent.parent
ART = BASE / "art"
SONGS = BASE / "songs"
STEP = 128                            # ticks per eighth (MIDI division 256)
MAX_CHORD = 5
MAX_ARR = 600
ORDER = [
    ("jingle-bells", "jingle-bells-keyboard.mid", "text"),
    ("deck-the-halls", "deck-the-halls.mid", "text"),
    ("merrily-on-high", "ding-dong-merrily-on-high.mid", "text"),
    ("o-christmas-tree", "o-christmas-tree.mid", "text"),
]
NAMES = ["JINGLE BELLS", "DECK THE HALLS", "MERRILY ON HIGH", "O CHRISTMAS TREE"]


def midi_notes(path):
    mid = mido.MidiFile(str(path))
    t, on, out = 0, {}, []
    for msg in mid.merged_track:
        t += msg.time
        if msg.type == "note_on" and msg.velocity > 0:
            on[msg.note] = (t, msg.velocity)
        elif msg.type == "note_off" or (msg.type == "note_on" and msg.velocity == 0):
            start = on.pop(msg.note, None)
            if start:
                out.append((start[0], t - start[0], msg.note, start[1]))
    return sorted(out)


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


# Each carol's beat: kick, snare and hat over one bar of swung sixteenths, the
# steps 0..9. A carol wants a brush, not a march -- the kick keeps two beats a
# bar, the snare answers on 2 and 4, and the hat walks the quarters with a
# lighter swing note between. tools/midi_to_song.py --style replaces these with
# the groove a Yamaha arranger style actually plays.
GROOVES = {
    "jingle-bells": {
        "kick":   [8, 0, 0, 0, 0, 0, 5, 0, 7, 0, 0, 0, 0, 0, 4, 0],
        "snare":  [0, 0, 0, 0, 4, 0, 0, 3, 0, 0, 0, 0, 5, 0, 0, 3],
        "hat":    [5, 0, 3, 0, 5, 0, 3, 0, 5, 0, 3, 0, 5, 0, 3, 0],
        "swing": 58,
    },
    "deck-the-halls": {
        "kick":   [8, 0, 0, 0, 0, 0, 0, 5, 7, 0, 0, 0, 0, 0, 5, 0],
        "snare":  [0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0],
        "hat":    [5, 0, 4, 0, 5, 0, 4, 0, 5, 0, 4, 0, 5, 0, 4, 0],
        "swing": 54,
    },
    "merrily-on-high": {
        "kick":   [8, 0, 0, 6, 0, 0, 7, 0, 8, 0, 0, 6, 0, 0, 7, 0],
        "snare":  [0, 0, 0, 0, 5, 0, 0, 4, 0, 0, 0, 0, 6, 0, 0, 4],
        "hat":    [6, 0, 4, 0, 6, 0, 4, 0, 6, 0, 4, 0, 6, 0, 4, 0],
        "swing": 60,
    },
    "o-christmas-tree": {
        "kick":   [7, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0],
        "snare":  [0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0],
        "hat":    [4, 0, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0],
        "swing": 54,
    },
}
BAND_STEPS = 16


def style_groove(path, main):
    """A Yamaha style's Main, averaged into one 16-step groove."""
    try:
        b = yam_style.beat(pathlib.Path(path).read_bytes(), main)
    except (OSError, yam_style.StyleError) as e:
        sys.exit(f"{path}: {e}")
    lines = {}
    for line in ("kick", "snare", "hat"):
        col = "shaker" if line == "hat" else line
        steps = [max(bar[col][s] for bar in b["bars"]) if b["bars"] else 0
                 for s in range(b["steps"])]
        steps = steps[:BAND_STEPS] + [0] * max(0, BAND_STEPS - len(steps))
        lines[line] = steps
    print(f"beat from {path}: {b['name']}, {b['tempo']:.0f} bpm, swing {b['swing']:.2f}")
    return dict(lines, swing=round(b["swing"] * 100))


def build(style_path=None, main="main a"):
    data, texts = [], []
    from_style = style_groove(style_path, main) if style_path else None
    for ci, (name, midi, origin) in enumerate(ORDER):
        ns = midi_notes(ART / midi)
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

        # the entire arrangement: delta ticks from the previous event, in eighths
        lead_at = set(lead_ticks)
        at = arr_p = arr_len = arr_vel = arr_voice = []
        at, arr_p, arr_len, arr_vel, arr_voice = [], [], [], [], []
        prev = 0
        for n in ns[:MAX_ARR]:
            at.append((n[0] - prev) // STEP)
            arr_p.append(n[2])
            arr_len.append(max(1, n[1] // STEP))
            arr_vel.append(n[3])
            tick, _, pitch, vel = n
            arr_voice.append(0 if tick in lead_at and vel >= 67 and pitch >= 62
                             else 2 if pitch <= 52 else 1)
            prev = n[0]
        data.append(dict(notes=[p for p, _ in lead], dur=[d for _, d in lead], bass=bass,
                         cn=cn, cp=cp, cv=cv, cl=cl, band=from_style or GROOVES[name],
                         an=len(at), at=at, ap=arr_p, al=arr_len, av=arr_vel, aw=arr_voice))
        arr_hex = " ".join(f"{t:02X}{p:02X}{l:02X}{v:02X}{w}" for t, p, l, v, w in
                           zip(at, arr_p, arr_len, arr_vel, arr_voice))
        texts.append("\n".join([
            f"# GENERATED by tools/midi_to_song.py from art/{midi}. Edit the MIDI, not this file.",
            f"name {NAMES[ci]}",
            "notes " + " ".join(f"{p}:{d}" for p, d in lead),
            "bass " + " ".join(f"{p}:{d}" for p, d in bass),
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
                     ",\n".join("    {" + ", ".join(f"{{{p}, {nn}}}" for p, nn in d["bass"]) + "}" for d in data) + "};"])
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
                  f"#define BAND_STEPS {BAND_STEPS}u   /* sixteenths in a record's bar */",
                  "static const uint8_t BAND_KICK[ARR_NCAROLS][BAND_STEPS] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["band"]["kick"]) + "}" for d in data) + "};",
                  "static const uint8_t BAND_SNARE[ARR_NCAROLS][BAND_STEPS] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["band"]["snare"]) + "}" for d in data) + "};",
                  "static const uint8_t BAND_HAT[ARR_NCAROLS][BAND_STEPS] = {",
                  ",\n".join("    {" + ", ".join(str(v) for v in d["band"]["hat"]) + "}" for d in data) + "};",
                  "static const uint8_t BAND_SWING[ARR_NCAROLS] = {" +
                  ", ".join(str(d["band"]["swing"]) for d in data) + "};"]);
    return ({"song_data.h": song, "chord_data.h": chord, "arrangement_data.h": arr},
            {name: text for (name, _, _), text in zip(ORDER, texts)})


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", action="store_true", help="fail if a generated file is stale")
    ap.add_argument("--style", help="take the beat from a Yamaha arranger style (.sty/.prs)")
    ap.add_argument("--main", default="main a", help="which of the style's Mains to read")
    args = ap.parse_args()
    headers, texts = build(args.style, args.main)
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
