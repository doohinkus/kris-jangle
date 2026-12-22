# Kris Jangle

By w33tSnx. Source: https://github.com/doohinkus/kris-jangle

A Christmas song game for the M-VAVE FM-1. The FM-1 plays the start
of a public-domain carol and you replay it on the 27 keys. The song
builds three notes per level until level 11 is the whole song. Three
misses sends you to Grump Mode (a recorded jeer), and Frosty melts as you
miss: one miss slumps him and tips his hat over his face, two leave him a
puddle with his hat and scarf lying in it. It plays in a winter
dusk — a deep blue sky fading to peach, the first stars, firs of different
sizes on the ridge — in a chunky pixel face (Terminus). The title screen
is laid out in wooden boxes with snow on their top edges — PLAY MODE and SONG
lists on top, a battery lightbulb beside the name and a KEEP SCORE box below —
and on the sound pages and during YOUR TURN holding a key shows a large
note modal with its name and MIDI number. For grown-ups, SELECT on the sound
page turns on a music staff that writes the notes the demo plays and you
play, with their real values — a treble clef, leaning note heads, sharps,
ledger lines, bar lines — written in black ink straight on the dusk sky, the
firs on the ridge stepping aside so the ink reads, a miss in deep crimson —
on by default. With the staff on, the note modal stays hidden: the staff
writes the notes instead.

Four carols: Jingle Bells, Deck the Halls, Carol of the Bells,
and O Christmas Tree. Pick one in the SONG box on the HOME screen
(turn SELECT); Deck the Halls by default. Replay is on piano or the
selected sound. Three misses → Grump Mode; the third Grump visit in one
song → Satan Mode, where the level plays backwards and you replay it
backwards; finish level 11 and PLAY offers the next song. Clearing a level
celebrates with the carol's own hook — Jingle Bells' "jingle bells, jingle
bells, jingle all the way" refrain (from bar 17 of its score), the other
three their opening notes — eight notes an octave above the notes you just
played, in tightened two-thirds fanfare steps, on piano, at the ALGO tempo.

On the menus — the title, the sound page and the badge opened from the
title — a quiet arrangement of Silent Night plays softly in the background:
piano melody and chords, a plucked synth bass and light percussion. Its tune and bass are the
printed score's own — `art/silent-night.musicxml`, read by homr, with the
first eight bars (one full period) as the loop. Each 20-second pass fades in
over 2 seconds, fades out at its end and rests for 4 seconds before beginning
again. A game has none: it stops on PLAY and stays away through the demo, your
turn and LEVEL CLEAR, until HOME.
`tools/score_to_bed.py` prints the tune and bass lines from the score; edit
`tracks/silent-night.txt` (its chords, percussion and fade/pause headers)
and re-run `tools/gen_bed.py`; no audio clip or flash layout changes are
needed.

**Santa Clause** on the HOME screen (press SEQ) plays the four carols' full
MIDI arrangements: every note of the melody, all the accompanying notes and
the bass, at their real ticks, lengths and velocities. The game's levels still
use their 32-note lead lines (Carol of the Bells plays its bell cell twice,
then the climbing bars and the high bells -- not twelve repetitions of the
same four notes), so scores and saved progress keep their meaning.
PRESET chooses a carol, PLAY starts or stops it, and K1/K2/K3 wear it like a
record. Each knob has levels 0 to 10: 0 is no effect at all and 10 is the
strongest, and they clamp at the ends; the page draws their levels as candy
meters in snowed-over tracks (art/meter10.png, art/meter16.png). K1 sweeps smoothly from a warm low-pass,
through a resonant middle, to a thin high-pass; K2 adds slow tape wow with
flutter, bending the pitch of the sampled notes themselves; K3 adds hiss and
crackle. K4 is the tape's own speed, −5 to 10 with 5 the written tempo: 6–10
play faster and pull the pitch up with them (10 is 2x), 4–1 drag down to a
floor of 0.4x, and 0 holds that same floor — the scale has no dead stop, so
the trip from slow into reverse flips direction at the slowest real speed
instead of passing through silence. The blue cells, −1 to −5, run the record
backwards, from the floor at −1 up to full at −5 (a flipped tape starts with
the song's closing chords, and each note swells into its own strike: the
piano clip reads backwards too). The pitch follows the square root of the
floored tempo — the deepest drop is about a fifth — so every dragged note
stays inside what the speaker can put out, and a slowed note whose clip runs
out keeps sounding, its own tail looping under the head until the next one
arrives. Run it backwards and the page flips to Satan
Mode's look — hell's sky, ember snow, the devil where Frosty stood — until
the tape stops or turns forward. Its meter fills outward from a notch at normal, and its
stripes scroll with the record while one plays. While the song plays the same knobs wear the picture too: K1
softens or thins it, K2 bends the scanlines and K3 snows on it, as on an old
television. SAVE keeps each carol's knobs and its speed. The record rides the ALGO tempo
the EDIT page sets (1x is the carol's written tempo, 1.25x/1.5x ride it up),
shown on both screens. Santa and Frosty move to the
beat.

`tools/midi_to_song.py` reads the four `.MID` files in `art/` and generates
`chord_data.h` (every note at each lead onset) and `arrangement_data.h` (the
full arrangements, on a **sixteenth-note grid** so dots and eighths survive).
`songs/*.txt` are generated, readable copies: a 32-note `NOTE:STEPS` lead line
for gameplay, a bass line and an `arr` line of packed MIDI events. Run
`python3 tools/midi_to_song.py` after changing a MIDI (`--check` verifies all
the outputs). All four carols come from printed scores the same way:
`homr` reads a beginner-edition PDF into `art/<song>.musicxml` (the committed
source of truth; provenance in `art/OMR.md`), and
`tools/musicxml_to_midi.py` renders it to `art/<song>.mid` — plain notation
of public-domain melodies. The old `art/jingle-bells-keyboard.mid` was a
mislabelled Coventry Carol with a third-party copyright, removed; slot 2
held a hand-matched Ding Dong Merrily on High MIDI until the user chose
Carol of the Bells to replace it. `tools/fidelity.py` proves each carol plays
the tune it is named after: **every note of the score, whole** (pitch, onset
and duration on the device's own grid, all four songs), with each score's
melody line as a sub-report. `art/OMR.md` records where every score reading
came from. The suite runs it as `kris-fidelity --strict`.

**To hear an edit, no firmware rebuild:** `python3 tools/audition.py
songs/deck-the-halls.txt --knobs 7,7,7` plays the generated arrangement through
the real app and prints an `afplay` command for the WAV. In the browser emulator,
switch on, pick the carol slot next to **Load song…**, choose the text file,
then press **SEQ** and **PLAY**; the screen shows `SONG EDITED`. Both send the
data as SysEx into RAM, so a reboot clears them. To make an edit permanent,
change the MIDI, run `midi_to_song.py`, rebuild and install.

Santa Clause plays the arrangement on the piano it was written for: every MIDI
note at its own pitch, velocity and written length, with a short piano fade.
The old lead/pad/bass split is gone from the record player, so its sound no
longer follows the selected sound; the game's own demo and levels are unchanged.
`piano-c4.wav` is in fact a C5 sample, so `PIANO_BASE` is 72, and
`tools/pitch_test.py --check` plays C4 and E5 through the app and fails if
either is more than 25 cents off. A carol sounds a dozen notes at once, so
each of its voices is mixed at 0.55 with a ~6 ms onset and a low-pass that
follows the pitch: at full level the sum reached 1.57 before the soft clip,
whose knee it is at 0.68, and every onset was being bent — `tests/arrangement.txt`
now expects the soft clip to bend under 1% of the samples it renders.

The carol plays the MIDI and nothing else: no drummer, no added beat. An
earlier build looped a swung kick/snare/hat bar under each carol (grooves
readable from Yamaha arranger styles by `tools/yam_style.py`); it stole piano
voices and coloured the record, so it was taken out. `tools/yam_style.py` and
`tests/sty_test.py` stay as the style reader, unused by the player.

**Investigating the arrangement's sound (Step 1 of the MIDI-fidelity hunt):**
`python3 tools/check_arrays.py` reports each carol's voice split, the busiest
moment (using the MIDI's lengths and the app's piano fade), and how its lead
notes compare with the MIDI's own melody; `--check` fails if the header is
stale. `python3 tools/trace_arrangement.py songs/jingle-bells.txt --slot 0`
runs the host with `FM1B_ARR_TRACE` set and writes a CSV of every scheduled
note, its voice slot and any voice it displaced, then compares the lead notes
with the MIDI. `audition.py --peaks` prints the strongest pitches in each
window of its WAV. These are diagnostics: the tools measure the sound, they do
not change it.

LFO shows the badge: a QR code on the FM-1's screen that opens a page
on the phone with the carol and the level in the address. The page is the
game's own world — the dusk sky in its ten bands, the chunky face (its
headings are drawn as images, the way the device draws them), and the
badge itself on a snowflake of ice with the game's paper inside it. It is
laid out for a phone held either way up. It can share the badge as an
image. It works offline after the first load. Finish a whole song and the
badge comes on its own — the trophy for the song. The codes are made at
build time (there is no QR encoder on the FM-1): one a carol and a level,
44 of them, 6 KB of flash.

- Try it first in the browser emulator:
  https://doohinkus.github.io/kris-jangle/emu/
- Install from Chrome or Edge (back up first — firmwares share the
  settings sectors):
  https://doohinkus.github.io/kris-jangle/install/
- The badge page: https://doohinkus.github.io/kris-jangle/sound/
- Full manual: `docs/MANUAL.md` / https://doohinkus.github.io/kris-jangle/manual/

| File | What |
| --- | --- |
| `app.h` | Name, store objects and offsets, and the app's half of the platform contract |
| `app.c` | The game: carol data, six-voice engine (bells/choir/kazoo/piano/flute/sax), screens, saving |
| `fm1.toml` | Build and site settings |
| `words.tsv` | Screen-reader words |
| `tests/basic.txt` | Host simulator checks: levels build cumulatively (3 then 6 notes), the combo/perfect/best callouts, the demo's chord backing and the LEVEL CLEAR success phrase, the menu-music flag, saving, three misses → Grump Mode |
| `tests/bed.txt` | The background carol: it waits out Santa's intro, stops for the game (LISTEN, YOUR TURN and LEVEL CLEAR), returns on HOME, wraps its 20-second loop, and is audible in a captured WAV |
| `tests/santa.txt` | Santa Clause: SEQ opens it, PRESET picks a carol, PLAY starts/stops, K1/K2/K3 change the wear, K4 starts at normal speed, and SAVE keeps the knobs per carol through a reboot |
| `tests/sc_speed.txt` | K4's tape speed: notes consumed in a fixed window scale with the level (2x nearly doubles them, the floor drags them), the knob clamps at −5 and 10, levels 0..2 share the 0.4x floor (no dead stop: the slow-to-reverse transition flips direction, not volume), and the negative levels walk the cursor backwards through the record |
| `tests/sc_tape.txt` | The flipped tape's tails: a two-event RAM arrangement played forwards and backwards, with rev_voices proving which reading the live notes use and tape-fwd/tape-rev.wav showing the mirrored shape (attack-and-decay vs swell-into-the-strike) |
| `tests/songs.txt` | A SysEx frame loads an edited song into a carol slot in RAM; the loaded notes and the game's chords play |
| `tests/tempo.txt` | The sound page's ALGO knob cycles 1x/1.25x/1.5x demo speed (1.5x by default), kept with SAVE, and the faster demo really finishes sooner |
| `tests/melt.txt` | Frosty melts as you miss: one miss slumps him, two leave him a puddle, a new turn puts him back together |
| `tests/satan.txt` | Satan Mode: the third Grump visit, the level's demo and turn backwards (Deck the Halls level 1 as 69, 70, 72), the double bonus for clearing it, the return to normal mode at the same level, and PLAY skipping the reversed sounds |
| `tests/staff.txt` | The staff: on by default, toggled on the sound page, kept with SAVE, writing the demo's and the player's notes with their values (misses red, a black key's sharp, the bar scrolling) |
| `tests/staff_upgrade.txt` | A pre-staff (CCR4) settings record keeps its bytes and the staff comes in on; it now upgrades through CCR6 (`tests/mk_ccr4_image.py` makes the flash image) |
| `tests/knob_upgrade.txt` | A CCR5 save keeps its scores and settings while its 0–3 knob levels spread onto 1–10 (`tests/mk_ccr5_image.py` makes the flash image) |
| `tests/knob7.txt` | A CCR7 save keeps its scores, settings and knob levels while K4's speed word comes in at normal for every carol, and a turned level survives the upgraded save (`tests/mk_ccr5_image.py OUTFILE ccr7` makes the flash image) |
| `tests/screens.txt` | The manual's screenshots |
| `tests/scan.txt` | The badge screen: LFO shows the QR, the code is the one for the carol and the level, PLAY goes back |
| `tests/song.txt` | The whole song, and the badge at its end: the celebration, then the QR of the song, then the next song (`tests/mk_song_script.py` makes the script from the generated notes in `song_data.h`) |
| `tests/badge_test.mjs` | The badge page's checks: the codes a carol and a level, the page's numbers, the art the page draws, the offline cache |
| `tracks/silent-night.txt` | The background carol: tune and bass as the printed score wrote them (see `tools/score_to_bed.py`), with this arrangement's chord qualities and a light kick/shaker pattern, all as text (`NOTE:STEPS`, in 3/4) |
| `bed_data.h` | The generated track: note, chord and percussion arrays made from the text above |
| `tools/gen_bed.py` | Compiles the text track into `bed_data.h`; `--check` says if the header is stale |
| `tools/score_to_bed.py` | Prints the bed's tune and bass lines from `art/silent-night.musicxml`, so the score stays their source of truth |
| `tools/musicxml_to_midi.py` | Renders a MusicXML score reading onto the app's grid: chords, ties, voices whole, one transposition into the playable window, format 1 at tpqn 256 (stdlib only) |
| `tools/fidelity.py` | Proves each record plays its score, every note whole (`--strict` in the suite, `kris-fidelity`); the melody line as a sub-report, `--audio` asks the sound itself |
| `tests/arrangement.txt` | A SysEx frame loads the first 39 events of a full MIDI arrangement into a carol slot in RAM and the record plays them, nothing else |
| `tests/sty_test.py` | The style reader, proven on a style it writes: 16 steps, tempo, the swing it recovers, the backbeat, the CASM remap of a bass channel |
| `songs/*.txt` | Generated, readable copies: 32 lead notes with lengths in eighths, a bass line and an `arr` line of packed MIDI events |
| `song_data.h` | The generated 32-note lead, durations and bass for the game's levels |
| `chord_data.h` | The generated accompaniment: every note at each of the 32 lead onsets, with velocity and length |
| `arrangement_data.h` | The generated full arrangements: every MIDI note's tick, length, velocity and voice |
| `tools/midi_to_song.py` | Compiles `art/*.mid` into all three headers and the text copies; `--check` says if any output is stale (`gen_songs.py` is a compatibility shim) |
| `tools/audition.py` | Loads one `songs/*.txt` through the host app and writes a WAV you can hear; `--knobs 7,7,7` adds wear, `--peaks` prints its strongest pitches |
| `tools/check_arrays.py` | The static half of the bug-hunt harness: voice split, note overlap and lead notes vs the MIDI; `--check` says if the header is stale |
| `tools/yam_style.py` | Reads a Yamaha arranger style (`.sty`/`.prs`) for its beat: the MIDI, the CASM channel map, and one Main quantised onto swung sixteenths |
| `tools/trace_arrangement.py` | The runtime half: a host trace of every scheduled note, its voice slot and any voice it stole, as CSV; `--strict` fails on lead mismatches |
| `web/emu/app.js`, `web/emu/app_worklet.js` | The emulator's **Load song…** control: sends a text file to the app as SysEx |
| `tools/gen_qr.py` | Makes the QR codes (`qr_data.h`), one a carol and a level; `--check` says if the header is stale |
| `tools/qrcodegen.py` | Project Nayuki's QR generator (MIT), kept as it is: the codes are made with it |
| `web/sound/` | The badge page: the ice card, the share image, and the offline cache |
| `art/gen_art.py` | The generated pixel art: the frosted title banner, the fir, the music note, the sound page's icons (in `art/palette.py`'s colours) |
| `art/gen_page_art.py` | The badge page's art: the card cut out of the reference drawing, the pixel headings, the paper ornaments, the sky's stars and the icons |
| `art/reference-badge.jpeg` | The badge page's reference drawing: the mock the page was designed from. `art/gen_page_art.py` cuts the ice card out of it (the sky flooded away, the paper flattened, the mock's own text and characters erased, the green `SAVED` seal kept) |
| `art/png2c.py` | The converter: the PNGs (and the hand-drawn ones) into `sprite_data.h` |
| `art/*.mid` | Rendered from `art/*.musicxml` (homr's readings of printed scores of the public-domain melodies) by `tools/musicxml_to_midi.py`; the `.musicxml` files are the source of truth |
| `art/frosty_melt1.png`, `art/frosty_melt2.png` | Frosty's two melting poses: the first miss and the second, traced pixel by pixel from the reference sheet in Aseprite (`art/frosty-melt1.aseprite`, `art/frosty-melt2.aseprite`), in the same palette as his standing pose |
| `docs/MANUAL.md` | The manual |
| `site/landing.md` | The site's front page |
