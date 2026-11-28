#pragma once

#include "PluginProcessor.h"
#include "Gui.h"
#include "About.h"
#include "Licens.h"

class LackagetContent;

class LackagetEditor : public juce::AudioProcessorEditor
{
public:
    explicit LackagetEditor (LackagetProcessor&);
    ~LackagetEditor() override;
    void resized() override;
    static constexpr int kW = 1200, kH = 680;   // LÄCKAGET 2.1: ringar till vänster, 4 ringar med 12 rattar till höger
    LackagetProcessor& proc;

private:
    ArmLnF lnf;
    void byggPanel();
    std::unique_ptr<LackagetContent> content;
    sprak::Knapp sprakKnapp;
    licens::Ruta licensRuta; // fullversionen: ber om nyckeln tills maskinen är upplåst
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LackagetEditor)
};
