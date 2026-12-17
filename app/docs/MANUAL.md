# KIFRAME

A pocket groovebox for the M-VAVE FM-1: sixteen sounds, six drum pieces, three note tracks, a step sequencer, effects
and a band of pixel animals that plays your song. It is a port of the synth on kiframe.xyz, written again in C.

![The band: nine pixel animals under the sound's wave, each with its instrument](img/band.png "Press HOME twice: the band")

---

## Contents

1. Install
2. The controls you always have
3. Pages
4. Songs
5. Patterns
6. MIDI
7. Good to know

---

## 1. Install

Use Chrome or Edge. Connect the FM-1 by USB, open the installer and press Install. The browser asks once to allow MIDI:
allow it, and don't unplug the cable while it writes. The same page can put M-VAVE's own firmware back.

You install it at your own risk. Save what you want to keep from your current firmware first.

---

## 2. The controls you always have

| Control | What it does |
| --- | --- |
| SELECT | Chooses the track: kick, snare, clap, hat, open hat, tom, note 1, note 2, note 3 |
| PRESET | The track's sound, or its drum kit |
| ALGORITHM | Tempo |
| K1 to K4 | What the bottom of the screen says |
| PLAY | Start and stop |
| REC | Records what you play, while PLAY is on |
| OCT- and OCT+ | Octave |

The sounds are LEAD, BASS, PAD, PLUCK, ACID, SUPER, BELL, ORGAN, STRINGS, VOICE, KEYS, RUBBER, GLASS, AIR, CHIP and DEEP.
All of them, and the drums, are made in code: there are no samples.

---

## 3. Pages

Press some buttons a second time for their second page.

| Button | Page | K1 K2 K3 K4 | Keys |
| --- | --- | --- | --- |
| HOME | Play | Filter, resonance, echo, reverb (drums: tune, decay, reverb, volume) | Notes, or the drums |
| HOME again | The band: each track is an animal that jumps when it sounds | Same as HOME | Same as HOME |
| HOME a third time | Visuals on the whole screen: each track draws its own shape | Same as HOME | Same as HOME |
| SEQ | The 16 steps | Same as HOME | White: steps. Black 1 to 9: track |
| EDIT | One step | Strength, repeats, chance, note | White: which step. Black: track |
| ENV | Envelope | Attack, decay, sustain, release | Notes |
| ENV again | | Filter envelope, glide, fatness, gate | Notes |
| LFO | Movement | Rate, amount, destination, wave | Notes |
| ARP | Arpeggiator | Direction, rate, octaves, chord | Notes |
| ARP again | | Hold, gate, scale, key | Notes |
| FX | Effects | Drive, crush, chorus, pump | Notes |
| FX again | | Echo time, feedback, reverb size, FREEZE | Notes |
| SEL | Mixer | Volume, pan, reverb, mute | White 1 to 9: track. Black: mute |
| GLO | Patterns | Scale, key, swing, style | See Patterns |
| SAVE | Songs | Same as HOME | See Songs |

![The EDIT page: one track's 16 steps as bars, with an accent and a ratchet](img/edit.png "EDIT: one step at a time")

With the chord set to KEY, one key plays the chord that belongs to the scale.

![The mixer: nine level meters, one for each track](img/mix.png "SEL: the mixer")

---

## 4. Songs

Press SAVE to open SONGS. There are eight places to save and eight songs to start from: GATITO, HOUSE, ACID, LOFI,
DREAM, RANA, TECHNO and JINGLE (Jingle Bells). HOUSE, ACID, DREAM and TECHNO open with their style (AMBIENT for DREAM), so RANDOM makes
patterns that fit them.

- SELECT moves through the songs, and PLAY opens the chosen one and starts it. You can change songs without stopping.
- SAVE again saves where SELECT is. On a factory song or a new one, it uses the first free place.
- White keys 1 to 8 open a song, and black keys 1 to 8 save there. White keys 9 to 16 open the factory songs. To
  start an empty one, turn SELECT to the + and press PLAY.

If something would be lost, the screen asks AGAIN? and waits for the same press. The last song you saved comes back when
you switch the FM-1 on.

---

## 5. Patterns

A song has eight patterns, A to H. Press GLO:

- White keys 1 to 8 choose the pattern. 9 copies it, 10 pastes, 11 clears, 12 makes a random one and 13 undoes.
- Black keys 1 to 8 put a pattern in the chain or take it out. The chain plays from A to H.

### Styles

K4 on GLO is STYLE: FREE, AMBIENT, ACID, TECHNO or HOUSE. A style sets the starting sounds of the three note tracks,
the BPM, the swing, the scale and the effects. Your patterns stay as they are. From then on, RANDOM (white key 12) makes
patterns of that style:

| Style | BPM | Sounds | What RANDOM makes |
|---|---|---|---|
| AMBIENT | 78 | Glass, deep, air | Almost no drums. A low note and a pad that hold, and a few high notes |
| ACID | 128 | Acid, deep, pad | Four on the floor, offbeat hats and a 303 line with accents, octave jumps and ratchets |
| TECHNO | 132 | Pluck, deep, air | A steady kick, running hats, open hats on the offbeat, a rolling bass and stabs |
| HOUSE | 124 | Keys, bass, organ | Kick on every beat, claps on 2 and 4, offbeat hats, a syncopated bass and chords |

FREE leaves everything as it is and RANDOM goes back to mixing everything. Turning the knob past a style applies it, so
turning from HOUSE back to FREE passes through the others. Songs remember their style. PUMP is on the FX page.

GLO also shows how much of the processor is in use (CPU), how many times the sound came late (DROPS: it should stay at
0) and the battery. The battery is also at the top, next to the BPM, when the name leaves room; it turns lime while USB
powers the FM-1. If a song asks for too much, fewer notes sound at once.

![The GLO page: patterns A to H and the key shortcuts](img/patterns.png "GLO: patterns")

---

## 6. MIDI

Over USB, channel 10 plays the drums. The other channels play the note track you have selected. The FM-1 is also a USB
sound card.

---

## 7. Good to know

- The FM-1's speaker is small, and the deepest bass only makes it sound distorted. On the speaker the firmware leaves
  out what's below 150 Hz; plug in headphones or a cable and the bass and the kick come back in full. A USB recording
  made with nothing in the jack comes without that bass too.
- Songs and projects from other firmwares don't open here.
- It works with the [FM-1 Screen Reader](https://github.com/charlesvestal/fm1-reader): the page, the track, the sound
  and the knob you move are spoken by your computer.
- FM-1s sold since autumn 2026 have another flash chip (UC25HQ80). The firmware accepts it, but it hasn't been tested on
  one yet.

Built on fm1-base by Charles Vestal and felucca-bsp by Leo Kuroshita, Hügelton Instruments. M-VAVE and FM-1 are
trademarks of their owners. KIFRAME is not affiliated with M-VAVE.
