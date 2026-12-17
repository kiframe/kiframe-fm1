# KIFRAME for the M-VAVE FM-1

A pocket groovebox with a band of pixel animals. It is the synth from [kiframe.xyz](https://kiframe.xyz), written again
in C for the FM-1.

![Four screens: the band, the LEAD sound with its steps, the mixer and the step editor](docs/screens.png)

- 16 sounds and 6 drum pieces with 4 kits each, all made in code: no samples
- 3 note tracks with their own envelope, filter envelope, LFO and glide
- 16 steps with accents, ratchets and chance; 8 patterns you can chain
- Arpeggiator, one-key chords, 7 scales and swing
- Four styles, AMBIENT, ACID, TECHNO and HOUSE: each sets the sounds, BPM and effects, and RANDOM makes patterns of that style
- A band of pixel animals and full-screen visuals that follow every track
- Drive, crush, chorus, pump, echo and a reverb you can freeze
- 8 songs to save and 8 to start from, Jingle Bells among them
- USB MIDI and USB audio, and it works with the [FM-1 Screen Reader](https://github.com/charlesvestal/fm1-reader)

## Install

With Chrome or Edge and the FM-1 connected by USB: **[open the installer](https://kiframe.github.io/kiframe-fm1/install/)**.
The same page can put M-VAVE's own firmware back. You install it at your own risk.

You can also [play it in the browser](https://kiframe.github.io/kiframe-fm1/emu/) without an FM-1.

## Manual

Every page and control: [manual](https://kiframe.github.io/kiframe-fm1/manual/) · [source of the manual](app/docs/MANUAL.md)
· [guía en español](LEEME.md)

## Build

    git clone --recursive https://github.com/kiframe/kiframe-fm1
    cd kiframe-fm1
    sh tests/run_tests.sh       # the host simulator: only a C compiler
    ./build.sh                  # app/build/kiframe.fwsc

The firmware needs JieLi's toolchain and SDK files, which
`sh base/fm1-base/tools/setup_toolchain.sh --only jieli,ac79-sdk` fetches. On macOS it runs in Podman or Docker. See
[fm1-base](https://github.com/charlesvestal/fm1-base).

Releases are built and signed on GitHub from their tag ([release.yml](.github/workflows/release.yml)).

## Where things are

| File | What |
| --- | --- |
| `app/motor.c` | The sound: voices, drums, sequencer and effects |
| `app/app.c`, `app/dibujo.h` | Controls, screen and the animals |
| `simulador/`, `app/pruebas/` | The host simulator and its test scripts |
| `base/fm1-base` | The platform, as a submodule |

Comments and names are in Spanish.

## Licence and credits

MPL-2.0 ([LICENSE](LICENSE)). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
[felucca-bsp](https://github.com/hugelton/felucca-bsp) by Leo Kuroshita (Hügelton Instruments), both MPL-2.0; their
licence notes are in [LICENSING.md](https://github.com/charlesvestal/fm1-base/blob/main/LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. KIFRAME is not affiliated with M-VAVE.
