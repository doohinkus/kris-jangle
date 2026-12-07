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

Four carols: Jingle Bells, Deck the Halls, Ding Dong Merrily on High,
and O Christmas Tree. Pick one in the SONG box on the HOME screen
(turn SELECT); Deck the Halls by default. Replay is on piano or the
selected sound. Three misses → Grump Mode; the third Grump visit in one
song → Satan Mode, where the level plays backwards and you replay it
backwards; finish level 11 and PLAY offers the next song.

On the screens where the game waits for you, a quiet, original arrangement
of Silent Night plays softly in the background instead of a pad: piano melody
and chords, a plucked synth bass and light percussion. Each 20-second pass
fades in over 2 seconds, fades out at its end and rests for 4 seconds before
beginning again. It stops for the demo, your turn and the success phrases.
Edit `tracks/silent-night.txt` (including the fade and pause headers) and
re-run `tools/gen_bed.py` to change the tune; no audio clip or flash layout
changes are needed.

**Santa Clause** on the HOME screen (press SEQ) plays the game's four carols
exactly the way LISTEN does — same selected sound, note lengths and chords.
PRESET chooses a carol, PLAY starts or stops it, and K1/K2/K3 wear it like a
record. Each knob has ten levels: 1 is clean and 10 is the strongest, and they
clamp at the ends. K1 sweeps smoothly from a warm low-pass, through a resonant
middle, to a thin high-pass; K2 adds slow tape wow with flutter; K3 adds hiss
and crackle. While the song plays the same knobs wear the picture too: K1
softens or thins it, K2 bends the scanlines and K3 snows on it, as on an old
television. SAVE keeps each carol's knobs. Tempo follows the global ALGO
setting (1x/1.25x/1.5x), shown on the screen. Santa and Frosty move to the
beat.

The four songs are editable text in `songs/`: 32 `NOTE:STEPS` melody notes and
a short bass line. Chords stay in `chord_data.h`, from the public-domain MIDIs.
Run `python3 tools/gen_songs.py` after editing (`--check` verifies the header).

**To hear an edit, no firmware rebuild:** `python3 tools/audition.py
songs/deck-the-halls.txt --knobs 7,7,7` plays it through the real app and prints
an `afplay` command for the WAV. In the browser emulator, switch on, pick the
carol slot next to **Load song…**, choose the text file, then press **SEQ** and
**PLAY**; the screen shows `SONG EDITED`. Both send the notes as SysEx into RAM,
so a reboot clears them. To make an edit permanent, run `gen_songs.py`, rebuild
and install.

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
| `tests/basic.txt` | Host simulator checks: levels build cumulatively (3 then 6 notes), the combo/perfect/best callouts, the demo's chord backing and the LEVEL CLEAR success phrase, the waiting-screen bed flag, saving, three misses → Grump Mode |
| `tests/bed.txt` | The background carol: it waits out Santa's intro and the LEVEL CLEAR phrase, stops for LISTEN/YOUR TURN, returns on RESULT, wraps its 20-second loop, and is audible in a captured WAV |
| `tests/santa.txt` | Santa Clause: SEQ opens it, PRESET picks a carol, PLAY starts/stops, K1/K2/K3 change the wear, and SAVE keeps the knobs per carol through a reboot |
| `tests/songs.txt` | A SysEx frame loads an edited song into a carol slot in RAM; the loaded notes and the game's chords play |
| `tests/tempo.txt` | The sound page's ALGO knob cycles 1x/1.25x/1.5x demo speed (1.5x by default), kept with SAVE, and the faster demo really finishes sooner |
| `tests/melt.txt` | Frosty melts as you miss: one miss slumps him, two leave him a puddle, a new turn puts him back together |
| `tests/satan.txt` | Satan Mode: the third Grump visit, the level's demo and turn backwards (Deck the Halls level 1 as 69, 70, 72), the double bonus for clearing it, the return to normal mode at the same level, and PLAY skipping the reversed sounds |
| `tests/staff.txt` | The staff: on by default, toggled on the sound page, kept with SAVE, writing the demo's and the player's notes with their values (misses red, a black key's sharp, the bar scrolling) |
| `tests/staff_upgrade.txt` | A pre-staff (CCR4) settings record keeps its bytes and the staff comes in on; it now upgrades through CCR6 (`tests/mk_ccr4_image.py` makes the flash image) |
| `tests/knob_upgrade.txt` | A CCR5 save keeps its scores and settings while its 0–3 knob levels spread onto 1–10 (`tests/mk_ccr5_image.py` makes the flash image) |
| `tests/screens.txt` | The manual's screenshots |
| `tests/scan.txt` | The badge screen: LFO shows the QR, the code is the one for the carol and the level, PLAY goes back |
| `tests/song.txt` | The whole song, and the badge at its end: the celebration, then the QR of the song, then the next song (`tests/mk_song_script.py` makes the script from the notes in `app.c`) |
| `tests/badge_test.mjs` | The badge page's checks: the codes a carol and a level, the page's numbers, the art the page draws, the offline cache |
| `tracks/silent-night.txt` | The background carol: an original, quiet arrangement of the public-domain tune — tune, bass, chords and a light kick/shaker pattern, all as text (`NOTE:STEPS`, in 3/4) |
| `bed_data.h` | The generated track: note, chord and percussion arrays made from the text above |
| `tools/gen_bed.py` | Compiles the text track into `bed_data.h`; `--check` says if the header is stale |
| `songs/*.txt` | The four Santa Clause songs: 32 melody notes with lengths in eighths and a bass line, as text |
| `song_data.h` | The generated songs: notes, durations and bass, made from `songs/*.txt` |
| `tools/gen_songs.py` | Compiles the songs into `song_data.h`; `--check` says if the header is stale |
| `tools/audition.py` | Loads one `songs/*.txt` through the host app and writes a WAV you can hear; `--knobs 2,2,2` adds wear |
| `web/emu/app.js`, `web/emu/app_worklet.js` | The emulator's **Load song…** control: sends a text file to the app as SysEx |
| `tools/gen_qr.py` | Makes the QR codes (`qr_data.h`), one a carol and a level; `--check` says if the header is stale |
| `tools/qrcodegen.py` | Project Nayuki's QR generator (MIT), kept as it is: the codes are made with it |
| `web/sound/` | The badge page: the ice card, the share image, and the offline cache |
| `art/gen_art.py` | The generated pixel art: the frosted title banner, the fir, the music note, the sound page's icons (in `art/palette.py`'s colours) |
| `art/gen_page_art.py` | The badge page's art: the card cut out of the reference drawing, the pixel headings, the paper ornaments, the sky's stars and the icons |
| `art/reference-badge.jpeg` | The badge page's reference drawing: the mock the page was designed from. `art/gen_page_art.py` cuts the ice card out of it (the sky flooded away, the paper flattened, the mock's own text and characters erased, the green `SAVED` seal kept) |
| `art/png2c.py` | The converter: the PNGs (and the hand-drawn ones) into `sprite_data.h` |
| `art/make_chords.py`, `art/*.mid`, `chord_data.h` | The demo's accompaniment: the other notes at each of the 32 melody onsets in the four public-domain carol MIDI files, played softly under the melody. The player still replays just the melody |
| `art/frosty_melt1.png`, `art/frosty_melt2.png` | Frosty's two melting poses: the first miss and the second, traced pixel by pixel from the reference sheet in Aseprite (`art/frosty-melt1.aseprite`, `art/frosty-melt2.aseprite`), in the same palette as his standing pose |
| `docs/MANUAL.md` | The manual |
| `site/landing.md` | The site's front page |
