# GreasyCratez Sirenz 0.1.0

![Sirenz](docs/screenshots/sirenz.png)

A dub siren for the MPC (instrument), in the spirit of the hand-built siren boxes used beside reggae sound systems.
GreasyCratez, version 0.1.0, MIT.

## Status (honest)

- **Tested on an MPC Key 61 (MPC OS 3.11.0.12).**
- The figures under "Measured" were measured on a PC.

## What it does
- **Thirty-two siren cards**: wails, whoops, yelps, two-tones, air raid, wobbles, beeps, lasers, a ray zap, machine gun,
  bomb drop, saucer, bird, riser, foghorn, sonar, thunder and more. `Siren` picks one; Pitch, Rate, Depth and Decay trim it.
- Six tones (a timer-chip pulse whose width follows the pitch, square, round, triangle, toy chip, ring), a second
  oscillator, noise, ten sweep shapes, a pitch shot with repeat, a release sweep.
- Five speakers, a tape echo (synced or free, two heads, ping width, up to 110 % feedback), a two-spring tank and the
  **Big Knob** (a stepped 18 dB high-pass, 70 Hz to 7.5 kHz).
- Six big keys: **SIREN** (latch), **SHOT**, **THROW**, **CUT**, **HOWL**, **KICK**, and a touch pad (across pitch, up speed).
- Mono or four stacked sirens, Hold or Latch, the pads as sixteen sirens (`Keys` = Sirens), bend, mod wheel, pressure, pedal.
- 64 programs.

## Pages
PLAY, TONE, SWEEP, SHOT, ECHO, SPACE, KEYS. Q-Links are vertical columns of four.

## Playing
Middle C plays a card at its own pitch. With Keys on Sirens, notes 36 to 51 play the sixteen cards of the half that
`Siren` is in. The screen keys and the pad are cleared to Off shortly after a project loads, so a project never comes
back sounding.
If the screen never reports the finger lifting, the pad lets go by itself after 8 s without movement, or when you press a
key or SIREN.

## Measured (on a PC)
- Tone pitch within 0.1 cent at 1200 Hz. Aliasing at 2 kHz, strongest other tone below 16 kHz: at least 41 dB under the note
  (ring tone excluded: it is inharmonic on purpose).
- Echo: dotted 1/8 at 120 BPM arrives after 376 ms (375 wanted). Changing 375 to 250 ms bends the echo up about 600 cents.
- Feedback 110 % and HOWL for 60 s stay bounded and without DC offset.
- Big Knob slope 18.1 to 18.2 dB an octave.
- Programs about -17 dB RMS on one held key (four very short ones are -21 to -25); no sample over 0.9.
- CPU on this PC: 1.3 % of one core for one siren, 2.3 % for four with everything on.

## Good to know

The cards are estimates from circuit descriptions, not measurements of any real unit.

## Install

Copy the folder `GreasyCratez - VST - Sirenz` into a `VST2 Plugins` folder on a drive of your MPC. The MPC needs MPC OS
3.10.1 or later, and External plugins switched on: Preferences → Enhancements (Beta) → Enable Enhancements and External
Plugin Support. It is an instrument, so it does not run on the MPC Sample.

## Build
`python tools/build_all.py`. The baked panel plates are in `tools/chassis/` (rebake only to change the look:
`python tools/panel_paint.py`, then Blender with `tools/render_plates.py -- --all`).

## Changes

- **0.1.0** (2026-12-23): first public release.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. Fonts: Barlow Semi Condensed and Titillium Web (SIL Open Font License, see
`tools/fonts/`).
