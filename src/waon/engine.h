// Waon sound engine: four paraphonic voices. No hardware or libDaisy code here.
#pragma once
#include <math.h>

#include "chord_waves.h"

namespace waon {

// MODE_CLASSIC: two saw/square oscillators per voice.
// MODE_ORGAN:   Organ Waves, one organ/wavetable oscillator per voice (Plaits chords), chorus.
// MODE_SUPER:   seven saw/square oscillators per voice, after the Roland JP-8000
//               as measured by Adam Szabo (detune curve, mix law, high pass).
// MODE_FM:      two detuned two-operator FM pairs per voice.
// MODE_TAPE:    an old synth on tape: drift, wow and flutter, saturation, dull top, hiss.
enum Mode { MODE_CLASSIC, MODE_SUPER, MODE_ORGAN, MODE_FM, MODE_TAPE, MODE_COUNT };

// All 0..1, already scaled for direction and with CV added.
// wave: saw to square, in MODE_ORGAN through all waves, in MODE_FM the ratio,
//       in MODE_TAPE from triangle over saw to pulse.
// mod: pulse width 5 to 95 %, in MODE_ORGAN the chorus speed (knob only),
//      in MODE_FM the modulation index, in MODE_TAPE the age.
// lfo: an external CV, in MODE_ORGAN it moves the chorus, in MODE_TAPE it
//      sets the wow and flutter.
// detune: oscillator spread, in MODE_ORGAN the chorus depth.
// sub_wave: sub oscillators from sine over triangle and saw to square.
// sub_octave: octaves the sub sits below the note, 0 to 2.
// sub_detune: spread of the two sub oscillators, like detune in MODE_CLASSIC.
// sub_out: level of the sub output, above kSubOutDefault it overdrives.
static const float kSubOutDefault = 0.7f;  // full clean level

struct Params {
  float wave, mod, detune, sub, lfo;
  float sub_wave = 1.f;
  int sub_octave = 1;
  float sub_detune = 0.f;
  float sub_out = kSubOutDefault;
};

static const int kVoices = 4;
static const int kMaxOsc = 7;
static const float kCeiling = 0.95f;  // mix limiter
static const int kCentre = 3;  // super: the oscillator that stays on the note
static const float kPairDetuneCents = 25.f;   // outer oscillators, DETUNE fully right
static const float kSuperDetuneCents = 50.f;
static const double kCurveEnd = 0.77;       // JP knob position that gives kSuperDetuneCents
static const float kDetuneDeadzone = 0.02f;  // pot end that still counts as zero
static const float kMaxFmIndex = 6.f;      // radians, MOD fully right
static const float kFmSecond = 0.6f;       // second pair quieter: beating never nulls
// The pitch amounts are for MOD at noon or so; fully right they are doubled.
static const float kDriftCents = 10.f;     // tape: slow wander
static const float kOffCents = 5.f;        // tape: fixed mistuning of a voice
static const float kWowCents = 12.f;       // tape: all voices together, 0.5 Hz
static const float kFlutterCents = 3.f;    // tape: the same, 7 Hz
static const float kWowKnob = 0.3f;        // tape: its share from MOD, little
static const float kWowCv = 1.7f;          // tape: its share from the CV
static const float kHiss = 0.009f;         // tape: noise before its low pass

class Engine {
 public:
  Params params = {0.f, 0.f, 0.2f, 0.5f, 0.f, 1.f};
  Mode mode = MODE_CLASSIC;

  void Init(float sample_rate) {
    sr_ = sample_rate;
    smooth_ = 1.f - expf(-1.f / (0.005f * sample_rate));
    now_ = params;
    MatchLevels();
    for (int i = 0; i <= kSine; i++) sine_[i] = sinf(6.2831853f * i / kSine);
    release_ = 1.f - expf(-1.f / (0.1f * sample_rate));
    dc_step_ = 6.2831853f * 10.f / sample_rate;
    for (int v = 0; v < kVoices; v++)
      for (int o = 0; o < 2; o++) drift_ratio_[v][o] = 1.f;
    // The outer super oscillators run free from scattered phases: started
    // together they would drift apart as one and cancel each other.
    for (int v = 0; v < kVoices; v++)
      for (int o = 2; o < kMaxOsc; o++) {
        float p = (v * kMaxOsc + o) * 0.618034f;
        phase_[v][o] = p - static_cast<int>(p);
      }
  }

  // NoteOn/NoteOff and Process must run in the same context (the audio callback).
  void NoteOn(int note) {
    if (Find(note) >= 0) return;
    if (count_ == kMaxHeld) NoteOff(held_[0]);
    held_[count_++] = note;
    int v = VoiceOf(-1);
    // All voices busy: take the one holding the oldest note.
    for (int i = 0; v < 0; i++) v = VoiceOf(held_[i]);
    owner_[v] = note;
    Restack();
  }

  void NoteOff(int note) {
    int at = Find(note);
    if (at < 0) return;
    for (count_--; at < count_; at++) held_[at] = held_[at + 1];
    int v = VoiceOf(note);
    if (v >= 0) {
      owner_[v] = -1;
      // A note that lost its voice earlier gets it back, newest first.
      for (int i = count_ - 1; i >= 0; i--)
        if (VoiceOf(held_[i]) < 0) {
          owner_[v] = held_[i];
          break;
        }
    }
    Restack();
  }

  bool Gate() const { return count_ > 0; }
  int VoiceNote(int v) const { return note_[v]; }

  int Oscillators() const { return mode == MODE_SUPER ? kMaxOsc : (mode == MODE_ORGAN ? 1 : 2); }

  // Cents of one oscillator of a voice against its note.
  float Cents(int osc) const { return Spread(osc) * DetuneCents(); }

  // Analog Tape: how far an oscillator is off its pitch right now, in cents.
  float Drift(int v, int o) const { return (drift_ratio_[v][o] - 1.f) * 1731.234f; }

  // One sample. mix and sub stay within -1..1.
  void Process(float* mix, float* sub) {
    now_.wave += smooth_ * (params.wave - now_.wave);
    now_.mod += smooth_ * (params.mod - now_.mod);
    now_.detune += smooth_ * (params.detune - now_.detune);
    now_.sub += smooth_ * (params.sub - now_.sub);
    now_.sub_wave += smooth_ * (params.sub_wave - now_.sub_wave);
    now_.sub_detune += smooth_ * (params.sub_detune - now_.sub_detune);
    now_.sub_out += smooth_ * (params.sub_out - now_.sub_out);

    int oscs = Oscillators();
    // Pitch at 3 kHz is plenty and saves most of the powf calls.
    if (tick_ == 0 || mode != pitched_mode_) UpdatePitch();
    tick_ = (tick_ + 1) % 16;

    bool tape = mode == MODE_TAPE;
    float width = tape ? 0.4f : 0.05f + 0.9f * now_.mod;
    float organ[4], table = 0.f, pos = 0.f;
    if (mode == MODE_ORGAN) ChordWave(organ, &table, &pos);

    // Super: the centre oscillator alone at DETUNE left; turning up, the other
    // six come in and the centre steps back. The level stays about the same.
    float centre = 1.f, side = 1.f, norm = 1.f / oscs;
    if (mode == MODE_FM) norm = 1.f / (1.f + kFmSecond);
    // Classic and FM: the second oscillator fades in over the first quarter of
    // DETUNE, the first one giving up as much. A slow beat between two equal
    // ones would cancel for seconds, unlike the single tone at DETUNE left.
    float fade = DetunePot() * 4.f < 1.f ? DetunePot() * 4.f : 1.f;
    float fm[2] = {1.f + kFmSecond * (1.f - fade), kFmSecond * fade};
    float pair[2] = {2.f - fade, fade};
    if (mode == MODE_SUPER) {
      float d = DetunePot(), x = 0.75f * d;  // the JP mix control, tied to DETUNE
      centre = 0.99785f - 0.55366f * x;
      side = (0.044372f + 1.2841f * x - 0.73764f * x * x) * (d * 8.f < 1.f ? d * 8.f : 1.f);
      // 1.2 makes up for what the high pass takes off the fundamental.
      norm = 1.2f / sqrtf(centre * centre + (kMaxOsc - 1) * side * side);
    }

    // The second sub oscillator fades in like the second one in Classic.
    float spread = Turned(now_.sub_detune);
    float sub_fade = spread * 4.f < 1.f ? spread * 4.f : 1.f;
    // Phases run two octaves below the note, multiplied for the higher ones.
    float mul = static_cast<float>(4 >> params.sub_octave);

    float sum = 0.f, subsum = 0.f;
    for (int v = 0; v < kVoices; v++) {
      if (note_[v] < 0) continue;
      float dt = dt_[v];
      float voice = 0.f, table_part = 0.f;
      for (int o = 0; o < oscs; o++) {
        float& p = phase_[v][o];
        float step = dt * ratio_[o];
        if (tape) step *= drift_ratio_[v][o];
        if (mode == MODE_ORGAN)
          voice += Chord(p, step, organ, table, pos, &table_part);
        else if (mode == MODE_FM)
          voice += fm[o] * Fm(p, step);
        else
          voice += (mode != MODE_SUPER ? pair[o] : (o == kCentre ? centre : side)) *
                   (tape ? TapeOsc(p, step, width) : Osc(p, step, width));
        Advance(p, step);
      }
      if (mode == MODE_ORGAN) {
        // As on Plaits only the wavetables are smoothed, not the organ.
        float c = 128.f * dt;
        lp_[v] += (c < 1.f ? c : 1.f) * (table_part - lp_[v]);
        voice += lp_[v];
      }
      if (mode == MODE_SUPER) voice = HighPass(v, voice);
      if (tape) voice = Saturate(voice);
      sum += voice;

      for (int k = 0; k < 2; k++) {
        float& p = sub_[v][k];
        float low = 0.25f * dt * sub_ratio_[k];
        if (tape) low *= drift_ratio_[v][0];  // the sub drifts with its voice
        float q = mul * p;
        q -= static_cast<int>(q);
        subsum += 0.5f * (k ? sub_fade : 2.f - sub_fade) * Sub(q, mul * low);
        Advance(p, low);
      }
      // On the note itself the sub shares its pitch: hold it where the two add,
      // or rounding would let it drift into cancelling.
      // Released once either DETUNE is clearly up (ratio: about 2 cents), where
      // the beat is quick enough.
      int ref = mode == MODE_SUPER ? kCentre : 0;
      if (params.sub_octave == 0 && sub_fade < 1.f && ratio_[ref] > 0.9987f) {
        float d = phase_[v][ref] + (mode == MODE_FM ? 0.f : 0.5f) -
                  mul * sub_[v][0];
        d -= floorf(d + 0.5f);
        sub_[v][0] = Wrap1(sub_[v][0] + 0.001f * d / mul + 1.f);
      }
    }
    // A doubled voice pulls into phase with the voice owning its note: two
    // copies of a note left at random phases could cancel each other. The pull
    // is gradual, so taking over a voice does not click.
    for (int v = 0; v < kVoices; v++) {
      int lead = lead_[v];
      if (note_[v] < 0 || lead == v) continue;
      for (int o = 0; o < oscs; o++) Pull(phase_[v][o], phase_[lead][o]);
      for (int k = 0; k < 2; k++) Pull(sub_[v][k], sub_[lead][k]);
    }
    if (mode == MODE_ORGAN) sum = Chorus(sum);
    if (tape) sum = Dull(sum);
    float out = (0.6f / kVoices) * norm * sum + 0.1f * now_.sub * subsum;
    if (tape) out += Hiss(out);
    *mix = Limit(out);
    *sub = SubOut(0.2f * subsum);
  }

 // Sine of x cycles from a table: sinf() is too slow for FM in every voice.
  float Sine(float x) const {
    float f = x * kSine;
    int i = static_cast<int>(f);
    if (f < i) i--;  // round down below zero too
    float frac = f - i;
    i &= kSine - 1;
    return sine_[i] + frac * (sine_[i + 1] - sine_[i]);
  }

 private:
  float drift_ratio_[kVoices][2], wander_[kVoices][2] = {}, target_[kVoices][2] = {};
  float dc_step_ = 0.f, dc_ = 0.f, dull_ = 0.f, dull_step_ = 1.f;
  float wow_ = 0.f, flutter_ = 0.f, depth_ = 0.f, hiss_ = 0.f;
  float grain_ = 1.f, grain_target_ = 1.f;
  unsigned rng_ = 1;
  static const int kSine = 512;  // a power of two
  float sine_[kSine + 1];

  static const int kMaxHeld = 16;
  static const int kDelay = 2048;  // holds the 14 ms longest tap up to 96 kHz

  void UpdatePitch() {
    chorus_step_ = 0.1f * powf(40.f, now_.mod) / sr_;  // 0.1 to 4 Hz
    float detune = DetuneCents();
    pitched_mode_ = mode;
    float cents = powf(Turned(now_.sub_detune), 1.75f) * kPairDetuneCents;
    sub_ratio_[0] = powf(2.f, -cents / 1200.f);
    sub_ratio_[1] = powf(2.f, cents / 1200.f);
    for (int o = 0; o < Oscillators(); o++)
      ratio_[o] = powf(2.f, Spread(o) * detune / 1200.f);
    if (mode == MODE_TAPE) UpdateDrift();
    for (int v = 0; v < kVoices; v++) {
      dt_[v] = 440.f * powf(2.f, (note_[v] - 69) / 12.f) / sr_;
      hp_g_[v] = tanf(3.1415927f * dt_[v]);
    }
  }

  // Triangle over saw to pulse; all three share the sign of their fundamental.
  float TapeOsc(float p, float dt, float width) const {
    float saw = 2.f * p - 1.f - Blep(p, dt);
    float w = now_.wave * 2.f;
    if (w < 1.f) {
      float tri = p < 0.25f ? -4.f * p : (p < 0.75f ? 4.f * p - 2.f : 4.f - 4.f * p);
      return tri + w * (saw - tri);
    }
    float pulse = 2.f * width - 1.f - Square(p, width, dt);
    return saw + (w - 1.f) * (pulse - saw);
  }

  // Every oscillator walks towards a random target of its own, a new one about
  // once a second; each voice is also a little off for good. On top the tape
  // moves all of them together.
  void UpdateDrift() {
    static const float kOff[kVoices] = {-1.f, 0.6f, -0.4f, 0.9f};
    float rate = 16.f / sr_;  // called every 16 samples
    wow_ = Wrap1(wow_ + 0.5f * rate);
    flutter_ = Wrap1(flutter_ + 7.f * rate);
    // Smoothed over about 30 ms against steps, still quick enough for an LFO.
    depth_ += 0.01f * (kWowKnob * now_.mod + kWowCv * params.lfo - depth_);
    float tape = depth_ * (kWowCents * Sine(wow_) + kFlutterCents * Sine(flutter_));
    // The noise wavers: a new level about eight times a second.
    rng_ = rng_ * 1664525u + 1013904223u;
    if ((rng_ >> 8) * (1.f / 16777216.f) < 8.f * rate) {
      rng_ = rng_ * 1664525u + 1013904223u;
      grain_target_ = 0.3f + (rng_ >> 8) * (1.4f / 16777216.f);
    }
    grain_ += 30.f * rate * (grain_target_ - grain_);
    // The low pass closes from wide open to about 600 Hz.
    dull_step_ = powf(1.f - expf(-6.2831853f * 600.f / sr_), now_.mod);
    for (int v = 0; v < kVoices; v++)
      for (int o = 0; o < 2; o++) {
        rng_ = rng_ * 1664525u + 1013904223u;
        if ((rng_ >> 8) * (1.f / 16777216.f) < rate) {
          rng_ = rng_ * 1664525u + 1013904223u;
          target_[v][o] = (rng_ >> 8) * (2.f / 16777216.f) - 1.f;
        }
        wander_[v][o] += 2.f * rate * (target_[v][o] - wander_[v][o]);
        float cents = Age() * (kDriftCents * wander_[v][o] + kOffCents * kOff[v]) + tape;
        drift_ratio_[v][o] = 1.f + cents / 1731.234f;  // 2^(c/1200) for small c
      }
  }

  // MOD with more to come at its right end: 0 to 2.
  float Age() const { return now_.mod * (1.f + now_.mod * now_.mod); }

  // Soft, slightly lopsided clipping of one voice (-2..2), more with age.
  float Saturate(float voice) const {
    float x = 0.5f * voice, g = 1.f + 4.f * Age(), u = g * x + 0.2f;
    float y = (u / (1.f + fabsf(u)) - 0.2f / 1.2f) * (1.f + g) / g;
    return 2.f * (x + now_.mod * (y - x));
  }

  // Old tape noise in the mix, coming up gently with MOD and getting darker: from
  // white down to a low pass at about 2.5 kHz. Its level wavers and swells with
  // the signal. WAVE brings more of it: the brighter waves would cover it.
  float Hiss(float signal) {
    rng_ = rng_ * 1664525u + 1013904223u;
    float white = (rng_ >> 8) * (2.f / 16777216.f) - 1.f;
    hiss_ += sqrtf(dull_step_) * (white - hiss_);
    float noise = kHiss * grain_ * (0.6f + 2.f * fabsf(signal)) * hiss_;
    return now_.mod * now_.mod * (1.f + 3.f * now_.wave) * noise;
  }

  // Takes off the DC of the lopsided clipping, and the top end with age
  // (see UpdateDrift).
  float Dull(float x) {
    dc_ += dc_step_ * (x - dc_);
    dull_ += dull_step_ * (x - dc_ - dull_);
    return dull_;
  }

  static float Wrap(float p) { return p < 0.f ? p + 1.f : p; }
  static float Wrap1(float p) { return p >= 1.f ? p - 1.f : p; }

  static float Blep(float t, float dt) {
    if (t < dt) {
      t /= dt;
      return t + t - t * t - 1.f;
    }
    if (t > 1.f - dt) {
      t = (t - 1.f) / dt;
      return t * t + t + t + 1.f;
    }
    return 0.f;
  }

  // +1 before the edge, -1 after it.
  static float Square(float p, float edge, float dt) {
    return (p < edge ? 1.f : -1.f) + Blep(p, dt) - Blep(Wrap(p - edge), dt);
  }

  // Carrier and modulator share one phase, the modulator running at a whole
  // multiple of it, so every ratio is harmonic. WAVE rests on each ratio and
  // blends over between them.
  float Fm(float p, float dt) const {
    static const float kRatio[6] = {1.f, 2.f, 3.f, 4.f, 5.f, 7.f};
    float s = now_.wave * 5.f;
    int i = s < 5.f ? static_cast<int>(s) : 4;
    float f = (s - i - 0.5f) * 3.f + 0.5f;
    f = f < 0.f ? 0.f : (f > 1.f ? 1.f : f);
    float y = 0.f;
    if (f < 1.f) y += (1.f - f) * FmPair(p, dt, kRatio[i]);
    if (f > 0.f) y += f * FmPair(p, dt, kRatio[i + 1]);
    return y;
  }

  // shortcut: the index is capped by Carson's rule so high notes do not alias;
  // oversample if they should stay as bright as the low ones.
  float FmPair(float p, float dt, float ratio) const {
    float index = now_.mod * kMaxFmIndex;
    float most = (0.5f / dt - 1.f) / ratio - 1.f;
    if (index > most) index = most > 0.f ? most : 0.f;
    float m = p * ratio;
    m -= static_cast<int>(m);
    return Sine(p + index / 6.2831853f * Sine(m));
  }

  // Sine, triangle, saw and square all rise through phase 0, so their fundamentals
  // add in the crossfade. All peak at 1.
  float Sub(float p, float dt) const {
    float tri = p < 0.25f ? 4.f * p : (p < 0.75f ? 2.f - 4.f * p : 4.f * p - 4.f);
    float saw = 1.f - 2.f * p + Blep(p, dt);  // falling, to rise through 0 too
    float s = now_.sub_wave * 3.f;
    if (s > 2.f) return saw + (s - 2.f) * (Square(p, 0.5f, dt) - saw);
    if (s > 1.f) return tri + (s - 1.f) * (saw - tri);
    float sine = Sine(p);
    return sine + s * (tri - sine);
  }

  // Both waves fall at phase 0, so their fundamentals add in the crossfade.
  float Osc(float p, float dt, float width) const {
    float saw = 2.f * p - 1.f - Blep(p, dt);
    // A narrow pulse carries DC, which would eat the headroom up to silence.
    float pulse = 2.f * width - 1.f - Square(p, width, dt);
    return saw + now_.wave * (pulse - saw);
  }

  // Nudges p towards the phase of target, the short way round.
  static void Pull(float& p, float target) {
    float d = target - p;
    d -= floorf(d + 0.5f);
    p = Wrap1(p + 0.001f * d + 1.f);
  }

  static void Advance(float& p, float dt) {
    p += dt;
    if (p >= 1.f) p -= 1.f;
  }

  float DetuneCents() const {
    if (mode == MODE_ORGAN) return 0.f;  // DETUNE is the chorus depth there
    float d = DetunePot();
    // Fine at the bottom so a slow beat is easy to set.
    if (mode != MODE_SUPER) return powf(d, 1.75f) * kPairDetuneCents;
    if (d == 0.f) return 0.f;
    // The JP curve, very fine at first and steep at the end, cut off where it
    // reaches our maximum.
    double c = Curve(d * kCurveEnd);
    return c > 0 ? static_cast<float>(kSuperDetuneCents * c / Curve(kCurveEnd)) : 0.f;
  }

  // Szabo's fit of the JP-8000 detune knob. Needs double: the terms cancel.
  static double Curve(double x) {
    static const double k[12] = {
        10028.7312891634,  -50818.8652045924, 111363.4808729368, -138150.6761080548,
        106649.6679158292, -53046.9642751875, 17019.9518580080,  -3425.0836591318,
        404.2703938388,    -24.1878824391,    0.6717417634,      0.0030115596};
    double y = 0;
    for (double c : k) y = y * x + c;
    return y;
  }

  // Two pole Butterworth high pass at the pitch of the voice.
  float HighPass(int v, float x) {
    float g = hp_g_[v], k = 1.4142136f;
    float hp = (x - (k + g) * hp_1_[v] - hp_2_[v]) / (1.f + g * (k + g));
    float bp = g * hp + hp_1_[v];
    hp_1_[v] = g * hp + bp;
    hp_2_[v] += 2.f * g * bp;
    return hp;
  }

  float DetunePot() const { return Turned(now_.detune); }

  // A detune pot without the dead zone at its left end.
  static float Turned(float pot) {
    float d = (pot - kDetuneDeadzone) / (1.f - kDetuneDeadzone);
    return d > 0.f ? d : 0.f;
  }

  // Peak limiter: down at once, back up over about 100 ms.
  float Limit(float x) {
    gain_ += (1.f - gain_) * release_;
    float peak = fabsf(x) * gain_;
    if (peak > kCeiling) gain_ *= kCeiling / peak;
    return x * gain_;
  }

  // Three taps around 7 ms, swept by one LFO a third of a cycle apart so they
  // never cancel together. MOD sets its speed, DETUNE the depth; an external
  // LFO shifts all three. At DETUNE left the dry signal passes untouched.
  float Chorus(float dry) {
    delay_[write_] = dry;
    lfo_ += smooth_ * (params.lfo - lfo_);  // smoothed against CV steps
    chorus_ += chorus_step_;
    chorus_ -= static_cast<int>(chorus_);
    float depth = DetunePot();
    float wet = depth * 5.f < 1.f ? depth * 5.f : 1.f;
    float base = 0.007f + depth * 0.004f * lfo_, taps = 0.f;
    for (int i = 0; i < 3; i++)
      taps += Tap((base + depth * 0.003f * sinf(6.2831853f * (chorus_ + i / 3.f))) * sr_);
    write_ = (write_ + 1) % kDelay;
    // Dry stays ahead, so a comb notch thins a note but never removes it.
    return dry * (1.f - 0.15f * wet) + (0.5f / 3.f) * wet * taps;
  }

  // The signal `ago` samples back.
  float Tap(float ago) const {
    int i = static_cast<int>(ago);
    float f = ago - i;
    float a = delay_[(write_ - i + kDelay) % kDelay];
    float b = delay_[(write_ - i - 1 + kDelay) % kDelay];
    return a + f * (b - a);
  }

  // Clean up to kSubOutDefault, from there blending into a soft clipper and
  // closing a low pass, down to about 700 Hz, so the drive stays warm.
  float SubOut(float x) {
    float level = now_.sub_out / kSubOutDefault;
    float a = (now_.sub_out - kSubOutDefault) / (1.f - kSubOutDefault);
    if (a < 0.f) a = 0.f;
    float y = level <= 1.f ? level * x : x + a * (0.95f * tanhf((1.f + 3.f * a) * x) - x);
    float open = 1.f - expf(-6.2831853f * 700.f / sr_);
    sub_lp_ += (1.f - a * (1.f - open)) * (y - sub_lp_);
    return sub_lp_;
  }

  // -1..1, where one oscillator of a voice sits in the detune spread.
  float Spread(int osc) const {
    // JP-8000 proportions, slightly lopsided so no two pairs beat in step.
    static const float kSuper[kMaxOsc] = {-1.f, -0.572f, -0.177f, 0.f, 0.181f, 0.565f, 0.977f};
    if (mode == MODE_SUPER) return kSuper[osc];
    return osc ? 1.f : -1.f;
  }

  // One organ registration as the gains of four saws. A square is a saw minus
  // the saw an octave up.
  static void Organ(int row, float* saws) {
    // Saw 8', square 8', saw 4', square 4', saw 2', square 2'.
    static const float kReg[8][6] = {
        {0.f, 1.f, 0.f, 0.f, 0.f, 0.f},       {1.f, 0.f, 0.f, 0.f, 0.f, 0.f},
        {.5f, 0.f, .5f, 0.f, 0.f, 0.f},       {.33f, 0.f, .33f, 0.f, .33f, 0.f},
        {.33f, 0.f, 0.f, .33f, 0.f, .33f},    {.5f, 0.f, 0.f, 0.f, 0.f, .5f},
        {0.f, .5f, 0.f, 0.f, 0.f, .5f},       {0.f, .1f, .1f, 0.f, .2f, .6f}};
    const float* a = kReg[row];
    saws[0] = a[0] + 2.f * a[1];
    saws[1] = a[2] - a[1] + 2.f * a[3];
    saws[2] = a[4] - a[3] + 2.f * a[5];
    saws[3] = -a[5];
  }

  // The Plaits registrations and waves differ widely in loudness. Bring every
  // one to the RMS of a saw, so turning WAVE leaves no holes.
  void MatchLevels() {
    for (int row = 0; row < 8; row++) {
      float saws[4], power = 0.f;
      Organ(row, saws);
      for (int i = 0; i < 256; i++) {
        float y = 0.f, p = (i + 0.5f) / 256.f;
        for (int k = 0, m = 1; k < 4; k++, m *= 2) {
          float q = p * m;
          y += saws[k] * (2.f * (q - static_cast<int>(q)) - 1.f);
        }
        power += y * y;
      }
      organ_gain_[row] = Gain(power / 256.f);
    }
    for (int w = 0; w < kChordWaves; w++) {
      float power = 0.f;
      for (int i = 0; i < 128; i++) {
        float y = (kChordWave[w][i + 1] - kChordWave[w][i]) / (1024.f * kChordWavePeak);
        power += y * y;
      }
      wave_gain_[w] = Gain(power / 128.f);
      // Neighbouring waves in opposite polarity would cancel halfway through
      // the crossfade. A single wave sounds the same either way up.
      if (w) {
        float dot = 0.f;
        for (int i = 0; i < 128; i++)
          dot += float(kChordWave[w - 1][i + 1] - kChordWave[w - 1][i]) *
                 float(kChordWave[w][i + 1] - kChordWave[w][i]);
        if (dot * wave_gain_[w - 1] < 0.f) wave_gain_[w] = -wave_gain_[w];
      }
    }
  }

  static float Gain(float power) {
    float g = sqrtf(1.f / (3.f * power));
    return g < 3.f ? g : 3.f;
  }

  // WAVE in MODE_ORGAN, as on Plaits: the left half runs through eight string
  // organ registrations (ending on a square), the right half through 15 waves.
  void ChordWave(float* organ, float* table, float* pos) const {
    float r = 1.f - now_.wave * 2.15f;
    r = (r > 0.f ? r : 0.f) * 6.999f;
    int i = static_cast<int>(r);
    float a[4], b[4];
    Organ(i, a);
    Organ(i + 1, b);
    for (int k = 0; k < 4; k++)
      organ[k] = a[k] * organ_gain_[i] + (r - i) * (b[k] * organ_gain_[i + 1] - a[k] * organ_gain_[i]);

    float t = (now_.wave - 0.47f) / 0.06f;
    *table = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
    float w = (now_.wave - 0.535f) * 2.15f;
    *pos = (w < 0.f ? 0.f : (w > 1.f ? 1.f : w)) * (kChordWaves - 1.001f);
  }

  static float Integral(int wave, float p) {
    float x = p * 128.f;
    int i = static_cast<int>(x);
    if (i > 127) i = 127;
    return kChordWave[wave][i] + (x - i) * (kChordWave[wave][i + 1] - kChordWave[wave][i]);
  }

  // Returns the organ part, *wavetable gets the table part.
  float Chord(float p, float dt, const float* organ, float table, float pos,
              float* wavetable) const {
    float y = 0.f;
    if (table < 1.f) {
      float m = 1.f;
      for (int k = 0; k < 4; k++, m *= 2.f) {
        // shortcut: partials above a quarter of the sample rate are dropped.
        if (m * dt > 0.25f) break;
        float q = p * m;
        q -= static_cast<int>(q);
        y += (1.f - table) * organ[k] * (2.f * q - 1.f - Blep(q, m * dt));
      }
    }
    if (table > 0.f) {
      int i = static_cast<int>(pos);
      float f = pos - i, q = Wrap(p - dt);
      float a = (Integral(i, p) - Integral(i, q)) * wave_gain_[i];
      float b = (Integral(i + 1, p) - Integral(i + 1, q)) * wave_gain_[i + 1];
      *wavetable = table * (a + f * (b - a)) / (dt * 131072.f * kChordWavePeak);
    }
    return y;
  }

  int Find(int note) const {
    for (int i = 0; i < count_; i++)
      if (held_[i] == note) return i;
    return -1;
  }

  int VoiceOf(int note) const {
    for (int v = 0; v < kVoices; v++)
      if (owner_[v] == note) return v;
    return -1;
  }

  // Free voices double the held notes, oldest first. With nothing held every
  // voice keeps its pitch: there is no VCA, only the gate drops.
  void Restack() {
    if (!count_) return;
    tick_ = 0;  // new notes take their pitch at once
    int sounding[kMaxHeld], n = 0, k = 0;
    for (int i = 0; i < count_; i++)
      if (VoiceOf(held_[i]) >= 0) sounding[n++] = held_[i];
    for (int v = 0; v < kVoices; v++) {
      note_[v] = owner_[v] < 0 ? sounding[k++ % n] : owner_[v];
      lead_[v] = VoiceOf(note_[v]);
    }
  }

  Params now_ = params;
  float sr_ = 48000.f, smooth_ = 1.f;
  float phase_[kVoices][kMaxOsc] = {};  // in phase, or stacked voices cancel at power up
  float sub_[kVoices][2] = {};
  float sub_ratio_[2] = {1.f, 1.f};
  float sub_lp_ = 0.f;
  float lp_[kVoices] = {};
  float delay_[kDelay] = {};
  float lfo_ = 0.f, chorus_ = 0.f, chorus_step_ = 0.f;
  int write_ = 0;
  float gain_ = 1.f, release_ = 0.f;
  float hp_g_[kVoices] = {}, hp_1_[kVoices] = {}, hp_2_[kVoices] = {};
  float organ_gain_[8] = {}, wave_gain_[kChordWaves] = {};
  float dt_[kVoices] = {};
  float ratio_[kMaxOsc] = {};
  int tick_ = 0;
  Mode pitched_mode_ = MODE_CLASSIC;
  int lead_[kVoices] = {0, 1, 2, 3};  // the voice owning this voice's note
  int owner_[kVoices] = {-1, -1, -1, -1};
  int note_[kVoices] = {-1, -1, -1, -1};
  int held_[kMaxHeld] = {};
  int count_ = 0;
};

}  // namespace waon
