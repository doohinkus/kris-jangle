#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""A flash image holding a CCR5 settings record (before the 1..10 knobs), to
check the 0..3 -> 1..10 knob upgrade in the host simulator.

The knobs were two bits each in env_a/env_d/env_r, four carols to a byte.
This image gives K1 carols 0..3 = 0,1,2,3 and K3 carol 1 = 1; they must come
in as 1,4,7,10 and 4. Scores, tempo, mode and sound must survive untouched.

    python3 kris-jangle/tests/mk_ccr5_image.py OUTFILE
    FM1B_FLASH=OUTFILE kris-jangle/build/host/kris-jangle_host \\
        kris-jangle/tests/knob_upgrade.txt OUTDIR
"""
import struct
import sys
import zlib

ST_MAGIC = 0x30583058
SETTINGS = 0xFC000                    # kris-jangle/app.h APP_STORE_MAP
HDR = struct.Struct("<IHHIII8xI")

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
)                                  # 40 bytes: the CCR5 record's exact length


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: mk_ccr5_image.py OUTFILE")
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
