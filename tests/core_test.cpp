// LÄCKAGET 2 (SLIRA-motorn): test utan JUCE.
// g++ -std=c++17 -O2 -Isrc -Itests tests/core_test.cpp -o core_test && ./core_test
#include "Lackaget.h"
#include "TestLoop.h"
#include <cstdio>

using namespace lackaget;

static int failures = 0;
#define CHECK(c, msg) do { if (! (c)) { std::printf ("  FAIL: %s\n", msg); ++failures; } } while (0)

static constexpr double SR = 48000.0;

static testloop::Stereo run (Lackaget& m, const testloop::Stereo& in, double bpm = 128.0, double startPpq = 0.0, int bs = 256)
{
    testloop::Stereo o = in;
    const double dp = bpm / 60.0 / SR;
    for (size_t p = 0; p < o.size(); p += (size_t) bs)
    {
        const int n = (int) std::min ((size_t) bs, o.size() - p);
        m.setTransport (bpm, startPpq + (double) p * dp, true);
        m.process (o.L.data() + p, o.R.data() + p, n);
    }
    return o;
}

static double rms (const std::vector<float>& x) { double s = 0; for (float v : x) s += (double) v * v; return std::sqrt (s / (double) x.size()); }
static double peak (const testloop::Stereo& s) { double m = 0; for (size_t i = 0; i < s.size(); ++i) m = std::max ({ m, (double) std::fabs (s.L[i]), (double) std::fabs (s.R[i]) }); return m; }
static bool finite (const testloop::Stereo& s) { for (size_t i = 0; i < s.size(); ++i) if (! std::isfinite (s.L[i]) || ! std::isfinite (s.R[i])) return false; return true; }

// antal slag på en ring under en tid (räknat via hits-räknaren)
static int countHits (Settings st, int ring, double secs, double bpm = 120.0)
{
    Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
    testloop::Stereo sil; sil.L.assign ((size_t) (SR * secs), 0.f); sil.R = sil.L;
    run (m, sil, bpm);
    return m.ringVis (ring).hits;
}

int main()
{
    std::printf ("LÄCKAGET 2 / SLIRA motortest\n");
    const auto loop = testloop::techno (SR, 128.0, 8.0);

    // 1. euklidiska mönster
    {
        int k = 0; for (int i = 0; i < 16; ++i) k += euklid (i, 16, 5);
        CHECK (k == 5, "euklid 5/16");
        k = 0; for (int i = 0; i < 13; ++i) k += euklid (i, 13, 4);
        CHECK (k == 4, "euklid 4/13");
        CHECK (euklid (0, 7, 3) && ! euklid (0, 7, 0) && euklid (3, 4, 4), "euklid kanter");
    }

    // 2. utan glid: exakt rätt antal slag (120 BPM, 1/16, 16 steg 5 slag, 8 s = 4 varv = 20 slag)
    {
        Settings st; st.ring[0] = { 16, 5, 2, MalVolym, 0.f, 1.f, 0.f, 0.f, .6f, .4f };
        const int h = countHits (st, 0, 8.0 - 0.001);
        std::printf ("HITS     %d (väntat 20)\n", h);
        CHECK (h == 20, "fel antal slag utan glid");
    }

    // 3. tyst in = tyst ut, allt på max
    {
        Settings st; for (auto& r : st.ring) { r.djup = 1; r.slir = 1; r.drag = 1; } st.stok = 1; st.eko = 1;
        st.ring[0].mal = MalEko; st.ring[1].mal = MalSmuts; st.ring[2].mal = MalPan;
        Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
        testloop::Stereo sil; sil.L.assign ((size_t) (SR * 3), 0.f); sil.R = sil.L;
        auto o = run (m, sil);
        std::printf ("TYST     peak %.2e\n", peak (o));
        CHECK (peak (o) == 0.0, "brus med tyst in");
    }

    // 4. standardläget: gaten tar bort ljud, ingenting exploderar
    {
        Settings st; Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
        auto o = run (m, loop);
        const double d = 20 * std::log10 (rms (o.L) / rms (loop.L));
        std::printf ("STANDARD %+.2f dB, peak %.2f\n", d, peak (o));
        CHECK (finite (o), "inte ändligt");
        CHECK (d < -1.0 && d > -18.0, "gaten gör för lite eller för mycket");
        CHECK (peak (o) < 1.05, "för högt");
    }

    // 5. samma inställning = samma ljud (seedat)
    {
        Settings st; st.stok = 0.6f;
        Lackaget a, b; a.prepare (SR, 256); b.prepare (SR, 128); a.setSettings (st); b.setSettings (st); a.reset(); b.reset();
        auto oa = run (a, loop, 128.0, 0.0, 256), ob = run (b, loop, 128.0, 0.0, 128);
        double diff = 0; for (size_t i = 0; i < oa.size(); ++i) diff = std::max (diff, (double) std::fabs (oa.L[i] - ob.L[i]));
        std::printf ("SAMMA    max diff %.2e\n", diff);
        CHECK (diff < 1.0e-3, "inte samma ljud med olika blockstorlek");
    }

    // 6. SLIR flyttar slagen av rutnätet, LÅS drar tillbaka dem
    {
        Settings st; st.ring[0].slir = 0.8f; st.grepp = 0.f;
        Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
        testloop::Stereo sil; sil.L.assign ((size_t) (SR * 6), 0.f); sil.R = sil.L;
        run (m, sil, 120.0);
        const float phi = m.ringVis (0).phi;
        const float frac = phi - std::floor (phi);
        std::printf ("SLIR     phi %.3f\n", phi);
        CHECK (std::fabs (phi) > 0.3f, "SLIR flyttar inte ringen");
        st.las = true; m.setSettings (st);
        run (m, sil, 120.0, 12.0);
        std::printf ("LÅS      phi %.4f (lås %.3f)\n", m.ringVis (0).phi, m.lockAmount());
        CHECK (std::fabs (m.ringVis (0).phi) < 0.01f, "LÅS drar inte tillbaka");
        (void) frac;
    }

    // 7. GREPP: ringen stannar nära rutnätet längre
    {
        auto nearGrid = [] (float g)
        {
            Settings st; st.ring[0].slir = 0.5f; st.grepp = g;
            Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
            int near = 0, tot = 0;
            std::vector<float> l (512, 0.f), r (512, 0.f);
            for (int b = 0; b < 2000; ++b)
            {
                m.setTransport (120.0, b * 512 * 2.0 / SR, true);
                m.process (l.data(), r.data(), 512);
                const float phi = m.ringVis (0).phi, f = phi - std::floor (phi);
                near += (f < 0.1f || f > 0.9f); ++tot;
            }
            return (double) near / tot;
        };
        const double a = nearGrid (0.f), b = nearGrid (1.f);
        std::printf ("GREPP    nära rutan %.2f -> %.2f\n", a, b);
        CHECK (b > a + 0.15, "GREPP drar inte mot rutnätet");
    }

    // 8. alla mål och extremlägen: ändligt och under taket
    {
        for (int mal = 0; mal < kNumMal; ++mal)
        {
            Settings st; for (auto& r : st.ring) { r.mal = mal; r.djup = 1; r.slir = -1; r.kant = 1; r.svans = 1; r.takt = 0; r.steg = 32; r.slag = 31; }
            st.eko = 1; st.stok = 1; st.ut = 12;
            Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
            auto o = run (m, loop, 174.0);
            CHECK (finite (o), "mål: inte ändligt");
            CHECK (peak (o) < 1.3, "mål: för högt");
        }
        std::printf ("MÅL      ok\n");
    }

    // 9. hopp i låten (loop) ger inga konstiga dubbelslag
    {
        Settings st; st.ring[0].slir = 0.f;
        Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
        testloop::Stereo sil; sil.L.assign ((size_t) (SR * 2), 0.f); sil.R = sil.L;
        run (m, sil, 120.0, 0.0); const int a = m.ringVis (0).hits;
        run (m, sil, 120.0, 0.0); const int b = m.ringVis (0).hits - a;
        std::printf ("LOOP     %d + %d slag\n", a, b);
        CHECK (a == b, "loopen ger olika antal slag");
    }


    // 10. 2.1: tyst in = tyst ut för alla 16 mål, med RULL, SPÖK, ÖS och MOTOR på max
    {
        double worst = 0;
        for (int mal = 0; mal < kNumMal; ++mal)
        {
            Settings st; for (auto& r : st.ring) { r.mal = mal; r.djup = 1; r.slir = 0.7f; r.rull = 4; r.spok = 1; r.farg = 1; }
            st.os = 1; st.motor = 1; st.bredd = 1; st.avfrost = 1; st.stok = 1;
            Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
            testloop::Stereo sil; sil.L.assign ((size_t) (SR * 2), 0.f); sil.R = sil.L;
            worst = std::max (worst, peak (run (m, sil)));
        }
        std::printf ("TYST 2.1 peak %.2e (16 mål)\n", worst);
        CHECK (worst == 0.0, "brus med tyst in (2.1)");
    }

    // 11. RULL, CHANS, VÄND, SPÖK räknar rätt
    {
        Settings st; st.ring[0] = { 16, 5, 2, MalVolym, 0.f, 1.f, 0.f, 0.f, .6f, .4f };
        st.ring[0].rull = 3;
        const int rull = countHits (st, 0, 8.0 - 0.001);
        st.ring[0].rull = 1; st.ring[0].chans = 0.f;
        const int chans0 = countHits (st, 0, 8.0 - 0.001);
        st.ring[0].chans = 1.f; st.ring[0].vand = true;
        const int vand = countHits (st, 0, 8.0 - 0.001);
        st.ring[0].vand = false; st.ring[0].spok = 1.f;
        const int spok = countHits (st, 0, 8.0 - 0.001);
        std::printf ("RULL     %d slag (20 x 1, rull räknas som 1), CHANS 0: %d, VÄND: %d (väntat 44), SPÖK: %d\n", rull, chans0, vand, spok);
        CHECK (rull == 20, "RULL ändrar antalet huvudslag");
        CHECK (chans0 == 0, "CHANS 0 spelar ändå");
        CHECK (vand == 44, "VÄND fel");
        CHECK (spok > 20 && spok < 64, "SPÖK fel");
    }

    // 12. varje mål gör något med ljudet, och håller sig under taket
    {
        bool ok = true; double worst = 0;
        for (int mal = 0; mal < kNumMal; ++mal)
        {
            Settings st; for (auto& r : st.ring) { r.mal = mal; r.djup = 1; r.farg = 0.5f; }
            Lackaget m; m.prepare (SR, 256); m.setSettings (st); m.reset();
            auto o = run (m, loop);
            double diff = 0; for (size_t i = 0; i < o.size(); ++i) diff += std::fabs (o.L[i] - loop.L[i]) + std::fabs (o.R[i] - loop.R[i]);
            diff /= (double) o.size();
            worst = std::max (worst, peak (o));
            if (diff < 0.002 || ! finite (o)) { std::printf ("  mål %s gör nästan inget (%.4f)\n", kMalNamn[mal], diff); ok = false; }
        }
        std::printf ("MÅL 2.1  alla 16 påverkar ljudet: %s, peak %.2f\n", ok ? "ja" : "NEJ", worst);
        CHECK (ok, "ett mål gör inget");
        CHECK (worst < 1.0, "över taket");
    }

    // 13. SPELA: SPOLA, BROMS, HALKA, TIDVATTEN, KOPPLING, DUELL, KICKSTART, FILL, EGET MÖNSTER, MIDI-SLAG
    {
        auto phiAfter = [&] (Settings st, double secs, const testloop::Stereo* in = nullptr, Lackaget* keep = nullptr)
        {
            Lackaget local; Lackaget& m = keep ? *keep : local;
            m.prepare (SR, 256); m.setSettings (st); m.reset();
            testloop::Stereo sil; sil.L.assign ((size_t) (SR * secs), 0.f); sil.R = sil.L;
            run (m, in ? *in : sil, 120.0);
            return m.ringVis (0).phi;
        };
        Settings base; base.ring[0].slir = 0.2f; base.grepp = 0.f;
        const float p0 = phiAfter (base, 6.0);
        Settings sp = base; sp.spola = true;
        const float p1 = phiAfter (sp, 6.0);
        std::printf ("SPOLA    phi %.2f -> %.2f\n", p0, p1);
        CHECK (std::fabs (p1) > std::fabs (p0) * 4.f, "SPOLA snurrar inte");

        Settings br = base; br.broms = true;
        const int hb = countHits (br, 0, 8.0), hn = countHits (base, 0, 8.0);
        std::printf ("BROMS    %d slag (utan broms %d)\n", hb, hn);
        CHECK (hb < hn / 2, "BROMS stannar inte");

        Settings ha = base; ha.halka = true;
        const float p2 = phiAfter (ha, 3.0);
        std::printf ("HALKA    phi %.2f\n", p2);
        CHECK (std::fabs (p2 - phiAfter (base, 3.0)) > 1.f, "HALKA gör inget");

        Settings ti = base; ti.ring[0].slir = 0.f; ti.tidvatten = 1.f; ti.tidLangd = 0;
        const float p3 = phiAfter (ti, 8.0);
        std::printf ("TIDVATTEN phi %.2f\n", p3);
        CHECK (std::fabs (p3) > 0.3f, "TIDVATTEN gör inget");

        Settings ko = base; ko.ring[1].slir = 0.f; ko.koppling = 1.f;
        Lackaget mk; phiAfter (ko, 4.0, nullptr, &mk);
        std::printf ("KOPPLING phi B %.2f\n", mk.ringVis (1).phi);
        CHECK (std::fabs (mk.ringVis (1).phi) > 1.f, "KOPPLING knuffar inte");

        Settings du = base; du.duell = 1.f; du.ring[1] = du.ring[0]; du.ring[1].mal = MalPan;
        Lackaget md; phiAfter (du, 4.0, nullptr, &md);
        std::printf ("DUELL    %d dueller\n", md.antalDueller());
        CHECK (md.antalDueller() > 5, "DUELL hittar inga samtidiga slag");

        Settings kc = base; kc.ring[0].slir = 0.9f; kc.kickstart = 1.f;
        Lackaget mc; phiAfter (kc, 8.0, &loop, &mc);
        std::printf ("KICKSTART %d kickar hittade (väntat ~17)\n", mc.antalKickar());
        CHECK (mc.antalKickar() >= 12 && mc.antalKickar() <= 22, "KICKSTART hittar inte kickarna");

        Settings fi = base; fi.fill = 1;
        const int hf = countHits (fi, 0, 8.0);
        std::printf ("FILL     %d slag (utan fill %d)\n", hf, hn);
        CHECK (hf > hn, "FILL fyller inte");

        Settings eg = base; eg.ring[0].slir = 0.f; eg.ring[0].monster = 0xFFFFu;   // alla 16 steg
        const int he = countHits (eg, 0, 8.0 - 0.001);
        Settings mo = base; mo.ring[0].slir = 0.f; mo.slagOverride = 8;
        const int hm = countHits (mo, 0, 8.0 - 0.001);
        std::printf ("EGET     %d slag (väntat 64), MIDI-SLAG 8: %d (väntat 32)\n", he, hm);
        CHECK (he == 64, "eget mönster fel");
        CHECK (hm == 32, "MIDI-SLAG fel");
    }

    std::printf (failures ? "\n%d FEL\n" : "\nALLT OK\n", failures);
    return failures ? 1 : 0;
}
