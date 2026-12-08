# OMR provenance — how each score got into `art/`

The records are played from `art/*.musicxml` (the committed readings of
printed scores) rendered by `tools/musicxml_to_midi.py`. Each reading is
recorded here with the tool that produced it, so a conversion can be
reproduced or audited years later.

The reader itself is **homr 0.6.2** (AGPL-3.0, CC-BY-SA model weights), run
offline as a dev tool through `uvx --from 'homr[cpu]' homr`: no homr code
or weights (models `segnet_308`, `encoder/decoder_pytorch_model_331`) ship
in the firmware. The outputs are plain notation of **public-domain
melodies**; the arrangement credit of each input print is kept below, and
where a print is a copyrighted *arrangement* rather than a melody edition,
only the melody line — the public-domain part — is used.

| song | source reading | input | input credit | converted | result |
| --- | --- | --- | --- | --- | --- |
| Jingle Bells | `art/jingle-bells.musicxml` | `Jingle_Bells_C_Major.pdf` (pianolessons4children.com beginner edition, 2 pages, C major), 300 dpi PNG via PyMuPDF 1.26.4, then local homr 0.6.2 — note-for-note identical to the homr.site export of Dec 8 2026 | melody: James Lord Pierpont, 1857 (PD); this beginner print sets the melody alone on one staff | `tools/musicxml_to_midi.py art/jingle-bells.musicxml --out art/jingle-bells.mid --bpm 105` (no tempo in the print; 105 BPM is the Dec 8 rendering the user approved; transpose 0, window 41..77) | 98 notes, 32 bars, 73 s; fidelity v2: 100% onsets, 100% durations |

The three older carols (`deck-the-halls.mid`,
`ding-dong-merrily-on-high.mid`, `o-christmas-tree.mid`) still play from
public-domain `.mid` sources until their PDFs are picked and put through
this route; `tools/fidelity.py` scores them by melody search until then.
