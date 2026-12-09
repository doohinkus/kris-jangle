#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""A flash image holding a CCR5 settings record (before the 0..10 knobs), to
check the 0..3 -> 0..10 knob upgrade in the host simulator.

    python3 kris-jangle/tests/mk_ccr5_image.py OUTFILE
    python3 kris-jangle/tests/mk_ccr5_image.py OUTFILE ccr6
    python3 kris-jangle/tests/mk_ccr5_image.py OUTFILE ccr7

The knobs were two bits each in env_a/env_d/env_r, four carols to a byte.
This image gives K1 carols 0..3 = 0,1,2,3 and K3 carol 1 = 1; they must come
in as 0,3,7,10 and 3. Scores, tempo, mode and sound must survive untouched.

With the "ccr6" argument it writes the later record instead: magic CCR6, the
1..10 knobs stored as nibbles 0..9 (K1 carols = 0,1,2,9, K3 carol 1 = 4).
Those must upgrade to 0..10 levels 0,1,2,10 and 4 (round(10v/9)).

With the "ccr7" argument it writes the record just before K4: magic CCR7,
the 0..10 knob levels as straight nibbles (K1 carols = 3,0,7,10, K2 carol 0
= 5, K3 carols = 1,2,3,4). The knobs must survive untouched and every
carol's K4 must come in at normal speed (level 5).

    FM1B_FLASH=OUTFILE kris-jangle/build/host/kris-jangle_host \\
        kris-jangle/tests/knob_upgrade.txt OUTDIR
"""
import struct
import sys
import zlib

ST_MAGIC = 0x30583058
SETTINGS = 0xFC000                    # kris-jangle/app.h APP_STORE_MAP
HDR = struct.Struct("<IHHIII8xI")

v6 = len(sys.argv) == 3 and sys.argv[2] == "ccr6"
v7 = len(sys.argv) == 3 and sys.argv[2] == "ccr7"
if v7:
    # CCR7: the 0..10 knob levels stored straight in nibbles, four carols to
    # a word, the word's low byte in env_a/env_d/env_r and its high byte in
    # the three knob_hi bytes. K4's speed word does not exist yet; the app
    # must start every carol at normal speed (sc_k4 5) on upgrade.
    payload = struct.pack(
        "<I4I4H2B2B2BB3BBB3Bx",         # 43 used + 1 pad: the CCR7 record is 44
        0x43435237,                    # "CCR7"
        550, 0, 0, 0,                  # best_score[4]
        1, 0, 0, 0,                    # best_level[4]
        0, 0,                          # last_w1, last_w2
        1, 1,                          # sound_on, leds_on
        1, 0,                          # rsv[0] = mode (MEDIUM), rsv[1] = MIDI on
        3,                             # snd = PIANO
        0x03, 0x05, 0x21,              # K1 carols 0,1 = 3,0; K2 carol 0 = 5; K3 carols 0,1 = 1,2
        2,                             # grain = 1.5x tempo
        1,                             # staff on
        0xA7, 0x00, 0x43,              # K1 carols 2,3 = 7,10; K2 = 0,0; K3 carols 2,3 = 3,4
    )
elif v6:
    payload = struct.pack(
        "<I4I4H2B2B2BB3BBB3Bx",         # 43 used + 1 pad: settings_t aligns to 44
        0x43435236,                    # "CCR6"
        550, 0, 0, 0,                  # best_score[4]
        1, 0, 0, 0,                    # best_level[4]
        0, 0,                          # last_w1, last_w2
        1, 1,                          # sound_on, leds_on
        1, 0,                          # rsv[0] = mode (MEDIUM), rsv[1] = MIDI on
        3,                             # snd = PIANO
        0x10, 0x00, 0x40,            # K1 low byte: carols 0,1; K3 carol 1 = 4
        2,                             # grain = 1.5x tempo
        1,                             # staff on
        0x92, 0, 0,                    # K1 high byte: carols 2,3 = 2,9
    )
else:
    payload = struct.pack(
        "<I4I4H2B2B2BB3BBB",
        0x43435235,                    # "CCR5"
        550, 0, 0, 0,                  # best_score[4]
        1, 0, 0, 0,                    # best_level[4]
        0, 0,                          # last_w1, last_w2
        1, 1,                          # sound_on, leds_on
        1, 0,                          # rsv[0] = mode (MEDIUM), rsv[1] = MIDI on
        3,                             # snd = PIANO
        0xE4, 0x00, 0x04,              # env_a: K1 = 0,1,2,3; env_d 0; env_r: K3 carol 1 = 1
        2,                             # grain = 1.5x tempo
        1,                             # staff on
    )                                  # the record's exact length


def main():
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] not in ("ccr6", "ccr7")):
        sys.exit("usage: mk_ccr5_image.py OUTFILE [ccr6|ccr7]")
    image = bytearray(b"\xff" * 0x100000)
    header = HDR.pack(ST_MAGIC, 0, 0, 1, len(payload), zlib.crc32(payload), 0)
    header = header[:28] + struct.pack("<I", zlib.crc32(header[:28]))
    sector = SETTINGS
    image[sector:sector + 32] = header
    image[sector + 256:sector + 256 + len(payload)] = payload
    with open(sys.argv[1], "wb") as f:
        f.write(image)


if __name__ == "__main__":
    main()
