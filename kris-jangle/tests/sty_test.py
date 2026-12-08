#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""tools/yam_style.py reads a style's beat: proven on a style written here.

Yamaha's layout is unpublished, so the reader is built against known files.
This writes one: a standard MIDI file with Main markers, a swung backbeat on
channel 9, a bass line recorded on channel 3 (which its CASM table says is the
bass), and chord stabs on 12 -- then asks the reader what the groove was.

    python3 tests/sty_test.py
"""
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import yam_style  # noqa: E402

TPQ = 480
FAILS = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        FAILS.append(what)


def vlq(n):
    out = bytes([n & 0x7F])
    n >>= 7
    while n:
        out = bytes([(n & 0x7F) | 0x80]) + out
        n >>= 7
    return out


def track(events):
    """Events in tick order: a MIDI file's times are deltas, never negative."""
    body, last = b"", 0
    for tick, data in sorted(events, key=lambda e: e[0]):
        body += vlq(tick - last) + data
        last = tick
    body += vlq(0) + b"\xFF\x2F\x00"
    return b"MTrk" + struct.pack(">I", len(body)) + body


def midi(ch, note, vel, at, end):
    """Note on/off for one channel, with its delta times."""
    return [(at, bytes([0x90 | ch, note, vel])), (end, bytes([0x80 | ch, note, 0]))]


def swing_grid(steps, step, swing):
    """Where a swung grid puts its steps: the second of each pair is late."""
    out, at = [], 0
    for s in range(steps):
        out.append(at)
        at += 2 * step * (1 - swing if s & 1 else swing)
    return out


def build_style():
    """Two bars of a swung 4/4 backbeat, with a bass line and chord stabs.

    Placed on a swung grid (the second of each pair of sixteenths late), which
    is what the reader is asked to notice: a straight quantise would miss every
    off-beat note here.
    """
    SWUNG = 0.62
    grid = swing_grid(16, TPQ // 4, SWUNG)
    ev = [(0, b"\xFF\x51\x03" + (500000).to_bytes(3, "big")),          # 120 bpm
          (0, b"\xFF\x58\x04\x04\x02\x24\x08"),                        # 4/4
          (0, b"\xFF\x06\x06Main A"),
          (0, bytes([0xC9, 1]))]                                       # a GM kit on channel 9
    bar = TPQ * 4
    for rep in range(2):
        base = rep * bar
        hit = lambda s: int(base + grid[s])                            # noqa: E731 (test fixture)
        for s, note, vel in ((0, 36, 110), (5, 36, 80),                # kick: beat 1, the swung and of 2
                             (4, 38, 110), (12, 38, 95),               # snare on beats 2 and 4
                             (2, 42, 45), (6, 42, 45), (10, 42, 45), (14, 42, 45)):
            ev += midi(9, note, vel, hit(s), hit(s) + 40)
        for s in (0, 4, 8, 12):                                        # hats keep the quarter
            ev += midi(9, 42, 60, hit(s), hit(s) + 40)
        for s, note in ((0, 48), (8, 55)):                             # bass: root, then its fifth
            ev += midi(3, note, 100, hit(s), hit(s) + TPQ)
        ev += midi(12, 64, 90, hit(0), hit(0) + 200)                   # chords on beats 1 and 3
        ev += midi(12, 67, 80, hit(8), hit(8) + 200)
    ev.append((bar * 2, b"\xFF\x06\x06Main B"))
    out = b"MThd" + struct.pack(">IHHH", 6, 1, 1, TPQ) + track(ev)

    # CASM: one group for both Mains, saying channel 3 is the bass on C
    def chunk(ident, body):
        return ident + struct.pack(">I", len(body)) + body

    ctab = bytearray(24)
    ctab[0] = 3            # the recorded channel
    ctab[9] = 10           # it is the bass
    ctab[18] = 0           # written on C
    cseg = chunk(b"Sdec", b"main a,main b") + chunk(b"Ctab", bytes(ctab))
    return out + chunk(b"CASM", chunk(b"CSEG", cseg))


def main():
    blob = build_style()
    pathlib.Path("/tmp/kris_style_probe.sty").write_bytes(blob)
    b = yam_style.beat(blob, "main a")
    check(b["steps"] == 16, "a 4/4 bar reads as 16 steps")
    check(abs(b["tempo"] - 120.0) < 0.01, f"tempo 120 (got {b['tempo']:.0f})")
    check(b["swing"] > 0.5, f"the swung eighths are felt (swing {b['swing']:.2f})")
    check(len(b["bars"]) == 2, f"both bars of the Main are read ({len(b['bars'])})")
    bar = b["bars"][0]
    check(bar["kick"][0] >= 8, f"the kick is on step 1 (level {bar['kick'][0]})")
    check(bar["kick"][5] >= 5, f"and on the swung and of 2 (step 6, level {bar['kick'][5]})")
    check(bar["snare"][4] >= 8 and bar["snare"][12] >= 7,
          f"the snare answers on beats 2 and 4 ({bar['snare'][4]}, {bar['snare'][12]})")
    check(sum(1 for v in bar["hat"] if v) >= 8, f"the hat keeps the quarters ({sum(1 for v in bar['hat'] if v)} steps)")
    check(b["bass"][0][0] == 0, "the bass's first note is its root")
    check(b["bass"][0][8] == 7, "and its beat-3 note is the fifth")
    check(b["comp"][0][0] >= 5, "a chord falls on beat 1")
    try:
        yam_style.casm(b"MThd" + struct.pack(">IHHH", 6, 1, 1, TPQ))
        check(True, "a file with no CASM still parses (an empty map)")
    except Exception as e:
        check(False, f"a file with no CASM still parses: {e}")
    try:
        yam_style.beat(b"not a midi file at all")
        check(False, "junk is refused")
    except yam_style.StyleError:
        check(True, "junk is refused")
    print("sty_test: " + ("FAILED " + "; ".join(FAILS) if FAILS else "ok"))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
