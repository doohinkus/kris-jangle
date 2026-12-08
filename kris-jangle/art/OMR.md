# OMR provenance — how each score got into `art/`

The records and the background carol play from `art/*.musicxml` (the
committed readings of printed scores), rendered by
`tools/musicxml_to_midi.py` (records) and `tools/score_to_bed.py` (bed).
Each reading is recorded here with the tool that produced it, so a
conversion can be reproduced or audited years later.

The reader itself is **homr 0.6.2** (AGPL-3.0, CC-BY-SA model weights), run
offline as a dev tool through `uvx --from 'homr[cpu]' homr`: no homr code
or weights (models `segnet_308`, `encoder/decoder_pytorch_model_331`) ship
in the firmware. The inputs are one-page rasterizations at 300 dpi (PyMuPDF
1.26.4) of beginner editions at michaelkravchuk.com. The *melodies* are all
public domain; where an input print is a modern arrangement, the reading is
kept to what that arrangement states in notes — for Carol of the Bells the
instrumental melody of Shchedryk (Leontovich, 1916; the Wilhousky *lyrics*
are a separate, copyrighted work and are not used here at all).

| song | source reading | input | input credit | converted | result |
| --- | --- | --- | --- | --- | --- |
| Jingle Bells | `art/jingle-bells.musicxml` | `Jingle_Bells_C_Major.pdf` (pianolessons4children.com beginner edition, 2 pages, C major), 300 dpi PNG, local homr — note-for-note identical to the homr.site export of Dec 8 2026 | melody: James Lord Pierpont, 1857 (PD); this beginner print sets the melody alone on one staff | `musicxml_to_midi.py art/jingle-bells.musicxml --out art/jingle-bells.mid --bpm 105` (no tempo in the print; 105 BPM is the rendering the user approved; transpose 0) | 98 notes, 32 bars, 73 s; fidelity v2: 100% onsets, 100% durations |
| Deck the Halls | `art/deck-the-halls.musicxml` | `Deck-The-Halls-Easy.pdf` (michaelkravchuk.com, 2017), 1 page, melody + one-note left hand | melody: traditional Welsh, 16th c. (PD; no lyrics used) | `musicxml_to_midi.py ... --bpm 164` (no tempo in the print; lively as carols of this one go; transpose 0) | 89 notes, 16 bars, 23 s; fidelity v2: 100% / 100% |
| Carol of the Bells | `art/carol-of-the-bells.musicxml` | `Carol-Of-The-Bells-Easy.pdf` (michaelkravchuk.com, 2017), 1 page, melody + bass ostinato | melody: Shchedryk, Stanislav Lyudkevych, 1916 (PD); instrumental only — the English lyrics' copyright is not touched | `musicxml_to_midi.py ... --bpm 112` (no tempo in the print; its usual brisk tempo; transpose -4 into the window) | 168 notes, 33 bars, 53 s; fidelity v2: 100% / 100% |
| O Christmas Tree | `art/o-christmas-tree.musicxml` | `O-Christmas-Tree-Easy.pdf` (michaelkravchuk.com, 2019), 1 page, melody + one-note left hand | melody: traditional German (Siesler's version, 1841 arrangement of a folk tune; melody PD) | `musicxml_to_midi.py ... --bpm 80` (no tempo in the print; the old MIDI's own tempo, which the user confirmed; transpose 0) | 81 notes, 17 bars, 36 s; fidelity v2: 100% / 100% |
| Silent Night (bed) | `art/silent-night.musicxml` | `Silent-Night-Easy-Full-Score.pdf` (michaelkravchuk.com, 2019), 1 page, 23 bars, melody + left-hand roots | melody: Franz Gruber, 1818 (PD; no lyrics used) | `tools/score_to_bed.py` — tune = the score's top voice, bass = each bar's lowest note an octave down; the loop is its bars 1-8. Chord qualities and the percussion are the bed arrangement's own | 8-bar, 20 s loop; `gen_bed.py --check` keeps `bed_data.h` matched |

Slot 2 held Ding Dong Merrily on High until this route replaced it with
Carol of the Bells (the user's choice); the old hand-matched MIDI
(`ding-dong-merrily-on-high.mid`) and every hand-keyed list are gone —
`tools/fidelity.py --strict` (the suite's `kris-fidelity`) now gates all
four records on their score readings, note for note.
