// What the buttons and the four pots do together. B1: short press for the next
// mode; held long, WAVE sets the sub waveform, MOD its octave, DETUNE its spread
// and SUB the level of the sub output. B2 (Carciofo only): held, WAVE sets
// the note, MOD the octave, DETUNE the chord and SUB the volume. A CV moves the
// root on top. No hardware or libDaisy code here.
#pragma once
#include <math.h>
#include <stdint.h>

#include "engine.h"

namespace waon {

// The chords of the Plaits chord engine (MIT, Emilie Gillet), in semitones over
// the root. Where notes repeat, the free voices double them.
static const int kChords = 11;
static const int kChord[kChords][4] = {
    {0, 0, 12, 12},  // OCT
    {0, 7, 7, 12},   // 5
    {0, 5, 7, 12},   // sus4
    {0, 3, 7, 12},   // m
    {0, 3, 7, 10},   // m7
    {0, 3, 10, 14},  // m9
    {0, 3, 10, 17},  // m11
    {0, 2, 9, 16},   // 69
    {0, 4, 11, 14},  // M9
    {0, 4, 7, 11},   // M7
    {0, 4, 7, 12},   // M
};
static const int kOctaves = 5;  // C1 to C5

// A pot that can set something else while a button is held. Its own value waits
// meanwhile, and afterwards until the pot is turned back to it.
struct Knob {
  float value = 0.f;

  void Press(float pot) {
    start_ = pot;
    moved_ = false;
  }
  // While held: true once the pot has been turned.
  bool Turned(float pot) {
    if (fabsf(pot - start_) > 0.02f) moved_ = true;
    return moved_;
  }
  void Release(float pot) {
    if (moved_) {
      pickup_ = true;
      below_ = pot < value;
    }
    moved_ = false;
  }
  void Follow(float pot, bool held) {
    if (pickup_ && (fabsf(pot - value) < 0.02f || (pot < value) != below_)) pickup_ = false;
    if (!held && !pickup_) value = pot;
  }

 private:
  float start_ = 0.f;
  bool moved_ = false, pickup_ = false, below_ = false;
};

struct Controls {
  static const uint32_t kLongMs = 500;

  int tune = 0;    // semitones above C, 0 to 11
  int octave = 2;  // 0 is C1
  int chord = 4;   // row of kChord
  float sub_wave = 1.f;  // 0 sine, 1/3 triangle, 2/3 saw, 1 square
  int sub_octave = 1;    // octaves below the note, 0 to 2
  float sub_detune = 0.f;
  float sub_out = kSubOutDefault;  // see Params::sub_out
  float volume = 1.f;  // both outputs, the pot position
  Knob wave, mod, detune, sub;
  bool setting_root = false;  // B2 is held and a pot has been turned
  bool setting_sub = false;  // B1 is held long, the pots set the sub

  // The root note: the pot settings, raised by the CV at 1 V per octave.
  int Root() const {
    int note = 24 + 12 * octave + tune + cv_;
    return note > 96 ? 96 : note;
  }

  // volts from 0 to 5. In semitones, with hysteresis against noise.
  void Cv(float volts) {
    float semis = volts * 12.f;
    if (fabsf(semis - cv_) > 0.7f) cv_ = static_cast<int>(semis + 0.5f);
  }

  // Call every main loop pass with the pots, the buttons as they are now and
  // the time. Returns true when a short press of B1 asks for the next mode.
  bool Update(float wave_pot, float mod_pot, float detune_pot, float sub_pot, bool b1,
              bool b2, uint32_t now) {
    bool next_mode = false;
    if (!held_) {
      if (b1 || b2) {
        held_ = b1 ? 1 : 2;
        since_ = now;
        wave.Press(wave_pot);
        mod.Press(mod_pot);
        detune.Press(detune_pot);
        sub.Press(sub_pot);
      }
    } else if (held_ == 1 ? b1 : b2) {
      if (held_ == 1 && !setting_sub && now - since_ >= kLongMs) {
        setting_sub = true;
        wave.Press(wave_pot);  // only turning from here on counts
        mod.Press(mod_pot);
        detune.Press(detune_pot);
        sub.Press(sub_pot);
      }
      if (setting_sub) {
        if (wave.Turned(wave_pot)) sub_wave = wave_pot;
        if (mod.Turned(mod_pot)) Step(mod_pot, 3, &sub_octave);
        if (detune.Turned(detune_pot)) sub_detune = detune_pot;
        if (sub.Turned(sub_pot)) sub_out = sub_pot;
      } else if (held_ == 2) {
        if (wave.Turned(wave_pot)) setting_root = true, Step(wave_pot, 12, &tune);
        if (mod.Turned(mod_pot)) setting_root = true, Step(mod_pot, kOctaves, &octave);
        if (detune.Turned(detune_pot)) setting_root = true, Step(detune_pot, kChords, &chord);
        if (sub.Turned(sub_pot)) setting_root = true, volume = sub_pot;
      }
    } else {
      next_mode = held_ == 1 && !setting_sub;
      wave.Release(wave_pot);
      mod.Release(mod_pot);
      detune.Release(detune_pot);
      sub.Release(sub_pot);
      held_ = 0;
      setting_root = setting_sub = false;
    }
    wave.Follow(wave_pot, held_ != 0);
    mod.Follow(mod_pot, held_ != 0);
    detune.Follow(detune_pot, held_ != 0);
    sub.Follow(sub_pot, held_ != 0);
    return next_mode;
  }

 private:
  // The pot in equal steps, with a margin so the step does not flicker.
  static void Step(float pot, int steps, int* step) {
    if (fabsf(pot * steps - 0.5f - *step) <= 0.6f) return;
    int s = static_cast<int>(pot * steps);
    *step = s < steps ? s : steps - 1;
  }

  int cv_ = 0;
  int held_ = 0;  // the button in charge, 0 for none
  uint32_t since_ = 0;
};

}  // namespace waon
