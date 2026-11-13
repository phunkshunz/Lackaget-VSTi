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
    bool acceptsMidi() const override { return true; }      // MIDI-noter trycker NÖDSTOPP
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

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
    void randomiseSection (int section);   // 0 regulator, 1 kompressor, 2 ventil, 3 förångare, 4 siktglas, 5 nödstopp
    std::atomic<int> currentPreset { 0 };

    juce::AudioProcessorValueTreeState apvts;

    // till panelen (läses från GUI-tråden)
    std::atomic<uint32_t> larm { 0 };
    std::atomic<float> tryck { 0.f }, borvarde { 0.f }, ventilLage { 0.f }, motorVarv { 1.f }, grDb { 0.f };
    std::atomic<int> storningNu { -1 };
    std::atomic<bool> nodstoppNu { false };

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
    enum { Hunting, Behorighet, Last, Ventil, Forangare, Ton, Resonans, Kompressor, Siktglas, Oljeretur, Spridning,
           Pressostat, Mix, Ut, StoppTid, StartTid, Liv, Storning, Svans, NumSmoothed };
    std::array<Smoothed, NumSmoothed> sm;
    std::atomic<float> *pMedium = nullptr, *pBorvarde = nullptr, *pNodstopp = nullptr, *pSeed = nullptr;

    std::vector<std::pair<juce::String, float>> demoLocked;   // DEMO: låsta parametrar och deras värden
    void captureDemoLocks();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LackagetProcessor)
};
