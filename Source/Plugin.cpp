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
  { "CHORUS", "chOn", false, { {"chRate","Velocidad",.3f}, {"chDepth","Prof.",.4f} } },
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
  l.add(std::make_unique<AudioParameterChoice>(ParameterID{"rvMode",1}, "Reverb Modo", StringArray{"Room","Hall","Plate"}, 1));
  return l;
}

using Filter = dsp::ProcessorDuplicator<dsp::IIR::Filter<float>, dsp::IIR::Coefficients<float>>;
using Co = dsp::IIR::ArrayCoefficients<float>;

struct Editor : AudioProcessorEditor {
  TextButton load { "Cargar IR" }, clear { "Quitar IR" };
  Label irName;
  ComboBox mode;
  std::unique_ptr<APVTS::ComboBoxAttachment> modeAtt;
  std::unique_ptr<FileChooser> chooser;
  struct Panel { GroupComponent box; ToggleButton on; OwnedArray<Slider> sliders; OwnedArray<Label> labels;
                 std::unique_ptr<APVTS::ButtonAttachment> ba; OwnedArray<APVTS::SliderAttachment> sa; };
  OwnedArray<Panel> panels;
  Editor(AudioProcessor& p, APVTS& state, std::function<void(File)> setIr) : AudioProcessorEditor(p) {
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
    for (Component* c : { (Component*) &load, (Component*) &clear, (Component*) &irName, (Component*) &mode }) addAndMakeVisible(c);
    auto show = [this, &state] { auto path = state.state.getProperty("ir").toString();
      irName.setText(path.isEmpty() ? String("Gabinete interno") : File(path).getFileName(), dontSendNotification); };
    show();
    Component::SafePointer<Editor> safe(this);
    std::function<void(const FileChooser&)> done = [setIr, show, safe](const FileChooser& fc) {
      if (safe.getComponent() == nullptr) return;
      const File file = fc.getResult();
      if (file == File()) return;
      setIr(file);
      show();
    };
    load.onClick = [this, done] {
      chooser = std::make_unique<FileChooser>("Elige un IR", File(), "*.wav;*.aif;*.aiff");
      const int flags = FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles;
      chooser->launchAsync(flags, done);
    };
    clear.onClick = [setIr, show] { setIr(File()); show(); };
    mode.addItemList({ "Room", "Hall", "Plate" }, 1);
    modeAtt = std::make_unique<APVTS::ComboBoxAttachment>(state, "rvMode", mode);
    setSize(780, 480);
  }
  void paint(Graphics& g) override { g.fillAll(Colour(0xff1c1c1e));
    const uint32 colors[] { 0xff6b5e0c, 0xff7a3d0c, 0xff2c3035, 0xff17406e, 0xff55585f, 0xff34505e };
    for (int i = 0; i < panels.size(); ++i) {
      g.setColour(Colour(colors[i]));
      g.fillRoundedRectangle(panels[i]->box.getBounds().reduced(3).toFloat(), 10.0f);
    }
  }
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
    auto a = panels[2]->on.getBounds().withTrimmedLeft(100);
    load.setBounds(a.removeFromLeft(100)); a.removeFromLeft(8);
    clear.setBounds(a.removeFromLeft(100)); a.removeFromLeft(8); irName.setBounds(a);
    mode.setBounds(panels[5]->on.getBounds().removeFromRight(90));
    panels[2]->on.setSize(90, 24); panels[5]->on.setSize(110, 24);
  }
};

struct TwinClean : AudioProcessor {
  APVTS state { *this, nullptr, "params", layout() };
  dsp::Oversampling<float> os { 2, 2, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
  Filter odHp, odLp, dcHp, dsScoop, dsLp, bass, mid, treble, bright, cabHp, cabPk, cabLp;
  dsp::Chorus<float> chorus;
  dsp::DelayLine<float, dsp::DelayLineInterpolationTypes::Linear> delay { 1 << 19 };
  dsp::Reverb spring, reverb;
  SmoothedValue<float> time;
  double sr = 44100;
  dsp::Convolution conv;
  std::atomic<bool> irOn { false };

  void loadIr(const File& f) {
    const bool ok = f.existsAsFile();
    if (ok) conv.loadImpulseResponse(f, dsp::Convolution::Stereo::yes, dsp::Convolution::Trim::yes, 0);
    irOn = ok;
    state.state.setProperty("ir", ok ? f.getFullPathName() : String(), nullptr);
  }

  TwinClean() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo(), true)
                                               .withOutput("Out", AudioChannelSet::stereo(), true)) {}
  float v(const char* id) const { return state.getRawParameterValue(id)->load(); }

  void prepareToPlay(double rate, int block) override {
    sr = rate;
    dsp::ProcessSpec spec { rate, (uint32) block, (uint32) getTotalNumOutputChannels() };
    os.reset(); os.initProcessing((size_t) block);
    setLatencySamples(roundToInt(os.getLatencyInSamples()));
    for (auto* f : { &odHp, &odLp, &dcHp, &dsScoop, &dsLp, &bass, &mid, &treble, &bright, &cabHp, &cabPk, &cabLp }) {
      *f->state = Co::makeAllPass(rate, 1000.0f); f->prepare(spec); }
    conv.prepare(spec); chorus.prepare(spec); delay.prepare(spec); spring.prepare(spec); reverb.prepare(spec);
    time.reset(rate, 0.2); time.setCurrentAndTargetValue((float) rate * (0.0125f + v("dlTime") * 0.7875f));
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

    *odHp.state = Co::makeFirstOrderHighPass(sr, 500.0f);
    *odLp.state = Co::makeLowPass(sr, 1200.0f + 5000.0f * v("odTone"));
    *dcHp.state = Co::makeHighPass(sr, 30.0f);
    *dsScoop.state = Co::makePeakFilter(sr, 600.0f, .8f, Decibels::decibelsToGain(-7.0f));
    *dsLp.state = Co::makeHighShelf(sr, 1200.0f, .7f, Decibels::decibelsToGain((v("dsTone") - .6f) * 24.0f));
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
        if (od) { const float y = x * odG; x = (y > 0 ? std::tanh(y) : std::tanh(y * .6f) / .75f) * v("odLevel") * 0.8f; }
        if (ds) x = std::tanh(2.5f * jlimit(-1.0f, 1.0f, x * dsG)) * v("dsLevel") * 0.4f;
        d[i] = x;
      }
    }
    os.processSamplesDown(block);
    if (od) { odLp.process(ctx); dcHp.process(ctx); }
    if (ds) { dsScoop.process(ctx); dsLp.process(ctx); }

    // Previo: mucho margen limpio, satura solo al final del volumen
    const float g = 0.5f + 6.0f * v("vol") * v("vol");
    for (int c = 0; c < buf.getNumChannels(); ++c) {
      auto* d = buf.getWritePointer(c);
      for (int i = 0; i < buf.getNumSamples(); ++i) d[i] = std::tanh(d[i] * g * 0.6f) / 0.6f;
    }
    for (auto* f : { &bass, &mid, &treble, &bright }) f->process(ctx);
    if (irOn) { conv.process(ctx); buf.applyGain(6.0f); }
    else for (auto* f : { &cabHp, &cabPk, &cabLp }) f->process(ctx);
    spring.setParameters({ .45f, .25f, v("spring") * .2f, .5f - v("spring") * .1f, .6f, 0.0f });
    spring.process(ctx);

    if (v("chOn") > .5f) {
      chorus.setRate(0.2f + 4.0f * v("chRate")); chorus.setDepth(v("chDepth") * .5f);
      chorus.setCentreDelay(8.0f); chorus.setFeedback(0.0f); chorus.setMix(.5f);
      chorus.process(ctx);
    }

    time.setTargetValue((float) sr * (0.0125f + v("dlTime") * 0.7875f));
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
      const int m = jlimit(0, 2, (int) v("rvMode"));
      const float base[] { .3f, .8f, .65f }, damp[] { .3f, .1f, -.2f };
      reverb.setParameters({ jlimit(0.0f, 1.0f, base[m] + (v("rvSize") - .5f) * .35f), jlimit(0.0f, 1.0f, v("rvDamp") + damp[m]), v("rvMix") * .33f, .5f - v("rvMix") * .25f, 1.0f, 0.0f });
      reverb.process(ctx);
    }
    buf.applyGain(v("master") * 1.4f);
  }

  AudioProcessorEditor* createEditor() override { return new Editor(*this, state, [this](File f) { loadIr(f); }); }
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
    if (auto x = getXmlFromBinary(d, n)) {
      state.replaceState(ValueTree::fromXml(*x));
      loadIr(File(state.state.getProperty("ir").toString()));
    } }
};
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TwinClean(); }
