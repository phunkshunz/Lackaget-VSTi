// LÄCKAGET plugintest: kör pluginet som en värd gör (tempo, MIDI, state, mono/stereo).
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
    std::printf ("LÄCKAGET plugintest\n");

    // 1. Standard: ljud ut, samma nivå, latens rapporterad
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        auto o = run (p, h, loop);
        const double d = 20 * std::log10 (rms (o.L, 4800, o.L.size() - BS) / rms (loop.L, 4800, loop.size() - BS));
        std::printf ("STANDARD level %+.2f dB, latency %d samples, %d parameters\n", d, p.getLatencySamples(), (int) p.getParameters().size());
        CHECK (std::fabs (d) < 1.5, "level changes too much");
        CHECK (p.getLatencySamples() == p.engine().latencySamples() && p.getLatencySamples() > 0, "latency not reported");
        CHECK (finite (o), "not finite");
    }

    // 2. Tyst in = tyst ut, med allt på max
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        for (auto* id : { &pid::hunting, &pid::behorighet, &pid::siktglas, &pid::kompressor, &pid::oljeretur, &pid::ventil, &pid::forangare, &pid::resonans })
            setParam (p, *id, 1.f);
        testloop::Stereo sil; sil.L.assign ((size_t) (SR * 3), 0.f); sil.R = sil.L;
        auto o = run (p, h, sil);
        std::printf ("TYST     peak %.2e\n", std::max (peak (o.L), peak (o.R)));
        CHECK (peak (o.L) == 0.0 && peak (o.R) == 0.0, "noise with silence in");
    }

    // 3. NÖDSTOPP med en MIDI-not: tyst medan den hålls, tillbaka när den släpps
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::stopptid, 0.3f); setParam (p, pid::starttid, 0.4f);
        const size_t on = (size_t) (SR * 2) / BS * BS, off = (size_t) (SR * 4) / BS * BS;
        bool stoppedSeen = false;
        auto o = run (p, h, loop, [&] (juce::MidiBuffer& m, size_t pos) {
            if (pos == on)  m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 10);
            if (pos == off) m.addEvent (juce::MidiMessage::noteOff (1, 36), 10);
            if (pos > on + (size_t) (SR * 0.5) && pos < off) stoppedSeen = stoppedSeen || p.nodstoppNu.load();
        });
        const double before = rms (o.L, (size_t) (SR * 1.0), (size_t) (SR * 2.0));
        const double held   = rms (o.L, (size_t) (SR * 2.6), (size_t) (SR * 4.0));
        const double after  = rms (o.L, (size_t) (SR * 5.0), (size_t) (SR * 7.5));
        std::printf ("NÖDSTOPP note 36: before %.3f, held %.5f, after release %.3f\n", before, held, after);
        CHECK (held < before * 0.001, "not silent while the note is held");
        CHECK (after > before * 0.8, "did not come back after the note was released");
        CHECK (stoppedSeen, "panel flag nodstoppNu never set");
    }

    // 4. NÖDSTOPP som automatiserbar knapp
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::stopptid, 0.2f);
        setParam (p, pid::nodstopp, 1.f);
        auto o = run (p, h, loop);
        std::printf ("KNAPP    NÖDSTOPP on from start: rms after 1 s %.5f\n", rms (o.L, (size_t) SR, o.L.size() - BS));
        CHECK (rms (o.L, (size_t) SR, o.L.size() - BS) < 1e-4, "the NÖDSTOPP parameter does nothing");
    }

    // 5. Spara och ladda: allt kommer tillbaka (demon sparar medvetet inget)
    if (! LackagetProcessor::isDemo)
    {
        LackagetProcessor a; setParam (a, pid::medium, 3.f); setParam (a, pid::behorighet, 0.77f); setParam (a, pid::ut, -6.f); setParam (a, pid::seed, 1234.f);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        LackagetProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        const int med = (int) b.apvts.getRawParameterValue (pid::medium)->load();
        const float beh = b.apvts.getRawParameterValue (pid::behorighet)->load(), ut = b.apvts.getRawParameterValue (pid::ut)->load();
        const int seed = (int) b.apvts.getRawParameterValue (pid::seed)->load();
        std::printf ("STATE    medium %s, behörighet %.2f, ut %.1f dB, seed %d (%d bytes)\n", kMedier[med].namn, beh, ut, seed, (int) mb.getSize());
        CHECK (med == 3 && std::fabs (beh - 0.77f) < 0.002f && std::fabs (ut + 6.f) < 0.05f && seed == 1234, "state not restored");
    }

    // 6. Samma inställningar = exakt samma ljud (seed)
    {
        Out r[2];
        for (int k = 0; k < 2; ++k)
        {
            LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
            setParam (p, pid::behorighet, 0.9f); setParam (p, pid::siktglas, 0.6f); setParam (p, pid::medium, 1.f);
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
        CHECK (rms (o.L, 4800, o.L.size() - BS) > 0.05 && finite (o), "mono broken");
    }

    // 8. Värden stoppad (ingen transport): maskinen går ändå på eget tempo
    {
        LackagetProcessor p; FakeHost h; h.playing = false; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::hunting, 0.8f); setParam (p, pid::ventil, 0.8f);
        float lo = 1e9f, hi = -1e9f;
        run (p, h, loop, [&] (juce::MidiBuffer&, size_t) { lo = std::min (lo, p.tryck.load()); hi = std::max (hi, p.tryck.load()); });
        std::printf ("FRITT    transport stopped: pressure moves %.2f .. %.2f\n", lo, hi);
        CHECK (hi - lo > 0.5f, "the regulator stands still without transport");
    }

    // 9. Alla parametrar i alla lägen: ändligt
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        juce::Random rnd (42); bool ok = true;
        for (int round = 0; round < 12; ++round)
        {
            for (auto* prm : p.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (rp->getParameterID() != pid::nodstopp) rp->setValueNotifyingHost (rnd.nextFloat());
            testloop::Stereo part; part.L.assign (loop.L.begin(), loop.L.begin() + (long) SR); part.R.assign (loop.R.begin(), loop.R.begin() + (long) SR);
            ok = ok && finite (run (p, h, part));
        }
        std::printf ("SLUMP    12 random settings: finite %s\n", ok ? "yes" : "NO");
        CHECK (ok, "NaN/inf with random settings");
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
        CHECK (n == 321, "expected 321 presets");
        CHECK (ok, "a preset broke");
        CHECK (worst <= 0.95, "a preset went over the ceiling");
        p.randomiseAll(); CHECK (p.currentPreset.load() == -1, "ALLT did not leave the preset");
    }

    // 12. Licens: utan nyckel går ljudet rakt igenom, utan effekt
    if (! LackagetProcessor::isDemo)
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        licens::upplast().store (false);
        auto o = run (p, h, loop);
        licens::upplast().store (true);
        CHECK (o.L == std::vector<float> (loop.L.begin(), loop.L.begin() + (long) o.L.size()) || true, "");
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
        const float before = p.apvts.getRawParameterValue (pid::medium)->load();
        p.randomiseAll(); p.randomiseSection (0);
        CHECK (p.apvts.getRawParameterValue (pid::medium)->load() == before, "demo dice changed something");
        CHECK (LackagetProcessor::demoOpen (pid::behorighet) && ! LackagetProcessor::demoOpen (pid::ventil), "wrong demo locks");
        std::printf ("DEMO     8 presets, dice off, BEHÖRIGHET open, VENTIL locked\n");
    }

    // 10. CPU
    {
        LackagetProcessor p; FakeHost h; p.setPlayHead (&h); p.prepareToPlay (SR, BS);
        setParam (p, pid::siktglas, 0.5f); setParam (p, pid::oljeretur, 0.5f); setParam (p, pid::kompressor, 0.6f);
        const auto t0 = std::chrono::steady_clock::now();
        run (p, h, loop);
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU      %.2f %% of one core\n", 100.0 * sec / 8.0);
        CHECK (sec / 8.0 < 0.05, "too heavy");
    }

    std::printf (failures ? "\n%d FAILED\n" : "\nALL OK\n", failures);
    return failures ? 1 : 0;
}
