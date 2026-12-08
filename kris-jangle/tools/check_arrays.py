#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Audit the generated carol arrangement against the source MIDIs.

This is the first half of the Step-1 bug-hunt harness: it reports, per carol,
how many events the app will schedule, which voice each one was given, the
written note lengths, and the busiest moment (the most notes sounding at
once). It also compares the classified lead notes with the strongest note at
each onset in the MIDI, which is where the stray high notes come from.

    python3 tools/check_arrays.py
    python3 tools/check_arrays.py --check   # fail if the header is stale

Musical problems are printed as WARN, not made into failures: the known bugs
are what we are hunting, not a reason to break the build before they are fixed.
"""
import argparse
import pathlib
import re
import sys

BASE = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(BASE / "tools"))
import midi_to_song as gen  # noqa: E402  (tools/ is not a package)

HIGH = 74                  # MIDI D5: a "lead" this high is suspicious in these carols
LEAD_VEL = 67              # the generator's lead-velocity floor


def parse_arrays(text):
    """Read ARR_N / ARR_DT / ARR_P / ARR_L / ARR_V / ARR_W from a header."""
    def body(name):
        m = re.search(r"ARR_" + name + r"\b[^=]*=\s*\{", text)
        if not m:
            raise ValueError(f"ARR_{name} missing")
        start = m.end() - 1
        depth = 0
        for j in range(start, len(text)):
            if text[j] == "{":
                depth += 1
            elif text[j] == "}":
                depth -= 1
                if depth == 0:
                    return text[start + 1:j]
        raise ValueError(f"ARR_{name} unbalanced")

    def ints(s):
        return [int(x) for x in re.findall(r"\d+", s)]

    def rows(s):
        out, depth, cur = [], 0, ""
        for ch in s:
            if ch == "{":
                depth += 1
                if depth == 1:
                    cur = ""
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    out.append(ints(cur))
            elif depth:
                cur += ch
        return out

    arr = {"n": ints(body("N"))}
    for name in ("DT", "P", "L", "V", "W"):
        arr[name.lower()] = rows(body(name))
    return arr


def read_arrays(path=None):
    return parse_arrays((path or BASE / "arrangement_data.h").read_text())


def expected_leads(name):
    """A heuristic melody: the loudest note at each onset.

    This is a hint, not ground truth — the arranging rules may put a high
    chord note above the tune. top_leads() is the second opinion.
    """
    midi = dict((n, f) for n, f, _ in gen.ORDER)[name]
    best = {}
    for tick, length, pitch, vel in gen.midi_notes(gen.ART / midi):
        if vel >= LEAD_VEL and pitch >= 62:
            old = best.get(tick)
            if old is None or (vel, pitch) > (old[3], old[2]):
                best[tick] = (tick, length, pitch, vel)
    return [(n[0], n[2]) for n in sorted(best.values())[:32]]


def rule_leads(name):
    """The melody rule the generator uses for this carol (a consistency check)."""
    midi, rule = dict((n, (f, r)) for n, f, r in gen.ORDER)[name]
    groups = {}
    for note in gen.midi_notes(gen.ART / midi):
        groups.setdefault(note[0], []).append(note)
    out = {}
    for tick, notes in groups.items():
        if rule == "loud":
            upper = [n for n in notes if n[2] >= 55 and n[3] >= 60]
            if upper:
                out[tick] = max(upper, key=lambda n: (n[3], n[2]))[2]
        elif rule == "top":
            out[tick] = max(notes, key=lambda n: (n[2], n[3]))[2]
    return [(t, p) for t, p in sorted(out.items())]


def top_leads(name):
    """Second melody heuristic: the highest note at each onset."""
    midi = dict((n, f) for n, f, _ in gen.ORDER)[name]
    best = {}
    for tick, length, pitch, vel in gen.midi_notes(gen.ART / midi):
        if vel >= 40:
            old = best.get(tick)
            if old is None or (pitch, vel) > (old[2], old[3]):
                best[tick] = (tick, length, pitch, vel)
    return [(n[0], n[2]) for n in sorted(best.values())[:32]]


def starts(arr, carol):
    """Absolute tick of each event, from the delta ticks in ARR_DT."""
    tick, out = 0, []
    for i in range(arr["n"][carol]):
        tick += arr["dt"][carol][i]
        out.append(tick)
    return out


def max_simultaneous(arr, carol, tail=None):
    """Most notes sounding at once.

    tail=None uses ARR_L, the length the MIDI wrote. A number adds the app's
    piano fade to each note: 0.35 s (rel_scale 0.3, rlim * 1.5), about 4
    sixteenths at 1x and about 6 at 1.5x. That is the number that can
    starve NVOICES.
    """
    if tail is None:
        spans = [(t, t + max(1, arr["l"][carol][i]))
                 for i, t in enumerate(starts(arr, carol))]
    else:
        spans = [(t, t + tail) for t in starts(arr, carol)]
    begins = sorted(s for s, _ in spans)
    ends = sorted(e for _, e in spans)
    i = j = now = peak = 0
    while i < len(begins):
        if begins[i] < ends[j]:          # an end at the same tick goes first
            now += 1
            peak = max(peak, now)
            i += 1
        else:
            now -= 1
            j += 1
    return peak


TAILS = ((1.0, 4), (1.25, 6), (1.5, 6))   # tempo multiplier, piano fade in sixteenths (rounded up)


def analyze(arr):
    """One report per carol: class counts, voice mismatches and lead notes."""
    out = []
    for c, (name, _, _) in enumerate(gen.ORDER):
        n = arr["n"][c]
        w = arr["w"][c][:n]
        p = arr["p"][c][:n]
        v = arr["v"][c][:n]
        ticks = starts(arr, c)
        want = expected_leads(name)
        lead_ticks = dict(want)
        want_w = [0 if ticks[i] in lead_ticks and p[i] == lead_ticks[ticks[i]]
                  else 2 if p[i] <= 52 else 1 for i in range(n)]
        classified = [pp for pp, ww in zip(p, w) if ww == 0]
        intended = [pp for _, pp in want]
        top = [pp for _, pp in top_leads(name)]
        rule = [pp for _, pp in rule_leads(name)]
        out.append(dict(name=name, n=n, lead=w.count(0), chord=w.count(1),
                        bass=w.count(2), peak=max_simultaneous(arr, c),
                        tails=[(tempo, max_simultaneous(arr, c, tail))
                               for tempo, tail in TAILS],
                        classified=classified, intended=intended, top=top, rule=rule,
                        voice_mismatch=sum(a != b for a, b in zip(w, want_w)),
                        high_leads=[(i, pp) for i, (pp, ww) in enumerate(zip(p, w))
                                    if ww == 0 and pp >= HIGH]))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", action="store_true", help="fail if the header is stale")
    args = ap.parse_args()
    arr = read_arrays()
    if args.check:
        fresh = parse_arrays(gen.build()[0]["arrangement_data.h"])
        if arr != fresh:
            print("FAIL arrangement_data.h is stale; run tools/midi_to_song.py", file=sys.stderr)
            return 1
        for key in ("dt", "p", "l", "v", "w"):
            if len(arr[key]) != len(arr["n"]) or any(len(col) != n for col, n in zip(arr[key], arr["n"])):
                print(f"FAIL ARR_{key.upper()} row lengths do not match ARR_N", file=sys.stderr)
                return 1
        print("  ok arrangement_data.h matches the MIDIs")
        return 0

    for r in analyze(arr):
        print(f"{r['name']}  ({r['n']} events)")
        print(f"  voices: lead {r['lead']}, chord {r['chord']}, bass {r['bass']}"
              f"   max simultaneous (written lengths): {r['peak']}")
        print("  max simultaneous (app's piano fade): "
              + ", ".join(f"{t}x: {n}" for t, n in r["tails"]))
        print(f"  classified lead: {' '.join(str(x) for x in r['classified'][:32])}")
        print(f"  MIDI loudest   : {' '.join(str(x) for x in r['intended'][:32])}")
        print(f"  MIDI highest   : {' '.join(str(x) for x in r['top'][:32])}")
        loud = sum(a != b for a, b in zip(r["classified"], r["intended"]))
        high = sum(a != b for a, b in zip(r["classified"], r["top"]))
        chosen = sum(a != b for a, b in zip(r["classified"], r["rule"]))
        print(f"  lead mismatch, rule/loudest/highest: {chosen}/{loud}/{high}"
              f"   voice-class mismatch: {r['voice_mismatch']}")
        if r["high_leads"]:
            print(f"  WARN lead notes >= {HIGH}: {r['high_leads'][:12]}")
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
