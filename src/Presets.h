#pragma once
// LÄCKAGET 2 (SLIRA-motorn): presets. 22 lägen x 10 underlag + fabriksinställningen = 221.
// (2.0 hade de 12 första lägena. 2.1 la till 8 lägen för de nya målen.)
// Varje preset räknas fram ur en mall och ett eget frö, så de är alltid exakt samma.
#include "Lackaget.h"
#include <string>
#include <vector>

namespace lackaget {

// underlaget man slirar på: ett namn per variant
inline constexpr const char* kUnderlag[] = { "BLANKIS", "OLJA", "GRUS", "SNÖSLASK", "SÅPA", "LERA", "DIESEL", "DAGG", "FROST", "KONDENS" };
constexpr int kNumUnderlag = (int) (sizeof (kUnderlag) / sizeof (kUnderlag[0]));

struct Preset
{
    std::string cat, name;   // name visas i listan, cat är rubriken
    Settings s;
};

struct Range { float lo, hi; };

struct RingMall
{
    std::vector<int> steg;   // väljs bland dessa
    Range tathet;            // slag = steg * täthet
    std::vector<int> takt;
    int mal;
    Range djup, slir, drag, kant, svans;   // slir: storlek, tecknet slumpas
    // 2.1 (de gamla lägena får standardvärdena)
    Range farg { .3f, .7f };
    std::vector<int> rull { 1 };
    Range chans { 1.f, 1.f }, spok { 0.f, 0.f };
};

struct Mall
{
    const char* cat;
    RingMall r[kNumRingar];
    Range grepp, accent, stok, eko;
    std::vector<int> accentSlag;
    Range motor { 0.f, 0.f }, bredd { 0.f, .3f }, avfrost { .2f, .4f };   // 2.1
};

inline const std::vector<Mall>& mallar()
{
    using R = Range;
    static const std::vector<Mall> m = {
        { "GRUNDGATE", {
            { { 16 },         R{.30f,.45f}, { 2 },    MalVolym, R{.85f,1.f}, R{.05f,.25f}, R{-.1f,.1f},  R{.55f,.8f}, R{.25f,.45f} },
            { { 12, 13, 14 }, R{.25f,.35f}, { 2 },    MalPan,   R{.5f,.8f},  R{.05f,.20f}, R{0.f,.25f},  R{.4f,.6f},  R{.4f,.6f} },
            { { 7, 9 },       R{.30f,.45f}, { 4 },    MalSmuts, R{.2f,.45f}, R{.10f,.30f}, R{-.15f,.1f}, R{.6f,.9f},  R{.2f,.4f} } },
          R{.3f,.5f}, R{.25f,.45f}, R{0.f,.08f}, R{.3f,.5f}, { 4, 5 } },
        { "DUBGATE", {
            { { 16, 12 },     R{.25f,.40f}, { 4, 3 }, MalVolym, R{.6f,.85f}, R{.05f,.20f}, R{0.f,.3f},   R{.2f,.45f}, R{.6f,.9f} },
            { { 9, 11 },      R{.20f,.35f}, { 4 },    MalEko,   R{.6f,1.f},  R{.10f,.30f}, R{-.1f,.2f},  R{.3f,.5f},  R{.4f,.7f} },
            { { 13, 7 },      R{.25f,.40f}, { 2 },    MalPan,   R{.4f,.7f},  R{.05f,.20f}, R{0.f,.2f},   R{.3f,.5f},  R{.5f,.8f} } },
          R{.2f,.45f}, R{.15f,.35f}, R{0.f,.1f}, R{.55f,.85f}, { 3, 4 } },
        { "HALKA", {
            { { 16 },         R{.30f,.50f}, { 2 },    MalVolym, R{.8f,1.f},  R{.35f,.65f}, R{-.2f,.2f},  R{.5f,.8f},  R{.25f,.5f} },
            { { 13, 11 },     R{.25f,.40f}, { 2 },    MalPan,   R{.6f,.9f},  R{.30f,.60f}, R{-.2f,.2f},  R{.4f,.6f},  R{.4f,.6f} },
            { { 7, 5 },       R{.35f,.60f}, { 4, 2 }, MalSmuts, R{.3f,.6f},  R{.40f,.75f}, R{-.2f,.2f},  R{.6f,.9f},  R{.2f,.4f} } },
          R{0.f,.2f}, R{.2f,.4f}, R{0.f,.1f}, R{.3f,.5f}, { 4, 5, 6 } },
        { "BLANKIS", {
            { { 16 },         R{.30f,.45f}, { 2 },    MalVolym, R{.85f,1.f}, R{.55f,.9f},  R{-.1f,.1f},  R{.6f,.85f}, R{.25f,.45f} },
            { { 12, 13 },     R{.25f,.40f}, { 2 },    MalPan,   R{.6f,.9f},  R{.45f,.8f},  R{-.1f,.2f},  R{.4f,.6f},  R{.4f,.6f} },
            { { 7, 9 },       R{.30f,.45f}, { 4 },    MalSmuts, R{.3f,.55f}, R{.50f,.9f},  R{-.1f,.1f},  R{.6f,.9f},  R{.2f,.4f} } },
          R{.75f,1.f}, R{.25f,.45f}, R{0.f,.06f}, R{.3f,.5f}, { 4, 5 } },
        { "POLYRYTM", {
            { { 11, 13, 15 }, R{.30f,.45f}, { 2 },    MalVolym, R{.8f,1.f},  R{.05f,.25f}, R{-.1f,.1f},  R{.55f,.8f}, R{.3f,.5f} },
            { { 5, 7 },       R{.40f,.60f}, { 2, 4 }, MalPan,   R{.6f,.9f},  R{.05f,.25f}, R{0.f,.2f},   R{.4f,.6f},  R{.4f,.6f} },
            { { 9, 10 },      R{.30f,.45f}, { 4 },    MalSmuts, R{.3f,.6f},  R{.05f,.30f}, R{-.1f,.1f},  R{.6f,.9f},  R{.2f,.4f} } },
          R{.3f,.6f}, R{.3f,.5f}, R{0.f,.08f}, R{.3f,.5f}, { 3, 5, 7 } },
        { "TRIOLER", {
            { { 12, 9 },      R{.30f,.50f}, { 1 },    MalVolym, R{.8f,1.f},  R{.05f,.25f}, R{-.1f,.1f},  R{.55f,.8f}, R{.3f,.5f} },
            { { 8, 10 },      R{.30f,.45f}, { 3 },    MalPan,   R{.5f,.8f},  R{.05f,.25f}, R{0.f,.2f},   R{.4f,.6f},  R{.4f,.6f} },
            { { 7, 5 },       R{.30f,.50f}, { 2 },    MalEko,   R{.4f,.7f},  R{.05f,.25f}, R{-.1f,.1f},  R{.5f,.8f},  R{.3f,.5f} } },
          R{.3f,.6f}, R{.3f,.5f}, R{0.f,.08f}, R{.35f,.6f}, { 4, 6 } },
        { "STAMNING", {
            { { 32, 24 },     R{.25f,.45f}, { 0 },    MalVolym, R{.85f,1.f}, R{.10f,.35f}, R{-.15f,.15f}, R{.8f,1.f}, R{.1f,.25f} },
            { { 16 },         R{.30f,.45f}, { 2 },    MalPan,   R{.6f,.9f},  R{.10f,.30f}, R{0.f,.2f},   R{.6f,.8f},  R{.2f,.4f} },
            { { 11, 13 },     R{.25f,.40f}, { 2 },    MalSmuts, R{.4f,.7f},  R{.10f,.40f}, R{-.1f,.1f},  R{.8f,1.f},  R{.1f,.3f} } },
          R{.3f,.6f}, R{.3f,.55f}, R{.1f,.3f}, R{.2f,.4f}, { 5, 6, 7 } },
        { "SMUTSIG", {
            { { 16 },         R{.40f,.60f}, { 2 },    MalSmuts, R{.6f,.9f},  R{.10f,.35f}, R{-.1f,.15f}, R{.7f,1.f},  R{.25f,.5f} },
            { { 7, 11 },      R{.30f,.50f}, { 2, 4 }, MalSmuts, R{.5f,.8f},  R{.15f,.40f}, R{-.1f,.15f}, R{.7f,1.f},  R{.2f,.45f} },
            { { 16, 12 },     R{.35f,.50f}, { 2 },    MalVolym, R{.5f,.8f},  R{.05f,.25f}, R{0.f,.2f},   R{.5f,.7f},  R{.35f,.6f} } },
          R{.3f,.6f}, R{.35f,.6f}, R{0.f,.12f}, R{.2f,.4f}, { 4, 5 } },
        { "EKOKAMMARE", {
            { { 16, 13 },     R{.20f,.35f}, { 2 },    MalEko,   R{.7f,1.f},  R{.10f,.35f}, R{-.1f,.2f},  R{.5f,.8f},  R{.25f,.5f} },
            { { 9, 7 },       R{.25f,.45f}, { 4, 2 }, MalEko,   R{.5f,.8f},  R{.10f,.35f}, R{-.1f,.2f},  R{.5f,.8f},  R{.25f,.5f} },
            { { 16 },         R{.40f,.60f}, { 2 },    MalVolym, R{.4f,.7f},  R{.05f,.20f}, R{0.f,.15f},  R{.4f,.6f},  R{.5f,.8f} } },
          R{.2f,.5f}, R{.25f,.45f}, R{0.f,.08f}, R{.6f,.95f}, { 3, 4, 5 } },
        { "PINGPONG", {
            { { 16 },         R{.35f,.55f}, { 2 },    MalPan,   R{.8f,1.f},  R{.10f,.35f}, R{0.f,.25f},  R{.5f,.8f},  R{.35f,.6f} },
            { { 11, 13 },     R{.25f,.40f}, { 2, 4 }, MalPan,   R{.6f,.9f},  R{.15f,.40f}, R{-.2f,.2f},  R{.5f,.8f},  R{.35f,.6f} },
            { { 16, 12 },     R{.30f,.45f}, { 2 },    MalVolym, R{.5f,.8f},  R{.05f,.20f}, R{0.f,.15f},  R{.5f,.7f},  R{.4f,.6f} } },
          R{.3f,.6f}, R{.25f,.45f}, R{0.f,.08f}, R{.3f,.55f}, { 4, 5 } },
        { "STÖKIGT", {
            { { 16, 15 },     R{.35f,.55f}, { 2, 0 }, MalVolym, R{.8f,1.f},  R{.20f,.50f}, R{-.3f,.3f},  R{.6f,.9f},  R{.2f,.45f} },
            { { 13, 11 },     R{.30f,.50f}, { 2 },    MalPan,   R{.6f,.9f},  R{.20f,.50f}, R{-.3f,.3f},  R{.5f,.8f},  R{.3f,.5f} },
            { { 7, 9 },       R{.35f,.55f}, { 2, 4 }, MalSmuts, R{.4f,.7f},  R{.20f,.50f}, R{-.3f,.3f},  R{.7f,1.f},  R{.2f,.4f} } },
          R{.1f,.5f}, R{.3f,.6f}, R{.35f,.7f}, R{.3f,.55f}, { 5, 6, 7 } },
        { "MINIMAL", {
            { { 16 },         R{.25f,.40f}, { 2 },    MalVolym, R{.35f,.6f}, R{.05f,.20f}, R{0.f,.2f},   R{.4f,.6f},  R{.45f,.7f} },
            { { 13, 11 },     R{.20f,.35f}, { 2 },    MalPan,   R{.25f,.5f}, R{.05f,.20f}, R{0.f,.2f},   R{.3f,.5f},  R{.5f,.7f} },
            { { 7, 5 },       R{.30f,.45f}, { 4 },    MalEko,   R{.25f,.5f}, R{.05f,.25f}, R{-.1f,.1f},  R{.4f,.6f},  R{.3f,.5f} } },
          R{.4f,.7f}, R{.15f,.3f}, R{0.f,.06f}, R{.3f,.5f}, { 3, 4 } },
        // ---- 2.1: lägen för de nya målen
        { "ISPROPP", {
            { { 16, 12 },     R{.20f,.35f}, { 2 },    MalIspropp, R{.8f,1.f}, R{.05f,.30f}, R{0.f,.2f},  R{.6f,.9f},  R{.15f,.35f}, R{.1f,.6f} },
            { { 16 },         R{.30f,.45f}, { 2 },    MalVolym,   R{.5f,.8f}, R{.05f,.20f}, R{0.f,.15f}, R{.5f,.7f},  R{.4f,.6f} },
            { { 7, 9 },       R{.30f,.45f}, { 4 },    MalPan,     R{.4f,.7f}, R{.10f,.30f}, R{-.1f,.1f}, R{.4f,.6f},  R{.4f,.6f} } },
          R{.3f,.6f}, R{.25f,.45f}, R{0.f,.1f}, R{.3f,.5f}, { 4, 5 }, R{0.f,.3f}, R{0.f,.3f}, R{.1f,.5f} },
        { "OMKAST", {
            { { 16 },         R{.25f,.45f}, { 2 },    MalOmkast,  R{.8f,1.f}, R{.05f,.30f}, R{0.f,.2f},  R{.7f,1.f},  R{.25f,.45f}, R{.3f,1.f} },
            { { 13, 11 },     R{.20f,.35f}, { 2 },    MalHoppa,   R{.6f,.9f}, R{.10f,.35f}, R{0.f,.2f},  R{.6f,.9f},  R{.2f,.4f},   R{0.f,.6f} },
            { { 16, 12 },     R{.30f,.50f}, { 2 },    MalPump,    R{.4f,.7f}, R{.05f,.20f}, R{0.f,.15f}, R{.6f,.9f},  R{.3f,.5f} } },
          R{.3f,.6f}, R{.3f,.5f}, R{0.f,.12f}, R{.3f,.5f}, { 4, 5 }, R{0.f,.3f}, R{0.f,.3f}, R{.1f,.3f} },
        { "RULLNING", {
            { { 16 },         R{.20f,.35f}, { 2, 4 }, MalVolym,   R{.8f,1.f}, R{.05f,.30f}, R{0.f,.15f}, R{.7f,1.f},  R{.15f,.3f},  R{.3f,.7f}, { 2, 3, 4 } },
            { { 13, 11 },     R{.20f,.35f}, { 2 },    MalIspropp, R{.5f,.8f}, R{.10f,.35f}, R{0.f,.2f},  R{.7f,1.f},  R{.15f,.35f}, R{0.f,.4f}, { 2, 3 } },
            { { 7, 5 },       R{.30f,.50f}, { 4 },    MalPan,     R{.5f,.8f}, R{.10f,.30f}, R{-.1f,.1f}, R{.5f,.8f},  R{.3f,.5f},   R{.3f,.7f}, { 1, 2 } } },
          R{.3f,.6f}, R{.3f,.55f}, R{0.f,.15f}, R{.3f,.5f}, { 4, 5, 6 }, R{0.f,.2f}, R{0.f,.4f}, R{.1f,.3f} },
        { "TRYCKFALL", {
            { { 16, 32 },     R{.10f,.25f}, { 2, 4 }, MalTryckfall, R{.7f,1.f}, R{.05f,.25f}, R{0.f,.15f}, R{.6f,.9f}, R{.4f,.8f},   R{.3f,1.f} },
            { { 16 },         R{.30f,.45f}, { 2 },    MalSub,       R{.5f,.9f}, R{.05f,.20f}, R{0.f,.15f}, R{.6f,.9f}, R{.3f,.5f},   R{.2f,.6f} },
            { { 9, 11 },      R{.25f,.40f}, { 2 },    MalVolym,     R{.4f,.7f}, R{.05f,.25f}, R{0.f,.2f},  R{.5f,.7f}, R{.4f,.6f} } },
          R{.3f,.6f}, R{.25f,.45f}, R{0.f,.08f}, R{.3f,.5f}, { 4 }, R{.1f,.4f}, R{0.f,.2f}, R{.2f,.5f} },
        { "KONDENS", {
            { { 16, 13 },     R{.25f,.40f}, { 2 },    MalKondens, R{.6f,1.f}, R{.10f,.35f}, R{0.f,.2f},  R{.6f,.9f},  R{.2f,.4f},   R{.1f,.9f} },
            { { 9, 7 },       R{.25f,.45f}, { 4, 2 }, MalFlashgas,R{.5f,.8f}, R{.10f,.35f}, R{-.1f,.2f}, R{.5f,.8f},  R{.3f,.6f},   R{.2f,.8f} },
            { { 16 },         R{.35f,.50f}, { 2 },    MalVolym,   R{.4f,.7f}, R{.05f,.20f}, R{0.f,.15f}, R{.4f,.6f},  R{.5f,.8f} } },
          R{.2f,.5f}, R{.2f,.4f}, R{0.f,.1f}, R{.4f,.7f}, { 3, 4 }, R{0.f,.2f}, R{.2f,.6f}, R{.2f,.4f} },
        { "FILTERBANA", {
            { { 16 },         R{.30f,.50f}, { 2 },    MalFilter,  R{.6f,1.f}, R{.10f,.35f}, R{0.f,.2f},  R{.5f,.8f},  R{.3f,.6f},   R{.1f,.5f} },
            { { 13, 11 },     R{.25f,.40f}, { 2 },    MalFilter,  R{.4f,.7f}, R{.10f,.40f}, R{-.1f,.2f}, R{.5f,.8f},  R{.3f,.6f},   R{.3f,.7f} },
            { { 7, 5 },       R{.30f,.50f}, { 4 },    MalEko,     R{.4f,.7f}, R{.10f,.30f}, R{-.1f,.1f}, R{.5f,.8f},  R{.3f,.5f} } },
          R{.3f,.6f}, R{.25f,.45f}, R{0.f,.08f}, R{.4f,.6f}, { 4, 5 }, R{0.f,.3f}, R{0.f,.4f}, R{.2f,.4f} },
        { "PUMPHUS", {
            { { 16 },         R{.25f,.25f}, { 2 },    MalPump,    R{.7f,1.f}, R{0.f,.10f},  R{0.f,.1f},  R{.8f,1.f},  R{.3f,.6f},   R{.2f,.6f} },
            { { 16, 12 },     R{.30f,.45f}, { 2 },    MalSmuts,   R{.4f,.7f}, R{.05f,.25f}, R{0.f,.2f},  R{.6f,.9f},  R{.2f,.45f},  R{.3f,.7f} },
            { { 13, 7 },      R{.25f,.40f}, { 2, 4 }, MalPan,     R{.4f,.7f}, R{.10f,.30f}, R{0.f,.2f},  R{.4f,.6f},  R{.4f,.6f} } },
          R{.3f,.6f}, R{.3f,.5f}, R{0.f,.08f}, R{.2f,.4f}, { 4 }, R{.2f,.5f}, R{0.f,.3f}, R{.2f,.4f} },
        { "KROSSVERK", {
            { { 16, 12 },     R{.35f,.55f}, { 2, 0 }, MalKross,   R{.6f,1.f}, R{.10f,.40f}, R{-.1f,.2f}, R{.7f,1.f},  R{.2f,.45f},  R{.2f,.9f} },
            { { 13, 11 },     R{.25f,.40f}, { 2 },    MalBaklanges,R{.5f,.8f},R{.10f,.35f}, R{0.f,.2f},  R{.6f,.9f},  R{.2f,.4f},   R{.2f,.7f} },
            { { 7, 9 },       R{.30f,.50f}, { 4 },    MalHalvfart,R{.4f,.7f}, R{.10f,.35f}, R{-.1f,.1f}, R{.6f,.9f},  R{.2f,.4f},   R{0.f,.6f} } },
          R{.2f,.5f}, R{.3f,.55f}, R{.1f,.35f}, R{.2f,.4f}, { 5, 6, 7 }, R{.1f,.4f}, R{0.f,.3f}, R{.1f,.4f} },
        // ---- 2.1 steg 3: lägen som använder ring D
        { "FYRA RINGAR", {
            { { 16 },         R{.30f,.45f}, { 2 },    MalVolym,   R{.8f,1.f}, R{.05f,.25f}, R{0.f,.15f}, R{.6f,.85f}, R{.25f,.45f} },
            { { 13, 11 },     R{.25f,.40f}, { 2 },    MalPan,     R{.5f,.8f}, R{.10f,.30f}, R{0.f,.2f},  R{.4f,.6f},  R{.4f,.6f} },
            { { 7, 9 },       R{.30f,.45f}, { 4 },    MalFilter,  R{.4f,.7f}, R{.10f,.35f}, R{-.1f,.1f}, R{.5f,.8f},  R{.3f,.5f},  R{.2f,.6f} },
            { { 5, 15 },      R{.20f,.40f}, { 2, 4 }, MalOmkast,  R{.5f,.8f}, R{.15f,.45f}, R{0.f,.2f},  R{.7f,1.f},  R{.2f,.4f},  R{.3f,.9f} } },
          R{.3f,.6f}, R{.3f,.5f}, R{0.f,.1f}, R{.3f,.5f}, { 4, 5 }, R{0.f,.3f}, R{0.f,.4f}, R{.2f,.4f} },
        { "ISKALL", {
            { { 16 },         R{.25f,.40f}, { 2 },    MalPump,    R{.6f,.9f}, R{0.f,.15f},  R{0.f,.1f},  R{.8f,1.f},  R{.3f,.5f},  R{.3f,.6f} },
            { { 12, 16 },     R{.20f,.35f}, { 2 },    MalIspropp, R{.6f,.9f}, R{.10f,.35f}, R{0.f,.2f},  R{.6f,.9f},  R{.15f,.35f}, R{0.f,.5f}, { 1, 2 } },
            { { 9, 11 },      R{.25f,.40f}, { 4 },    MalKondens, R{.5f,.8f}, R{.10f,.30f}, R{-.1f,.1f}, R{.5f,.8f},  R{.2f,.4f},  R{.2f,.8f} },
            { { 7, 13 },      R{.20f,.35f}, { 2 },    MalFlashgas,R{.4f,.7f}, R{.15f,.40f}, R{0.f,.2f},  R{.5f,.8f},  R{.3f,.5f},  R{.3f,.8f}, { 1 }, R{.7f,1.f}, R{0.f,.3f} } },
          R{.3f,.6f}, R{.25f,.45f}, R{0.f,.1f}, R{.3f,.5f}, { 3, 4 }, R{.1f,.3f}, R{.2f,.5f}, R{.3f,.6f} },
    };
    return m;
}

struct Fro
{
    uint32_t a, b; int n = 0;
    float f() { return hashF (a, b, (uint32_t) n++); }
    float in (Range r) { return r.lo + (r.hi - r.lo) * f(); }
    template <typename T> T pick (const std::vector<T>& v) { return v[(size_t) std::min ((int) v.size() - 1, (int) (f() * (float) v.size()))]; }
};

inline Settings fromMall (const Mall& m, uint32_t seed)
{
    Fro r { seed * 2654435761u + 17u, 0x5115A000u };
    Settings s;
    for (int i = 0; i < kNumRingar; ++i)
    {
        const auto& rm = m.r[i];
        auto& ring = s.ring[(size_t) i];
        if (rm.steg.empty()) continue;   // ringen finns inte i mallen (ring D i de äldre lägena): standard med DJUP 0
        ring.steg = r.pick (rm.steg);
        ring.slag = std::clamp ((int) std::lround ((float) ring.steg * r.in (rm.tathet)), 1, ring.steg - 1);
        ring.takt = r.pick (rm.takt);
        ring.mal = rm.mal;
        ring.vrid = std::floor (r.f() * (float) ring.steg) / (float) ring.steg;
        ring.djup = r.in (rm.djup);
        ring.slir = r.in (rm.slir) * (r.f() < 0.5f ? -1.f : 1.f);
        ring.drag = r.in (rm.drag);
        ring.kant = r.in (rm.kant);
        ring.svans = r.in (rm.svans);
    }
    s.grepp = r.in (m.grepp); s.accent = r.in (m.accent); s.stok = r.in (m.stok); s.eko = r.in (m.eko);
    s.accentSlag = r.pick (m.accentSlag);
    // 2.1: dras efter de gamla värdena, så att 2.0-lägena låter exakt som förut
    for (int i = 0; i < kNumRingar; ++i)
    {
        const auto& rm = m.r[i];
        auto& ring = s.ring[(size_t) i];
        if (rm.steg.empty()) continue;
        ring.farg = r.in (rm.farg); ring.rull = r.pick (rm.rull); ring.chans = r.in (rm.chans); ring.spok = r.in (rm.spok);
    }
    s.motor = r.in (m.motor); s.bredd = r.in (m.bredd); s.avfrost = r.in (m.avfrost);
    s.seed = 1 + (seed % 9999);
    return s;
}

inline const std::vector<std::string>& presetCats()
{
    static const std::vector<std::string> c = []
    {
        std::vector<std::string> v { "FABRIK" };
        for (const auto& m : mallar()) v.push_back (m.cat);
        return v;
    }();
    return c;
}

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p = []
    {
        std::vector<Preset> v;
        v.push_back ({ "FABRIK", "STANDARD", Settings() });
        uint32_t seed = 101;
        for (const auto& m : mallar())
            for (int u = 0; u < kNumUnderlag; ++u)
                v.push_back ({ m.cat, kUnderlag[u], fromMall (m, seed++) });
        return v;
    }();
    return p;
}

inline int findPreset (const std::string& cat, int underlag)
{
    const auto& all = presets();
    for (int i = 0; i < (int) all.size(); ++i)
        if (all[(size_t) i].cat == cat && all[(size_t) i].name == kUnderlag[underlag]) return i;
    return 0;
}

} // namespace lackaget
