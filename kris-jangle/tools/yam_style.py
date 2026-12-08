#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Read a Yamaha arranger style (.sty/.prs) for its beat, not its sounds.

A style is a band that follows a chord held on the keyboard: MIDI patterns for
drums, bass and chords, plus a CASM chunk that says which recorded channel is
which part of the band and which root it was written on. None of it is sound
data, so what crosses to a carol is the groove: where the kick, the snare, the
hi-hat and the shaker fall in a bar, and how swung they are.

Yamaha does not publish the layout. This reads what the format is known to
hold: the file begins as a standard MIDI file (its sections marked "Main A"
and so on), and the chunks after the tracks carry CASM/CSEG/Sdec/Ctab. Channels
follow the arranger convention -- 8 and 9 rhythm, 10 bass, 11 and 12 chords,
13 to 15 phrases, 16 pad -- remapped by Ctab where the file says otherwise.

    python3 tools/yam_style.py art/ChristmasSwing1.S418.prs

prints one bar per line. tools/midi_to_song.py --style uses it directly.
"""
import struct
import sys

# General Midi percussion, grouped by what the FM-1 has a voice for.
DRUMS = {
    "kick": (33, 35, 36), "snare": (38, 39, 40), "rim": (37,),
    "hat": (42,), "foot": (44,), "open": (46,),
    "ride": (51, 53, 59), "shaker": (54, 69, 70, 82), "sleigh": (83,),
}
LINE_FOR = {}
for _line, _notes in DRUMS.items():
    for _n in _notes:
        LINE_FOR[_n] = _line
LINES = ("kick", "snare", "hat", "foot", "shaker", "sleigh")
BASS, CHORD = 10, (11, 12)


class StyleError(Exception):
    pass


class SMF:
    """A standard MIDI file's tracks, tempo, marker and notes."""

    def __init__(self, blob):
        if len(blob) < 14 or blob[:4] != b"MThd":
            raise StyleError("not a MIDI file: it does not begin with MThd")
        size = struct.unpack_from(">I", blob, 4)[0]
        # the header body is format, tracks, division: division is its last field
        self.division = struct.unpack_from(">H", blob, 8 + size - 2)[0]
        if self.division & 0x8000:
            raise StyleError("this style counts time in frames; only tick-based styles read")
        if not self.division:
            raise StyleError("the style's tick resolution is 0")
        self.tempo = 0.0
        self.sig = (4, 4)
        self.marks = []
        self.notes = []
        self.prog = {}
        at = 8 + size
        while blob[at:at + 4] == b"MTrk" and at + 8 <= len(blob):
            stop = min(len(blob), at + 8 + struct.unpack_from(">I", blob, at + 4)[0])
            self._track(blob, at + 8, stop)
            at = stop

    def _track(self, b, p, stop):
        tick, running, held = 0, None, {}
        while p < stop:
            v, p = self._vlq(b, p)
            tick += v
            if p >= stop:
                break
            s = b[p]
            if s == 0xFF:                                  # meta
                kind = b[p + 1]
                n, p = self._vlq(b, p + 2)
                body = b[p:p + n]
                if kind == 0x51 and not self.tempo and n == 3:
                    self.tempo = 60e6 / int.from_bytes(body, "big")
                elif kind == 0x58 and n >= 2:
                    self.sig = (body[0], 2 ** body[1])
                elif kind == 0x06:
                    self.marks.append((tick, body.decode("latin-1").strip()))
                p += n
                continue
            if s in (0xF0, 0xF7):                          # sysex: skipped
                n, p = self._vlq(b, p + 1)
                p += n
                continue
            if s & 0x80:
                running = s
                p += 1
            d1 = b[p]
            d2 = b[p + 1] if p + 1 < stop else 0
            kind = running & 0xF0
            ch = running & 0x0F
            p += 1 if kind in (0xC0, 0xD0) else 2
            if kind == 0x90 and d2:
                held[(ch, d1)] = {"tick": tick, "ch": ch, "note": d1, "vel": d2, "len": 0}
                self.notes.append(held[(ch, d1)])
            elif kind == 0x80 or kind == 0x90:
                n = held.pop((ch, d1), None)
                if n:
                    n["len"] = tick - n["tick"]
            elif kind == 0xC0 and ch not in self.prog:
                self.prog[ch] = d1

    @staticmethod
    def _vlq(b, p):
        v = 0
        while True:
            c = b[p]
            p += 1
            v = v * 128 + (c & 0x7F)
            if not c & 0x80:
                return v, p


def casm(blob):
    """CASM -> [{sections, tabs: [{src, dest, root, major}]}], one per CSEG."""
    segs, i = [], 0
    while True:
        i = blob.find(b"CASM", i)
        if i < 0:
            return segs
        n = struct.unpack_from(">I", blob, i + 4)[0]
        _walk_casm(blob, i + 8, min(len(blob), i + 8 + n), None, segs)
        i += 8


def _walk_casm(b, at, stop, seg, segs):
    q = at
    while q + 8 <= stop:
        ident = b[q:q + 4]
        n = struct.unpack_from(">I", b, q + 4)[0]
        body, end = q + 8, q + 8 + n
        if ident == b"CASM":
            _walk_casm(b, body, min(stop, end), seg, segs)
        elif ident == b"CSEG":
            seg = {"secs": None, "tabs": []}
            segs.append(seg)
            _walk_casm(b, body, min(len(b), end), seg, segs)
        elif ident == b"Sdec" and seg is not None:
            seg["secs"] = b[body:end].decode("latin-1", "replace").lower()
        elif ident in (b"Ctab", b"Ctb2") and seg is not None and n >= 20:
            src, dest = b[body], b[body + 9]
            if src < 16 and dest < 16:
                mute = [b[body + i] for i in (13, 14, 15, 16, 17)]
                seg["tabs"].append({"src": src, "dest": dest,
                                    "root": b[body + 18] if b[body + 18] < 12 else 0,
                                    "major": not any(mute) or bool(mute[4] & 1)})
        q = end


def _grid(steps, step, swing):
    """Where each step of a bar begins, in ticks: steps come in pairs, the
    first of each pair the longer one when the groove is swung."""
    out, at = [], 0
    for s in range(steps):
        out.append(at)
        late = s & 1
        at += 2 * step * (1 - swing if late else swing)
    return out


def beat(blob, main="main a"):
    """-> {steps, tempo, swing, bars: [[{line: [level per step]}]], bass, comp}

    Levels are 0 (nothing) to 9. `bass` holds the scale degree of each bass note
    (0 root, 7 fifth) and `comp` where the chords fall, both per step.
    """
    smf = SMF(blob)
    marks = sorted(smf.marks)
    want = [(t, n) for t, n in marks if n.lower().startswith("main")]
    if not want:
        raise StyleError("no Main section: this does not look like an arranger style")
    end = max((n["tick"] + n["len"] for n in smf.notes), default=1)
    secs = [(t, t2) for (t, n), (t2, _) in zip(want, want[1:])] + [(want[-1][0], end)]
    hit = [(a, b) for (a, b), (t, n) in zip(secs, want) if n.lower().replace(" ", "") == main.replace(" ", "")]
    frm, to = hit[0] if hit else secs[0]
    steps = 16 if smf.sig[1] == 4 and smf.sig[0] == 4 else 12 if smf.sig[0] == 6 else 0
    if not steps:
        raise StyleError(f"time signature {smf.sig[0]}/{smf.sig[1]}: a carol bar is 4/4 or 6/8")
    step = smf.division / 4                      # a step is a sixteenth
    bar = steps * step

    # the file's own channel map: a style may record its bass on any channel
    tabs = {}
    for seg in casm(blob):
        if seg["secs"] and main.replace(" ", "") not in seg["secs"].replace(" ", ""):
            continue
        for t in seg["tabs"]:
            if t["major"]:
                tabs[t["src"]] = t
    chans = {8, 9, 10, 11, 12}
    notes = []
    for n in smf.notes:
        if not (frm <= n["tick"] < to):
            continue
        ch = tabs.get(n["ch"], {}).get("dest", n["ch"]) if tabs else n["ch"]
        if ch in chans:
            notes.append(dict(n, ch=ch))
    if not notes:
        raise StyleError("the style's Main has nothing on the rhythm, bass or chord channels")

    # whichever swing puts the recorded onsets nearest the grid
    onsets = [(n["tick"] - frm) % bar for n in notes]

    def err_for(sw):
        g = _grid(steps, step, sw)
        return sum(abs(t - min(g, key=lambda x: abs(x - t))) for t in onsets)

    tried = [(err_for(sw), sw) for sw in (0.5, 0.56, 0.58, 0.62, 0.66, 0.7)]
    straight = err_for(0.5)
    err, swing = min(tried)
    if swing != 0.5 and err > straight * 0.8:
        swing = 0.5                              # straight, unless swung is clearly nearer
    g = _grid(steps, step, swing)

    bars, bass, comp = [], [], []
    nbars = max(1, min(8, round((to - frm) / bar)))
    for i in range(nbars):
        row = {line: [0] * steps for line in LINES}
        bline, cline = [0] * steps, [0] * steps
        for n in notes:
            rel = n["tick"] - frm - i * bar
            if rel < -step / 2 or rel >= bar:
                continue
            s = min(range(steps + 1), key=lambda k: abs((g[k] if k < steps else bar) - max(0, rel)))
            if s == steps:
                s = 0
            level = max(1, min(9, round(n["vel"] / 127 * 9)))
            if n["ch"] in (8, 9):
                line = LINE_FOR.get(n["note"])
                if line and level > row[line][s]:
                    row[line][s] = level
            elif n["ch"] == BASS:
                bline[s] = (n["note"] - tabs.get(n["ch"], {}).get("root", 0)) % 12
            elif n["ch"] in CHORD:
                cline[s] = level
        bars.append(row)
        bass.append(bline)
        comp.append(cline)
    return {"steps": steps, "tempo": smf.tempo or 100.0, "swing": swing,
            "bars": bars, "bass": bass, "comp": comp,
            "name": next((n for t, n in marks if t == frm), main)}


def _show(b):
    print(f"{b['name']}: {len(b['bars'])} bars of {b['steps']} steps at "
          f"{b['tempo']:.0f} bpm, swing {b['swing']:.2f}")
    for line in LINES:
        print(f"  {line:7s} " + " ".join("".join(str(v) if v else "." for v in bar[line])
                                         for bar in b["bars"]))
    print("  comp    " + " ".join("".join(str(v) if v else "." for v in c) for c in b["comp"]))
    print("  bass    " + " ".join("".join(".R57O"[0] if not v else
                                         {0: "R", 7: "5"}.get(v % 12, "x") for v in c)
                                  for c in b["bass"]))


def main(argv):
    if len(argv) < 2:
        __doc__ and print(__doc__)
        return 2
    blob = open(argv[1], "rb").read()
    main_name = argv[2] if len(argv) > 2 else "main a"
    b = beat(blob, main_name)
    _show(b)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
