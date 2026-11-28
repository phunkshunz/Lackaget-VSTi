// LÄCKAGET 2 plugintest: kör pluginet som en värd gör (tempo, MIDI, state, mono/stereo).
#include "PluginProcessor.h"
#include "Licens.h"
#include "TestLoop.h"
#include <chrono>
#include <cstdio>

using namespace lackaget;

static int failures = 0;
#define CHECK(c, msg) do { if (! (c)) { std::printf ("  FAIL: %s\n", msg); ++failures; } } while (0)

struct FakeHost : juce::AudioPlayHead
{
    double bpm = 128.0, ppq = 0.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setIsPlaying (playing); p.setPpqPosition (ppq); return p;
    }
};

static constexpr double SR = 48000.0;
static constexpr int BS = 512;

struct Out { std::vector<float> L, R; };

static Out run (LackagetProcessor& p, FakeHost& h, const testloop::Stereo& in, std::function<void (juce::MidiBuffer&, size_t)> midiAt = {})
{
    Out o; o.L.resize (in.size()); o.R.resize (in.size());
    const int ch = p.getTotalNumOutputChannels();
    juce::AudioBuffer<float> buf (ch, BS);
    juce::MidiBuffer midi;
    for (size_t pos = 0; pos + BS <= in.size(); pos += BS)
    {
        buf.copyFrom (0, 0, in.L.data() + pos, BS);
        if (ch > 1) buf.copyFrom (1, 0, in.R.data() + pos, BS);
        midi.clear();
        if (midiAt) midiAt (midi, pos);
        h.ppq = (double) pos * h.bpm / 60.0 / SR;
        p.processBlock (buf, midi);
        std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + BS, o.L.begin() + (long) pos);
        std::copy (buf.getReadPointer (ch > 1 ? 1 : 0), buf.getReadPointer (ch > 1 ? 1 : 0) + BS, o.R.begin() + (long) pos);
    }
    return o;
}

static double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) (b - a)); }
static double peak (const std::vector<float>& x) { double m = 0; for (float v : x) m = std::max (m, (double) std::fabs (v)); return m; }
static bool finite (const Out& o) { for (size_t i = 0; i < o.L.size(); ++i) if (! std::isfinite (o.L[i]) || ! std::isfinite (o.R[i])) return false; return true; }
static void setParam (LackagetProcessor& p, const juce::String& id, float plainValue)
{ auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue)); }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto loop = testloop::techno (SR, 128.0, 8.0);
    std::printf ("LÄCKAGET 2 (SLIRA) plugintest\n");

    // 1. Standard: ljud ut, gaten jobbar, ingen latens
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        auto o = run (p, h, loop);
        const double d = 20 * std::log10 (rms (o.L, 4800, o.L.size() - BS) / rms (loop.L, 4800, loop.size() - BS));
        std::printf ("STANDARD level %+.2f dB, latency %d samples, %d parameters\n", d, p.getLatencySamples(), (int) p.getParameters().size());
        CHECK (d < -1.0 && d > -18.0, "level wrong");
        CHECK (p.getLatencySamples() == 0, "latency should be 0");
        CHECK (finite (o), "not finite");
        CHECK (p.vis[0].hits.load() > 20, "ring A never hit");
    }

    // 2. Tyst in = tyst ut, med allt på max
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        for (int r = 0; r < kNumRingar; ++r) { setParam (p, pid::ring (r, "slir"), 1.f); setParam (p, pid::ring (r, "djup"), 1.f); setParam (p, pid::ring (r, "mal"), (float) (8 + r * 2));
                                               setParam (p, pid::ring (r, "rull"), 4.f); setParam (p, pid::ring (r, "spok"), 1.f); }
        setParam (p, pid::stok, 1.f); setParam (p, pid::eko, 1.f); setParam (p, pid::os, 1.f); setParam (p, pid::motor, 1.f);
        testloop::Stereo sil; sil.L.assign ((size_t) (SR * 3), 0.f); sil.R = sil.L;
        auto o = run (p, h, sil);
        std::printf ("TYST     peak %.2e\n", std::max (peak (o.L), peak (o.R)));
        CHECK (peak (o.L) == 0.0 && peak (o.R) == 0.0, "noise with silence in");
    }

    // 3. LÅS med en MIDI-not: ringarna drar tillbaka till rutnätet, släpps när noten släpps
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::ring (0, "slir"), 0.9f); setParam (p, pid::grepp, 0.f);
        const size_t on = (size_t) (SR * 4) / BS * BS, off = (size_t) (SR * 6) / BS * BS;
        float lockHeld = 0.f, phiHeld = 99.f, lockAfter = 1.f;
        run (p, h, loop, [&] (juce::MidiBuffer& m, size_t pos) {
            if (pos == on)  m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 10);
            if (pos == off) m.addEvent (juce::MidiMessage::noteOff (1, 36), 10);
            if (pos == off - BS) { lockHeld = p.lockNu.load(); phiHeld = p.vis[0].phi.load(); }
            if (pos == off + (size_t) SR / BS * BS) lockAfter = p.lockNu.load();
        });
        std::printf ("LÅS/MIDI held: lock %.2f phi %.3f, after release: lock %.2f\n", lockHeld, phiHeld, lockAfter);
        CHECK (lockHeld > 0.99f && std::fabs (phiHeld) < 0.01f, "MIDI note does not lock");
        CHECK (lockAfter < 0.01f, "does not let go after the note");
    }


    // 3b. 2.1 MIDI: C#1 = SPOLA, D1 = BROMS, C3+ = SLAG på ring A. EGET MÖNSTER sparas i låten.
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        const size_t on = (size_t) (SR * 1) / BS * BS;
        float spola = 0.f, broms = 0.f, lockAt = 1.f;
        run (p, h, loop, [&] (juce::MidiBuffer& m, size_t pos) {
            if (pos == on) { m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 0); m.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0); }
            if (pos == on + (size_t) (SR * 4) / BS * BS) { spola = p.spolaNu.load(); broms = p.bromsNu.load(); lockAt = p.lockNu.load(); }
        });
        std::printf ("MIDI 2.1 SPOLA %.2f, BROMS %.2f, LÅS %.2f\n", spola, broms, lockAt);
        CHECK (spola > 0.5f && broms > 0.5f && lockAt < 0.01f, "MIDI SPOLA/BROMS wrong (or they triggered LÅS)");
        if (! LackagetProcessor::isDemo)
        {
            p.setMonster (1, 0b1011u);
            juce::MemoryBlock mb; p.getStateInformation (mb);
            LackagetProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
            std::printf ("EGET     mönster tillbaka: %u\n", b.monsterNu (1));
            CHECK (b.monsterNu (1) == 0b1011u, "custom pattern not saved");
            b.applyPreset (5); CHECK (b.monsterNu (1) == 0, "preset did not clear the custom pattern");
        }
    }

    // 3c. SCENER och Launch Control
    if (! LackagetProcessor::isDemo)
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::scentid, 0.f);   // DIREKT
        setParam (p, pid::ring (3, "djup"), 0.8f); setParam (p, pid::ring (0, "steg"), 9.f); p.setMonster (2, 0b101u);
        p.sparaScen (1);
        setParam (p, pid::ring (3, "djup"), 0.1f); setParam (p, pid::ring (0, "steg"), 16.f); p.setMonster (2, 0);
        p.hamtaScen (1);
        const float dj = p.apvts.getRawParameterValue (pid::ring (3, "djup"))->load();
        const int st = (int) p.apvts.getRawParameterValue (pid::ring (0, "steg"))->load();
        std::printf ("SCEN     djup D %.2f, steg A %d, mönster C %u, aktiv %d\n", dj, st, p.monsterNu (2), p.scenNu());
        CHECK (std::fabs (dj - 0.8f) < 0.01f && st == 9 && p.monsterNu (2) == 0b101u && p.scenNu() == 1, "scene recall wrong");
        juce::MemoryBlock mb; p.getStateInformation (mb);
        LackagetProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (b.harScen (1) && ! b.harScen (0), "scenes not saved in the song");

        // Launch Control XL: CC 13 (övre raden, första ratten) = SLIR ring A, paddar 57 = SCEN 1
        setParam (p, pid::lcmode, 2.f);
        juce::AudioBuffer<float> buf (2, BS); buf.clear(); juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::controllerEvent (1, 13, 127), 0);
        m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 127), 1);
        p.processBlock (buf, m);
        p.tickForTest();
        const float sl = p.apvts.getRawParameterValue (pid::ring (0, "slir"))->load();
        std::printf ("LAUNCH   XL CC13 -> SLIR A %.2f, pad 57 -> scen %d\n", sl, p.scenNu());
        CHECK (sl > 0.99f, "Launch Control CC not mapped");
    }

    // 4. LÅS som automatiserbar knapp
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::ring (1, "slir"), -0.8f); setParam (p, pid::las, 1.f);
        run (p, h, loop);
        std::printf ("KNAPP    LÅS: phi B %.4f\n", p.vis[1].phi.load());
        CHECK (std::fabs (p.vis[1].phi.load()) < 0.01f, "the LÅS parameter does nothing");
    }

    // 5. Spara och ladda: allt kommer tillbaka (demon sparar medvetet inget)
    if (! LackagetProcessor::isDemo)
    {
        LackagetProcessor a; setParam (a, pid::ring (1, "steg"), 11.f); setParam (a, pid::ring (2, "slir"), -0.42f);
        setParam (a, pid::ring (2, "rull"), 3.f); setParam (a, pid::ring (0, "vand"), 1.f); setParam (a, pid::os, 0.66f);
        setParam (a, pid::ring (0, "mal"), 3.f); setParam (a, pid::ut, -6.f); setParam (a, pid::seed, 1234.f);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        LackagetProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        auto g = [&] (const juce::String& id) { return b.apvts.getRawParameterValue (id)->load(); };
        std::printf ("STATE    steg B %d, slir C %.2f, mål A %d, ut %.1f, seed %d (%d bytes)\n", (int) g (pid::ring (1, "steg")),
                     g (pid::ring (2, "slir")), (int) g (pid::ring (0, "mal")), g (pid::ut), (int) g (pid::seed), (int) mb.getSize());
        CHECK ((int) g (pid::ring (1, "steg")) == 11 && std::fabs (g (pid::ring (2, "slir")) + 0.42f) < 0.002f && (int) g (pid::ring (0, "mal")) == 3
               && std::fabs (g (pid::ut) + 6.f) < 0.05f && (int) g (pid::seed) == 1234, "state not restored");
        CHECK ((int) g (pid::ring (2, "rull")) == 3 && g (pid::ring (0, "vand")) > 0.5f && std::fabs (g (pid::os) - 0.66f) < 0.002f, "2.1 state not restored");
        // en låt sparad med LÄCKAGET 1 (annan tagg) kraschar inte och ger standardläget
        juce::XmlElement old ("LACKAGET"); old.setAttribute ("preset", 5);
        juce::MemoryBlock ob; juce::AudioProcessor::copyXmlToBinary (old, ob);
        LackagetProcessor c; c.setStateInformation (ob.getData(), (int) ob.getSize());
        CHECK ((int) c.apvts.getRawParameterValue (pid::ring (0, "steg"))->load() == 16, "old LÄCKAGET 1 state changed things");
    }

    // 6. Samma inställningar = exakt samma ljud (seed)
    {
        Out r[2];
        for (int k = 0; k < 2; ++k)
        {
            LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
            setParam (p, pid::stok, 0.6f); setParam (p, pid::ring (0, "slir"), 0.5f);
            r[k] = run (p, h, loop);
        }
        CHECK (r[0].L == r[1].L, "two renders with the same settings differ");
        std::printf ("SEED     two renders identical: %s\n", r[0].L == r[1].L ? "yes" : "no");
    }

    // 7. Mono-spår fungerar
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h);
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        CHECK (p.setBusesLayout (layout), "mono layout refused");
        p.prepareToPlay (SR, BS);
        auto o = run (p, h, loop);
        std::printf ("MONO     rms %.3f, finite %s\n", rms (o.L, 4800, o.L.size() - BS), finite (o) ? "yes" : "NO");
        CHECK (rms (o.L, 4800, o.L.size() - BS) > 0.02 && finite (o), "mono broken");
    }

    // 8. Värden stoppad (ingen transport): ringarna går ändå på eget tempo
    {
        LackagetProcessor p; FakeHost h; h.playing = false; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        run (p, h, loop);
        std::printf ("FRITT    transport stopped: %d hits on ring A\n", p.vis[0].hits.load());
        CHECK (p.vis[0].hits.load() > 20, "the rings stand still without transport");
    }

    // 9. Alla parametrar slumpade: ändligt och under taket
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        juce::Random rnd (42); bool ok = true; double worst = 0;
        for (int round = 0; round < 16; ++round)
        {
            for (auto* prm : p.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (rp->getParameterID() != pid::ut) rp->setValueNotifyingHost (rnd.nextFloat());
            testloop::Stereo part; part.L.assign (loop.L.begin(), loop.L.begin() + (long) SR); part.R.assign (loop.R.begin(), loop.R.begin() + (long) SR);
            auto o = run (p, h, part);
            ok = ok && finite (o); worst = std::max ({ worst, peak (o.L), peak (o.R) });
        }
        std::printf ("SLUMP    16 random settings: finite %s, peak %.2f\n", ok ? "yes" : "NO", worst);
        CHECK (ok, "NaN/inf with random settings");
        CHECK (worst < 1.0, "over the ceiling");
    }

    // 11. Alla lägen: rätt antal, ändligt, under taket
    if (! LackagetProcessor::isDemo)
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        const int n = (int) presets().size(); bool ok = true; double worst = 0;
        testloop::Stereo part; part.L.assign (loop.L.begin(), loop.L.begin() + (long) (SR * 0.5)); part.R.assign (loop.R.begin(), loop.R.begin() + (long) (SR * 0.5));
        for (int i = 0; i < n; ++i)
        {
            p.applyPreset (i);
            auto o = run (p, h, part);
            ok = ok && finite (o) && p.currentPreset.load() == i;
            worst = std::max ({ worst, peak (o.L), peak (o.R) });
        }
        std::printf ("LÄGEN    %d presets in %d categories: finite %s, highest peak %.2f\n", n, (int) presetCats().size(), ok ? "yes" : "NO", worst);
        CHECK (n == 221, "expected 221 presets");
        CHECK (ok, "a preset broke");
        CHECK (worst <= 0.95, "a preset went over the ceiling");
        p.randomiseAll(); CHECK (p.currentPreset.load() == -1, "ALLT did not leave the preset");
        p.applyPreset (3); p.randomiseRing (1); CHECK (p.currentPreset.load() == -1, "ring dice did not leave the preset");
    }

    // 12. Licens: utan nyckel går ljudet rakt igenom, utan effekt
    if (! LackagetProcessor::isDemo)
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        licens::upplast().store (false);
        auto o = run (p, h, loop);
        licens::upplast().store (true);
        double err = 0; for (size_t i = 0; i + BS <= o.L.size(); ++i) err = std::max (err, (double) std::fabs (o.L[i] - loop.L[i]));
        std::printf ("LICENS   locked: dry passes through (max diff %.1e)\n", err);
        CHECK (err < 1e-7, "locked version does not pass the dry signal");
    }

    // 13. Demo: 8 lägen, tärningarna gör inget, låsta rattar finns
    if (LackagetProcessor::isDemo)
    {
        LackagetProcessor p;
        CHECK (p.getNumPrograms() == 8, "demo should have 8 presets");
        CHECK (! LackagetProcessor::presetAllowed (5), "demo allows a full-version preset");
        const float before = p.apvts.getRawParameterValue (pid::ring (1, "steg"))->load();
        p.randomiseAll(); p.randomiseRing (1); p.randomiseGlid();
        CHECK (p.apvts.getRawParameterValue (pid::ring (1, "steg"))->load() == before, "demo dice changed something");
        CHECK (LackagetProcessor::demoOpen (pid::ring (0, "slir")) && ! LackagetProcessor::demoOpen (pid::ring (1, "slir")), "wrong demo locks");
        std::printf ("DEMO     8 presets, dice off, RING A SLIR open, RING B SLIR locked\n");
    }

    // 10. CPU
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::ring (0, "mal"), 3.f); setParam (p, pid::ring (1, "mal"), 2.f); setParam (p, pid::stok, 0.5f);
        const auto t0 = std::chrono::steady_clock::now();
        run (p, h, loop);
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU      %.2f %% of one core\n", 100.0 * sec / 8.0);
        CHECK (sec / 8.0 < 0.05, "too heavy");
    }

    std::printf (failures ? "\n%d FAILED\n" : "\nALL OK\n", failures);
    return failures ? 1 : 0;
}
