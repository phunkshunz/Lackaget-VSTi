#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"

class LackagetProcessor : public juce::AudioProcessor
{
public:
    LackagetProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

   #if LACKAGET_DEMO
    const juce::String getName() const override { return juce::String::fromUTF8 (u8"LÄCKAGET DEMO"); }
   #else
    const juce::String getName() const override { return juce::String::fromUTF8 (u8"LÄCKAGET"); }
   #endif
    bool acceptsMidi() const override { return true; }      // MIDI-noter trycker NÖDSTOPP
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // till panelen (läses från GUI-tråden)
    std::atomic<uint32_t> larm { 0 };
    std::atomic<float> tryck { 0.f }, borvarde { 0.f }, ventilLage { 0.f }, motorVarv { 1.f }, grDb { 0.f };
    std::atomic<bool> nodstoppNu { false };

    lackaget::Lackaget& engine() { return machine; }

private:
    void pullSettings (lackaget::Settings& s, bool snap);

    lackaget::Lackaget machine;
    juce::AudioBuffer<float> scratch;
    double sr = 48000.0, freePpq = 0.0;
    int notesHeld = 0;

    struct Smoothed { std::atomic<float>* raw = nullptr; juce::LinearSmoothedValue<float> v; };
    enum { Hunting, Behorighet, Last, Ventil, Forangare, Ton, Resonans, Kompressor, Siktglas, Oljeretur, Spridning,
           Pressostat, Mix, Ut, StoppTid, StartTid, NumSmoothed };
    std::array<Smoothed, NumSmoothed> sm;
    std::atomic<float> *pMedium = nullptr, *pBorvarde = nullptr, *pNodstopp = nullptr, *pSeed = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LackagetProcessor)
};
