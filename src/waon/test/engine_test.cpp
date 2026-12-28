#include <assert.h>
#include <initializer_list>
#include <stdio.h>

#include "engine.h"
#include "controls.h"

using namespace waon;

static const float kSr = 48000.f;

static void Run(Engine& e, int n) {
  float m, s;
  for (int i = 0; i < n; i++) e.Process(&m, &s);
}

static void Notes(const Engine& e, int a, int b, int c, int d) {
  assert(e.VoiceNote(0) == a && e.VoiceNote(1) == b && e.VoiceNote(2) == c &&
         e.VoiceNote(3) == d);
}

// B1: short press steps the mode, held long WAVE and MOD set the sub. B2 held
// and turned sets the root. A pot stays until it is turned back.
static void Buttons() {
  Controls c;
  assert(!c.Update(0.2f, 0.3f, 0.4f, 0.9f, false, false, 0));
  assert(c.wave.value == 0.2f && c.mod.value == 0.3f && c.Root() == 48 && c.chord == 4);
  assert(c.sub_wave == 1.f && c.sub_octave == 1 && c.sub_detune == 0.f);

  assert(!c.Update(0.2f, 0.3f, 0.4f, 0.9f, true, false, 10));  // short press: mode on release
  assert(c.Update(0.2f, 0.3f, 0.4f, 0.9f, false, false, 100));

  c.Update(0.2f, 0.3f, 0.4f, 0.9f, true, false, 1000);  // long press without turning
  c.Update(0.2f, 0.3f, 0.4f, 0.9f, true, false, 1600);
  assert(c.setting_sub);
  assert(!c.Update(0.2f, 0.3f, 0.4f, 0.9f, false, false, 1700));
  assert(c.sub_wave == 1.f && c.sub_octave == 1 && c.sub_detune == 0.f && !c.setting_sub);

  c.Update(0.2f, 0.3f, 0.4f, 0.9f, true, false, 2000);  // long press, both pots
  c.Update(0.2f, 0.3f, 0.4f, 0.9f, true, false, 2600);
  c.Update(0.6f, 0.8f, 0.7f, 0.2f, true, false, 2700);
  assert(c.sub_out == 0.2f && c.sub.value == 0.9f);
  assert(c.sub_wave == 0.6f && c.sub_octave == 2 && c.sub_detune == 0.7f && c.Root() == 48);
  c.Update(0.6f, 0.65f, 0.7f, 0.9f, true, false, 2750);  // the margin keeps the octave
  assert(c.sub_octave == 2);
  c.Update(0.6f, 0.1f, 0.7f, 0.9f, true, false, 2760);
  assert(c.sub_octave == 0 && c.detune.value == 0.4f);
  assert(c.wave.value == 0.2f && c.mod.value == 0.3f);
  assert(!c.Update(0.6f, 0.8f, 0.4f, 0.9f, false, false, 2800));
  c.Update(0.5f, 0.7f, 0.4f, 0.9f, false, false, 2900);  // not back yet
  assert(c.wave.value == 0.2f && c.mod.value == 0.3f);
  c.Update(0.1f, 0.2f, 0.4f, 0.9f, false, false, 3000);  // passed both
  assert(c.wave.value == 0.1f && c.mod.value == 0.2f);

  c.Update(0.1f, 0.2f, 0.4f, 0.9f, false, true, 4000);  // B2 needs no long press
  c.Update(0.1f, 0.2f, 0.4f, 0.9f, false, true, 4010);
  assert(!c.setting_root);
  c.Update(1.f, 0.9f, 0.99f, 0.9f, false, true, 4020);  // note, octave, chord
  assert(c.setting_root && c.tune == 11 && c.octave == 4 && c.chord == 10);
  assert(c.Root() == 83 && c.wave.value == 0.1f && c.detune.value == 0.4f);
  c.Update(0.f, 0.f, 0.f, 0.9f, false, true, 4030);
  assert(c.Root() == 24 && c.chord == 0 && c.sub_wave == 0.6f && c.sub_octave == 0);
  assert(!c.Update(0.f, 0.f, 0.f, 0.9f, false, false, 4040));
  assert(!c.setting_root && c.detune.value == 0.4f);  // waits to be turned back

  c.Cv(1.f);  // 1 V: an octave up
  assert(c.Root() == 36);
  c.Cv(1.04f);  // noise stays on the note
  assert(c.Root() == 36);
  c.Cv(5.f);
  assert(c.Root() == 84);
  c.octave = 4, c.tune = 11;
  assert(c.Root() == 96);  // capped
  for (int i = 0; i < kChords; i++) assert(kChord[i][0] == 0 && kChord[i][3] <= 17);
}

static void Allocation() {
  Engine e;
  e.Init(kSr);
  e.NoteOn(60);
  Notes(e, 60, 60, 60, 60);
  e.NoteOn(64);
  Notes(e, 60, 64, 60, 64);
  e.NoteOn(67);
  Notes(e, 60, 64, 67, 60);
  e.NoteOn(70);
  Notes(e, 60, 64, 67, 70);
  e.NoteOn(72);  // fifth note steals the oldest
  Notes(e, 72, 64, 67, 70);
  e.NoteOff(72);  // the stolen note comes back
  Notes(e, 60, 64, 67, 70);
  e.NoteOff(64);  // the others keep their voices
  Notes(e, 60, 60, 67, 70);
  e.NoteOff(60);
  e.NoteOff(67);
  Notes(e, 70, 70, 70, 70);
  e.NoteOff(70);
  assert(!e.Gate());
  Notes(e, 70, 70, 70, 70);
}

static void Detune() {
  Engine e;
  e.params.detune = 0.f;
  e.Init(kSr);
  for (int n = 60; n < 64; n++) e.NoteOn(n);
  assert(e.Cents(0) == 0.f && e.Cents(1) == 0.f);
  e.params.detune = 1.f;
  Run(e, 4800);
  assert(fabsf(e.Cents(0) + 25.f) < 0.1f && fabsf(e.Cents(1) - 25.f) < 0.1f);
  e.params.detune = 0.5f;  // curved: well under half at half way
  Run(e, 4800);
  assert(e.Cents(1) > 6.f && e.Cents(1) < 8.f);
}

// Amplitude of one frequency in a 1 s signal.
static float Level(const float* x, float hz) {
  double re = 0, im = 0;
  for (int i = 0; i < 48000; i++) {
    double a = 6.283185307179586 * hz * i / kSr;
    re += x[i] * cos(a);
    im += x[i] * sin(a);
  }
  return float(2.0 * sqrt(re * re + im * im) / 48000);
}

// Turning DETUNE up and back down must not leave the pair cancelling.
static void Relock() {
  Engine e;
  e.params = {0.f, 0.f, 0.f, 0.f, 0.f};
  e.Init(kSr);
  for (int n : {48, 1, 2, 3}) e.NoteOn(n);  // voice 0 alone on C3
  e.params.detune = 1.f;
  Run(e, 67000);  // pair drifted about half a cycle apart
  static float a[48000];
  float s;
  // A touch of DETUNE from there must sound close to none, not cancelled.
  e.params.detune = 0.05f;
  Run(e, 4800);
  for (int i = 0; i < 48000; i++) e.Process(&a[i], &s);
  assert(Level(a, 130.81f) > 0.07f);
  e.params.detune = 0.01f;  // pot end inside the dead zone
  Run(e, 48000);
  assert(e.Cents(0) == 0.f && e.Cents(1) == 0.f);
  for (int i = 0; i < 48000; i++) e.Process(&a[i], &s);
  // Back to full level: 2 * 0.075 * 2/pi at C3.
  assert(Level(a, 130.81f) > 0.085f);
}

// Sub from sine over triangle and saw to square: the fundamental in step, harmonics
// growing only away from the sine.
static void SubShapes() {
  static float mix[48000], sub[48000];
  // Fundamental and third harmonic of one voice, peak 0.2 per voice, 4 voices.
  const float want[4][2] = {
      {0.2f, 0.f}, {0.162f, 0.018f}, {0.127f, 0.042f}, {0.255f, 0.085f}};
  for (int octave = 0; octave < 3; octave++)
    for (int i = 0; i < 4; i++) {
      Engine e;
      e.params = {0.f, 0.f, 0.f, 0.f, 0.f, i / 3.f, octave};
      e.Init(kSr);
      for (int n : {69, 1, 2, 3}) e.NoteOn(n);  // voice 0 on A4, the rest subsonic
      for (int k = 0; k < 48000; k++) e.Process(&mix[k], &sub[k]);
      float hz = 440.f / (1 << octave);
      assert(fabsf(Level(sub, hz) - want[i][0]) < 0.01f);
      assert(fabsf(Level(sub, 3.f * hz) - want[i][1]) < 0.012f);
    }
}

// Sub on the note itself: it adds to the oscillators and stays that way.
static void SubUnison() {
  static float mix[48000], sub[48000];
  for (int mode : {MODE_CLASSIC, MODE_FM}) {
    Engine e;
    e.mode = static_cast<Mode>(mode);
    e.params = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0};  // sine sub
    e.Init(kSr);
    for (int n : {69, 1, 2, 3}) e.NoteOn(n);
    for (int s = 0; s < 60; s++)
      for (int k = 0; k < 48000; k++) e.Process(&mix[k], &sub[k]);
    float osc = mode == MODE_FM ? 0.15f : 0.0955f;
    assert(Level(mix, 440.f) > osc + 0.015f);

    // A touch of sub DETUNE keeps the lock: no slow cancelling.
    e.params.sub_detune = 0.05f;
    for (int s = 0; s < 60; s++) {
      for (int k = 0; k < 48000; k++) e.Process(&mix[k], &sub[k]);
      assert(Level(mix, 440.f) > osc + 0.015f);
    }

    // Main DETUNE up must not pull the sub off its note.
    e.params.sub_detune = 0.f;
    e.params.detune = 1.f;
    for (int s = 0; s < 5; s++)
      for (int k = 0; k < 48000; k++) e.Process(&mix[k], &sub[k]);
    assert(Level(sub, 440.f) > 0.19f);
  }
}

// Sub DETUNE: nothing at the left end, two pitches fully right.
static void SubDetune() {
  static float mix[48000], sub[48000];
  for (float spread : {0.f, 1.f}) {
    Engine e;
    e.params = {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0, spread};
    e.Init(kSr);
    for (int n : {93, 1, 2, 3}) e.NoteOn(n);  // A6, 1760 Hz: 25 cent is 26 Hz
    for (int k = 0; k < 48000; k++) e.Process(&mix[k], &sub[k]);
    if (spread == 0.f)
      assert(Level(sub, 1760.f) > 0.19f);
    else
      assert(Level(sub, 1760.f) < 0.02f && Level(sub, 1785.6f) + Level(sub, 1785.f) > 0.05f);
  }
}

// Voice 0 plays A4: 440 Hz in the mix, its sub at 220 Hz.
static void Pitch() {
  static float mix[48000], sub[48000];
  Engine e;
  e.params = {0.f, 0.f, 0.f, 0.f, 0.f, 1.f};  // saw, square sub
  e.Init(kSr);
  for (int n : {69, 72, 75, 78}) e.NoteOn(n);
  for (int i = 0; i < 48000; i++) e.Process(&mix[i], &sub[i]);
  assert(fabsf(Level(mix, 440.f) - 0.0955f) < 0.01f);  // two saws
  assert(Level(mix, 438.f) < 0.02f && Level(mix, 442.f) < 0.02f);
  assert(fabsf(Level(sub, 220.f) - 0.255f) < 0.02f);
  assert(Level(sub, 440.f) < 0.02f);
}

// One note at power up with DETUNE left: all four voices stacked. Full level
// is 0.6 and stays there.
static void Stacked() {
  Engine e;
  e.params = {0.f, 0.f, 0.f, 0.f, 0.f};
  e.Init(kSr);
  e.NoteOn(48);
  for (int window = 0; window < 300; window++) {  // 30 s in 0.1 s steps
    float peak = 0.f, m, s;
    for (int i = 0; i < 4800; i++) {
      e.Process(&m, &s);
      if (fabsf(m) > peak) peak = fabsf(m);
    }
    assert(peak > 0.55f);
  }
}

// Three notes, the fourth voice doubles the oldest: once it has locked, that
// note keeps its level in the mix and the sub, from any starting phase.
static void Doubled() {
  static float mix[48000], sub[48000];
  for (int mode : {MODE_CLASSIC, MODE_SUPER}) {
    Engine e;
    e.mode = static_cast<Mode>(mode);
    e.params = {0.f, 0.f, 0.f, 0.f, 0.f};
    e.Init(kSr);
    for (int n : {48, 55, 63, 70}) e.NoteOn(n);
    Run(e, 12345);
    e.NoteOff(70);
    Run(e, 48000);
    float low[2] = {9.f, 9.f}, high[2] = {0.f, 0.f};
    for (int w = 0; w < 30; w++) {
      for (int i = 0; i < 48000; i++) e.Process(&mix[i], &sub[i]);
      float level[2] = {Level(mix, 130.813f), Level(sub, 65.406f)};
      for (int k = 0; k < 2; k++) {
        if (level[k] < low[k]) low[k] = level[k];
        if (level[k] > high[k]) high[k] = level[k];
      }
    }
    for (int k = 0; k < 2; k++) assert(high[k] > 0.05f && low[k] > 0.85f * high[k]);
  }
}

// MODE_ORGAN: organ and wavetable A4 sound at 440 Hz or its octaves.
static void OrganWaves() {
  static float mix[48000];
  for (float wave : {0.45f, 1.f}) {
    Engine e;
    e.mode = MODE_ORGAN;
    e.params = {wave, 0.f, 0.f, 0.f, 0.f};
    e.Init(kSr);
    for (int n : {69, 1, 2, 3}) e.NoteOn(n);
    float s;
    for (int i = 0; i < 48000; i++) e.Process(&mix[i], &s);
    float low = Level(mix, 440.f) + Level(mix, 880.f);
    assert(low > 0.02f);
  }
}

// DETUNE left: neither MOD nor the LFO does anything. DETUNE up: both do.
static void ChorusDepth() {
  for (float depth : {0.f, 1.f})
    for (int input = 0; input < 2; input++) {
      Engine a, b;
      a.mode = b.mode = MODE_ORGAN;
      a.params = b.params = {1.f, 0.f, depth, 0.f, 0.f};
      (input ? b.params.lfo : b.params.mod) = 1.f;
      a.Init(kSr);
      b.Init(kSr);
      a.NoteOn(60);
      b.NoteOn(60);
      float diff = 0.f, m, m2, s;
      for (int i = 0; i < 48000; i++) {
        a.Process(&m, &s);
        b.Process(&m2, &s);
        diff += fabsf(m - m2);
      }
      assert(depth == 0.f ? diff == 0.f : diff > 30.f);
    }
}

// MODE_FM: a pure sine with MOD left, sidebands with MOD up, level never gone.
static void FmIndex() {
  static float mix[48000];
  for (float mod : {0.f, 0.3f}) {
    Engine e;
    e.mode = MODE_FM;
    e.params = {0.f, mod, 0.f, 0.f, 0.f};
    e.Init(kSr);
    for (int n : {69, 1, 2, 3}) e.NoteOn(n);
    float s;
    Run(e, 4800);
    for (int i = 0; i < 48000; i++) e.Process(&mix[i], &s);
    float fundamental = Level(mix, 440.f), second = Level(mix, 880.f);
    if (mod == 0.f)
      assert(fabsf(fundamental - 0.15f) < 0.01f && second < 0.005f);
    else
      assert(second > 0.05f);
  }
}

// The organ square keeps its top end: harmonic 41 of C2 near 1/41.
static void OrganBright() {
  static float mix[48000];
  Engine e;
  e.mode = MODE_ORGAN;
  e.params = {0.467f, 0.f, 0.f, 0.f, 0.f};
  e.Init(kSr);
  for (int n : {36, 1, 2, 3}) e.NoteOn(n);
  float s;
  for (int i = 0; i < 48000; i++) e.Process(&mix[i], &s);
  float ratio = Level(mix, 41 * 65.406f) / Level(mix, 65.406f);
  assert(ratio > 0.019f && ratio < 0.030f);
}

// MODE_SUPER: seven oscillators, in phase again once DETUNE is back left.
static void Super() {
  static float mix[48000];
  Engine e;
  e.mode = MODE_SUPER;
  e.params = {0.f, 0.f, 1.f, 0.f, 0.f};
  e.Init(kSr);
  for (int n : {48, 1, 2, 3}) e.NoteOn(n);
  assert(e.Oscillators() == 7);
  Run(e, 100000);
  assert(fabsf(e.Cents(0) + 50.f) < 0.1f && e.Cents(3) == 0.f);
  e.params.detune = 0.5f;  // the JP curve: much less than half at half way
  Run(e, 4800);
  assert(e.Cents(0) < -5.f && e.Cents(0) > -20.f);
  e.params.detune = 0.f;
  Run(e, 96000);
  float s;
  for (int i = 0; i < 48000; i++) e.Process(&mix[i], &s);
  // One saw at C3 behind the high pass: -3 dB and the 1.2 make up, 0.081.
  assert(fabsf(Level(mix, 130.81f) - 0.081f) < 0.006f);
}

// Holding DETUNE up in super mode must not make the level collapse.
static void SuperSteady() {
  for (float depth : {0.05f, 0.4f, 1.f}) {
    Engine e;
    e.mode = MODE_SUPER;
    e.params = {0.f, 0.f, 0.f, 0.f, 0.f};
    e.Init(kSr);
    for (int n : {48, 55, 63, 70}) e.NoteOn(n);
    Run(e, 48000);
    e.params.detune = depth;
    Run(e, 48000);
    double low = 1e9, clipped = 0;
    for (int w = 0; w < 200; w++) {
      double acc = 0;
      for (int i = 0; i < 4800; i++) {
        float m, s;
        e.Process(&m, &s);
        acc += double(m) * m;
        if (fabsf(m) >= 1.f) clipped++;
      }
      double rms = sqrt(acc / 4800);
      if (rms < low) low = rms;
    }
    // Beating stays (that is the supersaw), but no holes: symmetric, phase
    // locked saws fell to 0.04 here.
    assert(low > 0.1 && clipped == 0);
  }
}

static float Rms(Engine& e, int n) {
  double acc = 0;
  float m, s;
  for (int i = 0; i < n; i++) {
    e.Process(&m, &s);
    acc += double(m) * m;
  }
  return float(sqrt(acc / n));
}

// No pot position may leave a hole: every WAVE position of every mode, also
// with a narrow pulse, DETUNE and the chorus, stays near the same level.
static void NoHoles() {
  for (int mode = 0; mode < MODE_COUNT; mode++) {
    float low = 1e9f, high = 0.f;
    for (int w = 0; w <= 200; w++)
      for (float mod : {0.f, 0.2f, 0.5f, 1.f})
        for (float detune : {0.f, 0.3f, 1.f}) {
          Engine e;
          e.mode = static_cast<Mode>(mode);
          e.params = {w / 200.f, mod, detune, 0.f, 0.f};
          e.Init(kSr);
          for (int n : {48, 55, 63, 70}) e.NoteOn(n);
          Run(e, 4800);
          float r = Rms(e, 24000);
          if (r < low) low = r;
          if (r > high) high = r;
        }
    printf("mode %d: rms %.3f..%.3f (%.1f dB)\n", mode, low, high, 20 * log10f(high / low));
    // Thin pulses (classic, super) and the chorus comb (chords) are quieter,
    // but nothing may drop out.
    assert(low > 0.07f);
  }
}

// SUB output level: silent at the left, clean at the default, clipped to the
// right. The mix does not hear it.
static void SubOutput() {
  static float mix[3][48000], sub[3][48000];
  const float pos[3] = {0.f, kSubOutDefault, 1.f};
  for (int i = 0; i < 3; i++) {
    Engine e;
    e.params = {0.f, 0.f, 0.f, 0.5f, 0.f, 0.f};  // sine sub
    e.params.sub_out = pos[i];
    e.Init(kSr);
    e.NoteOn(69);  // all four voices on one note, in phase
    for (int k = 0; k < 48000; k++) e.Process(&mix[i][k], &sub[i][k]);
  }
  assert(Level(sub[0], 220.f) < 0.001f);
  assert(fabsf(Level(sub[1], 220.f) - 0.8f) < 0.01f && Level(sub[1], 660.f) < 0.005f);
  assert(Level(sub[2], 220.f) > 0.95f && Level(sub[2], 660.f) > 0.1f);
  assert(Level(sub[2], 15.f * 220.f) < 0.002f);  // warm: little up high
  for (int k = 0; k < 48000; k++) assert(mix[0][k] == mix[2][k] && fabsf(sub[2][k]) <= 1.f);
}

static void SubAndBounds() {
  for (int mode = 0; mode < MODE_COUNT; mode++)
    for (int corner = 0; corner < 24; corner++) {
      // WAVE also in the middle, where the organ registrations are.
      Params p = {corner >= 16 ? 0.25f : float(corner >> 3 & 1), float(corner >> 1 & 1),
                  float(corner >> 2 & 1), float(corner & 1), 0.f, (corner % 3) * 0.5f};
      Engine a, b;
      a.mode = b.mode = static_cast<Mode>(mode);
      a.params = b.params = p;
      b.params.sub = 1.f - p.sub;
      a.Init(kSr);
      b.Init(kSr);
      for (int n : {96, 24, 61, 108}) a.NoteOn(n), b.NoteOn(n);
      for (int i = 0; i < 48000; i++) {
        float m, s, m2, s2;
        a.Process(&m, &s);
        b.Process(&m2, &s2);
        assert(s == s2);  // SUB pot never touches the sub output
        assert(fabsf(m) <= 1.f && fabsf(s) <= 1.f);
      }
    }
}

// MODE_TAPE: in tune with MOD left; with MOD up the pitch wanders, within
// bounds, and the lopsided clipping leaves no DC.
static void Tape() {
  static waon::Engine e;
  e.Init(48000.f);
  e.mode = waon::MODE_TAPE;
  e.params.mod = 0.f;
  e.NoteOn(57);
  float m, s;
  for (int i = 0; i < 48000; i++) e.Process(&m, &s);
  assert(e.Drift(0, 0) == 0.f);
  e.params.mod = 1.f;
  for (int i = 0; i < 48000; i++) e.Process(&m, &s);
  float before = e.Drift(0, 0), low = before, high = before, dc = 0.f;
  for (int i = 0; i < 48000 * 10; i++) {
    e.Process(&m, &s);
    dc += m;
    float c = e.Drift(0, 0);
    low = c < low ? c : low;
    high = c > high ? c : high;
  }
  assert(high - low > 3.f && low > -62.f && high < 62.f);
  assert(fabsf(dc / (48000 * 10)) < 0.01f);
  // Tape hiss: there with MOD up even without a note, gone with MOD left.
  static waon::Engine quiet;
  quiet.Init(48000.f);
  quiet.mode = waon::MODE_TAPE;
  for (float mod : {0.f, 1.f}) {
    quiet.params.mod = mod;
    // Ten seconds in tenths: old tape does not hiss evenly.
    float peak = 0.f, low = 1.f, high = 0.f, sum = 0.f;
    for (int i = 0; i < 48000 * 11; i++) {
      quiet.Process(&m, &s);
      if (i < 48000) continue;
      peak = fabsf(m) > peak ? fabsf(m) : peak;
      sum += m * m;
      if (i % 4800 == 4799) {
        low = sum < low ? sum : low;
        high = sum > high ? sum : high;
        sum = 0.f;
      }
    }
    assert(mod == 0.f ? peak < 0.001f : peak > 0.002f && peak < 0.012f && high > 3.f * low);
  }
  // The CV alone brings wow and flutter.
  e.params.mod = 0.f;
  e.params.lfo = 1.f;
  float most = 0.f;
  for (int i = 0; i < 48000 * 3; i++) {
    e.Process(&m, &s);
    most = fabsf(e.Drift(0, 0)) > most ? fabsf(e.Drift(0, 0)) : most;
  }
  assert(most > 15.f && most < 31.f);
  e.params.lfo = 0.f;
  // WAVE left is a triangle: no steps in it, unlike a saw.
  e.params.mod = e.params.wave = e.params.sub = 0.f;
  for (int i = 0; i < 48000; i++) e.Process(&m, &s);
  float last = m, step = 0.f;
  for (int i = 0; i < 4800; i++) {
    e.Process(&m, &s);
    step = fabsf(m - last) > step ? fabsf(m - last) : step;
    last = m;
  }
  assert(step < 0.02f);
}

static void Volume() {
  waon::Controls c;
  c.Update(0.2f, 0.3f, 0.4f, 0.5f, false, false, 0);
  c.Update(0.2f, 0.3f, 0.4f, 0.5f, false, true, 10);
  assert(c.volume == 1.f);
  c.Update(0.2f, 0.3f, 0.4f, 0.2f, false, true, 20);
  c.Update(0.2f, 0.3f, 0.4f, 0.2f, false, false, 30);
  assert(c.volume == 0.2f && c.sub.value == 0.5f);  // SUB waits for the pot
}

static void SineTable() {
  static waon::Engine e;
  e.Init(48000.f);
  for (float x = -3.f; x < 3.f; x += 0.00013f)
    assert(fabsf(e.Sine(x) - sinf(6.2831853f * x)) < 1e-4f);
}

int main() {
  Buttons();
  SubShapes();
  SubUnison();
  SubDetune();
  SubOutput();
  Allocation();
  Detune();
  Pitch();
  Relock();
  Stacked();
  Doubled();
  OrganWaves();
  FmIndex();
  OrganBright();
  ChorusDepth();
  Super();
  SuperSteady();
  NoHoles();
  SubAndBounds();
  SineTable();
  Volume();
  Tape();
  puts("ok");
}
