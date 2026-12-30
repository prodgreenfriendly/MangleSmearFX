#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

struct Info { const char* id; const char* name; float lo, hi, def, skew; };
static const Info knobs[] = {
    {"size", "Tamano (ms)", 20, 500, 140, 0.5f}, {"density", "Densidad", 1, 8, 5, 1},
    {"stretch", "Stretch", 0, 1, 0.5f, 1},       {"smear", "Smear", 0, 1, 0.7f, 1},
    {"mangle", "Mangle", 0, 1, 0.3f, 1},         {"pitch", "Pitch (st)", -12, 12, 0, 1},
    {"feedback", "Feedback", 0, 0.85f, 0.35f, 1},{"tone", "Tono (Hz)", 500, 18000, 9000, 0.4f},
    {"mix", "Mix", 0, 1, 0.65f, 1},              {"out", "Salida (dB)", -18, 12, 0, 1}};

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& k : knobs) {
        const float step = juce::String(k.id) == "pitch" ? 1.0f : 0.0f;
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{k.id, 1}, k.name,
              juce::NormalisableRange<float>(k.lo, k.hi, step, k.skew), k.def));
    }
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"freeze", 1}, "Freeze", false));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"sync", 1}, "Sync", true));
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"division", 1}, "Division",
          juce::StringArray{"1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4"}, 3));
    return l;
}

class Editor : public juce::AudioProcessorEditor {
public:
    Editor(juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& state)
        : AudioProcessorEditor(p), freezeLink(state, "freeze", freeze) {
        sync.setButtonText("Sync tempo");
        division.addItemList({"1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4"}, 1);
        addAndMakeVisible(sync);
        addAndMakeVisible(division);
        syncLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state, "sync", sync);
        divisionLink = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, "division", division);
        // "Tamano (ms)" only applies with sync off.
        sync.onStateChange = [this] {
            sliders[0].setEnabled(!sync.getToggleState());
            division.setEnabled(sync.getToggleState());
        };
        sync.onStateChange();
        for (int i = 0; i < 10; ++i) {
            sliders[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            sliders[i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
            labels[i].setText(knobs[i].name, juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(sliders[i]);
            addAndMakeVisible(labels[i]);
            links[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, knobs[i].id, sliders[i]);
            sliders[i].setNumDecimalPlacesToDisplay(2);
        }
        freeze.setButtonText("Freeze");
        addAndMakeVisible(freeze);
        setSize(550, 320);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff16121f));
        g.setColour(juce::Colours::white);
        g.setFont(22.0f);
        g.drawText("MANGLE SMEAR FX", 16, 8, 300, 30, juce::Justification::centredLeft);
    }
    void resized() override {
        sync.setBounds(230, 10, 110, 26);
        division.setBounds(345, 10, 80, 26);
        freeze.setBounds(440, 10, 100, 26);
        for (int i = 0; i < 10; ++i) {
            const int x = 10 + (i % 5) * 106, y = 46 + (i / 5) * 134;
            labels[i].setBounds(x, y, 106, 20);
            sliders[i].setBounds(x, y + 20, 106, 104);
        }
    }
private:
    juce::Slider sliders[10];
    juce::Label labels[10];
    juce::ToggleButton freeze, sync;
    juce::ComboBox division;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> links[10];
    juce::AudioProcessorValueTreeState::ButtonAttachment freezeLink;
};

class MangleSmear : public juce::AudioProcessor {
public:
    MangleSmear()
        : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::stereo(), true)
                                          .withOutput("Out", juce::AudioChannelSet::stereo(), true)),
          state(*this, nullptr, "params", layout()) {}
    void prepareToPlay(double sampleRate, int) override { engine.prepare(sampleRate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        return b.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
            && b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (audio.getNumChannels() < 2) return;
        double bpm = 124.0, ppq = -1.0;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition()) {
                if (auto hostBpm = pos->getBpm()) bpm = *hostBpm;
                if (pos->getIsPlaying())
                    if (auto q = pos->getPpqPosition()) ppq = *q;
            }
        auto v = [this](const char* id) { return state.getRawParameterValue(id)->load(); };
        Settings s;
        s.sizeMs = v("size"); s.density = v("density"); s.stretch = v("stretch");
        s.smear = v("smear"); s.mangle = v("mangle"); s.pitch = v("pitch");
        s.feedback = v("feedback"); s.tone = v("tone"); s.mix = v("mix");
        s.outDb = v("out"); s.freeze = v("freeze") > 0.5f;
        s.sync = v("sync") > 0.5f;
        const float beats[] = {0.125f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f};
        s.beats = beats[juce::jlimit(0, 5, (int)v("division"))];
        s.ppq = ppq;
        engine.process(audio.getWritePointer(0), audio.getWritePointer(1), audio.getNumSamples(), s, bpm);
    }
    juce::AudioProcessorEditor* createEditor() override { return new Editor(*this, state); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Mangle Smear FX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) state.replaceState(juce::ValueTree::fromXml(*xml));
    }
private:
    juce::AudioProcessorValueTreeState state;
    Engine engine;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MangleSmear(); }
