# KRIS JANGLE

Kris Jangle is a Christmas song game for the M-VAVE FM-1. It plays the
start of a public-domain carol (choose SONG: on the HOME screen) and you replay it on the 27 keys, on piano
(or the sound selected with EDIT) throughout. The song builds as you level up: level 1 asks for
the first 3 notes, and each level adds 3 more on top of all the notes
before, so level 11 is the whole 32-note song. Accurate notes earn 100
points each plus 25 for every note in a row (to a cap of 200), a clean level
adds 250 and a flawless turn another 100; beating your best for the carol is
called out too. A quiet arrangement of Silent Night plays softly
on the menus (never during a game) — piano melody and chords, a plucked bass and light
percussion. It fades in, fades out at the end of its 20-second tune and rests
for four seconds before starting again. While the carol is demonstrated the carol's own chords
play softly behind it, but your own turn is just the sound you picked. Three misses sends you to Grump
Mode — a recorded jeer from the Grump — before you retry the level. The
third Grump visit in one song is Satan Mode: his sounds play backwards,
the level's demo plays backwards, and you replay it backwards. Clear it
and normal mode resumes at the same level. Finish
the whole song and you get a celebration screen offering the next song. On the title screen, press SEQ to open **Santa Clause**: it plays each carol's full MIDI arrangement — melody, every accompanying note and the bass, with their real lengths and velocities — on a sampled piano, nothing added, while the game's levels still use the 32 lead notes you play (Carol of the Bells' lead states its bell cell twice and then goes on to the climbing bars and the high bells, instead of drilling the twelve repetitions). Turn PRESET to choose a carol and PLAY to start or stop it; K1 sweeps from a warm muffled sound to a thin one, K2 makes the speed wander like an old tape, and K3 adds hiss and crackle. Each knob has levels 0 to 10: 0 is no effect at all, 10 is strongest, and the knob stops at either end; their meters show the level as candy stripes. K4 is the tape's speed and it has its own scale, −5 to 10 with 5 the written speed: higher levels play faster and ring the pitch up with it (10 is 2x), lower ones drag down to a floor of 0.4x, and level 0 holds that floor — the scale has no dead stop, so turning from slow into reverse flips direction at the slowest real speed instead of passing through silence. The pitch bends on a gentler curve than the tempo — about its square root — and with the tempo floored, the deepest drop is about a fifth, every note squarely in the speaker's voice. The blue cells below zero run the record backwards, from the floor at −1 up to full at −5: it enters moving, never dying — and like a flipped tape it starts with the song's closing chords, while each note itself swells up to its own strike instead of fading from one. Run a record backwards and the scene takes the joke: the sky drops to Satan Mode's dark ramp, the snow becomes embers, and the devil takes Frosty's place on his ground, waving on the devil's own cadence — Christmas snaps back the moment the tape stops or turns forward. Its meter fills outward from the notch, and while a record plays the candy stripes themselves scroll: one way for forward, the other for reverse. While a song plays the picture wears too: K1 softens or thins it, K2 bends it, K3 snows on it. SAVE keeps each knob for each carol. Each song plays at its printed score's written tempo when ALGO is on 1x;
the ALGO tempo you set on the EDIT page rides the record and the demo
together (1.25x, 1.5x). Santa and Frosty move with the song. HOME returns to the game.

## Contents

1. Install
2. The screen
3. Controls
4. Saving
5. The screen reader
6. Troubleshooting

---

## 1. Install

To try it first, open the emulator. It runs the same code in your browser,
with sound, and you can play it with a mouse, a touch screen or your computer
keyboard.

To install it from the browser, use Chrome or Edge. Connect the FM-1 by USB,
open the installer and press Install. The browser asks once to allow MIDI, so
allow it. Don't unplug the cable while it writes. Back up first: firmwares
share the settings sectors, and installing overwrites them.

To go back to the stock firmware, use the installer's last section, which
writes M-VAVE's own firmware back. If the FM-1 doesn't start, it starts in
SAFE MODE after two failed starts, and the web installer can reach it there.

---

## 2. The screen

The game plays in a winter dusk: a deep blue sky fading to a warm peach at
the horizon, the first stars out in the dark, firs of different sizes on the
ridge and the snow below. The boot splash shows the frosted name over it:

![The boot splash](img/splash.png?v=0.18.0 "The boot splash")

![Kris Jangle title screen](img/screen-title.png?v=0.18.0 "The title screen")

| Screen | What it shows |
| --- | --- |
| Title (HOME) | The name, a battery lightbulb by the title (red when low, orange at medium, green when full), a PLAY MODE box showing EASY, MEDIUM, HARD with the picked one checked (GLO cycles it), a SONG box listing all four carols with a red arrow on the picked one (turn SELECT to change — Deck the Halls by default), and a KEEP SCORE box. The boxes are wooden frames with a snow cap on the top edge and their headers in gold. |
| Listen | A boxed grid in a wooden frame (snow on the top edge): `LISTEN...` in the gold header, then `Note: {note} / {total}` and `Press PLAY to skip`, with a divider between them. Frosty stands on top of the box (still melting, if you missed on the last try). In EASY and MEDIUM, the key blinks as each note sounds. |
| Your turn | A boxed grid in a wooden frame (snow on the top edge): `YOUR TURN` in the gold header, then `Note: {played} / {total}`, `Score: {score}`, `Combo: {combo}` and `Misses: {misses}` (3 = Grump Mode) in two columns, and a blinking `Press PLAY to Repeat` below the box — PLAY replays the level. In EASY, the key to press stays lit the whole turn. Frosty melts as you miss: the first miss slumps him and tips his hat over his face, the second leaves him a puddle with his hat and scarf lying in it. A new turn puts him back together. |
| Grump Mode | The Grump jeers (recorded clip), then you retry it. |
| Satan Mode | The third Grump visit in one song. The Grump's lose sting and jeer play backwards, then the level's demo plays backwards, and you replay it backwards (`PLAY` skips the sounds). Clear it and the backwards level pays double the usual bonus; normal mode resumes where it was. While it lasts the dusk turns to an inferno — red sky bands, embers instead of snow, the ground ash with a hot rim, flames instead of snow on the box tops — and the devil watches the box where Frosty would stand; his own screen spells `EDOM NATAS`. |
| Result | A boxed grid in a wooden frame (snow on the top edge): `LEVEL CLEAR` in the gold header, then `Score: {score}` and `Level: {level}` in two columns, and a blinking `PRESS PLAY` in a spanning bottom row — PLAY goes to the next level. The confetti falls in two waves, in front of the panel, the carol's own hook says the level is clear — Jingle Bells plays its "jingle bells, jingle bells, jingle all the way" refrain from the score's bar 17, the other three their opening notes — eight notes an octave above the turn, at two-thirds of the written step lengths — a fanfare, not a continuation — on piano, riding the ALGO tempo — and Santa waves in the corner, waiting for the song to end. A flawless turn or a new personal best takes over the bottom row for a moment. |
| Song complete | The whole song played: score, Santa waving his thanks and the confetti, with Santa's jingle. The badge follows on its own — the trophy for the song, the QR code of the carol and the whole song (level 11). PLAY on the badge goes to the next song. |
| Badge | A QR code on paper, with the carol and the level it is a badge for, `SCAN FOR YOUR BADGE` and `PLAY: BACK`. LFO opens it (on the title, the song's best level; after a level, the level just cleared; after a whole song, the song itself). Scan it with a phone's camera and the page on the phone shows the badge on the ice card — the carol's name, the level, the levels cleared, Frosty and the Grump he was saved from, a green `SAVED` seal, and `Congratulations, you saved Jingle Bells from the Grump. Save more carols to spread holiday cheer.` You can share it as an image. The page is the reference's own world (the indigo-to-rose sky, its snowflake stars, the ice card with its green seal) and is laid out for a phone held either way up: held sideways, the badge and the message stand side by side and the page does not scroll. It works offline after the first load; a badge from a scanned code is a challenge, not a verified trophy (that comes with the sound link). |
| The staff | On the LISTEN, YOUR TURN and LEVEL CLEAR screens (not the title, the sound page or Grump Mode), a treble clef and five lines write the notes as they are played, on the sky under the boxes: there is no panel behind them, the staff is written in black ink on the dusk, and the firs on the ridge step aside so the ink is not lost in the trees. The demo's notes land on the staff as they sound, yours line up as you press. They carry the tune's own values — a quarter, a half, a dotted quarter — with the head a leaning oval, filled or hollow, the stem on the head's far side, the flag of an eighth, the dot of a dotted note, and a bar line every four beats. The staff is a bar of 4/4 that scrolls: what is written stays until a bar has passed, and the oldest notes leave at the left. A black key's head comes with a sharp sign; a note below the staff (F3 and under) draws its ledger lines. The notes are in ink, a miss in deep crimson (a bright red would not read on the pink sky). On by default — turned off with SELECT on the sound page (below). |
| Held keys | While any key is physically held (sound pages and YOUR TURN; not on the title/HOME screen), a large note modal in a wooden frame (no snow) covers the screen showing every held note as `C4 60` (name + octave above, MIDI number below); it disappears on release. A note a phone or a computer sends over Bluetooth shows there too. On YOUR TURN each note carries a dot: green if it was correct when pressed, red if it was a miss. With the staff on, the modal stays hidden: the staff writes the notes instead, so the two never share the screen. |

With the staff on, it draws under the boxes on the game screens:

![The staff writing the notes](img/screen-staff-listen.png?v=0.18.0 "The staff writing the demo's notes")

![The staff on the level-clear screen](img/screen-staff-clear.png?v=0.18.0 "The staff under the LEVEL CLEAR box")

---

## 3. Controls

| Control | What it does |
| --- | --- |
| Keys | Play the level's notes, in the selected sound (PIANO is the default: a sampled grand piano pitch‑shifted over the 27 keys). Holding a key shows a large note modal naming the note and its MIDI number, except on the title/HOME screen (see Held keys, above). Each key also sends its note, with velocity, as MIDI out over USB and Bluetooth (channel 1) while MIDI is on. The Listen playback is not sent — only what you play. On Bluetooth, choose the FM-1 in your app's MIDI input list (it appears as the device name). With MIDI on `IN` or `BOTH`, the notes a phone or a computer sends back over Bluetooth play as well, and count as your turns (see MIDI over Bluetooth, below). |
| PLAY | Start from the title screen (at the selected `SONG:`), skip Listen, replay a level, go to the next level from the result screen, or start the next song from the song-complete screen. |
| PRESET | Unassigned in the game; in Santa Clause it chooses the carol. |
| SELECT | On the HOME screen: cycle the song (`SONG:` — Jingle Bells, Deck the Halls, Carol of Bells, O Christmas Tree). Defaults to Deck the Halls; the choice applies to the next game and is session-only. On the SELECT SOUND page (EDIT): turn SELECT to switch the grown-ups' staff on or off; the page shows `SELECT: STAFF` with its state. The staff choice is kept with SAVE. |
| ARP, OCT−, OCT+, ENV | Unassigned in this game; they do nothing. |
| LFO | Show the badge: a QR code on the screen that opens the badge page on a phone (the carol and the level are in the address). On the HOME screen it is the song's best level, after a level the level just cleared. PLAY goes back. After a whole song the badge comes on its own: it is the trophy for the song. |
| GLO | Cycle the play mode: EASY, MEDIUM, HARD. The mode is shown at the top of every screen. |
| FX | Cycle the MIDI mode: `OUT`, `IN`, `BOTH`, `OFF` (the screen reader says MIDI OUT, MIDI IN, MIDI BOTH or MIDI OFF). `OUT` sends the keys' notes over USB and Bluetooth, `IN` takes the notes a phone or a computer sends over Bluetooth, `BOTH` does the two. A modal shows the new mode for two seconds, and the mode itself stays in the lower-left corner (see MIDI over Bluetooth, below). The mode is kept with SAVE. |
| EDIT | Open SELECT SOUND: turn PRESET to change the sound (BELLS, CHOIR, KAZOO, PIANO, FLUTE, SAX), turn ALGO to set the demo speed (1x, 1.25x, 1.5x; 1.5x by default), play keys to audition, PLAY to finish. Both choices are kept with SAVE. |
| MASTER | Volume. Sound is always on. |
| K1, K2, K3, K4 | Unassigned in the game. In Santa Clause, K1–K3 have levels 0–10 (0 is no effect, 10 strongest): K1 sweeps from muffled to thin and softens or thins the picture, K2 adds tape wow and bends it, K3 adds hiss and crackle and snows on it. K4 is the tape speed, −5 to 10 with 5 the normal written speed: 6–10 play faster and ring higher (10 is 2x), 4–1 slow down to a floor of 0.4x, and 0 holds that floor — there is no dead stop; the knob stops at either end. The pitch follows the square root of the floored tempo, so the deepest drop is about a fifth and slow notes stay audible on the speaker. Its meter fills from the notch: right for fast, left for slow, and the blue cells beyond the slow half run the record backwards — with reversed clip tails, each note swelling into its strike. While a record plays the K4 stripes scroll in its direction. |
| SEQ | On the title screen only: open Santa Clause, the song player. |
| OCT−, OCT+ | Unassigned in this game; they do nothing. |
| SAVE | Save your best scores and settings. SAVE lights while there's something to save. |
| HOME | Back to the title screen. |

Play modes (GLO cycles them; the mode is saved with SAVE — and the title
screen names each control):

| Mode | Listen | Your turn |
| --- | --- | --- |
| EASY | The sounding note's key blinks. | The key to press next stays dimly lit, so you can see what to play while you play it. |
| MEDIUM | The sounding note's key blinks. | No key is shown; you play from memory of the Listen phase. |
| HARD | No key is shown; you play from the sound alone. | No key is shown; sound alone. |

In every mode the key you physically press still lights, and the unlit
buttons still glow. Grump Mode's replay follows the same rules as Listen,
and so does Satan Mode's — backwards.

### MIDI over Bluetooth

The FM-1 is a Bluetooth MIDI device: it shows up in a phone's or a DAW's MIDI
list, and whatever sends it notes can play the game.

The app that sends the notes has to be able to **transmit** MIDI, not only
to receive it. On iPhone and iPad,
[MIDI Wrench](https://apps.apple.com/app/midi-wrench/id589243566) (free, by
Crudebyte) does: connect the FM-1 in its MIDI device list, and what you play
on its keyboard comes out of the FM-1. **GarageBand does not**: it plays the
notes the FM-1 sends it, so the FM-1's own keys sound in GarageBand, but it
never sends a note back, and the FM-1 stays silent however you play.
(Checked on an iPhone against this firmware, 2026-11-16.) This game takes its
MIDI in over Bluetooth only: notes that arrive over the USB cable are
ignored.

- Turn MIDI to `IN` or `BOTH` with FX. A modal shows the mode for two
  seconds; the mode stays in the lower-left corner for good, on a small white
  card on the snow: **MIDI IN** and the rest, in bold blue while a phone or a
  computer is connected, dimmed and plain while none is.
- Connect to the FM-1 from the app that sends the notes. The screen reader
  says "bluetooth connected", and the card in the corner turns blue.
- The notes play on the FM-1's own sound, in the selected instrument, and in
  YOUR TURN they count exactly as your own keys do: the right note scores,
  the wrong one is a miss, and both go on the staff.
- A note outside the game's 27 keys (F3 to G5) sounds, but is not judged.
- A note that comes in over Bluetooth is never sent back over Bluetooth — it
  would come straight round again. With `BOTH` it goes to USB instead, so a
  DAW sees what the phone plays.
- The link going takes the notes it held with it: nothing keeps sounding.

Bluetooth notes arrive in bursts (the radio's connection events are 7.5 to
30 ms apart), so a note sent over Bluetooth lands a little later than one you
play on the keys, and the timing is looser. The judgement is not: the right
note in the right order counts, whenever it arrives.

---

## 4. Saving

Press SAVE to keep your best score and level for each carol, the play mode,
the MIDI mode, the selected sound, and the grown-ups' staff on/off.
They come back the next time the FM-1 starts.
The backup files moved with the staff: a `.ccb` made before this change
(version 3) is refused on restore. Make a new backup on the old firmware
before you update, if you want to keep one.
Note: on FM-1s with the newer flash chip, some firmwares can't persist
saves — if yours vanish after a power cycle, that's a known platform issue,
not a broken FM-1.

---

## 5. The screen reader

Kris Jangle tells a screen reader what's on its screen through the
[FM-1 Screen Reader](https://charlesvestal.github.io/fm1-reader/). When the
reader starts listening, it hears the name, and then each change as it
happens. Turning the staff on or off is announced (`STAFF ON` / `STAFF OFF`),
and so is the sound and the play mode.

---

## 6. Troubleshooting

If you hear no sound, turn MASTER up. Sound is always on — there is no mute.

If the installer doesn't find the FM-1, use Chrome or Edge, allow MIDI when
the browser asks, and close any other programs using the FM-1's MIDI port.

If the FM-1's own keys sound on your phone but the FM-1 hears nothing back,
the app is only receiving: GarageBand does that, and
[MIDI Wrench](https://apps.apple.com/app/midi-wrench/id589243566) sends as
well, so the FM-1 hears what you play on it. The card in the lower-left
corner turns bold blue when the link is up; if it stays dim, nothing is
connected. To see what the FM-1 has actually received, read its radio log
over USB (`tools/fm1_remote.py log`): the `midi i11 o108 a11` line counts
the messages that came in from Bluetooth, went out to it, and were handed to
the game. A sender that sends nothing leaves the `i` count standing still.

If you keep landing in Grump Mode, slow down: the window is generous, and
in EASY the key to press stays lit (in MEDIUM it blinks during Listen, and
HARD shows no guidance). Grump Mode is an
interlude, not a game over — you always retry the same level. Satan Mode
is the same bargain backwards: clear the level end-first and you carry on
where you were.
