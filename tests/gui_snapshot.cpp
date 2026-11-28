// Ritar LÄCKAGET-panelen till en PNG utan fönster: LackagetSnapshot ut.png [sv|en] [skala] [preset] [sekunder ljud] [locked|spela]
#include "PluginEditor.h"
#include "TestLoop.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String out = argc > 1 ? argv[1] : "panel.png";
    const bool en = argc > 2 && juce::String (argv[2]) == "en";
    const float scale = argc > 3 ? (float) std::atof (argv[3]) : 1.0f;
    const int preset = argc > 4 ? std::atoi (argv[4]) : 0;
    const double secs = argc > 5 ? std::atof (argv[5]) : 6.0;
    const bool locked = argc > 6 && juce::String (argv[6]) == "locked";
    const bool spela = argc > 6 && juce::String (argv[6]) == "spela";

    sprak::laddaOm(); sprak::sattEngelska (en);
    if (locked) licens::upplast().store (false);
    LackagetProcessor p;
    if (! LackagetProcessor::isDemo) p.applyPreset (preset);
    p.prepareToPlay (48000.0, 512);
    // kör lite ljud så att kurvan och larmen har något att visa
    auto loop = testloop::techno (48000.0, 128.0, secs);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (LackagetEditor::kW, LackagetEditor::kH);
    for (size_t pos = 0; pos + 512 <= loop.size(); pos += 512)
    {
        buf.copyFrom (0, 0, loop.L.data() + pos, 512); buf.copyFrom (1, 0, loop.R.data() + pos, 512);
        p.processBlock (buf, midi);
        if ((pos / 512) % 4 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    if (spela)
    {   // öppna fliken SPELA och sätt lite värden så att den syns
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            if (auto* b = dynamic_cast<juce::TextButton*> (&c); b && (b->getButtonText() == "SPELA" || b->getButtonText() == "PLAY")) b->triggerClick();
            for (auto* ch : c.getChildren()) find (*ch);
        };
        find (*ed);
        p.setPlainGui ("platx", 0.4f); p.setPlainGui ("platy", 0.3f); p.setPlainGui ("tidvatten", 0.5f); p.setPlainGui ("fill", 2.f);
    }
    for (int i = 0; i < 10; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (35);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (out));
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png; png.writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", out.toRawUTF8(), img.getWidth(), img.getHeight());
    return 0;
}
