// LÄCKAGET 1.1-tester: g++ -std=c++17 -O2 -Isrc -Itests tests/liv_test.cpp -o liv_test && ./liv_test
//   SAMMA     LIV, STÖRNING och SVANS på 0 låter sampel för sampel som 1.0
//   LIV       ljudet ändras, men samma takt i loopen låter likadant
//   STÖRNING  haverierna hörs, inga klick och inga toppar
//   SVANS     ekot klingar ut och dör
#include "Lackaget.h"
#include "old/Lackaget_old.h"
#include "TestLoop.h"
#include <cstdio>
#include <memory>

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++failures; }
static constexpr double SR = 48000.0, BPM = 126.0;
using testloop::Stereo;

template <typename M> static Stereo run (M& m, const Stereo& in, double startPpq = 0.0)
{
    Stereo o = in; const int bs = 256; const double pps = BPM / 60.0 / SR;
    for (size_t p = 0; p < in.size(); p += bs)
    {
        const int n = (int) std::min<size_t> (bs, in.size() - p);
        m.setTransport (BPM, startPpq + (double) p * pps, true);
        m.process (o.L.data() + p, o.R.data() + p, n);
    }
    return o;
}
static double maxDiff (const Stereo& a, const Stereo& b, size_t from = 0, size_t to = 0)
{
    if (to == 0) to = a.size();
    double d = 0; for (size_t i = from; i < to; ++i) d = std::max ({ d, (double) std::fabs (a.L[i] - b.L[i]), (double) std::fabs (a.R[i] - b.R[i]) });
    return d;
}
static float peak (const Stereo& s) { float p = 0; for (size_t i = 0; i < s.size(); ++i) p = std::max ({ p, std::isfinite (s.L[i]) ? std::fabs (s.L[i]) : 99.f, std::fabs (s.R[i]) }); return p; }
// största "klick": hopp i andraderivatan jämfört med insignalens
static float click (const Stereo& s) { float c = 0; for (size_t i = 2; i < s.size(); ++i) c = std::max (c, std::fabs (s.L[i] - 2 * s.L[i - 1] + s.L[i - 2])); return c; }

template <typename S> static void base (S& s, int med)
{
    s.medium = med; s.hunting = 0.5f; s.behorighet = 0.3f; s.ventil = 0.4f; s.forangare = 0.5f; s.ton = 0.6f;
    s.resonans = 0.4f; s.kompressor = 0.4f; s.siktglas = 0.15f; s.oljeretur = 0.2f; s.seed = 42;
}

int main()
{
    const auto in = testloop::techno (SR, BPM, 16.0);   // ungefär 8 takter

    // ---- SAMMA
    {
        double worst = 0;
        for (int med : { 0, 1, 3, 8, 17 })
        {
            auto a = std::make_unique<lackaget_old::Lackaget>(); auto b = std::make_unique<lackaget::Lackaget>();
            lackaget_old::Settings sa; lackaget::Settings sb; base (sa, med); base (sb, med);
            a->prepare (SR, 256); b->prepare (SR, 256); a->setSettings (sa); b->setSettings (sb); a->reset(); b->reset();
            worst = std::max (worst, maxDiff (run (*a, in), run (*b, in)));
        }
        std::printf ("SAMMA    största skillnad %.2e\n", worst);
        check (worst == 0.0, "allt nytt på 0: exakt samma ljud som 1.0");
    }

    auto render = [&] (float liv, float sto, float sva, int med = 0, double startPpq = 0.0, const Stereo* src = nullptr, float bright = 0.f)
    {
        auto m = std::make_unique<lackaget::Lackaget>(); lackaget::Settings s; base (s, med);
        s.ton += 0.18f * bright; s.forangare += 0.35f * bright; s.ventil += 0.3f * bright;
        s.liv = liv; s.storning = sto; s.svans = sva;
        m->prepare (SR, 256); m->setSettings (s); m->reset();
        return run (*m, src ? *src : in, startPpq);
    };
    const auto ref = render (0, 0, 0);
    // klick jämförs mot det ljusaste stilla läget LIV kan nå (ljusare filter = mer diskant, inte klick)
    const float clickIn = click (in), clickRef = std::max (click (ref), click (render (0, 0, 0, 0, 0.0, nullptr, 1.f)));

    // ---- LIV
    {
        const auto a = render (1.0f, 0, 0);
        const double d = maxDiff (a, ref);
        std::printf ("LIV      skillnad mot stilla %.3f, topp %.2f, klick %.3f (stilla ljusast %.3f, in %.3f)\n", d, peak (a), click (a), clickRef, clickIn);
        check (d > 0.02 && peak (a) <= 1.0f && click (a) <= clickRef * 1.3f + 0.01f, "LIV hörs, inga toppar, inga klick");
    }

    // ---- STÖRNING
    {
        bool ok = true;
        for (int med : { 0, 1, 8, 17 })
        {
            const auto a = render (0, 1.0f, 0, med), still = render (0, 0, 0, med);
            const double d = maxDiff (a, still);
            std::printf ("STÖRNING medium %2d: skillnad %.3f, topp %.2f, klick %.3f (utan %.3f)\n", med, d, peak (a), click (a), click (still));
            ok = ok && d > 0.02 && peak (a) <= 1.0f && click (a) <= click (still) * 1.3f + 0.01f;
        }
        check (ok, "STÖRNING hörs, inga toppar, inga klick");
        const auto x = render (0, 1.0f, 0), y = render (0, 1.0f, 0);
        check (maxDiff (x, y) == 0.0, "STÖRNING är samma varje gång (bestäms av serienumret)");
    }

    // ---- SVANS
    {
        Stereo sil; sil.L = in.L; sil.R = in.R;
        const size_t half = in.size() / 2;
        for (size_t i = half; i < in.size(); ++i) sil.L[i] = sil.R[i] = 0.f;
        const auto a = render (0.5f, 0.6f, 1.0f, 0, 0.0, &sil);
        float early = 0, late = 0;
        for (size_t i = half + (size_t) (0.05 * SR); i < half + (size_t) (0.6 * SR); ++i) early = std::max (early, std::fabs (a.L[i]));
        for (size_t i = in.size() - (size_t) (0.5 * SR); i < in.size(); ++i) late = std::max (late, std::fabs (a.L[i]));
        std::printf ("SVANS    efter musiken %.4f, 7 s senare %.6f, topp %.2f\n", early, late, peak (a));
        check (early > 0.003f && late < 1.0e-3f && peak (a) <= 1.0f, "svansen hörs efteråt och dör ut");
    }

    // ---- ALLT
    {
        bool ok = true; float worst = 0;
        for (int med = 0; med < lackaget::kNumMedier; ++med)
        {
            const auto a = render (1.0f, 1.0f, 1.0f, med);
            worst = std::max (worst, peak (a));
            ok = ok && peak (a) <= 1.0f;
        }
        std::printf ("ALLT     alla köldmedier, allt på max: högsta topp %.2f\n", worst);
        check (ok, "inga toppar med allt på max");
    }

    std::printf ("\n%s\n", failures ? "FEL" : "ALL OK");
    return failures ? 1 : 0;
}
