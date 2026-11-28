#pragma once
// LÄCKAGET 2 (SLIRA-motorn): alla parametrar. ID:na får aldrig ändras när version 2 är ute
// (de sparas i köparens låtar). De är nya jämfört med version 1, så gamla låtar med
// LÄCKAGET 1 öppnas med standardläget.
#include <juce_audio_processors/juce_audio_processors.h>
#include "Lackaget.h"

namespace lackaget::pid {
// per ring: "r1_steg", "r2_slir" osv.
inline juce::String ring (int r, const char* namn) { return "r" + juce::String (r + 1) + "_" + namn; }
inline const char* const kRingNamn[] = { "steg", "slag", "takt", "mal", "vrid", "djup", "slir", "drag", "kant", "svans",
                                         "farg", "rull", "chans", "spok", "vand" };   // de fem sista: 2.1
inline const juce::String grepp = "grepp", accent = "accent", accentslag = "accentslag", stok = "stok", eko = "eko",
    mix = "mix", ut = "ut", las = "las", seed = "seed",
    os = "os", motor = "motor", bredd = "bredd", avfrost = "avfrost",   // 2.1
    spola = "spola", broms = "broms", halka = "halka", tidvatten = "tidvatten", tidlangd = "tidlangd",   // 2.1 SPELA
    troghet = "troghet", koppling = "koppling", duell = "duell", kickstart = "kickstart", tryckvakt = "tryckvakt",
    fill = "fill", platx = "platx", platy = "platy",
    scentid = "scentid", lcmode = "lcmode";   // 2.1 steg 3
}

namespace lackaget {

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const Settings d;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.f)) + " %"; });
    auto bip = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        { const int p = roundToInt (v * 100.f); return (p > 0 ? "+" : "") + String (p); });
    auto knob = [&] (const String& id, const String& name, float def, bool bipolar = false)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
               NormalisableRange<float> (bipolar ? -1.f : 0.f, 1.f, 0.001f), def, bipolar ? bip : pct));
    };

    StringArray takt; for (const auto* t : kTaktNamn) takt.add (t);
    StringArray mal;  for (const auto* m : kMalNamn) mal.add (String::fromUTF8 (m));   // nya mål läggs alltid sist

    for (int r = 0; r < kNumRingar; ++r)
    {
        const auto& rd = d.ring[(size_t) r];
        const String n = String ("RING ") + String::charToString ((juce_wchar) ('A' + r)) + " ";
        l.add (std::make_unique<AudioParameterInt> (ParameterID { pid::ring (r, "steg"), 1 }, n + "STEG", 2, kMaxSteg, rd.steg));
        l.add (std::make_unique<AudioParameterInt> (ParameterID { pid::ring (r, "slag"), 1 }, n + "SLAG", 0, kMaxSteg, rd.slag));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::ring (r, "takt"), 1 }, n + "TAKT", takt, rd.takt));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::ring (r, "mal"), 1 }, n + String::fromUTF8 (u8"MÅL"), mal, rd.mal));
        knob (pid::ring (r, "vrid"),  n + "VRID",  rd.vrid);
        knob (pid::ring (r, "djup"),  n + "DJUP",  rd.djup);
        knob (pid::ring (r, "slir"),  n + "SLIR",  rd.slir, true);
        knob (pid::ring (r, "drag"),  n + "DRAG",  rd.drag, true);
        knob (pid::ring (r, "kant"),  n + "KANT",  rd.kant);
        knob (pid::ring (r, "svans"), n + "SVANS", rd.svans);
        // 2.1
        knob (pid::ring (r, "farg"),  n + String::fromUTF8 (u8"FÄRG"), rd.farg);
        l.add (std::make_unique<AudioParameterInt> (ParameterID { pid::ring (r, "rull"), 1 }, n + "RULL", 1, kMaxRull, rd.rull));
        knob (pid::ring (r, "chans"), n + "CHANS", rd.chans);
        knob (pid::ring (r, "spok"),  n + String::fromUTF8 (u8"SPÖK"), rd.spok);
        l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::ring (r, "vand"), 1 }, n + String::fromUTF8 (u8"VÄND"), rd.vand));
    }
    knob (pid::grepp,  "GREPP",  d.grepp);
    knob (pid::accent, "ACCENT", d.accent);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { pid::accentslag, 1 }, String::fromUTF8 (u8"ACCENTMÖNSTER"), 1, 15, d.accentSlag));
    knob (pid::stok,   String::fromUTF8 (u8"STÖK"), d.stok);
    knob (pid::eko,    "EKO",    d.eko);
    knob (pid::mix,    "MIX",    d.mix);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::ut, 1 }, "UT",
           NormalisableRange<float> (-24.f, 12.f, 0.1f), d.ut, AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::las, 1 }, String::fromUTF8 (u8"LÅS"), false));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { pid::seed, 1 }, "SERIENUMMER", 1, 9999, 1));
    // 2.1
    knob (pid::os,      String::fromUTF8 (u8"ÖS"), d.os);
    knob (pid::motor,   "MOTOR", d.motor);
    knob (pid::bredd,   "BREDD", d.bredd);
    knob (pid::avfrost, "AVFROSTNING", d.avfrost);
    // 2.1 SPELA
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::spola, 1 }, "SPOLA", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::broms, 1 }, "BROMS", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::halka, 1 }, "HALKA", false));
    knob (pid::tidvatten, "TIDVATTEN", d.tidvatten);
    StringArray tl; for (int t : kTidLangdTakter) tl.add (String (t));   // takter
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::tidlangd, 1 }, String::fromUTF8 (u8"TIDLÄNGD"), tl, d.tidLangd));
    knob (pid::troghet,   String::fromUTF8 (u8"TRÖGHET"), d.troghet);
    knob (pid::koppling,  "KOPPLING",  d.koppling);
    knob (pid::duell,     "DUELL",     d.duell);
    knob (pid::kickstart, "KICKSTART", d.kickstart);
    knob (pid::tryckvakt, "TRYCKVAKT", d.tryckvakt);
    StringArray fl; for (const auto* f : kFillNamn) fl.add (f);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::fill, 1 }, "FILL", fl, d.fill));
    knob (pid::platx, "SLIRPLATTA X", d.platX, true);
    knob (pid::platy, "SLIRPLATTA Y", d.platY);
    // 2.1 steg 3: SCENER och Launch Control
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::scentid, 1 }, "SCENTID",
           StringArray { "DIREKT", "1 TAKT", "2 TAKTER", "4 TAKTER", "8 TAKTER" }, 2));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::lcmode, 1 }, "MIDI-STYRNING",
           StringArray { "NOTER", "LAUNCH CONTROL", "LAUNCH CONTROL XL" }, 0));
    return l;
}

} // namespace lackaget
