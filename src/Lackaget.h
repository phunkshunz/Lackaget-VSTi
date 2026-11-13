#pragma once
// LÄCKAGET: ljudmotorn (bara C++17, inget JUCE, går att testa fristående).
//
// Ljudet går genom en kylkrets:
//   KOMPRESSOR (mättnad) -> EXPANSIONSVENTIL (svaj i tonhöjd + OLJERETUR-släp) -> FÖRÅNGARE (filter)
//   -> SIKTGLAS (bubblor) -> NÖDSTOPP (varvar ner / upp) -> HÖGTRYCKSPRESSOSTAT (limiter) -> MIX
//
// Allt styrs av en medvetet felinställd PI-regulator med dödtid. Börvärdet hoppar i takt
// (BÖRVÄRDE = 1/4 .. 1/32) och dödtiden är låst till samma steg, så pendlingen landar i groovet.
// Låtens egen nivå är "värmelast": mycket ljud in -> regulatorn tappar greppet.
//
// Viktigt: tyst in ger tyst ut. Allt brus i maskinen rör bara modulationen, aldrig ljudet direkt.

#include "Koldmedier.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lackaget {

inline constexpr float kPi = 3.14159265358979f;

// ------------------------------------------------------------------ helpers
struct Rng
{
    uint32_t s = 0x9e3779b9u;
    explicit Rng (uint32_t seed = 1) { reseed (seed); }
    void reseed (uint32_t seed) { s = seed * 2654435761u + 0x6d2b79f5u; if (s == 0) s = 1; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
    float bip() { return uni() * 2.f - 1.f; }
    float gauss() { return (uni() + uni() + uni() + uni() - 2.f) * 1.7320508f; }
};

inline float dbToGain (float db) { return std::pow (10.f, db / 20.f); }
inline float clampf (float x, float a, float b) { return std::min (b, std::max (a, x)); }

// numerically safe log(cosh(x)) for ADAA
inline double logCosh (double x) { const double a = std::fabs (x); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531; }

// tanh saturation. Only the non-linear part (tanh(x) - x) gets first-order antiderivative
// anti-aliasing, so a clean signal keeps all its top end (plain ADAA dulls everything above 10 kHz).
struct AdaaTanh
{
    double x1 = 0, f1 = 0;
    void reset() { x1 = 0; f1 = 0; }
    static double F (double x) { return logCosh (x) - 0.5 * x * x; }   // antiderivative of tanh(x) - x
    float process (float xf)
    {
        const double x = xf, f = F (x), d = x - x1;
        const double r = std::fabs (d) < 1.0e-5 ? std::tanh (0.5 * (x + x1)) - 0.5 * (x + x1) : (f - f1) / d;
        x1 = x; f1 = f;
        return (float) (x + r);
    }
};

struct DcBlock
{
    float x1 = 0, y1 = 0, r = 0.9995f;
    void prepare (double sr) { r = (float) std::exp (-2.0 * kPi * 8.0 / sr); }
    void reset() { x1 = y1 = 0; }
    float process (float x) { const float y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
};

// TPT state variable filter (Zavalishin), low-pass out
struct Svf
{
    float ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    float lp (float x, float g, float k)
    {
        const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1; ic2 = 2.f * v2 - ic2;
        return v2;
    }
};

// circular delay with 4-point Hermite read
struct Delay
{
    std::vector<float> buf; int mask = 0, w = 0;
    void prepare (int minLen) { int n = 1; while (n < minLen + 4) n <<= 1; buf.assign ((size_t) n, 0.f); mask = n - 1; w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.f); w = 0; }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    // d = delay in samples (>= 1), measured back from the newest sample
    float read (double d) const
    {
        const double pos = (double) w - 1.0 - d;
        const double fl = std::floor (pos); const float t = (float) (pos - fl);
        const int i = (int) fl;
        const float y0 = buf[(size_t) ((i - 1) & mask)], y1 = buf[(size_t) (i & mask)],
                    y2 = buf[(size_t) ((i + 1) & mask)], y3 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
};

// ------------------------------------------------------------------ settings
enum class Rate { Fjardedel, Attondel, Sextondel, Trettiotvaondel, AttondelTriol, SextondelTriol, PunkteradAttondel, Halv };
inline constexpr float kRateBeats[] = { 1.f, 0.5f, 0.25f, 0.125f, 1.f / 3.f, 1.f / 6.f, 0.75f, 2.f };
inline constexpr const char* kRateName[] = { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T", "1/8.", "1/2" };
inline constexpr int kNumRates = 8;

struct Settings
{
    int   medium      = 0;      // index i kMedier
    int   borvarde    = 1;      // Rate
    float hunting     = 0.40f;  // EXPANSIONSVENTIL HUNTING: hur mycket regulatorn överkompenserar
    float behorighet  = 0.20f;  // BEHÖRIGHET: 0 kat 1-tekniker .. 1 lärling fredag 15:30
    float last        = 0.40f;  // VÄRMELAST: hur mycket låten stör regulatorn
    float ventil      = 0.30f;  // svaj i tonhöjd (djup)
    float forangare   = 0.35f;  // hur mycket filtret följer ventilen
    float ton         = 0.80f;  // filtrets grundläge (0 = 120 Hz .. 1 = 20 kHz)
    float resonans    = 0.30f;
    float kompressor  = 0.30f;  // mättnad
    float siktglas    = 0.10f;  // bubblor
    float oljeretur   = 0.10f;  // släp: off-beat-16-delar kommer sent + modulationen kletar
    float spridning   = 0.40f;  // vänster och höger förångare pendlar olika
    float pressostat  = -0.5f;  // tak i dBFS
    float mix         = 1.00f;
    float ut          = 0.00f;  // dB
    float stopptid    = 0.70f;  // sekunder
    float starttid    = 0.90f;  // sekunder
    // ---- 1.1: levande stök (allt 0 = exakt som 1.0)
    float liv         = 0.0f;   // LIV: rattarna vandrar själva inom ramar, nytt läge varje takt, loopar över 8 takter
    float storning    = 0.0f;   // STÖRNING: korta haverier i takt (ventilhack, isbildning, flashgas, hicka)
    float svans       = 0.0f;   // SVANS: mörkt pingpong-eko som störningarna stänker in i
    uint32_t seed     = 1;
};

enum Larm : uint32_t
{
    LarmHogtryck   = 1u << 0,   // A1
    LarmLagtryck   = 1u << 1,   // A2
    LarmPressostat = 1u << 2,   // A3
    LarmFlashgas   = 1u << 3,   // A12
    LarmPendling   = 1u << 4,   // A17
    LarmBrand      = 1u << 5,   // A30
    LarmNodstopp   = 1u << 6,   // A99
};

// ------------------------------------------------------------------ the regulator ("anläggningen")
// First-order plant with dead time, controlled by a mis-tuned PI loop. Runs at control rate.
struct Anlaggning
{
    Rng rng { 7 };
    std::vector<float> deadBuf; int deadW = 0;
    float y = 0, ySens = 0, integ = 0, u = 0, r = 0, ePrev = 0;
    float spike = 0, peakErr = 0;

    void prepare (int maxDeadTicks) { deadBuf.assign ((size_t) std::max (8, maxDeadTicks + 2), 0.f); reset(); }
    void reset() { std::fill (deadBuf.begin(), deadBuf.end(), 0.f); deadW = 0; y = ySens = integ = u = r = ePrev = spike = peakErr = 0; }

    // dt seconds; tau, theta seconds; returns nothing, read y/u/err afterwards
    void tick (float dt, float target, float tau, float theta, const Koldmedium& m,
               float hunting, float beh, float load)
    {
        r = target;
        // dead time: the valve change reaches the sensor late
        const int n = (int) deadBuf.size();
        const int dTicks = std::clamp ((int) std::lround (theta / dt), 1, n - 1);
        deadBuf[(size_t) deadW] = u; deadW = (deadW + 1) % n;
        const float uLate = deadBuf[(size_t) ((deadW - 1 - dTicks + 2 * n) % n)];

        // plant: tau dy/dt = K*u + load - y   (+ spikes from flammable media)
        const float K = m.forstarkning;
        y += dt / tau * (K * uLate + load - y);
        y += spike; spike *= 0.f;
        y = clampf (y, -6.f, 6.f);

        // sensor lies: lag + noise (more for a sloppy technician)
        const float sTau = 0.004f + 0.05f * beh;
        ySens += (1.f - std::exp (-dt / sTau)) * (y - ySens);
        const float meas = ySens + m.brus * (0.15f + 1.2f * beh) * rng.gauss() * 0.25f;

        // SIMC PI tuning for FOPDT, then deliberately over-gained
        const float thetaEff = std::max (theta, dt);
        const float Kc = tau / (K * 2.f * thetaEff);
        const float tauI = std::min (tau, 8.f * thetaEff);
        const float g = 1.f + hunting * 1.9f * (1.5f - m.dampning) + beh * 1.6f * (1.2f - m.dampning);
        const float e = r - meas;
        integ += e * dt / tauI;
        if (beh < 0.5f) integ = clampf (integ, -2.f, 2.f);                 // a real technician has anti-windup
        else            integ = clampf (integ * (1.f - 0.05f * dt), -5.f, 5.f);   // the apprentice doesn't
        u = clampf (Kc * g * (e + integ), -2.5f, 2.5f);
        peakErr = std::max (std::fabs (e), peakErr * (1.f - dt * 2.f));
        ePrev = e;
    }
};

// ------------------------------------------------------------------ the machine
class Lackaget
{
public:
    static constexpr int kCtl = 16;               // control-rate divider
    static constexpr float kBaseMs = 8.f;         // fixed latency of the valve delay
    static constexpr float kWobbleMs = 5.f;       // max pitch-wobble excursion
    static constexpr float kDragMs = 28.f;        // max OLJERETUR drag
    static constexpr float kLookMs = 1.5f;        // PRESSOSTAT look-ahead (part of the fixed latency)

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate;
        const int maxDelay = (int) std::ceil ((kBaseMs + kWobbleMs + kDragMs + 4.f) * 0.001 * sr);
        for (auto& d : dly) d.prepare (maxDelay + (int) std::ceil (4.5 * sr));   // room for the full stop + restart lag
        for (auto& c : comb) c.prepare ((int) std::ceil (0.02 * sr));
        const float dt = kCtl / (float) sr;
        for (auto& a : plant) a.prepare ((int) std::ceil (2.0 / dt));
        for (auto& d : dc) d.prepare (sr);
        for (auto& d : look) d.prepare (lookSamples() + 4);
        lookPeak.assign ((size_t) lookSamples() + 1, 0.f);
        tailMax = (int) std::ceil (2.6 * sr);
        for (auto& t : tail) t.prepare (tailMax + 8);
        tLpA = 1.f - std::exp (-2.f * kPi * 3200.f / (float) sr);
        tHpA = 1.f - std::exp (-2.f * kPi * 200.f / (float) sr);
        reset();
    }

    void reset()
    {
        for (auto& d : dly) d.reset();
        for (auto& c : comb) c.reset();
        for (auto& a : plant) a.reset();
        for (auto& f : filt) f.reset();
        for (auto& s : sat) s.reset();
        for (auto& d : dc) d.reset();
        for (auto& d : look) d.reset();
        std::fill (lookPeak.begin(), lookPeak.end(), 0.f); lookW = 0;
        velL = velR = wob1L = wob1R = wobL = wobR = 0; uSm1L = uSm1R = uSmL = uSmR = 0; logFcL = logFcR = -1.f;
        dragA = dragB = 0; dragX = 0; dragFading = false;
        bubW = 0; bubLpL = bubLpR = 0; bubPhase = 0;
        agc = -1.f; inMs = satMs = 0;   // -1: set to 1/drive on the first sample (no loud first hit) gIn = gOut = 0; guard = 1.f; limGain = 1.f;
        plant[0].rng.reseed (cfg.seed * 3 + 1); plant[1].rng.reseed (cfg.seed * 7 + 5); rng.reseed (cfg.seed);
        envFast = envSlow = 0; gapEnv = gapRef = 0; ctlCount = 0; ppqFree = 0;
        modL = modR = modLp = modRp = 0; uL = uR = 0; dragNow = 0;
        gPrev = { 0, 0 }; gNow = { 0, 0 };
        bubbleLeft = 0; holdL = holdR = 0; holdCount = 0;
        speed = 1; lag = 0; stopState = Kor; xfade = 0; stopTimer = 0;
        limEnv = 0; grDb = 0; larm = 0; firstCtl = true;
        stepIdx = -1;
        for (auto& t : tail) t.reset();
        tLp[0] = tLp[1] = tHp[0] = tHp[1] = 0; tailE = 0;
        evS16 = -999999; evLeft = 0; evLen = 1; evType = 0; evWNow = 0; hickLag = 0; hickX = 0;
        livBar = -999999; for (auto& o : livNow) o = 0.f; for (auto& o : livTgt) o = 0.f;
    }

    void setSettings (const Settings& s)
    {
        if (s.seed != cfg.seed) { plant[0].rng.reseed (s.seed * 3 + 1); plant[1].rng.reseed (s.seed * 7 + 5); rng.reseed (s.seed); }
        cfg = s;
        cfg.medium = std::clamp (cfg.medium, 0, kNumMedier - 1);
        cfg.borvarde = std::clamp (cfg.borvarde, 0, kNumRates - 1);
    }
    const Settings& settings() const { return cfg; }

    // host tempo/position for the next block. playing=false -> free running at bpm
    void setTransport (double bpm, double ppqAtBlockStart, bool hostPlaying)
    {
        tempo = std::clamp (bpm, 30.0, 300.0);
        if (hostPlaying) { ppq = ppqAtBlockStart; usingHost = true; }
        else             { ppq = ppqFree; usingHost = false; }
    }

    // NÖDSTOPP: true = varva ner och stanna, false = starta igen
    void nodstopp (bool on)
    {
        // start each move from the current motor speed, so a stop during a restart (or the reverse) never jumps
        if (on && (stopState == Kor || stopState == Startar || stopState == Kopplar))
        { if (stopState == Kopplar) { lag = 0.f; xfade = 0.f; } stopState = Stannar; stopTimer = 0; speed0 = speed; }
        if (! on && (stopState == Stannar || stopState == Stilla)) { stopState = Startar; stopTimer = 0; speed0 = speed; }
    }
    bool nodstoppAktiv() const { return stopState == Stannar || stopState == Stilla; }

    int latencySamples() const { return baseSamples() + lookSamples(); }
    int baseSamples() const { return (int) std::lround (kBaseMs * 0.001 * sr); }
    int lookSamples() const { return std::max (1, (int) std::lround (kLookMs * 0.001 * sr)); }

    // stereo in place
    void process (float* L, float* R, int n)
    {
        // LIV: rattarna vandrar inom ramar. Användarens värden sparas och läggs tillbaka efter blocket.
        const Settings user = cfg;
        updateLiv (n);
        struct Restore { Settings& c; const Settings& u; ~Restore() { c = u; } } restore { cfg, user };
        const Koldmedium& m = kMedier[cfg.medium];
        const float stepBeats = kRateBeats[cfg.borvarde];
        const double ppqPerSample = tempo / 60.0 / sr;
        const float beatSec = (float) (60.0 / tempo);
        const float dtCtl = kCtl / (float) sr;
        const float wet = clampf (cfg.mix, 0.f, 1.f);
        const float outGain = dbToGain (cfg.ut);
        const float ceil = dbToGain (std::min (cfg.pressostat, 0.f));
        const float drive = 1.f + 9.f * cfg.kompressor * (0.4f + 0.6f * m.tryck);
        // KOMPRESSOR is level-neutral: an automatic make-up gain follows the real loudness (never a +10 dB jump)
        const float msA = 1.f - std::exp (-1.f / (0.30f * (float) sr));
        const float agcA = 1.f - std::exp (-1.f / (0.15f * (float) sr));
        // SÄKERHETSVENTIL: the wet signal may never be more than +2 dB louder than what came in
        const float gdA = 1.f - std::exp (-1.f / (0.20f * (float) sr));
        const float guardDown = 1.f - std::exp (-1.f / (0.025f * (float) sr)), guardUp = 1.f - std::exp (-1.f / (0.6f * (float) sr));
        // EXPANSIONSVENTIL: the pitch can only move this fast (max deviation per sample = max pitch change)
        const float wobA = 1.f - std::exp (-2.f * kPi * 7.f / (float) sr);
        const float maxDev = 0.0015f + 0.034f * cfg.ventil;          // 0.15 % .. 3.5 % (about 60 cents)
        const float velA = 1.f - std::exp (-2.f * kPi * 6.f / (float) sr);
        // FÖRÅNGARE: smooth valve, and the cutoff may sweep at most this many octaves per second
        const float uA = 1.f - std::exp (-2.f * kPi * 18.f * dtCtl);
        const float maxOct = 22.f * dtCtl;
        const float lookN = (float) lookSamples();
        const float limAtt = 1.f - std::exp (-3.f / lookN), limRel2 = 1.f - std::exp (-1.f / (0.12f * (float) sr));
        const float bubA = 1.f - std::exp (-2.f * kPi * 1800.f / (float) sr);
        const float asym = 0.25f * cfg.kompressor * m.tryck;
        // TON 1 = fully open whatever the medium; lower down, icy media sit brighter and dark ones darker
        const float tonEff = clampf (cfg.ton + (m.ljus - 0.5f) * 0.3f * (1.f - cfg.ton), 0.f, 1.f);
        const float baseCut = 120.f * std::pow (22000.f / 120.f, tonEff);
        const float kRes = 1.414f - 1.32f * clampf (cfg.resonans, 0.f, 1.f);   // 1/Q, Butterworth at 0
        const float resComp = std::pow (kRes / 1.414f, 0.35f);   // high resonance is turned down so it can't whistle out
        const float wobble = cfg.ventil * kWobbleMs * 0.001f * (float) sr * clampf (std::sqrt (m.troghet / 0.3f), 0.6f, 1.5f);   // slow plants swing wider
        const float base = kBaseMs * 0.001f * (float) sr;
        const float dragMax = cfg.oljeretur * kDragMs * 0.001f * (float) sr;
        const float smear = 1.f - std::exp (-dtCtl / (0.004f + cfg.oljeretur * 0.15f * beatSec));
        const float envA = 1.f - std::exp (-1.f / (0.0015f * (float) sr)), envR = 1.f - std::exp (-1.f / (0.060f * (float) sr));
        const float envS = 1.f - std::exp (-1.f / (0.400f * (float) sr));
        gapDecay = std::exp (-1.f / (0.012f * (float) sr)); gapRefDecay = std::exp (-1.f / (0.5f * (float) sr));
        uint32_t larmNow = 0;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            const float mono = 0.5f * (std::fabs (inL) + std::fabs (inR));
            envFast += (mono > envFast ? envA : envR) * (mono - envFast);
            envSlow += envS * (envFast - envSlow);

            // ---------------- control rate: the regulator
            if (ctlCount == 0)
            {
                const double beat = ppq;
                const long step = (long) std::floor (beat / stepBeats);
                const float stepPhase = (float) (beat / stepBeats - (double) step);
                if (step != stepIdx) { stepIdx = step; onStep (m); }
                static constexpr float pat[8] = { 1.f, -1.f, 0.55f, -1.f, 1.f, -0.45f, 0.3f, -1.f };
                float target = pat[(size_t) (((step % 8) + 8) % 8)];
                target += m.glid * 0.8f * std::sin (2.f * kPi * (float) (beat / 32.0));    // glide over 8 bars
                const float tau = std::max (0.004f, m.troghet * beatSec);
                const float theta = m.dodtid * 0.5f * stepBeats * beatSec * (1.f + cfg.behorighet * 0.6f * rng.bip());
                const float loadDb = 20.f * std::log10 (envSlow + 1.0e-6f);
                const float load = cfg.last * clampf ((loadDb + 40.f) / 34.f, 0.f, 1.4f) * 1.6f;

                plant[0].tick (dtCtl, target, tau, theta, m, cfg.hunting, cfg.behorighet, load);
                plant[1].tick (dtCtl, target, tau * 1.13f, theta * 0.92f, m, cfg.hunting, cfg.behorighet, load * 0.9f);

                // OLJERETUR: the modulation smears
                const float a = firstCtl ? 1.f : smear;
                modL += a * (plant[0].y - modL);
                const float rOwn = plant[1].y;
                modR += a * (modL + cfg.spridning * (rOwn - modL) - modR);
                uL += a * (std::tanh (plant[0].u / 1.5f) - uL);
                uR += a * (std::tanh ((plant[0].u + cfg.spridning * (plant[1].u - plant[0].u)) / 1.5f) - uR);
                firstCtl = false;

                // filter coefficients for this tick (interpolated per sample)
                gPrev = gNow; openPrev = openNow;
                uSm1L += uA * (uL - uSm1L); uSmL += uA * (uSm1L - uSmL);
                uSm1R += uA * (uR - uSm1R); uSmR += uA * (uSm1R - uSmR);
                for (int c = 0; c < 2; ++c)
                {
                    const float uu = c == 0 ? uSmL : uSmR;
                    float lf = std::log2 (baseCut) + cfg.forangare * 3.f * uu;
                    if (stopState != Kor) lf += std::log2 (0.15f + 0.85f * speed * speed);   // the evaporator goes dark when the motor dies
                    if (evType == 1 && evLeft > 0) lf -= 3.2f * evDepth * evWNow;              // ISBILDNING: förångaren fryser igen en stund
                    float& st = c == 0 ? logFcL : logFcR;
                    st = st < 0.f ? lf : st + clampf (lf - st, -maxOct, maxOct);
                    const float fc = clampf (std::exp2 (st), 30.f, 0.45f * (float) sr);
                    gNow[(size_t) c] = std::tan (kPi * fc / (float) sr);
                    openNow[(size_t) c] = clampf ((fc - 13000.f) / 7000.f, 0.f, 1.f);   // near the top: fade the filter out
                }
                if (gPrev[0] <= 0.f) gPrev = gNow;

                // OLJERETUR drag: offbeat 16ths land late. Only moves freely in the gaps.
                const double sixteenth = beat * 4.0;
                const long s16 = (long) std::floor (sixteenth);
                const float ph16 = (float) (sixteenth - (double) s16);
                const long upcoming = ph16 > 0.35f ? s16 + 1 : s16;
                const bool off = (upcoming & 1) != 0;
                dragTarget = off ? dragMax * (1.f + 0.35f * cfg.behorighet * rng.bip()) : 0.f;

                // STÖRNING: på varje ny sextondel kan ett kort haveri starta. Bestäms av serienumret och var i
                // loopen vi är, så samma takt låter likadant varje varv (loopar över 4 takter, nytt var 16:e takt).
                if (s16 != evS16)
                {
                    evS16 = s16;
                    if (cfg.storning > 0.001f && evLeft <= 0)
                    {
                        const long bar = (long) std::floor (beat / 4.0);
                        const long key = ((bar % 4) + 4) % 4 + 4 * (long) std::floor ((double) bar / 16.0);
                        const int pos = (int) (((s16 % 16) + 16) % 16);
                        Rng er ((uint32_t) (cfg.seed * 977u + (uint32_t) (key * 131 + pos) * 2654435761u));
                        er.next();
                        const float p = 0.03f + 0.22f * cfg.storning * cfg.storning;
                        if (er.uni() < p * (pos % 4 == 0 ? 0.6f : 1.0f))   // helst mellan slagen, så kicken får stå
                        {
                            static constexpr float lens[3] = { 1.f, 2.f, 4.f };
                            const float l16 = lens[std::min (2, (int) (er.uni() * 3.f))];
                            evType = std::min (3, (int) (er.uni() * 4.f));
                            evLen = evLeft = std::max (64, (int) (l16 * 0.25f * beatSec * (float) sr));
                            evDepth = (0.45f + 0.55f * er.uni()) * (0.4f + 0.6f * cfg.storning);
                            evSign = er.uni() < 0.5f ? -1.f : 1.f;
                            if (evType == 2) { bubbleLen = bubbleLeft = std::max (64, std::min (evLen, (int) (0.06f * (float) sr)));
                                               bubbleDepth = 0.25f + 0.5f * evDepth; larmNow |= LarmFlashgas; }
                        }
                    }
                }

                // flammable media: rare pressure spikes on loud onsets
                if (m.brand > 0.f && envFast > 2.5f * envSlow + 0.02f && rng.uni() < m.brand * 0.02f * (0.3f + cfg.last))
                { const float sp = m.brand * 1.6f * rng.bip(); plant[0].spike = sp; plant[1].spike = sp * 0.8f; larmNow |= LarmBrand; }

                // alarms
                // the plant's own alarms: pressure outside the setpoint band, and overshoot past the setpoint
                if (plant[0].y > 1.8f)  larmNow |= LarmHogtryck;
                if (plant[0].y < -1.8f) larmNow |= LarmLagtryck;
                if ((plant[0].y - plant[0].r) * (plant[0].r >= 0.f ? 1.f : -1.f) > 0.55f) larmNow |= LarmPendling;
                (void) stepPhase;
            }
            if (++ctlCount >= kCtl) ctlCount = 0;
            const float ci = (float) ctlCount / (float) kCtl;

            // störningens fönster: mjukt upp och ner, inga klick
            float evW = 0.f;
            if (evLeft > 0)
            {
                const float t = 1.f - (float) evLeft / (float) evLen;
                evW = std::sin (kPi * t);
                --evLeft;
            }
            evWNow = evW;

            // ---------------- KOMPRESSOR
            const float dPress = 1.f + 0.25f * std::tanh (std::fabs (plant[0].r - plant[0].y)) * cfg.kompressor;
            float sL = inL, sR = inR;
            inMs += msA * (0.5f * (inL * inL + inR * inR) - inMs);
            if (agc < 0.f) agc = 1.f / drive;
            if (cfg.kompressor > 0.001f)
            {
                // symmetric tanh + a square term for warmth (even harmonics). Zero in = zero out.
                const float tl = sat[0].process (inL * drive * dPress), tr = sat[1].process (inR * drive * dPress);
                const float rawL = dc[0].process (tl + asym * tl * tl), rawR = dc[1].process (tr + asym * tr * tr);
                satMs += msA * (0.5f * (rawL * rawL + rawR * rawR) - satMs);
                if (inMs > 1.0e-10f && satMs > 1.0e-12f)
                    agc += agcA * (clampf (std::sqrt (inMs / satMs), 0.05f, 2.f) - agc);
                sL = rawL * agc; sR = rawR * agc;
            }
            else { agc = 1.f / drive; satMs = inMs * drive * drive; }

            // ---------------- EXPANSIONSVENTIL + OLJERETUR + NÖDSTOPP (one varispeed delay)
            gapEnv = std::max (mono, gapEnv * gapDecay);
            gapRef = std::max (gapEnv, gapRef * gapRefDecay);
            // OLJERETUR: the timing jumps with a 5 ms crossfade between two read heads, started once the hit has rung out
            if (! dragFading && std::fabs (dragTarget - dragA) > 0.5f && (gapEnv < 0.001f || gapEnv < 0.3f * gapRef))
            { dragB = dragTarget; dragX = 0.f; dragFading = true; }
            // EXPANSIONSVENTIL: smoothed twice, then speed-limited, so the pitch can never jump
            {
                float tL = wobble * std::tanh (modL * 0.6f), tR = wobble * std::tanh (modR * 0.6f);
                if (evType == 0 && evW > 0.f)   // VENTILHACK: tonhöjden dyker eller lyfter en stund
                { const float e = evSign * evDepth * evW * kWobbleMs * 0.001f * (float) sr * 0.9f; tL += e; tR += e * 0.85f; }
                wob1L += wobA * (tL - wob1L); wob1R += wobA * (tR - wob1R);
                // the speed itself is soft-limited and smoothed, so the pitch glides instead of flipping
                const float vdL = wobA * (wob1L - wobL) * 4.f, vdR = wobA * (wob1R - wobR) * 4.f;
                velL += velA * (maxDev * std::tanh (vdL / maxDev) - velL);
                velR += velA * (maxDev * std::tanh (vdR / maxDev) - velR);
                wobL += velL; wobR += velR;
            }
            dly[0].push (sL); dly[1].push (sR);
            advanceStop();
            // HICKA: motorn tappar varv en kort stund (bandet bromsar och tar sig), sedan tonas den tillbaka till realtid
            if (evType == 3 && evW > 0.f) hickLag += 0.55f * evDepth * evW;
            else if (hickLag > 0.f && hickX <= 0.f) hickX = 1.f;
            const float dl = base + wobL + dragA + lag + hickLag;
            const float dr = base + wobR + dragA + lag + hickLag;
            float vL = dly[0].read (std::max (1.f, dl)), vR = dly[1].read (std::max (1.f, dr));
            if (dragFading)
            {
                dragX += 1.f / (0.005f * (float) sr);
                const float t = std::min (dragX, 1.f);
                const float bL = dly[0].read (std::max (1.f, dl - dragA + dragB)), bR = dly[1].read (std::max (1.f, dr - dragA + dragB));
                vL += t * (bL - vL); vR += t * (bR - vR);
                if (dragX >= 1.f) { dragA = dragB; dragFading = false; }
            }
            if (hickX > 0.f)
            {
                hickX -= 1.f / (0.025f * (float) sr);
                const float t = 1.f - std::max (0.f, hickX);
                const float liveL = dly[0].read (std::max (1.f, dl - hickLag)), liveR = dly[1].read (std::max (1.f, dr - hickLag));
                vL = vL * std::cos (t * 0.5f * kPi) + liveL * std::sin (t * 0.5f * kPi);
                vR = vR * std::cos (t * 0.5f * kPi) + liveR * std::sin (t * 0.5f * kPi);
                if (hickX <= 0.f) { hickLag = 0.f; hickX = 0.f; }
            }
            if (xfade > 0.f)   // restart: crossfade from the lagging head back to real time
            {
                const float liveL = dly[0].read (std::max (1.f, dl - lag)), liveR = dly[1].read (std::max (1.f, dr - lag));
                const float t = 1.f - xfade;
                vL = vL * std::cos (t * 0.5f * kPi) + liveL * std::sin (t * 0.5f * kPi);
                vR = vR * std::cos (t * 0.5f * kPi) + liveR * std::sin (t * 0.5f * kPi);
            }

            // ---------------- FÖRÅNGARE
            const float gl = gPrev[0] + (gNow[0] - gPrev[0]) * ci, gr = gPrev[1] + (gNow[1] - gPrev[1]) * ci;
            float fL = filt[0].lp (vL, gl, kRes), fR = filt[1].lp (vR, gr, kRes);
            const float opL = openPrev[0] + (openNow[0] - openPrev[0]) * ci, opR = openPrev[1] + (openNow[1] - openPrev[1]) * ci;
            fL *= resComp; fR *= resComp;
            fL += opL * (vL - fL); fR += opR * (vR - fR);
            if (cfg.ton >= 0.999f && cfg.forangare < 0.001f && stopState == Kor) { fL = vL; fR = vR; }   // fully open: bypass

            // ---------------- metallic comb while the compressor seizes
            if (stopState != Kor)
            {
                const float amt = 1.f - speed;
                const float cd = (float) sr * (0.0021f + 0.0045f * speed);
                const float cL = comb[0].read (cd), cR = comb[1].read (cd * 1.07f);
                comb[0].push (fL + 0.86f * cL); comb[1].push (fR + 0.86f * cR);
                fL += amt * 0.45f * cL; fR += amt * 0.45f * cR;
                const float duck = std::sqrt (std::max (speed, 0.f));
                fL *= duck; fR *= duck;
            }

            // ---------------- SIKTGLAS: bubbles (flash gas) crush and choke the signal for a moment
            if (bubbleLeft <= 0 && cfg.siktglas > 0.001f)
            {
                const float flash = std::max (0.f, plant[0].y - plant[0].r) * 0.5f + std::max (0.f, -plant[0].u) * 0.15f;
                const float pPerMs = cfg.siktglas * (0.02f + 0.6f * m.bubblor + 0.5f * flash) * (0.3f + 3.f * envFast);
                if (rng.uni() < pPerMs * 1000.f / (float) sr)
                {
                    bubbleLen = bubbleLeft = (int) ((0.010f + 0.030f * rng.uni()) * (float) sr);
                    bubbleDepth = 0.15f + 0.55f * cfg.siktglas * rng.uni();
                    larmNow |= LarmFlashgas;
                }
            }
            {
                float w = 0.f;
                if (bubbleLeft > 0)
                {
                    const float t = 1.f - (float) bubbleLeft / (float) bubbleLen;
                    w = 0.5f - 0.5f * std::cos (2.f * kPi * t);          // smooth window: no clicks
                    --bubbleLeft;
                }
                // the bubble darkens and chokes the sound for a moment, like gas passing the sight glass
                const float a = 1.f + w * (bubA - 1.f);
                bubLpL += a * (fL - bubLpL); bubLpR += a * (fR - bubLpR);
                const float choke = 1.f - bubbleDepth * w;
                fL = bubLpL * choke; fR = bubLpR * choke;
            }

            // ---------------- SVANS: mörkt pingpong-eko (punkterad åttondel). Störningarna stänker in extra.
            if (cfg.svans > 0.001f || tailE > 1.0e-7f)
            {
                const float sv = clampf (cfg.svans, 0.f, 1.f);
                const float D = std::min ((float) (tailMax - 8), 0.75f * beatSec * (float) sr);
                const float dL = tail[0].read (D), dR = tail[1].read (D);
                const float send = sv * (0.35f + 0.65f * evW);
                const float fb = 0.25f + 0.5f * sv;
                tLp[0] += tLpA * (dR - tLp[0]); tHp[0] += tHpA * (tLp[0] - tHp[0]);
                tLp[1] += tLpA * (dL - tLp[1]); tHp[1] += tHpA * (tLp[1] - tHp[1]);
                tail[0].push (fL * send + fb * std::tanh (tLp[0] - tHp[0]));
                tail[1].push (fR * send + fb * std::tanh (tLp[1] - tHp[1]));
                fL += 0.8f * sv * dL; fR += 0.8f * sv * dR;
                tailE = tailE * 0.9995f + std::fabs (dL) + std::fabs (dR) + std::fabs (fL * send);
            }

            // ---------------- SÄKERHETSVENTIL: never more than +2 dB over the input loudness
            gIn  += gdA * (0.5f * (inL * inL + inR * inR) - gIn);
            gOut += gdA * (0.5f * (fL * fL + fR * fR) - gOut);
            {
                const float lim = 1.585f * gIn + 1.0e-12f;             // +2 dB in power
                const float target = gOut > lim ? std::sqrt (lim / gOut) : 1.f;
                guard += (target < guard ? guardDown : guardUp) * (target - guard);
            }
            float oL = fL * guard * outGain, oR = fR * guard * outGain;

            // ---------------- HÖGTRYCKSPRESSOSTAT: look-ahead peak limiter, then a soft safety clip
            look[0].push (oL); look[1].push (oR);
            lookPeak[(size_t) lookW] = std::max (std::fabs (oL), std::fabs (oR));
            lookW = (lookW + 1) % (int) lookPeak.size();
            float pk = 0.f; for (float v : lookPeak) pk = std::max (pk, v);
            const float target = pk > ceil ? ceil / pk : 1.f;
            limGain += (target < limGain ? limAtt : limRel2) * (target - limGain);
            oL = look[0].read (lookN) * limGain; oR = look[1].read (lookN) * limGain;
            if (limGain < 0.5f) larmNow |= LarmPressostat;
            grDb = std::max (grDb * 0.9995f, -20.f * std::log10 (std::max (limGain, 1.0e-4f)));
            auto softClip = [ceil] (float x) { const float a = std::fabs (x), k = 0.9f * ceil;
                return a <= k ? x : std::copysign (k + (ceil - k) * std::tanh ((a - k) / (ceil - k)), x); };
            oL = softClip (oL); oR = softClip (oR);

            // dry is delayed by the same fixed latency so MIX does not comb
            dly[2].push (inL); dly[3].push (inR);
            const float dryL = dly[2].read (base + lookN), dryR = dly[3].read (base + lookN);
            L[i] = dryL + wet * (oL - dryL);
            R[i] = dryR + wet * (oR - dryR);

            ppq += ppqPerSample;
        }
        if (! usingHost) ppqFree = ppq;
        if (stopState != Kor) larmNow |= LarmNodstopp;
        larm = larmNow;
    }

    // for the panel
    uint32_t larmBits() const { return larm; }
    float tryckL() const { return modL; }                 // "trycket" (process value)
    float tryckR() const { return modR; }
    float borvardeNu() const { return plant[0].r; }
    float ventilLage() const { return uL; }
    float motorVarv() const { return speed; }
    float gainReductionDb() const { return grDb; }
    int storningNu() const { return evLeft > 0 ? evType : -1; }   // för panelen: vilket haveri som pågår
    float livVarde (int i) const { return livNow[(size_t) std::clamp (i, 0, kLiv - 1)]; }

private:
    enum StopState { Kor, Stannar, Stilla, Startar, Kopplar };

    void onStep (const Koldmedium& m)
    {
        (void) m;
    }

    // LIV: sex rattar vandrar. Nytt mål varje takt, samma mål på samma plats i en 8-takters loop
    // (som byts var 32:a takt). Målen glider fram under ungefär ett taktslag, så det andas i stället för att hoppa.
    static constexpr int kLiv = 6;   // hunting, ventil, förångare, ton, siktglas, oljeretur
    void updateLiv (int n)
    {
        if (cfg.liv <= 0.001f && livNow[0] == 0.f && livNow[1] == 0.f && livNow[2] == 0.f && livNow[3] == 0.f && livNow[4] == 0.f && livNow[5] == 0.f) return;
        const long bar = (long) std::floor (ppq / 4.0);
        if (bar != livBar)
        {
            livBar = bar;
            const long key = ((bar % 8) + 8) % 8 + 8 * (long) std::floor ((double) bar / 32.0);
            Rng lr ((uint32_t) (cfg.seed * 7349u + (uint32_t) key * 2246822519u + 99u));
            lr.next();
            static constexpr float span[kLiv] = { 0.35f, 0.30f, 0.35f, 0.18f, 0.12f, 0.15f };
            for (int i = 0; i < kLiv; ++i) livTgt[(size_t) i] = cfg.liv * span[i] * lr.bip();
        }
        const float a = 1.f - std::exp (-(float) n / (float) (60.0 / tempo * sr));
        for (int i = 0; i < kLiv; ++i)
        {
            float& v = livNow[(size_t) i];
            v += a * ((cfg.liv > 0.001f ? livTgt[(size_t) i] : 0.f) - v);
            if (cfg.liv <= 0.001f && std::fabs (v) < 1.0e-5f) v = 0.f;
        }
        cfg.hunting   = clampf (cfg.hunting + livNow[0], 0.f, 1.f);
        cfg.ventil    = clampf (cfg.ventil + livNow[1], 0.f, 1.f);
        cfg.forangare = clampf (cfg.forangare + livNow[2], 0.f, 1.f);
        cfg.ton       = clampf (cfg.ton + livNow[3], 0.f, 1.f);
        cfg.siktglas  = clampf (cfg.siktglas + livNow[4], 0.f, 1.f);
        cfg.oljeretur = clampf (cfg.oljeretur + livNow[5], 0.f, 1.f);
    }

    // motor speed and the lag it causes (varispeed)
    void advanceStop()
    {
        const float dt = 1.f / (float) sr;
        switch (stopState)
        {
            case Kor: speed = 1.f; lag = 0.f; xfade = 0.f; return;
            case Stannar:
            {
                stopTimer += dt;
                const float T = clampf (cfg.stopptid, 0.05f, 2.f);
                const float t = std::min (1.f, stopTimer / T);
                speed = speed0 * std::pow (1.f - t, 1.6f);        // the motor coasts down
                if (t >= 1.f) { stopState = Stilla; speed = 0.f; }
                break;
            }
            case Stilla: speed = 0.f; return;                     // lag frozen: nothing is read
            case Startar:
            {
                stopTimer += dt;
                const float T = clampf (cfg.starttid, 0.05f, 2.f);
                const float t = std::min (1.f, stopTimer / T);
                speed = speed0 + (1.f - speed0) * t * t * (3.f - 2.f * t);   // spins up
                if (t >= 1.f) { stopState = Kopplar; xfade = 1.f; speed = 1.f; }
                break;
            }
            case Kopplar:
                xfade -= dt / 0.03f;
                if (xfade <= 0.f) { stopState = Kor; xfade = 0.f; lag = 0.f; speed = 1.f; return; }
                break;
        }
        lag += 1.f - speed;
        const float maxLag = (float) (4.4 * sr);
        if (lag > maxLag) lag = maxLag;
    }

    double sr = 48000.0, tempo = 120.0, ppq = 0.0, ppqFree = 0.0;
    bool usingHost = false, firstCtl = true;
    Settings cfg;
    Rng rng { 1 };
    std::array<Delay, 4> dly;            // 0,1 wet varispeed; 2,3 dry latency match
    std::array<Delay, 2> comb;
    std::array<Anlaggning, 2> plant;
    std::array<Svf, 2> filt;
    std::array<AdaaTanh, 2> sat;
    std::array<DcBlock, 2> dc;
    std::array<float, 2> gPrev { 0, 0 }, gNow { 0, 0 }, openPrev { 0, 0 }, openNow { 0, 0 };
    float envFast = 0, envSlow = 0;
    int ctlCount = 0; long stepIdx = -1;
    float modL = 0, modR = 0, modLp = 0, modRp = 0, uL = 0, uR = 0;
    float dragNow = 0, dragTarget = 0, gapEnv = 0, gapRef = 0, gapDecay = 0.99f, gapRefDecay = 0.9999f;
    int bubbleLeft = 0, bubbleLen = 1, bubbleDecim = 2, holdCount = 0;
    float bubbleDepth = 0, holdL = 0, holdR = 0;
    StopState stopState = Kor;
    float speed = 1, speed0 = 1, lag = 0, xfade = 0, stopTimer = 0;
    float limEnv = 0, grDb = 0, limGain = 1.f, guard = 1.f, gIn = 0, gOut = 0, agc = 1.f, inMs = 0, satMs = 0;
    std::array<Delay, 2> look; std::vector<float> lookPeak; int lookW = 0;
    float velL = 0, velR = 0, wob1L = 0, wob1R = 0, wobL = 0, wobR = 0, uSm1L = 0, uSm1R = 0, uSmL = 0, uSmR = 0, logFcL = -1.f, logFcR = -1.f;
    float dragA = 0, dragB = 0, dragX = 0; bool dragFading = false;
    float bubW = 0, bubLpL = 0, bubLpR = 0, bubPhase = 0;
    uint32_t larm = 0;
    // 1.1
    std::array<Delay, 2> tail; int tailMax = 1; float tLp[2] { 0, 0 }, tHp[2] { 0, 0 }, tLpA = 0.3f, tHpA = 0.03f, tailE = 0;
    long evS16 = -999999; int evLeft = 0, evLen = 1, evType = 0; float evDepth = 0, evSign = 1, evWNow = 0, hickLag = 0, hickX = 0;
    long livBar = -999999; std::array<float, kLiv> livNow {}, livTgt {};
};

} // namespace lackaget
