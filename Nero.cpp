#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

constexpr int N = 17;
static const char* ids[N] = {"shape","unison","detune","fm","ratio","sub","cutoff","res","band","rate","depth","drive","attack","decay","sustain","release","gain"};
static const float lo[N]  = {0,1,0,0,0.5f,0,40,0.5f,0,0,0,1,0.001f,0.01f,0,0.01f,0};
static const float hi[N]  = {1,7,1,8,8,1,16000,10,1,5,1,20,2,3,1,4,1};
static const float step[N]= {0,1,0,0,0.5f,0,0,0,1,1,0,0,0,0,0,0,0};
// rate: 0=1/1 1=1/2 2=1/4 3=1/8 4=1/8T 5=1/16
static const float beats[6] = {4,2,1,0.5f,1.0f/3,0.25f};

struct Preset { const char* name; float v[N]; };
static const Preset presets[] = {
 {"Riot Wobble",   {0.7f,3,0.2f,1.5f,1,  0.6f,180,4,0,  3,0.9f,8,  0.005f,0.3f,1,0.1f,0.5f}},
 {"Metal Growl",   {0.3f,2,0.1f,5,  0.5f,0.5f,300,6,1,  2,0.8f,12, 0.005f,0.3f,1,0.1f,0.45f}},
 {"Yoi Talker",    {0.9f,3,0.15f,2.5f,2, 0.4f,350,8,1,  4,0.7f,6,  0.01f,0.3f,1,0.1f,0.5f}},
 {"Laser Screech", {0.5f,5,0.3f,6,  3.5f,0,  1200,7,1,  5,0.6f,10, 0.001f,0.4f,0.8f,0.15f,0.35f}},
 {"Machine Gun",   {1,   2,0.1f,3,  1,  0.5f,250,5,0,  5,1,   14, 0.001f,0.2f,1,0.05f,0.45f}},
 {"Sub Crusher",   {0.1f,1,0,   0.5f,1,  1,  500,1,0,  1,0.2f,4,  0.005f,0.5f,1,0.1f,0.6f}},
 {"Neon Supersaw", {0,   7,0.5f,0,  1,  0.2f,9000,0.7f,0, 0,0, 1.5f,0.02f,0.8f,0.8f,0.6f,0.45f}},
 {"Drop Stab",     {0.4f,7,0.35f,1, 2,  0.4f,4000,2,0,  0,0,   5,  0.001f,0.25f,0,0.15f,0.5f}}
};
constexpr int NP = (int) std::size (presets);

struct Shared { std::atomic<float>* p[N]; double bpm = 140; float get (int i) const { return p[i]->load(); } };

struct Sound : juce::SynthesiserSound {
  bool appliesToNote (int) override { return true; }
  bool appliesToChannel (int) override { return true; }
};

static float blep (float t, float d) {
  if (t < d)     { t /= d;           return t + t - t * t - 1; }
  if (t > 1 - d) { t = (t - 1) / d;  return t * t + t + t + 1; }
  return 0;
}
static float wrap (float x) { return x - std::floor (x); }

struct Voice : juce::SynthesiserVoice {
  Shared& s; juce::ADSR env; juce::dsp::StateVariableTPTFilter<float> filter;
  float ph[7] {}, modPh = 0, subPh = 0, lfo = 0, freq = 100, vel = 0;
  Voice (Shared& sh) : s (sh) {}
  bool canPlaySound (juce::SynthesiserSound*) override { return true; }
  void prepare (double sr, int block) { env.setSampleRate (sr); filter.prepare ({ sr, (juce::uint32) block, 1 }); }
  void startNote (int note, float v, juce::SynthesiserSound*, int) override {
    freq = (float) juce::MidiMessage::getMidiNoteInHertz (note); vel = v; lfo = modPh = subPh = 0;
    for (int i = 0; i < 7; ++i) ph[i] = i * 0.137f;
    filter.reset(); env.setParameters ({ s.get(12), s.get(13), s.get(14), s.get(15) }); env.noteOn();
  }
  void stopNote (float, bool tail) override { if (tail) env.noteOff(); else { env.reset(); clearCurrentNote(); } }
  void pitchWheelMoved (int) override {}
  void controllerMoved (int, int) override {}
  void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override {
    if (! isVoiceActive()) return;
    const float sr = (float) getSampleRate(), two = juce::MathConstants<float>::twoPi;
    const int uni = (int) s.get(1);
    const float shape = s.get(0), det = s.get(2), fm = s.get(3), ratio = s.get(4);
    const float lfoInc = (float) (s.bpm / 60.0) / beats[(int) s.get(9)] / sr;
    filter.setType (s.get(8) > 0.5f ? juce::dsp::StateVariableTPTFilterType::bandpass
                                    : juce::dsp::StateVariableTPTFilterType::lowpass);
    filter.setResonance (s.get(7));
    for (int n = start; n < start + num; ++n) {
      const float open = 0.5f - 0.5f * std::cos (two * lfo);
      lfo = wrap (lfo + lfoInc);
      filter.setCutoffFrequency (juce::jlimit (30.0f, sr * 0.45f, s.get(6) * std::pow (2.0f, open * s.get(10) * 5)));
      const float mod = std::sin (two * modPh) * fm * 0.16f;
      modPh = wrap (modPh + freq * ratio / sr);
      float x = 0;
      for (int u = 0; u < uni; ++u) {
        const float spread = uni > 1 ? (float) u / (uni - 1) * 2 - 1 : 0;
        const float d = freq * std::pow (2.0f, spread * det * 0.5f / 12) / sr;
        const float t = wrap (ph[u] + mod);
        const float saw = 2 * t - 1 - blep (t, d);
        const float sq  = (t < 0.5f ? 1.0f : -1.0f) + blep (t, d) - blep (wrap (t + 0.5f), d);
        x += saw + (sq - saw) * shape;
        ph[u] = wrap (ph[u] + d);
      }
      x = filter.processSample (0, x / std::sqrt ((float) uni));
      x = std::tanh (x * s.get(11));
      x += std::sin (two * subPh) * s.get(5) * 0.7f;
      subPh = wrap (subPh + freq * 0.5f / sr);
      x *= env.getNextSample() * vel * s.get(16) * 0.5f;
      for (int c = 0; c < out.getNumChannels(); ++c) out.addSample (c, n, x);
      if (! env.isActive()) { clearCurrentNote(); break; }
    }
  }
};

struct Nero : juce::AudioProcessor {
  juce::AudioProcessorValueTreeState state;
  Shared shared; juce::Synthesiser synth; int current = 0;

  static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < N; ++i) {
      juce::NormalisableRange<float> r (lo[i], hi[i], step[i]);
      if (i == 6) r.setSkewForCentre (800);
      l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids[i], 1 }, ids[i], r, presets[0].v[i]));
    }
    return l;
  }
  Nero() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
           state (*this, nullptr, "NERO", layout()) {
    for (int i = 0; i < N; ++i) shared.p[i] = state.getRawParameterValue (ids[i]);
    synth.addSound (new Sound());
    for (int i = 0; i < 12; ++i) synth.addVoice (new Voice (shared));
  }
  void load (int i) {
    current = juce::jlimit (0, NP - 1, i);
    for (int k = 0; k < N; ++k) {
      auto* p = state.getParameter (ids[k]);
      p->setValueNotifyingHost (p->convertTo0to1 (presets[current].v[k]));
    }
  }
  void prepareToPlay (double sr, int block) override {
    synth.setCurrentPlaybackSampleRate (sr);
    for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*> (synth.getVoice (i))->prepare (sr, block);
  }
  void releaseResources() override {}
  void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override {
    juce::ScopedNoDenormals nd;
    if (auto* h = getPlayHead())
      if (auto pos = h->getPosition())
        if (auto bpm = pos->getBpm()) shared.bpm = *bpm;
    b.clear();
    synth.renderNextBlock (b, m, 0, b.getNumSamples());
    for (int c = 0; c < b.getNumChannels(); ++c)
      juce::FloatVectorOperations::clip (b.getWritePointer (c), b.getReadPointer (c), -1.0f, 1.0f, b.getNumSamples());
  }
  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  const juce::String getName() const override { return "Nero"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 4; }
  int getNumPrograms() override { return NP; }
  int getCurrentProgram() override { return current; }
  void setCurrentProgram (int i) override { if (i != current) load (i); }
  const juce::String getProgramName (int i) override { return presets[juce::jlimit (0, NP - 1, i)].name; }
  void changeProgramName (int, const juce::String&) override {}
  void getStateInformation (juce::MemoryBlock& d) override {
    auto tree = state.copyState(); tree.setProperty ("preset", current, nullptr);
    if (auto xml = tree.createXml()) copyXmlToBinary (*xml, d);
  }
  void setStateInformation (const void* d, int size) override {
    if (auto xml = getXmlFromBinary (d, size)) {
      auto tree = juce::ValueTree::fromXml (*xml);
      current = tree.getProperty ("preset", 0); state.replaceState (tree);
    }
  }
};

struct Editor : juce::AudioProcessorEditor {
  juce::ComboBox box; juce::GenericAudioProcessorEditor knobs;
  Editor (Nero& p) : AudioProcessorEditor (p), knobs (p) {
    for (int i = 0; i < NP; ++i) box.addItem (presets[i].name, i + 1);
    box.setSelectedId (p.getCurrentProgram() + 1, juce::dontSendNotification);
    box.onChange = [this, &p] { p.load (box.getSelectedId() - 1); };
    addAndMakeVisible (box); addAndMakeVisible (knobs); setSize (500, 520);
  }
  void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff14080c)); }
  void resized() override { auto r = getLocalBounds(); box.setBounds (r.removeFromTop (44).reduced (8)); knobs.setBounds (r); }
};
juce::AudioProcessorEditor* Nero::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Nero(); }
