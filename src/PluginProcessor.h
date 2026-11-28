#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Presets.h"

// DEMO: byggs med -DLACKAGET_DEMO=ON. Samma ljud, men bara några rattar öppna och 8 lägen.
#ifndef LACKAGET_DEMO
 #define LACKAGET_DEMO 0
#endif

class LackagetProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LackagetProcessor();
    ~LackagetProcessor() override { stopTimer(); }

    static constexpr bool isDemo = LACKAGET_DEMO != 0;
    static const std::vector<int>& demoPresets();
    static bool presetAllowed (int index);
    static bool demoOpen (const juce::String& paramId);   // rattar som går att vrida i demon

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return juce::String::fromUTF8 (isDemo ? u8"LÄCKAGET DEMO" : u8"LÄCKAGET"); }
    bool acceptsMidi() const override { return true; }      // en hållen MIDI-not = LÅS
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // presets och tärningar (anropas från panelen)
    void applyPreset (int index);
    void randomiseAll();
    void randomiseRing (int ring);
    void randomiseGlid();
    void randomiseSpela();
    void setPlainGui (const juce::String& id, float v) { setPlain (id, v); }

    // EGET MÖNSTER per ring (sparas i låten). 0 = euklidiskt
    void setMonster (int ring, uint32_t mask);
    uint32_t monsterNu (int ring) const { return monster[(size_t) ring].load(); }
    std::atomic<int> currentPreset { 0 };

    juce::AudioProcessorValueTreeState apvts;

    // till panelen (läses från GUI-tråden)
    struct RingVisAtomic { std::atomic<float> phi { 0 }, q { 0 }, env { 0 }; std::atomic<int> hits { 0 }; };
    std::array<RingVisAtomic, lackaget::kNumRingar> vis;
    std::atomic<float> lockNu { 0 }, spolaNu { 0 }, bromsNu { 0 }, halkaNu { 0 };
    std::atomic<bool> fillNu { false };
    std::array<std::atomic<uint32_t>, lackaget::kNumRingar> monster {};
    std::atomic<double> ppqNu { 0 };

    lackaget::Lackaget& engine() { return machine; }

private:
    void timerCallback() override;
    void pullSettings (lackaget::Settings& s, bool snap);
    void setPlain (const juce::String& id, float v);
    void writeSettings (const lackaget::Settings& s);

    lackaget::Lackaget machine;
    juce::AudioBuffer<float> scratch;
    double sr = 48000.0, freePpq = 0.0;
    int notesHeld = 0;
    juce::Random rnd;

    struct Smoothed { std::atomic<float>* raw = nullptr; juce::LinearSmoothedValue<float> v; };
    // per ring: vrid, djup, slir, drag, kant, svans, färg, chans, spök. Sedan grepp, accent, stök, eko, mix, ut, ös, motor, bredd, avfrost
    static constexpr int kRingKnobs = 9;
    // + tidvatten, tröghet, koppling, duell, kickstart, tryckvakt, platx, platy (2.1 SPELA)
    static constexpr int NumSmoothed = lackaget::kNumRingar * kRingKnobs + 18;
    std::array<Smoothed, NumSmoothed> sm;
    struct RingInts { std::atomic<float> *steg = nullptr, *slag = nullptr, *takt = nullptr, *mal = nullptr, *rull = nullptr, *vand = nullptr; };
    std::array<RingInts, lackaget::kNumRingar> ri;
    std::atomic<float> *pAccentSlag = nullptr, *pLas = nullptr, *pSeed = nullptr;
    std::atomic<float> *pSpola = nullptr, *pBroms = nullptr, *pHalka = nullptr, *pTidLangd = nullptr, *pFill = nullptr;
    int notesLas = 0, notesSpola = 0, notesBroms = 0, notesHalka = 0, slagNote = 0;

    std::vector<std::pair<juce::String, float>> demoLocked;   // DEMO: låsta parametrar och deras värden
    void captureDemoLocks();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LackagetProcessor)
};
