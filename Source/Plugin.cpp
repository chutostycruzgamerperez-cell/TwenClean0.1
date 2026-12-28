#include <JuceHeader.h>
using namespace juce;
using APVTS = AudioProcessorValueTreeState;

struct Knob { const char* id; const char* name; float def; };
struct Section { const char* title; const char* onId; bool on; std::vector<Knob> knobs; };

static const std::vector<Section> sections {
  { "OVERDRIVE",  "odOn", false, { {"odDrive","Drive",.4f}, {"odTone","Tono",.5f}, {"odLevel","Nivel",.5f} } },
  { "DISTORTION", "dsOn", false, { {"dsDrive","Dist",.5f}, {"dsTone","Tono",.5f}, {"dsLevel","Nivel",.5f} } },
  { "AMPLIFICADOR (estilo Twin)", "bright", false, { {"vol","Volumen",.4f}, {"treble","Agudos",.6f}, {"mid","Medios",.5f},
                                  {"bass","Graves",.5f}, {"spring","Reverb",.2f}, {"master","Master",.5f} } },
  { "CHORUS", "chOn", false, { {"chRate","Velocidad",.3f}, {"chDepth","Prof.",.4f}, {"chMix","Mezcla",.5f} } },
  { "DELAY",  "dlOn", false, { {"dlTime","Tiempo",.35f}, {"dlFb","Repet.",.35f}, {"dlMix","Mezcla",.3f} } },
  { "REVERB", "rvOn", false, { {"rvSize","Tamaño",.6f}, {"rvDamp","Apagado",.4f}, {"rvMix","Mezcla",.3f} } } };

static APVTS::ParameterLayout layout() {
  APVTS::ParameterLayout l;
  for (auto& s : sections) {
    l.add(std::make_unique<AudioParameterBool>(ParameterID{s.onId,1},
          String(s.onId) == "bright" ? String("Bright") : String(s.title) + " On", s.on));
    for (auto& k : s.knobs)
      l.add(std::make_unique<AudioParameterFloat>(ParameterID{k.id,1},
            String(s.title).upToFirstOccurrenceOf(" ",false,false) + " " + String::fromUTF8(k.name), 0.0f, 1.0f, k.def));
  }
  return l;
}

using Filter = dsp::ProcessorDuplicator<dsp::IIR::Filter<float>, dsp::IIR::Coefficients<float>>;
using Co = dsp::IIR::ArrayCoefficients<float>;

struct Editor : AudioProcessorEditor {
  struct Panel { GroupComponent box; ToggleButton on; OwnedArray<Slider> sliders; OwnedArray<Label> labels;
                 std::unique_ptr<APVTS::ButtonAttachment> ba; OwnedArray<APVTS::SliderAttachment> sa; };
  OwnedArray<Panel> panels;
  Editor(AudioProcessor& p, APVTS& state) : AudioProcessorEditor(p) {
    for (auto& s : sections) {
      auto* x = panels.add(new Panel());
      x->box.setText(s.title); addAndMakeVisible(x->box);
      x->on.setButtonText(String(s.onId) == "bright" ? "Bright" : "Encendido"); addAndMakeVisible(x->on);
      x->ba = std::make_unique<APVTS::ButtonAttachment>(state, s.onId, x->on);
      for (auto& k : s.knobs) {
        auto* sl = x->sliders.add(new Slider(Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox));
        sl->setPopupDisplayEnabled(true, false, this); addAndMakeVisible(sl);
        x->sa.add(new APVTS::SliderAttachment(state, k.id, *sl));
        auto* lb = x->labels.add(new Label({}, String::fromUTF8(k.name)));
        lb->setJustificationType(Justification::centred); addAndMakeVisible(lb);
      }
    }
    setSize(780, 480);
  }
  void paint(Graphics& g) override { g.fillAll(Colour(0xff1c1c1e)); }
  void place(Panel& p, Rectangle<int> r) {
    p.box.setBounds(r); r.reduce(10, 18);
    p.on.setBounds(r.removeFromTop(24));
    int w = r.getWidth() / p.sliders.size();
    for (int i = 0; i < p.sliders.size(); ++i) {
      auto c = r.removeFromLeft(w);
      p.labels[i]->setBounds(c.removeFromBottom(20)); p.sliders[i]->setBounds(c);
    }
  }
  void resized() override {
    auto r = getLocalBounds().reduced(8);
    auto top = r.removeFromTop(155), amp = r.removeFromTop(155);
    place(*panels[0], top.removeFromLeft(top.getWidth() / 2)); place(*panels[1], top);
    place(*panels[2], amp);
    int w = r.getWidth() / 3;
    place(*panels[3], r.removeFromLeft(w)); place(*panels[4], r.removeFromLeft(w)); place(*panels[5], r);
  }
};

struct TwinClean : AudioProcessor {
  APVTS state { *this, nullptr, "params", layout() };
  dsp::Oversampling<float> os { 2, 2, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
  Filter odHp, odLp, dsLp, bass, mid, treble, bright, cabHp, cabPk, cabLp;
  dsp::Chorus<float> chorus;
  dsp::DelayLine<float, dsp::DelayLineInterpolationTypes::Linear> delay { 1 << 19 };
  dsp::Reverb spring, reverb;
  SmoothedValue<float> time;
  double sr = 44100;

  TwinClean() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo(), true)
                                               .withOutput("Out", AudioChannelSet::stereo(), true)) {}
  float v(const char* id) const { return state.getRawParameterValue(id)->load(); }

  void prepareToPlay(double rate, int block) override {
    sr = rate;
    dsp::ProcessSpec spec { rate, (uint32) block, (uint32) getTotalNumOutputChannels() };
    os.reset(); os.initProcessing((size_t) block);
    setLatencySamples(roundToInt(os.getLatencyInSamples()));
    for (auto* f : { &odHp, &odLp, &dsLp, &bass, &mid, &treble, &bright, &cabHp, &cabPk, &cabLp }) {
      *f->state = Co::makeAllPass(rate, 1000.0f); f->prepare(spec); }
    chorus.prepare(spec); delay.prepare(spec); spring.prepare(spec); reverb.prepare(spec);
    time.reset(rate, 0.2); time.setCurrentAndTargetValue((float) rate * (0.04f + v("dlTime") * 0.96f));
  }
  void releaseResources() override {}
  bool isBusesLayoutSupported(const BusesLayout& l) const override {
    auto o = l.getMainOutputChannelSet();
    return o == l.getMainInputChannelSet() && (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo());
  }

  void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override {
    ScopedNoDenormals noDenormals;
    dsp::AudioBlock<float> block(buf);
    dsp::ProcessContextReplacing<float> ctx(block);
    const bool od = v("odOn") > .5f, ds = v("dsOn") > .5f;

    *odHp.state = Co::makeFirstOrderHighPass(sr, 180.0f);
    *odLp.state = Co::makeLowPass(sr, 1200.0f + 5000.0f * v("odTone"));
    *dsLp.state = Co::makeLowPass(sr, 800.0f + 6000.0f * v("dsTone"));
    *bass.state = Co::makeLowShelf(sr, 120.0f, .7f, Decibels::decibelsToGain((v("bass") - .5f) * 20.0f));
    *mid.state = Co::makePeakFilter(sr, 450.0f, .7f, Decibels::decibelsToGain(-5.0f + (v("mid") - .5f) * 14.0f));
    *treble.state = Co::makeHighShelf(sr, 2200.0f, .7f, Decibels::decibelsToGain((v("treble") - .5f) * 20.0f));
    *bright.state = Co::makeHighShelf(sr, 3500.0f, .7f, Decibels::decibelsToGain(v("bright") > .5f ? 6.0f : 0.0f));
    *cabHp.state = Co::makeHighPass(sr, 80.0f);
    *cabPk.state = Co::makePeakFilter(sr, 2500.0f, 1.0f, Decibels::decibelsToGain(3.0f));
    *cabLp.state = Co::makeLowPass(sr, 5500.0f);

    // Pedales de ganancia, con sobremuestreo 4x para reducir aliasing
    if (od) odHp.process(ctx);
    auto up = os.processSamplesUp(block);
    const float odG = 1.0f + 30.0f * v("odDrive"), dsG = 5.0f + 120.0f * v("dsDrive");
    for (size_t c = 0; c < up.getNumChannels(); ++c) {
      auto* d = up.getChannelPointer(c);
      for (size_t i = 0; i < up.getNumSamples(); ++i) {
        float x = d[i];
        if (od) x = std::tanh(x * odG) * v("odLevel") * 0.8f;
        if (ds) x = jlimit(-0.7f, 0.7f, x * dsG) * v("dsLevel") * 0.6f;
        d[i] = x;
      }
    }
    os.processSamplesDown(block);
    if (od) odLp.process(ctx);
    if (ds) dsLp.process(ctx);

    // Previo: mucho margen limpio, satura solo al final del volumen
    const float g = 0.5f + 6.0f * v("vol") * v("vol");
    for (int c = 0; c < buf.getNumChannels(); ++c) {
      auto* d = buf.getWritePointer(c);
      for (int i = 0; i < buf.getNumSamples(); ++i) d[i] = std::tanh(d[i] * g * 0.6f) / 0.6f;
    }
    for (auto* f : { &bass, &mid, &treble, &bright, &cabHp, &cabPk, &cabLp }) f->process(ctx);
    spring.setParameters({ .45f, .25f, v("spring") * .2f, .5f - v("spring") * .1f, .6f, 0.0f });
    spring.process(ctx);

    if (v("chOn") > .5f) {
      chorus.setRate(0.2f + 4.0f * v("chRate")); chorus.setDepth(v("chDepth") * .5f);
      chorus.setCentreDelay(8.0f); chorus.setFeedback(0.0f); chorus.setMix(v("chMix"));
      chorus.process(ctx);
    }

    time.setTargetValue((float) sr * (0.04f + v("dlTime") * 0.96f));
    const bool dl = v("dlOn") > .5f;
    const float fb = v("dlFb") * .85f, mix = v("dlMix");
    for (int i = 0; i < buf.getNumSamples(); ++i) {
      const float t = time.getNextValue();
      for (int c = 0; c < buf.getNumChannels(); ++c) {
        auto* d = buf.getWritePointer(c);
        const float wet = delay.popSample(c, t);
        delay.pushSample(c, (dl ? d[i] : 0.0f) + wet * fb);
        if (dl) d[i] += wet * mix;
      }
    }

    if (v("rvOn") > .5f) {
      reverb.setParameters({ v("rvSize"), v("rvDamp"), v("rvMix") * .33f, .5f - v("rvMix") * .25f, 1.0f, 0.0f });
      reverb.process(ctx);
    }
    buf.applyGain(v("master") * 1.4f);
  }

  AudioProcessorEditor* createEditor() override { return new Editor(*this, state); }
  bool hasEditor() const override { return true; }
  const String getName() const override { return "Twin Clean"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 8.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; }
  void changeProgramName(int, const String&) override {}
  void getStateInformation(MemoryBlock& m) override { if (auto x = state.copyState().createXml()) copyXmlToBinary(*x, m); }
  void setStateInformation(const void* d, int n) override {
    if (auto x = getXmlFromBinary(d, n)) state.replaceState(ValueTree::fromXml(*x)); }
};
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TwinClean(); }
