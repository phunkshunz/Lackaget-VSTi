#pragma once
// LÄCKAGET 2: SLIRA-motorn.
//
// Tre euklidiska ringar som sakta glider runt, av rutnätet och tillbaka igen.
// Varje ring styr en sak i ljudet: VOLYM (gate), PAN, SMUTS (mättnad) eller EKO.
//
//  - SLIR   hur fort och åt vilket håll ringen vrider sig. Inte i hela steg:
//           slagen halkar av rutnätet lite i taget och hittar hem efter några takter.
//  - GREPP  rutnätet drar i slagen. Högt grepp: slagen stannar kvar på rutan en stund
//           och slinker sedan snabbt vidare till nästa.
//  - DRAG   vartannat steg släpar eller rusar.
//  - LÅS    alla ringar tillbaka till rutnätet, direkt. Bra till ett drop.
//  - STÖK   slag som hoppas över och små timingfel. Samma ställe i takten låter
//           likadant varje gång (det är seedat, inte slump).
//
// Tyst in = tyst ut. Ingen JUCE här, så motorn kan testas fristående.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lackaget {

constexpr int kNumRingar = 3;
constexpr int kMaxSteg = 32;

constexpr int kNumTakt = 6;
inline constexpr const char* kTaktNamn[kNumTakt] = { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
inline constexpr double kTaktPpq[kNumTakt] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 };

enum Mal { MalVolym, MalPan, MalSmuts, MalEko, kNumMal };
inline constexpr const char* kMalNamn[kNumMal] = { "VOLYM", "PAN", "SMUTS", "EKO" };

struct Ring
{
    int steg = 16, slag = 5, takt = 2, mal = MalVolym;
    float vrid = 0.f;     // 0..1 av ringens längd: startläget
    float djup = 1.f;     // 0..1
    float slir = 0.f;     // -1..1: fart och riktning
    float drag = 0.f;     // -1..1: vartannat steg tidigt/sent
    float kant = 0.6f;    // 0 mjuk .. 1 hård
    float svans = 0.4f;   // 0 kort .. 1 lång
};

struct Settings
{
    std::array<Ring, kNumRingar> ring {};
    float grepp = 0.35f;
    float accent = 0.35f;
    int accentSlag = 5;     // slag av 16
    float stok = 0.f;
    float eko = 0.4f;
    float mix = 1.f;
    float ut = 0.f;         // dB
    bool las = false;
    uint32_t seed = 1;

    Settings()
    {
        ring[0] = { 16, 5, 2, MalVolym, 0.f, 1.0f,  0.18f,  0.00f, 0.65f, 0.35f };
        ring[1] = { 13, 4, 2, MalPan,   0.f, 0.7f, -0.12f,  0.20f, 0.50f, 0.50f };
        ring[2] = {  7, 3, 4, MalSmuts, 0.f, 0.5f,  0.30f, -0.10f, 0.80f, 0.25f };
    }
};

// Euklidiskt mönster: K slag så jämnt som möjligt på N steg. Steg 0 är alltid ett slag (om K > 0).
inline bool euklid (int i, int n, int k)
{
    if (n <= 0 || k <= 0) return false;
    if (k >= n) return true;
    i = ((i % n) + n) % n;
    return ((i * k) % n) < k;
}

inline uint32_t hash3 (uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
inline float hashF (uint32_t a, uint32_t b, uint32_t c) { return (float) (hash3 (a, b, c) >> 8) * (1.0f / 16777216.0f); }

// Fart i steg per takt: kvadratisk kurva, så små rattrörelser blir riktigt långsamma.
inline double slirFart (float slir) { return (double) slir * std::fabs ((double) slir) * 2.0; }

// GREPP: drar bråkdelen mot hela steg. Alltid växande, så slagen kan aldrig gå baklänges.
inline double greppa (double x, double g)
{
    constexpr double tau = 6.283185307179586;
    return x - g * std::sin (tau * x) / tau;
}

class Lackaget
{
public:
    struct RingVis { float phi = 0, q = 0, env = 0; int hits = 0; };

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        fs = sampleRate > 0 ? sampleRate : 48000.0;
        const size_t len = (size_t) (fs * 2.6) + 8;   // räcker för 0,75 slag ner till 18 BPM
        dl.assign (len, 0.f); dr.assign (len, 0.f);
        lockCoef = (float) (1.0 - std::exp (-1.0 / (0.04 * fs)));
        reset();
    }

    void reset()
    {
        std::fill (dl.begin(), dl.end(), 0.f);
        std::fill (dr.begin(), dr.end(), 0.f);
        w = 0; lpL = lpR = 0.f; delaySmp = -1.0;
        for (auto& r : rs) r = RingState {};
        lock = st.las ? 1.f : 0.f;
        synced = false;
    }

    void setSettings (const Settings& s)
    {
        for (int i = 0; i < kNumRingar; ++i)
            if (s.ring[(size_t) i].takt != st.ring[(size_t) i].takt || s.ring[(size_t) i].steg != st.ring[(size_t) i].steg)
                rs[(size_t) i].valid = false;   // stegens längd ändrades: börja om utan att trigga
        st = s;
    }
    const Settings& settings() const { return st; }

    void setTransport (double newBpm, double ppq, bool /*playing*/)
    {
        bpm = std::clamp (newBpm, 20.0, 400.0);
        if (synced && std::fabs (ppq - expectedPpq) > 0.02) synced = false;   // hopp i låten (loop, ny position)
        ppqNow = ppq;
    }

    int latencySamples() const { return 0; }

    void process (float* L, float* R, int n)
    {
        const double dp = bpm / 60.0 / fs;           // ppq per sampel
        const double dBar = dp / 4.0;
        const double stepSecBase = 60.0 / bpm;       // ett slag i sekunder
        const double g = std::clamp ((double) st.grepp, 0.0, 1.0);

        if (! synced)
        {   // förankra glidet i låtens position, så samma ställe låter likadant varje gång
            for (int i = 0; i < kNumRingar; ++i) { rs[(size_t) i].drift = slirFart (st.ring[(size_t) i].slir) * ppqNow / 4.0; rs[(size_t) i].valid = false; }
            synced = true;
        }

        struct Pre { double stepPpq, speed, rotSteps; int hold; float aCoef, dCoef; };
        std::array<Pre, kNumRingar> pre {};
        for (int i = 0; i < kNumRingar; ++i)
        {
            const auto& r = st.ring[(size_t) i];
            auto& p = pre[(size_t) i];
            p.stepPpq = kTaktPpq[std::clamp (r.takt, 0, kNumTakt - 1)];
            p.speed = slirFart (r.slir);
            p.rotSteps = std::floor ((double) r.vrid * (double) std::clamp (r.steg, 1, kMaxSteg) + 0.5);
            const double stepSec = p.stepPpq * stepSecBase;
            const double kant = std::clamp ((double) r.kant, 0.0, 1.0), svans = std::clamp ((double) r.svans, 0.0, 1.0);
            const double att = 0.0006 + (1.0 - kant) * (1.0 - kant) * 0.03;
            p.aCoef = (float) (1.0 - std::exp (-1.0 / (att * fs)));
            p.hold = (int) (svans * 0.55 * stepSec * fs);
            const double tau = stepSec * (0.06 + svans * svans * 1.6) * (0.6 + 0.4 * (1.0 - kant));
            p.dCoef = (float) std::exp (-1.0 / (std::max (0.002, tau) * fs));
        }

        const double fb = 0.2 + 0.62 * std::clamp ((double) st.eko, 0.0, 1.0);
        const float wet = (float) (0.3 + 0.45 * std::clamp ((double) st.eko, 0.0, 1.0));
        const double targetDelay = std::min (0.75 * stepSecBase * fs, (double) dl.size() - 4.0);
        if (delaySmp < 0) delaySmp = targetDelay;
        const float lockTarget = st.las ? 1.f : 0.f;
        const float mix = std::clamp (st.mix, 0.f, 1.f);
        const float outGain = std::pow (10.f, st.ut / 20.f);
        const int dn = (int) dl.size();

        for (int t = 0; t < n; ++t)
        {
            const double ppq = ppqNow + (double) t * dp;
            lock += (lockTarget - lock) * lockCoef;

            float gVol = 1.f; bool anyVol = false;
            float pan = 0.f, smuts = 0.f, send = 0.f;

            for (int i = 0; i < kNumRingar; ++i)
            {
                const auto& r = st.ring[(size_t) i];
                auto& s = rs[(size_t) i];
                const auto& p = pre[(size_t) i];
                s.drift += p.speed * dBar;
                const double phiFree = p.rotSteps + greppa (s.drift, g);
                const double phi = phiFree + (p.rotSteps - phiFree) * (double) lock;
                const double q = ppq / p.stepPpq - phi;
                s.phi = phi; s.q = q;

                // nystart eller hopp i låten: börja precis innan, så ett slag som ligger exakt här (t.ex. ettan) kommer med
                if (! s.valid || q - s.prevQ > 2.0 || q < s.prevQ - 2.0) { s.prevQ = q - 1.0e-7; s.valid = true; }
                if (q > s.prevQ)
                {
                    const int steg = std::clamp (r.steg, 1, kMaxSteg), slag = std::clamp (r.slag, 0, steg);
                    for (long long k = (long long) std::floor (s.prevQ) - 1; k <= (long long) std::floor (q) + 1; ++k)
                    {
                        if (! euklid ((int) (k % steg), steg, slag)) continue;
                        const uint32_t kk = (uint32_t) (k & 0xffffffff);
                        float off = (k & 1) ? r.drag * 0.45f : 0.f;
                        off += (hashF (st.seed, (uint32_t) i * 7 + 1, kk) - 0.5f) * st.stok * 0.35f;
                        const double th = (double) k + off;
                        if (! (s.prevQ < th && th <= q)) continue;
                        if (hashF (st.seed, (uint32_t) i * 7 + 2, kk) < st.stok * 0.45f) continue;   // STÖK: slaget hoppas över

                        // ACCENT: eget euklidiskt mönster på 16-delar, som vrider sig ett steg varannan takt
                        const double hitPpq = (th + phi) * p.stepPpq;
                        const long long six = (long long) std::floor (hitPpq * 4.0 + 1.0e-6);
                        const long long accShift = (long long) std::floor (hitPpq / 8.0);
                        const bool acc = euklid ((int) (((six - accShift) % 16 + 16) % 16), 16, std::clamp (st.accentSlag, 0, 16));
                        s.peak = acc ? 1.f : 1.f - std::clamp (st.accent, 0.f, 1.f) * 0.7f;
                        s.attacking = true; s.holdLeft = p.hold;
                        // PAN: varannat slag vänster/höger, STÖK vänder ibland på det
                        s.side = ((s.hits & 1) ? -1.f : 1.f) * (hashF (st.seed, (uint32_t) i * 7 + 3, kk) < st.stok * 0.5f ? -1.f : 1.f);
                        ++s.hits;
                    }
                    s.prevQ = q;
                }

                // kuvert
                if (s.attacking) { s.env += (s.peak * 1.05f - s.env) * p.aCoef; if (s.env >= s.peak) { s.env = s.peak; s.attacking = false; } }
                else if (s.holdLeft > 0) --s.holdLeft;
                else s.env *= p.dCoef;
                if (s.env < 1.0e-6f) s.env = 0.f;

                const float d = std::clamp (r.djup, 0.f, 1.f);
                if (d < 0.001f) continue;
                switch (r.mal)
                {
                    case MalVolym: { const float gi = 1.f - d * (1.f - s.env); gVol = anyVol ? std::max (gVol, gi) : gi; anyVol = true; break; }
                    case MalPan:   pan += s.side * s.env * d; break;
                    case MalSmuts: smuts = std::max (smuts, s.env * d); break;
                    case MalEko:   send += s.env * d; break;
                    default: break;
                }
            }

            const float inL = L[t], inR = R[t];
            float xl = inL * gVol, xr = inR * gVol;

            if (smuts > 0.0005f)
            {
                const float drive = 1.f + smuts * 14.f, makeup = std::pow (drive, -0.78f);
                const float sl = std::tanh (xl * drive) * makeup, sr = std::tanh (xr * drive) * makeup;
                xl += (sl - xl) * smuts; xr += (sr - xr) * smuts;
            }

            pan = std::clamp (pan, -1.f, 1.f);
            if (pan > 0.f)      { xr += xl * pan * 0.7f; xl *= 1.f - pan; }
            else if (pan < 0.f) { xl += xr * -pan * 0.7f; xr *= 1.f + pan; }

            // EKO: pingpong på 3/16, mörknar för varje varv
            send = std::min (send, 1.f);
            delaySmp += (targetDelay - delaySmp) * 0.0005;
            double rp = (double) w - delaySmp; while (rp < 0) rp += dn;
            const int i0 = (int) rp, i1 = (i0 + 1) % dn; const float fr = (float) (rp - i0);
            const float eL = dl[(size_t) i0] + (dl[(size_t) i1] - dl[(size_t) i0]) * fr;
            const float eR = dr[(size_t) i0] + (dr[(size_t) i1] - dr[(size_t) i0]) * fr;
            lpL += (eL - lpL) * 0.35f; lpR += (eR - lpR) * 0.35f;
            dl[(size_t) w] = (inL + inR) * 0.5f * send + lpR * (float) fb;
            dr[(size_t) w] = lpL * (float) fb;
            if (std::fabs (dl[(size_t) w]) < 1.0e-12f) dl[(size_t) w] = 0.f;
            if (std::fabs (dr[(size_t) w]) < 1.0e-12f) dr[(size_t) w] = 0.f;
            w = (w + 1) % dn;
            xl += eL * wet; xr += eR * wet;

            float ol = (inL + (xl - inL) * mix) * outGain, orr = (inR + (xr - inR) * mix) * outGain;
            ol = ol / std::sqrt (std::sqrt (1.f + ol * ol * ol * ol));   // mjukt tak, rör knappt låga nivåer
            orr = orr / std::sqrt (std::sqrt (1.f + orr * orr * orr * orr));
            L[t] = ol; R[t] = orr;
        }

        ppqNow += (double) n * dp;
        expectedPpq = ppqNow;
    }

    RingVis ringVis (int i) const
    {
        const auto& s = rs[(size_t) std::clamp (i, 0, kNumRingar - 1)];
        return { (float) s.phi, (float) s.q, s.env, s.hits };
    }
    float lockAmount() const { return lock; }

private:
    struct RingState
    {
        double drift = 0, phi = 0, q = 0, prevQ = 0;
        bool valid = false, attacking = false;
        float env = 0, peak = 1, side = 1;
        int holdLeft = 0, hits = 0;
    };

    Settings st;
    std::array<RingState, kNumRingar> rs {};
    double fs = 48000.0, bpm = 120.0, ppqNow = 0.0, expectedPpq = 0.0, delaySmp = -1.0;
    bool synced = false;
    float lock = 0.f, lockCoef = 0.001f, lpL = 0.f, lpR = 0.f;
    std::vector<float> dl, dr;
    int w = 0;
};

} // namespace lackaget
