#pragma once
// LÄCKAGET 2 (SLIRA-motorn)
//
// Tre euklidiska ringar som sakta glider runt, av rutnätet och tillbaka igen.
// Varje ring styr en sak i ljudet (MÅL). 16 mål:
//   VOLYM, PAN, SMUTS, EKO                         (2.0)
//   FILTER, PUMP, KROSS, SUB                       (2.1: forma ljudet)
//   ISPROPP, BAKLÄNGES, HOPPA, HALVFART, OMKAST,   (2.1: hacka om ljudet ur ett minne
//   TRYCKFALL                                       av de senaste sekunderna)
//   FLASHGAS, KONDENS                              (2.1: kylljud)
// Fyra ringar: A, B, C och D (D kom i 2.1).
// FÄRG är ringens extraratt. Den betyder olika saker för olika mål (se kFargNamn).
//
//  - SLIR   hur fort och åt vilket håll ringen vrider sig, inte i hela steg.
//  - GREPP  rutnätet drar i slagen.
//  - DRAG   vartannat steg släpar eller rusar.
//  - RULL   varje slag blir 1-4 snabba upprepningar.
//  - CHANS  sannolikhet att ett slag spelar. SPÖK: svaga extraslag i pauserna. VÄND: slag blir paus.
//  - LÅS    alla ringar tillbaka till rutnätet.
//  - STÖK   slag som hoppas över och små timingfel. Allt slumpat är seedat: samma ställe
//           i takten låter likadant varje gång.
//  - ÖS     en ratt som skruvar upp allt. MOTOR: bandmättning på utgången. BREDD: stereo.
//  - AVFROSTNING: hur länge ISPROPP och de andra minnesmålen hänger kvar.
//
// 2.1 SPELA:
//  - SPOLA (håll): ringarna snurrar allt fortare. BROMS (håll): de saktar in och stannar.
//    HALKA (håll): ett hårt glid åt ett slumpat håll per ring.
//  - TIDVATTEN: SLIR går själv fram och tillbaka över 8-64 takter.
//  - TRÖGHET: farten ändras mjukt, som ett svänghjul.
//  - KOPPLING: varje rings slag knuffar nästa ring. DUELL: när två ringar slår samtidigt blir det
//    ett hårdare slag och ett stänk i ekot.
//  - KICKSTART: ringarna dras tillbaka mot rutnätet på varje kick i ljudet.
//    TRYCKVAKT: mycket ljud in = mer slir, tyst = lugnt.
//  - FILL: sista slaget var 4:e, 8:e eller 16:e takt rullar ringarna och fyller i pauserna.
//  - SLIRPLATTA: X lägger till slir på alla ringar, Y lägger till stök.
//  - EGET MÖNSTER: klicka på stegen i panelen. 0 = euklidiskt.
//
// Tyst in = tyst ut. Ingen JUCE här, så motorn kan testas fristående.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lackaget {

constexpr int kNumRingar = 4;   // 2.1: ring D (av i alla gamla lägen: DJUP 0)
constexpr int kMaxSteg = 32;
constexpr int kMaxRull = 4;

constexpr int kNumTakt = 6;
inline constexpr const char* kTaktNamn[kNumTakt] = { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
inline constexpr double kTaktPpq[kNumTakt] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 };

enum Mal
{
    MalVolym, MalPan, MalSmuts, MalEko,
    MalFilter, MalPump, MalKross, MalSub,
    MalIspropp, MalBaklanges, MalHoppa, MalHalvfart, MalOmkast, MalTryckfall,
    MalFlashgas, MalKondens,
    kNumMal
};
inline constexpr const char* kMalNamn[kNumMal] = {
    "VOLYM", "PAN", "SMUTS", "EKO",
    "FILTER", "PUMP", "KROSS", "SUB",
    "ISPROPP", "BAKLÄNGES", "HOPPA", "HALVFART", "OMKAST", "TRYCKFALL",
    "FLASHGAS", "KONDENS" };
// vad FÄRG gör för varje mål (visas i panelen)
inline constexpr const char* kFargNamn[kNumMal] = {
    "MJUKHET", "BREDD", "VÄRME", "LJUS",
    "TON", "KURVA", "BITAR", "BOTTEN",
    "LÄNGD", "LÄNGD", "HOPP", "FART", "RÄCKVIDD", "FALL",
    "BUBBLOR", "DROPPAR" };

inline bool malMinne (int m) { return m >= MalIspropp && m <= MalTryckfall; }

struct Ring
{
    int steg = 16, slag = 5, takt = 2, mal = MalVolym;
    float vrid = 0.f;     // 0..1 av ringens längd: startläget
    float djup = 1.f;     // 0..1
    float slir = 0.f;     // -1..1: fart och riktning
    float drag = 0.f;     // -1..1: vartannat steg tidigt/sent
    float kant = 0.6f;    // 0 mjuk .. 1 hård
    float svans = 0.4f;   // 0 kort .. 1 lång
    float farg = 0.5f;    // 0..1, betyder olika för olika mål
    int rull = 1;         // 1..4 upprepningar per slag
    float chans = 1.f;    // 0..1
    float spok = 0.f;     // 0..1
    bool vand = false;
    uint32_t monster = 0; // eget mönster (bit per steg), 0 = euklidiskt
};

constexpr int kNumTidLangd = 4;
inline constexpr int kTidLangdTakter[kNumTidLangd] = { 8, 16, 32, 64 };
constexpr int kNumFill = 4;
inline constexpr int kFillTakter[kNumFill] = { 0, 4, 8, 16 };
inline constexpr const char* kFillNamn[kNumFill] = { "AV", "4", "8", "16" };

struct Settings
{
    std::array<Ring, kNumRingar> ring {};
    float grepp = 0.35f;
    float accent = 0.35f;
    int accentSlag = 5;     // slag av 16
    float stok = 0.f;
    float eko = 0.4f;
    float os = 0.f;         // ÖS
    float motor = 0.f;
    float bredd = 0.f;
    float avfrost = 0.3f;   // AVFROSTNING
    float mix = 1.f;
    float ut = 0.f;         // dB
    bool las = false;
    uint32_t seed = 1;
    // 2.1 SPELA
    bool spola = false, broms = false, halka = false;
    float tidvatten = 0.f; int tidLangd = 1;
    float troghet = 0.2f, koppling = 0.f, duell = 0.f, kickstart = 0.f, tryckvakt = 0.f;
    int fill = 0;
    float platX = 0.f, platY = 0.f;
    int slagOverride = 0;   // MIDI-not: ring A:s SLAG medan noten hålls (0 = av)

    Settings()
    {
        ring[0] = { 16, 5, 2, MalVolym, 0.f, 1.0f,  0.18f,  0.00f, 0.65f, 0.35f };
        ring[1] = { 13, 4, 2, MalPan,   0.f, 0.7f, -0.12f,  0.20f, 0.50f, 0.50f };
        ring[2] = {  7, 3, 4, MalSmuts, 0.f, 0.5f,  0.30f, -0.10f, 0.80f, 0.25f };
        ring[3] = { 16, 3, 2, MalIspropp, 0.f, 0.0f, 0.10f, 0.00f, 0.70f, 0.30f };   // ring D: av tills man vrider upp DJUP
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

// Är steg i ett slag? Eget mönster om det finns, annars euklidiskt.
inline bool slagBit (const Ring& r, int i, int steg, int slag)
{
    i = ((i % steg) + steg) % steg;
    if (r.monster != 0) return ((r.monster >> i) & 1u) != 0;
    return euklid (i, steg, slag);
}

// Fart i steg per takt: kvadratisk kurva, så små rattrörelser blir riktigt långsamma.
inline double slirFart (float slir) { return (double) slir * std::fabs ((double) slir) * 2.0; }

// GREPP: drar bråkdelen mot hela steg. Alltid växande, så slagen kan aldrig gå baklänges.
inline double greppa (double x, double g)
{
    constexpr double tau = 6.283185307179586;
    return x - g * std::sin (tau * x) / tau;
}

// ÖS: samma uträkning i motorn och i testerna
inline float osDjup (float djup, float os) { return std::min (1.f, djup * (1.f + os * 0.6f) + os * 0.15f); }

class Lackaget
{
public:
    struct RingVis { float phi = 0, q = 0, env = 0; int hits = 0; };

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        fs = sampleRate > 0 ? sampleRate : 48000.0;
        const size_t len = (size_t) (fs * 2.6) + 8;   // EKO: räcker för 0,75 slag ner till 18 BPM
        dl.assign (len, 0.f); dr.assign (len, 0.f);
        kl.assign ((size_t) (fs * 0.9) + 8, 0.f); kr.assign (kl.size(), 0.f);   // KONDENS
        histN = (int) (fs * 12.0);                    // minnet: 12 s räcker för en hel takt i 20 BPM
        hl.assign ((size_t) histN, 0.f); hr.assign ((size_t) histN, 0.f);
        lockCoef = (float) (1.0 - std::exp (-1.0 / (0.04 * fs)));
        reset();
    }

    void reset()
    {
        for (auto* v : { &dl, &dr, &kl, &kr, &hl, &hr }) std::fill (v->begin(), v->end(), 0.f);
        w = kw = 0; wc = 0; lpL = lpR = klpL = klpR = 0.f; delaySmp = dripSmp = -1.0;
        subL = subR = 0.f; motL = motR = 0.f;
        for (auto& r : rs) r = RingState {};
        lock = st.las ? 1.f : 0.f;
        spolaAmt = bromsAmt = 0; halkaAmt = level = kLow = kEnv = kAvg = duelEnv = 0; kCool = 0;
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
        const double beatSec = 60.0 / bpm;
        const double beatS = beatSec * fs;
        const double g = std::clamp ((double) st.grepp, 0.0, 1.0);
        const float os = std::clamp (st.os, 0.f, 1.f);
        const float stok = std::min (1.f, st.stok + os * 0.25f + std::clamp (st.platY, 0.f, 1.f) * 0.6f);
        const double spolaCoefUp = dBar / 3.0, spolaCoefDn = dBar * 4.0, bromsCoefUp = dBar * 1.5, bromsCoefDn = dBar * 3.0;
        const double tide = std::clamp ((double) st.tidvatten, 0.0, 1.0);
        const double tideBars = (double) kTidLangdTakter[std::clamp (st.tidLangd, 0, kNumTidLangd - 1)];
        const double tro = std::clamp ((double) st.troghet, 0.0, 1.0);
        const double inertia = 1.0 - std::exp (-1.0 / std::max (1.0, tro * tro * 4.0 * 4.0 * beatSecFrom (bpm) * fs));
        const int fillN = kFillTakter[std::clamp (st.fill, 0, kNumFill - 1)];
        const float levCoef = (float) (1.0 - std::exp (-1.0 / (0.08 * fs)));
        const float kAtt = (float) (1.0 - std::exp (-1.0 / (0.001 * fs))), kRel = (float) (1.0 - std::exp (-1.0 / (0.06 * fs)));
        const float kAvgC = (float) (1.0 - std::exp (-1.0 / (0.4 * fs))), kLp = (float) (1.0 - std::exp (-6.283185307 * 150.0 / fs));
        const float duelCoef = (float) std::exp (-1.0 / (0.25 * fs));
        if (st.halka && ! halkaWas) { ++halkaCount; halkaAmt = 1.f; }
        halkaWas = st.halka;

        if (! synced)
        {   // förankra glidet i låtens position, så samma ställe låter likadant varje gång
            for (int i = 0; i < kNumRingar; ++i)
            {
                auto& r = rs[(size_t) i];
                r.speed = slirFart (st.ring[(size_t) i].slir) * (1.0 + os * 0.8);
                r.drift = r.speed * ppqNow / 4.0; r.valid = false;
            }
            synced = true;
        }

        for (int i = 0; i < kNumRingar; ++i)
        {
            const auto& r = st.ring[(size_t) i];
            auto& p = pre[(size_t) i];
            p.stepPpq = kTaktPpq[std::clamp (r.takt, 0, kNumTakt - 1)];
            p.stepS = p.stepPpq * beatS;
            p.speed = (1.0 + os * 0.8);   // multiplikator: farten räknas per sampel (TIDVATTEN, SPOLA osv)
            p.rotSteps = std::floor ((double) r.vrid * (double) std::clamp (r.steg, 1, kMaxSteg) + 0.5);
            const double stepSec = p.stepPpq * beatSec;
            const double kant = std::clamp ((double) r.kant, 0.0, 1.0), svans = std::clamp ((double) r.svans, 0.0, 1.0);
            const double att = 0.0006 + (1.0 - kant) * (1.0 - kant) * 0.03;
            p.aCoef = (float) (1.0 - std::exp (-1.0 / (att * fs)));
            p.hold = (int) (svans * 0.55 * stepSec * fs / std::max (1, r.rull));
            const double tau = stepSec * (0.06 + svans * svans * 1.6) * (0.6 + 0.4 * (1.0 - kant)) / std::sqrt ((double) std::max (1, r.rull));
            p.dCoef = (float) std::exp (-1.0 / (std::max (0.002, tau) * fs));
            p.djup = osDjup (std::clamp (r.djup, 0.f, 1.f), os);
            p.farg = std::clamp (r.farg, 0.f, 1.f);
        }

        const double eko = std::min (1.0, (double) st.eko + os * 0.2);
        const double fb = 0.2 + 0.62 * eko;
        const float wet = (float) (0.3 + 0.45 * eko);
        const double targetDelay = std::min (0.75 * beatS, (double) dl.size() - 4.0);
        if (delaySmp < 0) delaySmp = targetDelay;
        const float lockTarget = st.las ? 1.f : 0.f;
        const float mix = std::clamp (st.mix, 0.f, 1.f);
        const float outGain = std::pow (10.f, st.ut / 20.f);
        const float motor = std::min (1.f, std::clamp (st.motor, 0.f, 1.f) + os * 0.5f);
        const float motDrive = 1.f + motor * 4.f, motMake = std::pow (motDrive, -0.7f);
        const float bredd = std::clamp (st.bredd, 0.f, 1.f);
        const float avCoef = (float) std::exp (-1.0 / (fs * (0.005 + (double) st.avfrost * st.avfrost * 0.6)));
        const int dn = (int) dl.size(), kn = (int) kl.size();

        // KONDENS och SUB: inställningen tas från den första ringen med det målet
        double dripTarget = beatS * 0.125; float subFarg = 0.5f;
        for (int i = kNumRingar - 1; i >= 0; --i)
        {
            if (st.ring[(size_t) i].mal == MalKondens) dripTarget = beatS * (1.0 / 16.0 + pre[(size_t) i].farg * (3.0 / 16.0));
            if (st.ring[(size_t) i].mal == MalSub) subFarg = pre[(size_t) i].farg;
        }
        dripTarget = std::min (dripTarget, (double) kn - 4.0);
        if (dripSmp < 0) dripSmp = dripTarget;
        const float subCoef = (float) (1.0 - std::exp (-6.283185307 * (40.0 + subFarg * 100.0) / fs));

        for (int t = 0; t < n; ++t)
        {
            const double ppq = ppqNow + (double) t * dp;
            lock += (lockTarget - lock) * lockCoef;
            const float inL = L[t], inR = R[t];

            // SPELA: knapparnas mängd, ljudnivå och kick-detektor
            spolaAmt += ((st.spola ? 1.0 : 0.0) - spolaAmt) * (st.spola ? spolaCoefUp : spolaCoefDn);
            bromsAmt += ((st.broms ? 1.0 : 0.0) - bromsAmt) * (st.broms ? bromsCoefUp : bromsCoefDn);
            if (! st.halka) halkaAmt *= (float) std::exp (-dBar * 3.0);
            const float mono = 0.5f * (inL + inR);
            level += (std::fabs (mono) - level) * levCoef;
            kLow += (mono - kLow) * kLp;
            const float ka = std::fabs (kLow);
            kEnv += (ka - kEnv) * (ka > kEnv ? kAtt : kRel);
            kAvg += (kEnv - kAvg) * kAvgC;
            if (kCool > 0) --kCool;
            bool kick = false;
            if (kCool == 0 && kEnv > 0.04f && kEnv > kAvg * 1.8f) { kick = true; kCool = (int) (0.12 * fs); ++kicks; }
            const double loud = 1.0 - (double) st.tryckvakt + (double) st.tryckvakt * std::min (2.0, (double) level * 6.0);
            duelEnv *= duelCoef;
            const bool inFill = fillN > 0 && (((long long) std::floor (ppq / 4.0) + 1) % fillN == 0) && std::fmod (std::fmod (ppq, 4.0) + 4.0, 4.0) >= 3.0;
            fillNu = inFill;

            // minnet: torrt ljud in, så att minnesmålen kan läsa de senaste sekunderna
            hl[(size_t) (wc % histN)] = inL; hr[(size_t) (wc % histN)] = inR;
            ++wc;

            float xl = inL, xr = inR;
            float gVol = 1.f; bool anyVol = false;
            float gPump = 1.f, pan = 0.f, smuts = 0.f, send = 0.f, drip = 0.f, sub = 0.f;

            for (int i = 0; i < kNumRingar; ++i)
            {
                const auto& r = st.ring[(size_t) i];
                auto& s = rs[(size_t) i];
                const auto& p = pre[(size_t) i];
                {
                    // fart: SLIR + TIDVATTEN + SLIRPLATTA, gånger ÖS och TRYCKVAKT, plus SPOLA och HALKA, minus BROMS
                    const double tideOff = tide * 0.7 * std::sin (6.283185307 * (ppq / (4.0 * tideBars) + (double) i / (double) kNumRingar));
                    const double slir = std::clamp ((double) r.slir + tideOff + (double) st.platX * 0.6, -1.5, 1.5);
                    const double dir = r.slir < 0 ? -1.0 : 1.0;
                    const double halkDir = (hash3 (st.seed, (uint32_t) i, (uint32_t) halkaCount) & 1u) ? 1.0 : -1.0;
                    const double target = (slirFart ((float) slir) * p.speed * loud + spolaAmt * spolaAmt * 12.0 * dir
                                           + (double) halkaAmt * 6.0 * halkDir) * (1.0 - bromsAmt);
                    s.speed += (target - s.speed) * inertia;
                    s.drift += s.speed * dBar + bromsAmt * dp / p.stepPpq;   // BROMS: spelhuvudet saktar in
                    if (kick && st.kickstart > 0.f) s.drift -= (s.drift - std::round (s.drift)) * (double) st.kickstart;
                }
                const double phiFree = p.rotSteps + greppa (s.drift, g);
                const double phi = phiFree + (p.rotSteps - phiFree) * (double) lock;
                const double q = ppq / p.stepPpq - phi;
                s.phi = phi; s.q = q;

                // nystart eller hopp i låten: börja precis innan, så ett slag som ligger exakt här (t.ex. ettan) kommer med
                if (! s.valid || q - s.prevQ > 2.0 || q < s.prevQ - 2.0) { s.prevQ = q - 1.0e-7; s.valid = true; }
                if (q > s.prevQ)
                {
                    const int steg = std::clamp (r.steg, 1, kMaxSteg);
                    const int slag = std::clamp (i == 0 && st.slagOverride > 0 ? st.slagOverride : r.slag, 0, steg);
                    const float spok = inFill ? std::max (r.spok, 0.7f) : r.spok;
                    const int rull = inFill ? std::max (r.rull, 3) : r.rull;
                    for (long long k = (long long) std::floor (s.prevQ) - 1; k <= (long long) std::floor (q) + 1; ++k)
                    {
                        const uint32_t kk = (uint32_t) (k & 0xffffffff);
                        Ring rr = r; if (i == 0 && st.slagOverride > 0) rr.monster = 0;
                        const bool bit = slagBit (rr, (int) (k % steg), steg, slag) != r.vand;
                        float strength = 1.f;
                        if (! bit)
                        {   // SPÖK: svaga slag i pauserna
                            if (spok <= 0.f || hashF (st.seed, (uint32_t) i * 7 + 5, kk) >= spok * 0.6f) continue;
                            strength = 0.32f;
                        }
                        float off = (k & 1) ? r.drag * 0.45f : 0.f;
                        off += (hashF (st.seed, (uint32_t) i * 7 + 1, kk) - 0.5f) * stok * 0.35f;
                        const double th = (double) k + off;
                        if (! (s.prevQ < th && th <= q)) continue;
                        if (hashF (st.seed, (uint32_t) i * 7 + 2, kk) < stok * 0.45f) continue;          // STÖK: slaget hoppas över
                        if (bit && ! inFill && hashF (st.seed, (uint32_t) i * 7 + 4, kk) >= r.chans) continue;   // CHANS

                        // ACCENT: eget euklidiskt mönster på 16-delar, som vrider sig ett steg varannan takt
                        const double hitPpq = (th + phi) * p.stepPpq;
                        const long long six = (long long) std::floor (hitPpq * 4.0 + 1.0e-6);
                        const long long accShift = (long long) std::floor (hitPpq / 8.0);
                        const bool acc = euklid ((int) (((six - accShift) % 16 + 16) % 16), 16, std::clamp (st.accentSlag, 0, 16));
                        float peak = strength * (acc ? 1.f : 1.f - std::clamp (st.accent, 0.f, 1.f) * 0.7f);
                        // DUELL: en annan ring slog nyss
                        if (st.duell > 0.f)
                            for (int j = 0; j < kNumRingar; ++j)
                                if (j != i && wc - rs[(size_t) j].lastHit < (long long) (0.035 * beatS))
                                { peak = std::min (1.f, peak * (1.f + st.duell * 0.6f)); duelEnv = std::max (duelEnv, st.duell); ++duels; break; }
                        s.lastHit = wc;
                        // KOPPLING: knuffa nästa ring
                        if (st.koppling > 0.f) rs[(size_t) ((i + 1) % kNumRingar)].drift += (double) st.koppling * 0.25 * strength;
                        // PAN: varannat slag vänster/höger, STÖK vänder ibland på det
                        s.side = ((s.hits & 1) ? -1.f : 1.f) * (hashF (st.seed, (uint32_t) i * 7 + 3, kk) < stok * 0.5f ? -1.f : 1.f);
                        trigger (i, peak, kk, beatS);
                        s.rollLeft = std::clamp (rull, 1, kMaxRull) - 1;
                        s.rollInterval = p.stepS / (double) std::clamp (rull, 1, kMaxRull);
                        s.rollTimer = s.rollInterval;
                        s.rollPeak = peak;
                        s.rollK = kk;
                        ++s.hits;
                    }
                    s.prevQ = q;
                }

                // RULL: resten av upprepningarna inom steget
                if (s.rollLeft > 0 && (s.rollTimer -= 1.0) <= 0.0)
                {
                    s.rollPeak *= 0.82f;
                    trigger (i, s.rollPeak, s.rollK + 0x10000u * (uint32_t) s.rollLeft, beatS);
                    --s.rollLeft; s.rollTimer += s.rollInterval;
                }

                // kuvert
                if (s.attacking) { s.env += (s.peak * 1.05f - s.env) * p.aCoef; if (s.env >= s.peak) { s.env = s.peak; s.attacking = false; } }
                else if (s.holdLeft > 0) --s.holdLeft;
                else s.env *= p.dCoef;
                if (s.env < 1.0e-6f) s.env = 0.f;

                const float d = p.djup;
                if (d < 0.001f) continue;
                const float e = s.env * d;
                switch (r.mal)
                {
                    case MalVolym: { const float gi = 1.f - d * (1.f - s.env); gVol = anyVol ? std::max (gVol, gi) : gi; anyVol = true; break; }
                    case MalPan:   pan += s.side * e * (0.6f + 0.4f * p.farg); break;
                    case MalSmuts: smuts = std::max (smuts, e * (0.6f + 0.8f * p.farg)); break;
                    case MalEko:   send += e; break;
                    case MalPump:  gPump *= 1.f - d * std::pow (s.env, 0.4f + p.farg * 1.6f); break;
                    case MalSub:   sub = std::max (sub, e); break;
                    case MalKondens: drip += e; break;
                    case MalFilter:
                    {   // lågpass som öppnar på slaget. FÄRG = grundton
                        const double fc = std::min (0.45 * fs, 60.0 * std::pow (2.0, (double) p.farg * 7.0 + (double) e * 6.5));
                        const float gg = (float) std::tan (3.14159265358979 * fc / fs);
                        const float k = 2.f - 2.f * (0.5f + 0.25f * s.peak);
                        const float a1 = 1.f / (1.f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
                        auto svf = [&] (float x, float& ic1, float& ic2)
                        {
                            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                            ic1 = 2.f * v1 - ic1; ic2 = 2.f * v2 - ic2;
                            return v2;
                        };
                        xl = svf (xl, s.f1l, s.f2l); xr = svf (xr, s.f1r, s.f2r);
                        break;
                    }
                    case MalKross:
                    {   // färre bitar och lägre samplingsfrekvens på slaget. FÄRG = hur hårt
                        if (e > 0.002f)
                        {
                            const float hold = 1.f + e * (1.f + p.farg * 30.f);
                            if ((s.crushT += 1.f) >= hold) { s.crushT -= hold; s.crushL = xl; s.crushR = xr; }
                            const float levels = std::pow (2.f, 15.f - e * (9.f + p.farg * 3.f));
                            const float cl = std::round (s.crushL * levels) / levels, cr = std::round (s.crushR * levels) / levels;
                            const float a = std::min (1.f, e * 1.5f);
                            xl += (cl - xl) * a; xr += (cr - xr) * a;
                        }
                        else { s.crushL = xl; s.crushR = xr; }
                        break;
                    }
                    case MalFlashgas:
                    {   // bubblor: snabb, ostadig amplitudmodulering på slaget
                        s.flashPh += s.flashRate / fs;
                        if (s.flashPh > 1.0) s.flashPh -= 1.0;
                        const double ph = 6.283185307 * s.flashPh;
                        const float m = 0.5f + 0.5f * (float) std::sin (ph + 0.9 * std::sin (ph * 2.37));
                        const float gg = 1.f - e * m * 0.9f;
                        xl *= gg; xr *= gg;
                        break;
                    }
                    default:
                        if (malMinne (r.mal))
                        {
                            s.va = std::max (e, s.va * avCoef);   // AVFROSTNING: hänger kvar efter slaget
                            if (s.va > 0.0005f && s.voiceOn)
                            {
                                float vl, vr, edge;
                                readVoice (s, vl, vr, edge);
                                const float a = std::min (1.f, s.va * 1.2f) * edge;
                                xl += (vl - xl) * a; xr += (vr - xr) * a;
                            }
                            s.vt += 1.0;
                        }
                        break;
                }
            }

            xl *= gVol * gPump; xr *= gVol * gPump;

            if (smuts > 0.0005f)
            {
                const float drive = 1.f + smuts * 14.f * (1.f + os), makeup = std::pow (drive, -0.78f);
                const float sl = std::tanh (xl * drive) * makeup, sr = std::tanh (xr * drive) * makeup;
                const float a = std::min (1.f, smuts);
                xl += (sl - xl) * a; xr += (sr - xr) * a;
            }

            // SUB: trycker till botten på slaget
            subL += (xl - subL) * subCoef; subR += (xr - subR) * subCoef;
            if (sub > 0.0005f)
            {
                const float b = 1.f + sub * 3.f;
                xl += std::tanh (subL * b * 1.4f) / 1.4f - subL;
                xr += std::tanh (subR * b * 1.4f) / 1.4f - subR;
            }

            pan = std::clamp (pan, -1.f, 1.f);
            if (pan > 0.f)      { xr += xl * pan * 0.7f; xl *= 1.f - pan; }
            else if (pan < 0.f) { xl += xr * -pan * 0.7f; xr *= 1.f + pan; }

            // KONDENS: korta droppar som rinner efter slagen
            {
                drip = std::min (drip, 1.f);
                dripSmp += (dripTarget - dripSmp) * 0.0005;
                double rp = (double) kw - dripSmp; while (rp < 0) rp += kn;
                const int i0 = (int) rp, i1 = (i0 + 1) % kn; const float fr = (float) (rp - i0);
                const float eL = kl[(size_t) i0] + (kl[(size_t) i1] - kl[(size_t) i0]) * fr;
                const float eR = kr[(size_t) i0] + (kr[(size_t) i1] - kr[(size_t) i0]) * fr;
                klpL += (eL - klpL) * 0.5f; klpR += (eR - klpR) * 0.5f;
                kl[(size_t) kw] = (inL + inR) * 0.5f * drip + (eR - klpR * 0.5f) * 0.62f;
                kr[(size_t) kw] = (eL - klpL * 0.5f) * 0.62f;
                if (std::fabs (kl[(size_t) kw]) < 1.0e-12f) kl[(size_t) kw] = 0.f;
                if (std::fabs (kr[(size_t) kw]) < 1.0e-12f) kr[(size_t) kw] = 0.f;
                kw = (kw + 1) % kn;
                xl += eL * 0.8f; xr += eR * 0.8f;
            }

            // EKO: pingpong på 3/16, mörknar för varje varv
            {
                send = std::min (send + duelEnv * 0.6f, 1.f);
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
            }

            // MOTOR: bandmättning, lite mörkare ju hårdare
            if (motor > 0.001f)
            {
                const float ml = std::tanh (xl * motDrive) * motMake, mr = std::tanh (xr * motDrive) * motMake;
                const float tone = 1.f - motor * 0.55f;
                motL += (ml - motL) * tone; motR += (mr - motR) * tone;
                xl = motL; xr = motR;
            }
            else { motL = xl; motR = xr; }

            // BREDD
            if (bredd > 0.001f)
            {
                const float m = 0.5f * (xl + xr), sd = 0.5f * (xl - xr) * (1.f + bredd * 1.2f);
                xl = m + sd; xr = m - sd;
            }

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
    // till panelen och testerna
    float spolaNu() const { return (float) spolaAmt; }
    float bromsNu() const { return (float) bromsAmt; }
    float halkaNu() const { return halkaAmt; }
    bool fillAktiv() const { return fillNu; }
    int antalKickar() const { return kicks; }
    int antalDueller() const { return duels; }

private:
    struct Pre { double stepPpq = 0.25, stepS = 0, speed = 0, rotSteps = 0; int hold = 0; float aCoef = 0, dCoef = 0, djup = 0, farg = 0; };

    struct RingState
    {
        double drift = 0, phi = 0, q = 0, prevQ = 0, speed = 0;
        long long lastHit = -1000000;
        bool valid = false, attacking = false;
        float env = 0, peak = 1, side = 1;
        int holdLeft = 0, hits = 0;
        // RULL
        int rollLeft = 0; double rollTimer = 0, rollInterval = 0; float rollPeak = 1; uint32_t rollK = 0;
        // FILTER, KROSS, FLASHGAS
        float f1l = 0, f2l = 0, f1r = 0, f2r = 0, crushT = 0, crushL = 0, crushR = 0;
        double flashPh = 0, flashRate = 30;
        // minnesmålen
        bool voiceOn = false; int vmode = 0;
        long long vStart = 0; double vLoop = 0, vt = 0, vPos = 0, vRate = 1; float va = 0, vPeak = 1;
    };

    void trigger (int i, float peak, uint32_t kk, double beatS)
    {
        auto& s = rs[(size_t) i];
        const auto& r = st.ring[(size_t) i];
        const auto& p = pre[(size_t) i];
        s.peak = peak; s.attacking = true; s.holdLeft = p.hold;
        s.flashRate = 18.0 + 55.0 * (double) hashF (st.seed, (uint32_t) i * 7 + 6, kk) * (0.5 + p.farg);
        if (! malMinne (r.mal)) return;

        // minnesmålen: bestäm vad som ska spelas ur minnet från det här slaget
        const long long now = wc;
        const double f = p.farg;
        s.voiceOn = true; s.vmode = r.mal; s.vt = 0; s.vPeak = peak; s.vRate = 1.0;
        switch (r.mal)
        {
            case MalIspropp:   // kort bit som loopar: fryser fast
                s.vLoop = std::max (64.0, p.stepS * std::pow (2.0, -3.0 + f * 3.0));
                s.vStart = now - (long long) s.vLoop; break;
            case MalHoppa:     // hoppar tillbaka 1/8 till 1 slag och upprepar
                s.vLoop = std::max (64.0, beatS * std::pow (2.0, -3.0 + std::floor (f * 3.99)));
                s.vStart = now - (long long) s.vLoop; break;
            case MalBaklanges: // baklänges i bitar
                s.vLoop = std::max (64.0, p.stepS * (0.5 + f * 1.5));
                s.vStart = now - 1; break;
            case MalHalvfart:  // segare och segare
                s.vRate = 0.5 - 0.25 * f; s.vStart = now - 1; s.vPos = 0; break;
            case MalOmkast:    // en annan sextondel ur senaste takten
            {
                const double s16 = beatS / 4.0;
                const int maxBack = 2 + (int) (f * 14.0);
                const int back = 1 + (int) (hashF (st.seed, (uint32_t) i * 7 + 7, kk) * (float) maxBack);
                s.vLoop = std::max (64.0, s16);
                s.vStart = now - (long long) (s16 * back); break;
            }
            case MalTryckfall: // tonhöjden rasar
                s.vStart = now - 1; s.vPos = 0; break;
            default: break;
        }
        const long long oldest = std::max (0LL, wc - histN + 8);
        if (s.vStart < oldest) s.vStart = oldest;
    }

    float hist (const std::vector<float>& h, double absPos) const
    {
        // aldrig före det äldsta i minnet och aldrig efter det senaste (och aldrig före start)
        const double lo = (double) std::max (0LL, wc - histN + 4), hi = (double) std::max (0LL, wc - 2);
        absPos = std::clamp (absPos, lo, std::max (lo, hi));
        const long long i0 = (long long) std::floor (absPos);
        const float fr = (float) (absPos - (double) i0);
        const float a = h[(size_t) (i0 % histN)], b = h[(size_t) ((i0 + 1) % histN)];
        return a + (b - a) * fr;
    }

    void readVoice (RingState& s, float& vl, float& vr, float& edge)
    {
        double pos = 0; edge = 1.f;
        auto loopEdge = [&] (double ph, double len)
        {
            const double fade = std::min (0.002 * fs, len * 0.25);
            return (float) std::min ({ 1.0, ph / fade, (len - ph) / fade });
        };
        switch (s.vmode)
        {
            case MalIspropp: case MalHoppa: case MalOmkast:
            {
                const double ph = std::fmod (s.vt, s.vLoop);
                pos = (double) s.vStart + ph; edge = loopEdge (ph, s.vLoop); break;
            }
            case MalBaklanges:
            {
                const double ph = std::fmod (s.vt, s.vLoop);
                pos = (double) s.vStart - ph; edge = loopEdge (ph, s.vLoop); break;
            }
            case MalHalvfart:
                s.vPos += s.vRate; pos = (double) s.vStart + s.vPos; break;
            case MalTryckfall:
            {
                const float prog = s.vPeak > 0 ? std::clamp (1.f - s.env / s.vPeak, 0.f, 1.f) : 1.f;
                const double f = pre[(size_t) (&s - rs.data())].farg;
                s.vPos += std::max (0.05, 1.0 - (0.3 + 0.7 * f) * (double) prog);
                pos = (double) s.vStart + s.vPos; break;
            }
            default: break;
        }
        vl = hist (hl, pos); vr = hist (hr, pos);
        edge = std::clamp (edge, 0.f, 1.f);
    }

    Settings st;
    std::array<RingState, kNumRingar> rs {};
    std::array<Pre, kNumRingar> pre {};
    double fs = 48000.0, bpm = 120.0, ppqNow = 0.0, expectedPpq = 0.0, delaySmp = -1.0, dripSmp = -1.0;
    bool synced = false;
    float lock = 0.f, lockCoef = 0.001f, lpL = 0.f, lpR = 0.f, klpL = 0.f, klpR = 0.f;
    float subL = 0.f, subR = 0.f, motL = 0.f, motR = 0.f;
    std::vector<float> dl, dr, kl, kr, hl, hr;
    int w = 0, kw = 0, histN = 1;
    long long wc = 0;
    // SPELA
    double spolaAmt = 0, bromsAmt = 0;
    float halkaAmt = 0, level = 0, kLow = 0, kEnv = 0, kAvg = 0, duelEnv = 0;
    int kCool = 0, kicks = 0, duels = 0; uint32_t halkaCount = 0; bool halkaWas = false, fillNu = false;
    static double beatSecFrom (double b) { return 60.0 / b; }
};

} // namespace lackaget
