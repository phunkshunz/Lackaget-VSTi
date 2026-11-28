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
    static constexpr int kW = 1080, kH = 620;   // LÄCKAGET 2: ringar till vänster, rattar till höger
    LackagetProcessor& proc;

private:
    ArmLnF lnf;
    void byggPanel();
    std::unique_ptr<LackagetContent> content;
    sprak::Knapp sprakKnapp;
    licens::Ruta licensRuta; // fullversionen: ber om nyckeln tills maskinen är upplåst
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LackagetEditor)
};
