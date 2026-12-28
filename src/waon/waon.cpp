// Carciofo hardware layer for the Waon engine. Without MIDI the buttons play:
// always a four note chord. B1 short: mode, B1 long + P1: sub waveform,
// B1 long + P2: sub octave, B1 long + P3: sub detune,
// B1 long + P4: sub output level,
// B2 + P1: note, B2 + P2: octave, B2 + P3: chord, B2 + P4: volume.
// CV1: root, 1 V per octave.
#include <math.h>

#include "../../lib/carciofo.h"
#include "../../lib/settings.h"
#include "controls.h"
#include "engine.h"

using namespace daisy;
using namespace carciofo;

static Carciofo hw;
static waon::Engine engine;

// Kept in the QSPI flash as a number: a new order needs a new version below.
static_assert(waon::MODE_SUPER == 1 && waon::MODE_ORGAN == 2 && waon::MODE_FM == 3,
              "mode order changed: bump the settings version");
struct Saved {
  int32_t mode;
  float sub_wave;
  int32_t sub_octave;
  float sub_detune;
  float sub_out;
  int32_t tune, octave, chord;
  float volume;
  bool operator==(const Saved& o) const {
    return mode == o.mode && sub_wave == o.sub_wave && sub_octave == o.sub_octave &&
           sub_detune == o.sub_detune && sub_out == o.sub_out && tune == o.tune &&
           octave == o.octave && chord == o.chord && volume == o.volume;
  }
};
static Settings<Saved> settings;

// LED colour of each mode: red, blue, green, yellow, cyan.
static const float kHue[waon::MODE_COUNT] = {0.f, 2.f / 3.f, 1.f / 3.f, 0.15f, 0.5f};

// Root and chord requested by the main loop, played by the audio callback.
static volatile int want_root = 48, want_chord = 4;

static void UpdateChord() {
  static int root = -1, chord = 0;
  int new_root = want_root, new_chord = want_chord;
  if (new_root == root && new_chord == chord) return;
  if (root >= 0)
    for (int i = 0; i < 4; i++) engine.NoteOff(root + waon::kChord[chord][i]);
  for (int i = 0; i < 4; i++) engine.NoteOn(new_root + waon::kChord[new_chord][i]);
  root = new_root;
  chord = new_chord;
}

// Master volume. At most 0.6 of the engine's level: about 10 Vpp on Carciofo,
// as measured, which leaves a following module some headroom.
static const float kMaxGain = 0.6f;
static volatile float want_gain = kMaxGain;

static void AudioCallback(AudioHandle::InputBuffer, AudioHandle::OutputBuffer out,
                          size_t frames) {
  UpdateChord();
  static float gain = 0.f;  // fades in to the saved volume
  for (size_t i = 0; i < frames; i++) {
    engine.Process(&out[0][i], &out[1][i]);
    gain += 0.002f * (want_gain - gain);  // no zipper noise
    out[0][i] *= gain;
    out[1][i] *= gain;
  }
}

int main() {
  hw.Init();
  engine.Init(hw.SampleRate());

  settings.Init(hw, SLOT_WAON, 8,  // before the audio
                Saved{waon::MODE_CLASSIC, 1.f, 1, 0.f, waon::kSubOutDefault, 0, 2, 4, 1.f});
  int32_t saved = settings.Get().mode;
  if (saved >= 0 && saved < waon::MODE_COUNT) engine.mode = static_cast<waon::Mode>(saved);
  waon::Controls control;
  control.sub_wave = ValidKnob(settings.Get().sub_wave, 1.f);
  engine.params.sub_wave = control.sub_wave;
  int32_t octave = settings.Get().sub_octave;
  if (octave >= 0 && octave <= 2) control.sub_octave = octave;
  control.sub_detune = ValidKnob(settings.Get().sub_detune, 0.f);
  engine.params.sub_octave = control.sub_octave;
  engine.params.sub_detune = control.sub_detune;
  control.sub_out = ValidKnob(settings.Get().sub_out, waon::kSubOutDefault);
  engine.params.sub_out = control.sub_out;
  const Saved& s = settings.Get();
  if (s.tune >= 0 && s.tune < 12) control.tune = s.tune;
  if (s.octave >= 0 && s.octave < waon::kOctaves) control.octave = s.octave;
  if (s.chord >= 0 && s.chord < waon::kChords) control.chord = s.chord;
  want_root = control.Root();
  want_chord = control.chord;
  control.volume = ValidKnob(s.volume, 1.f);
  want_gain = kMaxGain * control.volume * control.volume;
  hw.StartAudio(AudioCallback);

  // Held state from the edges: Pressed() would take one bad poll for a release.
  bool b1 = false, b2 = false;

  while (true) {
    hw.ProcessControls();

    if (hw.button[BUTTON_1].RisingEdge()) b1 = true;
    if (hw.button[BUTTON_1].FallingEdge()) b1 = false;
    if (hw.button[BUTTON_2].RisingEdge()) b2 = true;
    if (hw.button[BUTTON_2].FallingEdge()) b2 = false;
    if (control.Update(hw.GetPot(POT_1), hw.GetPot(POT_2), hw.GetPot(POT_3),
                       hw.GetPot(POT_4), b1, b2, System::GetNow()))
      engine.mode = static_cast<waon::Mode>((engine.mode + 1) % waon::MODE_COUNT);
    control.Cv(5.f * hw.GetCv(CV_1));
    want_root = control.Root();
    want_chord = control.chord;
    want_gain = kMaxGain * control.volume * control.volume;
    engine.params.sub_wave = control.sub_wave;
    engine.params.sub_octave = control.sub_octave;
    engine.params.sub_detune = control.sub_detune;

    engine.params.wave = control.wave.value;
    // In the Organ Waves and Analog Tape modes CV2 does not add to MOD: it has its own job,
    // moving the chorus or setting the wow and flutter.
    bool own_cv = engine.mode == waon::MODE_ORGAN || engine.mode == waon::MODE_TAPE;
    engine.params.mod = Clamp(control.mod.value + (own_cv ? 0.f : hw.GetCv(CV_2)), 0.f, 1.f);
    engine.params.lfo = hw.GetCv(CV_2);
    engine.params.detune = control.detune.value;
    engine.params.sub = control.sub.value;
    engine.params.sub_out = control.sub_out;

    // LED: colour = mode, white = setting the chord, violet = setting the sub.
    if (control.setting_root)
      hw.led.Set(0.5f, 0.5f, 0.5f);
    else if (control.setting_sub)
      hw.led.SetHsv(0.8f, 1.f, 0.6f);
    else
      hw.led.SetHsv(kHue[engine.mode], 1.f, 0.6f);

    settings.Get().mode = engine.mode;
    settings.Get().sub_wave = control.sub_wave;
    settings.Get().sub_octave = control.sub_octave;
    settings.Get().sub_detune = control.sub_detune;
    settings.Get().sub_out = control.sub_out;
    settings.Get().tune = control.tune;
    settings.Get().octave = control.octave;
    settings.Get().chord = control.chord;
    settings.Get().volume = control.volume;
    settings.Process();  // saves two seconds after the last change

    System::Delay(1);
  }
}
