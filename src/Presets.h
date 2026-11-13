#pragma once
// LÄCKAGET: presets. 16 driftlägen x 20 köldmedier + fabriksinställningen = 321 lägen.
// Varje läge räknas fram ur en mall och ett eget frö, så de är alltid exakt samma.
#include "Lackaget.h"
#include <string>
#include <vector>

namespace lackaget {

// smeknamn i listan
inline constexpr const char* kSmeknamn[] = { "Bil-AC", "CO2", "Propan", "Ammoniak", "Frysdisk", "Värmepump", "Ny VP",
    "Ny bil", "Kylskåp", "Freon", "1960", "Glid", "Butik", "Chiller", "Propylen", "Kaskad", "Kylrum", "Vatten", "Halon", "Etan" };
static_assert (sizeof (kSmeknamn) / sizeof (kSmeknamn[0]) == (size_t) kNumMedier, "ett smeknamn per köldmedium");

struct Preset
{
    std::string cat, name;   // name visas i listan, cat är rubriken
    Settings s;
};

struct Range { float lo, hi; };

struct Mall
{
    const char* cat;
    std::vector<int> rates;
    Range hunting, beh, last, ventil, forangare, ton, resonans, kompressor, siktglas, oljeretur, spridning;
    Range liv { .15f, .35f }, storning { .00f, .15f }, svans { .00f, .20f };   // 1.1: lite liv i alla lägen
};

inline const std::vector<Mall>& mallar()
{
    using R = Range;
    static const std::vector<Mall> m = {
        //  kategori            börvärden                hunting       behörighet    last          ventil        förångare     ton           resonans      kompressor    siktglas      oljeretur     spridning
        { "SERVICE",          { 1, 2 },          R{.20f,.40f}, R{.00f,.15f}, R{.20f,.40f}, R{.15f,.30f}, R{.20f,.40f}, R{.80f,1.0f}, R{.10f,.30f}, R{.10f,.30f}, R{.00f,.08f}, R{.00f,.10f}, R{.30f,.50f} },
        { "NATTSKIFT",        { 1 },             R{.35f,.50f}, R{.20f,.40f}, R{.30f,.50f}, R{.25f,.40f}, R{.35f,.50f}, R{.65f,.85f}, R{.25f,.40f}, R{.25f,.45f}, R{.08f,.15f}, R{.10f,.25f}, R{.40f,.60f} },
        { "DUBTECHNO",        { 0, 7, 6 },       R{.40f,.60f}, R{.15f,.35f}, R{.30f,.50f}, R{.30f,.50f}, R{.50f,.80f}, R{.45f,.65f}, R{.35f,.60f}, R{.20f,.40f}, R{.05f,.15f}, R{.05f,.20f}, R{.60f,.90f} },
        { "SLÄP",             { 2, 1 },          R{.25f,.45f}, R{.10f,.30f}, R{.20f,.40f}, R{.10f,.25f}, R{.20f,.40f}, R{.75f,.95f}, R{.15f,.30f}, R{.20f,.40f}, R{.03f,.10f}, R{.40f,.80f}, R{.30f,.50f} },
        { "FILTERHAVERI",     { 2, 4, 5 },       R{.60f,.90f}, R{.30f,.60f}, R{.40f,.60f}, R{.15f,.35f}, R{.70f,1.0f}, R{.35f,.60f}, R{.55f,.85f}, R{.20f,.45f}, R{.05f,.15f}, R{.00f,.20f}, R{.40f,.70f} },
        { "FLASHGAS",         { 1, 2 },          R{.40f,.70f}, R{.40f,.70f}, R{.40f,.70f}, R{.20f,.40f}, R{.30f,.50f}, R{.60f,.85f}, R{.20f,.40f}, R{.20f,.40f}, R{.50f,.90f}, R{.05f,.25f}, R{.40f,.70f} },
        { "KOMPRESSORHAVERI", { 1, 2, 4 },       R{.40f,.70f}, R{.40f,.80f}, R{.60f,.90f}, R{.20f,.40f}, R{.30f,.50f}, R{.60f,.90f}, R{.20f,.40f}, R{.70f,1.0f}, R{.10f,.25f}, R{.05f,.20f}, R{.30f,.50f} },
        { "LÄRLING",          { 2, 5, 3 },       R{.70f,1.0f}, R{.80f,1.0f}, R{.40f,.80f}, R{.40f,.80f}, R{.40f,.80f}, R{.45f,.80f}, R{.30f,.60f}, R{.30f,.70f}, R{.20f,.50f}, R{.10f,.40f}, R{.50f,.90f} },
        { "ISBILDNING",       { 7, 0 },          R{.50f,.80f}, R{.20f,.40f}, R{.20f,.40f}, R{.50f,.80f}, R{.50f,.80f}, R{.30f,.50f}, R{.30f,.55f}, R{.10f,.30f}, R{.10f,.30f}, R{.00f,.15f}, R{.60f,.90f} },
        { "HÖGTRYCK",         { 3, 5 },          R{.70f,1.0f}, R{.30f,.60f}, R{.40f,.70f}, R{.30f,.60f}, R{.40f,.70f}, R{.55f,.80f}, R{.30f,.60f}, R{.40f,.70f}, R{.10f,.25f}, R{.00f,.15f}, R{.40f,.70f} },
        { "VÄRMEBÖLJA",       { 1, 6 },          R{.40f,.60f}, R{.30f,.60f}, R{.80f,1.0f}, R{.30f,.60f}, R{.30f,.60f}, R{.55f,.80f}, R{.20f,.45f}, R{.40f,.70f}, R{.10f,.30f}, R{.10f,.30f}, R{.40f,.70f} },
        { "TRANSKRITISK",     { 4, 5 },          R{.80f,1.0f}, R{.50f,.80f}, R{.50f,.80f}, R{.40f,.70f}, R{.50f,.80f}, R{.45f,.70f}, R{.40f,.70f}, R{.30f,.60f}, R{.20f,.50f}, R{.05f,.30f}, R{.50f,.90f} },
        // 1.1: levande stök. Anläggningen lever sitt eget liv inom ramar. Sista tre: liv, störning, svans
        { "LEVANDE",          { 1, 2 },          R{.30f,.50f}, R{.10f,.25f}, R{.30f,.50f}, R{.20f,.35f}, R{.35f,.55f}, R{.60f,.80f}, R{.25f,.45f}, R{.20f,.40f}, R{.05f,.15f}, R{.05f,.20f}, R{.40f,.70f},
                                                 R{.55f,.85f}, R{.10f,.25f}, R{.15f,.35f} },
        { "BUBBEL",           { 2, 5 },          R{.35f,.55f}, R{.20f,.40f}, R{.30f,.50f}, R{.20f,.40f}, R{.40f,.60f}, R{.55f,.80f}, R{.30f,.50f}, R{.20f,.40f}, R{.25f,.50f}, R{.05f,.20f}, R{.50f,.80f},
                                                 R{.40f,.70f}, R{.40f,.65f}, R{.25f,.45f} },
        { "SERVICEBESÖK",     { 1, 6, 0 },       R{.30f,.50f}, R{.20f,.40f}, R{.30f,.50f}, R{.25f,.45f}, R{.45f,.70f}, R{.50f,.75f}, R{.30f,.55f}, R{.15f,.35f}, R{.05f,.15f}, R{.10f,.25f}, R{.60f,.90f},
                                                 R{.30f,.55f}, R{.25f,.45f}, R{.45f,.75f} },
        { "SKIFTBYTE",        { 2, 4, 1 },       R{.45f,.70f}, R{.35f,.60f}, R{.40f,.60f}, R{.25f,.45f}, R{.45f,.70f}, R{.50f,.75f}, R{.35f,.60f}, R{.30f,.50f}, R{.10f,.25f}, R{.10f,.30f}, R{.40f,.70f},
                                                 R{.70f,1.0f}, R{.55f,.85f}, R{.20f,.40f} },
    };
    return m;
}

inline Settings fromMall (const Mall& t, int medium, uint32_t seed)
{
    Rng r (seed);
    auto pick = [&] (Range x) { return x.lo + (x.hi - x.lo) * r.uni(); };
    Settings s;
    s.medium = medium;
    s.borvarde = t.rates[(size_t) (r.uni() * (float) t.rates.size()) % t.rates.size()];
    s.hunting = pick (t.hunting); s.behorighet = pick (t.beh); s.last = pick (t.last); s.ventil = pick (t.ventil);
    s.forangare = pick (t.forangare); s.ton = pick (t.ton); s.resonans = pick (t.resonans); s.kompressor = pick (t.kompressor);
    s.siktglas = pick (t.siktglas); s.oljeretur = pick (t.oljeretur); s.spridning = pick (t.spridning);
    s.stopptid = 0.3f + 0.9f * r.uni(); s.starttid = 0.4f + 1.0f * r.uni();
    s.seed = 1 + seed % 9999;
    s.liv = pick (t.liv); s.storning = pick (t.storning); s.svans = pick (t.svans);   // sist, så de gamla värdena inte flyttas
    return s;
}

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> all = []
    {
        std::vector<Preset> v;
        v.push_back ({ "START", "FABRIKSINSTÄLLNING", Settings{} });
        const auto& ms = mallar();
        for (size_t c = 0; c < ms.size(); ++c)
            for (int med = 0; med < kNumMedier; ++med)
            {
                const uint32_t seed = (uint32_t) (c * 131 + (size_t) med * 7919 + 17);
                v.push_back ({ ms[c].cat, std::string (kMedier[med].namn) + " " + kSmeknamn[med], fromMall (ms[c], med, seed) });
            }
        return v;
    }();
    return all;
}

inline std::vector<std::string> presetCats()
{
    std::vector<std::string> c { "START" };
    for (const auto& m : mallar()) c.push_back (m.cat);
    return c;
}

inline int findPreset (const char* cat, int medium)
{
    const auto& all = presets();
    const std::string want = std::string (kMedier[medium].namn) + " " + kSmeknamn[medium];
    for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].cat == cat && all[(size_t) i].name == want) return i;
    return 0;
}

} // namespace lackaget
