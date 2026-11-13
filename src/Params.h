#pragma once
// LÄCKAGET: alla parametrar. ID:na får aldrig ändras (de sparas i köparens låtar).
#include <juce_audio_processors/juce_audio_processors.h>
#include "Lackaget.h"

namespace lackaget::pid {
inline const juce::String medium = "medium", borvarde = "borvarde", hunting = "hunting", behorighet = "behorighet",
    last = "last", ventil = "ventil", forangare = "forangare", ton = "ton", resonans = "resonans",
    kompressor = "kompressor", siktglas = "siktglas", oljeretur = "oljeretur", spridning = "spridning",
    pressostat = "pressostat", mix = "mix", ut = "ut", stopptid = "stopptid", starttid = "starttid",
    nodstopp = "nodstopp", seed = "seed", liv = "liv", storning = "storning", svans = "svans";
}

namespace lackaget {

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const Settings d;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.f)) + " %"; });
    auto knob = [&] (const String& id, const char* name, float def)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, String::fromUTF8 (name), NormalisableRange<float> (0.f, 1.f, 0.001f), def, pct)); };

    StringArray medier; for (const auto& m : kMedier) medier.add (m.namn);
    StringArray rates;  for (const auto* r : kRateName) rates.add (r);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::medium, 1 }, String::fromUTF8 (u8"KÖLDMEDIUM"), medier, d.medium));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::borvarde, 1 }, String::fromUTF8 (u8"BÖRVÄRDE"), rates, d.borvarde));
    knob (pid::hunting,    u8"HUNTING",        d.hunting);
    knob (pid::behorighet, u8"BEHÖRIGHET",     d.behorighet);
    knob (pid::last,       u8"VÄRMELAST",      d.last);
    knob (pid::ventil,     u8"VENTIL",         d.ventil);
    knob (pid::forangare,  u8"FÖRÅNGARE",      d.forangare);
    knob (pid::ton,        u8"TON",            d.ton);
    knob (pid::resonans,   u8"RESONANS",       d.resonans);
    knob (pid::kompressor, u8"KOMPRESSOR",     d.kompressor);
    knob (pid::siktglas,   u8"SIKTGLAS",       d.siktglas);
    knob (pid::oljeretur,  u8"OLJERETUR",      d.oljeretur);
    knob (pid::spridning,  u8"SPRIDNING",      d.spridning);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::pressostat, 1 }, String::fromUTF8 (u8"PRESSOSTAT"),
           NormalisableRange<float> (-12.f, 0.f, 0.1f), d.pressostat, AudioParameterFloatAttributes().withLabel ("dB")));
    knob (pid::mix,        u8"MIX",            d.mix);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::ut, 1 }, String::fromUTF8 (u8"UT"),
           NormalisableRange<float> (-24.f, 12.f, 0.1f), d.ut, AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::stopptid, 1 }, String::fromUTF8 (u8"STOPPTID"),
           NormalisableRange<float> (0.05f, 2.f, 0.01f, 0.6f), d.stopptid, AudioParameterFloatAttributes().withLabel ("s")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::starttid, 1 }, String::fromUTF8 (u8"STARTTID"),
           NormalisableRange<float> (0.05f, 2.f, 0.01f, 0.6f), d.starttid, AudioParameterFloatAttributes().withLabel ("s")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::nodstopp, 1 }, String::fromUTF8 (u8"NÖDSTOPP"), false));
    knob (pid::liv,        u8"LIV",            d.liv);
    knob (pid::storning,   u8"STÖRNING",       d.storning);
    knob (pid::svans,      u8"SVANS",          d.svans);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { pid::seed, 1 }, String::fromUTF8 (u8"SERIENUMMER"), 1, 9999, 1));
    return l;
}

} // namespace lackaget
