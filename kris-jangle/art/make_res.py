#!/usr/bin/env python3
"""Build Carol Courier's resource payload from the art/*.wav clips.

Usage: python3 carol-courier/art/make_res.py   (run from the fm1-base root)
Reads the WAV sources below (44.1 kHz stereo, 16-bit) and writes
art/carol_res.bin, the payload tools/build.py places in the resource
region (fm1.toml resources = "art/carol_res.bin"). Add a clip by adding
its source and id here; the app (app.c) looks clips up by id.

piano-c4.wav is CC0 1.0 from Sam Gossner's VCSL (Versilian Studios,
https://github.com/sgossner/VCSL): Chordophones/Zithers/Grand Piano,
Kawai/Sustains/GPiano_sus_C4_v2_rr1_Player.wav, via
github.com/doohinkus/Felucca assets/samples-cc0/PIANO. Only the first
~0.9 s is used, pitch-shifted from C4 over F3..G5.
flute-c5.wav is CC0 1.0 from Sam Gossner's VSCO-2 Community Edition
(https://github.com/sgossner/VSCO-2-CE): Woodwinds/Flute/susvib/
LDFlute_susvib_C5_v1_1.wav, via the same Felucca directory.
sax-a3.wav is CC0 1.0 from VCSL: Aerophones/Reed Aerophones/Tenor
Saxophone/Non-Vibrato/BrettTenor_NV_Main_A#3_vl2_rr1.wav, same source.
Both are pitch-shifted like the piano; flute and sax are sustained
wind, so their attack and decay ride on the device's fixed envelope.

Each clip is downmixed to mono, leading/trailing silence (below a small
threshold) is trimmed with a short pad, downsampled to its rate below
(22050 Hz by averaging; voice and effects at 11025 Hz, which are still
intelligible and keep the whole payload inside the resource region:
app.h's APP_RES_SECTORS * 4096 - 32), peak-normalised and stored at the
clip's own width: unsigned 8-bit linear by default, with first-order noise
shaping to push the quantisation hiss where the low-pass and the ear both
care less; or signed 16-bit linear for clips where even the shaped 8-bit
floor is audible -- the piano's decay tail measured ~42 dB down at 8-bit,
mild static riding on every held note, and at 16-bit its noise is just the
source recording's own again.
Payload layout (little-endian):

    u32 magic "CSND" (0x444E5343)
    u32 version (2)
    u32 count (clips)
    u32 reserved (0)
    per clip: u16 id, u16 rate (Hz), u16 width (8 or 16), u16 reserved,
              u32 offset, u32 samples     (16 bytes; samples counts samples,
                                           whatever the width)
    clip data, back to back from the first offset

(version 1 was the same with 12-byte entries -- id/rate/offset/samples --
and 8-bit data only; the app reads both.)

The app (app.c) validates this and plays clips by id; if the resource
region is missing or does not match, it plays without them.
"""
import math
import pathlib
import struct
import wave
import array

ROOT = pathlib.Path(__file__).resolve().parent.parent  # carol-courier/
DST = ROOT / "art" / "carol_res.bin"
TRIM = 400        # |sample| below this (of 32767) counts as silence
# The instrument excerpts are cut from longer recordings while they still
# sound (the piano at a fifth of its strike): ended on that cut, every note
# that ran to its clip's end stopped with a click. Pitched up, the clip runs
# out sooner -- the octave-up LEVEL CLEAR phrase clicked on nearly every note.
FADE_MS = 80

CLIPS = [(1, "santa-intro.wav", 8820, 8), (2, "grump-jeer.wav", 8820, 8),
         (3, "reward-jingle.wav", 11025, 8), (4, "grump-lose.wav", 8820, 8),
         (5, "piano-c4.wav", 44100, 16), (6, "flute-c5.wav", 22050, 8),
         (7, "sax-a3.wav", 22050, 8)]  # id, source, output rate, sample width
# 8-bit linear costs about 60 KB against the speech clips (11025 -> 8820 Hz,
# still intelligible) to pay for the piano at full 44.1 kHz: its 22050 version
# had an 11 kHz ceiling, which is what made the carols' top octave sound
# buried. The instrument clips ride that trade. The piano goes 16-bit: its
# long decay lives 30-40 dB under the strike, where even shaped 8-bit noise
# rides the note as mild static -- measured tail floor ~42 dBFS before, the
# source's own floor now -- and its +25.7 KB fits the resource region's
# spare sectors. Speech and the winds stay 8-bit, where the shaping works.


def convert(src, out_rate, width):
    pad = 1102 * out_rate // 22050       # ~50 ms of silence kept at each end
    w = wave.open(str(ROOT / "art" / src))
    in_rate = w.getframerate()
    sampwidth = w.getsampwidth()
    chans = w.getnchannels()
    n = w.getnframes()
    # Instrument clips are short excerpts: piano 0.9 s, flute 0.6 s, sax 0.5 s.
    limit = {"piano-c4.wav": 22000, "flute-c5.wav": 15400, "sax-a3.wav": 14000}.get(src)
    if limit:
        n = min(n, limit)
    raw = w.readframes(n)
    w.close()
    # de-interleave any channel count and depth into mono 16-bit-range floats,
    # resampling 48 kHz sources down to 44.1 kHz by averaging.
    if sampwidth == 2:
        p = array.array("h")
        p.frombytes(raw)
        vals = [float(v) for v in p]
    elif sampwidth == 3:
        vals = []
        for i in range(0, len(raw) - 2, 3):
            v = raw[i] | (raw[i + 1] << 8) | (raw[i + 2] << 16)
            if v & 0x800000:
                v -= 0x1000000  # sign-extend 24-bit
            vals.append(float(v) / (1 << 24) * 32768.0)
    else:
        raise AssertionError(f"{src}: want 16/24-bit")
    if chans == 2:
        mono = [(vals[2 * i] + vals[2 * i + 1]) / 2.0 for i in range(len(vals) // 2)]
    else:
        mono = vals
    if in_rate != 44100:
        # 48 kHz -> 44.1 kHz: linear interpolation per frame, mono before.
        out = []
        for i in range(int(len(mono) * 44100 / in_rate)):
            f = i * in_rate / 44100.0
            j = int(f)
            frac = f - j
            if j + 1 < len(mono):
                out.append(mono[j] * (1.0 - frac) + mono[j + 1] * frac)
            else:
                out.append(mono[j])
        mono = out
    trim = 60 if src in ("piano-c4.wav", "flute-c5.wav", "sax-a3.wav") else TRIM
    live = [i for i, v in enumerate(mono) if abs(v) > trim]
    if live:
        mono = mono[live[0]:live[-1] + 1]
    factor = 44100 // out_rate
    down = [sum(mono[i:i + factor]) / len(mono[i:i + factor])
            for i in range(0, len(mono), factor)]
    peak = max(abs(v) for v in down) or 1.0   # before the fade: the level stays the same
    if limit:
        fade = min(len(down), FADE_MS * out_rate // 1000)
        for i in range(fade):            # raised cosine: 0 at the last sample
            down[-1 - i] *= 0.5 - 0.5 * math.cos(math.pi * i / fade)
    if width == 16:
        # signed 16-bit at the very same relative level (120/127 of scale):
        # no shaping -- the 16-bit floor is the recording's own, far below
        # anything audible through the player
        gain = 32767.0 * (120.0 / 127.0) / peak
        out16 = []
        for v in down:
            out16.append(max(-32768, min(32767, int(round(v * gain)))))
        z = b"\x00\x00"
        return (z * pad) + struct.pack("<%dh" % len(out16), *out16) + (z * pad)
    gain = 120.0 / peak
    # First-order noise shaping: the quantisation error is fed back against the
    # next sample, pushing the 8-bit hiss up where the player's low-pass and the
    # ear both care less. Unshaped 8-bit hiss reads as dust on every note.
    out8 = []
    err = 0.0
    for v in down:
        x = v * gain + err
        q = max(-128, min(127, int(round(x))))
        err = 0.9 * (x - q)
        out8.append(max(0, min(255, 128 + q)))
    return bytes([128] * pad) + bytes(out8) + bytes([128] * pad)


blobs = []
for clip_id, src, rate, width in CLIPS:
    data = convert(src, rate, width)
    blobs.append((clip_id, rate, width, data))
    print(f"{src} -> clip {clip_id}: {len(data) // (width // 8)} samples "
          f"at {rate} Hz, {width}-bit ({len(data) / (width // 8) / rate:.2f} s)")

header = struct.pack("<4I", 0x444E5343, 2, len(blobs), 0)
entries = b""
body = b""
for clip_id, rate, width, data in blobs:
    entries += struct.pack("<HHHHII", clip_id, rate, width, 0,
                           len(header) + 16 * len(blobs) + len(body),
                           len(data) // (width // 8))
    body += data
DST.write_bytes(header + entries + body)
print(f"payload {len(header) + len(entries) + len(body)} B -> {DST.name}")
