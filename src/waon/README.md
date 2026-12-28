# Waon

A four voice paraphonic chord oscillator with a sub oscillator output.

It is the sound engine of Waon, a 4 HP Eurorack module in the making, running on the Carciofo for testing. It has no MIDI yet: it always plays a chord, set with the buttons and CV1.

## Controls

| Control | Function |
|---|---|
| P1 | WAVE, see Modes |
| P2 + CV2 | MOD, see Modes |
| P3 | DETUNE, see Modes |
| P4 | Sub level in the mix |
| CV1 | Root note, 1 V per octave, 0 to +5 V, in semitones, not calibrated |
| B1 short | Next mode (on release) |
| B1 long (0.5 s) + P1 | Sub waveform: sine, triangle (1/3), saw (2/3), square |
| B1 long + P2 | Sub octave: left on the note, middle one below, right two below |
| B1 long + P3 | Spread of the two sub oscillators, up to ±25 cents, off at the left |
| B1 long + P4 | Level of the SUB output: silent at the left, full and clean at about 70 %, overdrive above |
| B2 + P1 | Note, C to B |
| B2 + P2 | Octave, C1 to C5 |
| B2 + P3 | Chord as in Plaits: OCT, 5, sus4, m, m7, m9, m11, 69, M9, M7, M |
| B2 + P4 | Volume of both outputs: silent at the left, full at the right (about 10 Vpp) |
| L / R | Mix / Sub |

The LED shows the mode: red Classic, blue Super, green Organ Waves, yellow FM, cyan Analog Tape. It turns white while B2 sets the chord and violet while B1 sets the sub. A pot used with a button held takes over its setting at once, and afterwards waits until it is turned back to where it was.

## Modes

| Mode | Per voice | WAVE | MOD | DETUNE |
|---|---|---|---|---|
| Classic | 2 oscillators | Saw to square | Pulse width 5 to 95 % | up to ±25 cents, fine at the low end |
| Super | 7 oscillators, after the Roland JP-8000 | Saw to square | Pulse width 5 to 95 % | up to ±50 cents, along the JP curve |
| Organ Waves | 1 oscillator, then a chorus | Left half 8 string organ registrations, right half 15 waves | Chorus speed, 0.1 to 4 Hz; an LFO (0 to +5 V) on CV2 moves it too | Chorus depth, off at the left |
| FM | 2 carrier and modulator pairs | Ratio 1, 2, 3, 4, 5 or 7 to 1 | FM amount, a pure sine at the left | up to ±25 cents |
| Analog Tape | 2 oscillators, saturation, low pass | Triangle over saw to pulse; more hiss towards the right | Age: drift, saturation, a duller top, hiss, a little wow and flutter | as Classic |

Analog Tape is meant to sound like an old synth recorded on a worn tape. CV2 does not add to MOD there: it only brings in wow and flutter. The sub drifts and wobbles with its voices.

The waves and registrations of Organ Waves and the chord table come from the chord engine of Plaits by Émilie Gillet (MIT, licence text in `chord_waves.h`). Super follows Adam Szabo's analysis of the JP-8000 supersaw.

## Chords

B2 + P3 steps through the eleven chords of the chord engine of Plaits by Émilie Gillet, from left to right. They work in every mode.

| Chord | Semitones over the root | On C |
|---|---|---|
| OCT | 0, 0, 12, 12 | C, C, C', C' |
| 5 | 0, 7, 7, 12 | C, G, G, C' |
| sus4 | 0, 5, 7, 12 | C, F, G, C' |
| m | 0, 3, 7, 12 | C, Eb, G, C' |
| m7 | 0, 3, 7, 10 | C, Eb, G, Bb |
| m9 | 0, 3, 10, 14 | C, Eb, Bb, D' |
| m11 | 0, 3, 10, 17 | C, Eb, Bb, F' |
| 69 | 0, 2, 9, 16 | C, D, A, E' |
| M9 | 0, 4, 11, 14 | C, E, B, D' |
| M7 | 0, 4, 7, 11 | C, E, G, B |
| M | 0, 4, 7, 12 | C, E, G, C' |

A note with ' is an octave up. The factory chord is m7.

## Voices

The sub sits under each voice as two oscillators, from the factory a square one octave down. Chords with repeated notes (OCT, 5) double voices, which then run in phase. The oscillators never stop, there is no VCA: patch one behind the module.

The mix has a peak limiter, the SUB output its own overdrive.

## Saved settings

Mode, sub settings, note, octave, chord and volume come back after a power cycle, saved two seconds after the last change. Hold both buttons while powering up to go back to the defaults: Classic, Cm7 from C3, square sub one octave down, full volume.

## Building

`pixi run build waon` builds the firmware. `make test` in this folder checks the engine and the controls on the computer.
