#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Licens.h"

using namespace lackaget;

LackagetProcessor::LackagetProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LACKAGET", createLayout())
{
    const juce::String ids[NumSmoothed] = { pid::hunting, pid::behorighet, pid::last, pid::ventil, pid::forangare, pid::ton,
        pid::resonans, pid::kompressor, pid::siktglas, pid::oljeretur, pid::spridning, pid::pressostat, pid::mix, pid::ut,
        pid::stopptid, pid::starttid, pid::liv, pid::storning, pid::svans };
    for (int i = 0; i < NumSmoothed; ++i) sm[(size_t) i].raw = apvts.getRawParameterValue (ids[i]);
    pMedium   = apvts.getRawParameterValue (pid::medium);
    pBorvarde = apvts.getRawParameterValue (pid::borvarde);
    pNodstopp = apvts.getRawParameterValue (pid::nodstopp);
    pSeed     = apvts.getRawParameterValue (pid::seed);

   #if LACKAGET_TEST_UNLOCKED
    licens::upplast().store (true);   // bara testverktygen, aldrig det som säljs
   #else
    if (! isDemo) licens::kontrollera();   // fullversionen: finns en giltig nyckel?
   #endif
    if (isDemo) { applyPreset (demoPresets().front()); startTimerHz (10); }
}

// ------------------------------------------------------------------ demo
const std::vector<int>& LackagetProcessor::demoPresets()
{
    static const std::vector<int> d = {
        0,
        findPreset ("SERVICE", 0),        // R134a
        findPreset ("DUBTECHNO", 17),     // R718 vatten
        findPreset ("SLÄP", 9),           // R22
        findPreset ("FILTERHAVERI", 1),   // R744
        findPreset ("FLASHGAS", 8),       // R600a
        findPreset ("LÄRLING", 1),        // R744
        findPreset ("TRANSKRITISK", 3),   // R717
    };
    return d;
}

bool LackagetProcessor::presetAllowed (int index)
{
    if (! isDemo) return index >= 0 && index < (int) presets().size();
    const auto& d = demoPresets();
    return std::find (d.begin(), d.end(), index) != d.end();
}

bool LackagetProcessor::demoOpen (const juce::String& id)
{
    return id == pid::behorighet || id == pid::mix || id == pid::ut || id == pid::nodstopp;
}

void LackagetProcessor::captureDemoLocks()
{
    demoLocked.clear();
    if (! isDemo) return;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! demoOpen (rp->getParameterID()))
                demoLocked.push_back ({ rp->getParameterID(), apvts.getRawParameterValue (rp->getParameterID())->load() });
}

void LackagetProcessor::timerCallback()
{
    // DEMO: låsta rattar går tillbaka till lägets värde, även om DAW:en automatiserar dem
    for (const auto& [id, v] : demoLocked)
        if (auto* raw = apvts.getRawParameterValue (id); raw != nullptr && std::abs (raw->load() - v) > 1.0e-4f)
            setPlain (id, v);
}

// ------------------------------------------------------------------ audio
bool LackagetProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

void LackagetProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    machine.prepare (sr, samplesPerBlock);
    scratch.setSize (2, std::max (samplesPerBlock, 32), false, false, true);
    for (auto& s : sm) { s.v.reset (sr, 0.02); s.v.setCurrentAndTargetValue (s.raw->load()); }
    Settings st; pullSettings (st, true); machine.setSettings (st); machine.reset();
    setLatencySamples (machine.latencySamples());
    notesHeld = 0;
}

void LackagetProcessor::pullSettings (Settings& s, bool snap)
{
    auto v = [&] (int i) { auto& x = sm[(size_t) i]; if (snap) x.v.setCurrentAndTargetValue (x.raw->load()); return x.v.getCurrentValue(); };
    s.medium = (int) pMedium->load(); s.borvarde = (int) pBorvarde->load(); s.seed = (uint32_t) pSeed->load();
    s.hunting = v (Hunting); s.behorighet = v (Behorighet); s.last = v (Last); s.ventil = v (Ventil);
    s.forangare = v (Forangare); s.ton = v (Ton); s.resonans = v (Resonans); s.kompressor = v (Kompressor);
    s.siktglas = v (Siktglas); s.oljeretur = v (Oljeretur); s.spridning = v (Spridning); s.pressostat = v (Pressostat);
    s.mix = v (Mix); s.ut = v (Ut); s.stopptid = v (StoppTid); s.starttid = v (StartTid);
    s.liv = v (Liv); s.storning = v (Storning); s.svans = v (Svans);
}

void LackagetProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
    for (int c = getTotalNumInputChannels(); c < chans; ++c) buffer.clear (c, 0, n);
    // fullversionen utan nyckel: ljudet går rakt igenom, utan effekt (nyckelrutan syns i panelen)
    if (! isDemo && ! licens::upplast().load (std::memory_order_relaxed)) { midi.clear(); return; }
    if (n == 0) return;

    double bpm = 120.0, ppq = freePpq; bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition(); q && pos->getIsPlaying()) { ppq = *q; playing = true; }
        }
    const double ppqPerSample = bpm / 60.0 / sr;

    for (auto& s : sm) s.v.setTargetValue (s.raw->load());

    auto midiIt = midi.cbegin();
    float* L = buffer.getWritePointer (0);
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr && scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);   // host broke its block-size promise
    if (R == nullptr) { scratch.copyFrom (0, 0, buffer, 0, 0, n); R = scratch.getWritePointer (0); }   // mono: run the right side on a copy

    constexpr int sub = 32;
    for (int p = 0; p < n; p += sub)
    {
        const int len = std::min (sub, n - p);
        for (; midiIt != midi.cend() && (*midiIt).samplePosition < p + len; ++midiIt)
        {
            const auto msg = (*midiIt).getMessage();
            if (msg.isNoteOn()) ++notesHeld;
            else if (msg.isNoteOff()) notesHeld = std::max (0, notesHeld - 1);
            else if (msg.isAllNotesOff() || msg.isAllSoundOff()) notesHeld = 0;
        }
        machine.nodstopp (pNodstopp->load() > 0.5f || notesHeld > 0);

        Settings st; pullSettings (st, false);
        machine.setSettings (st);
        machine.setTransport (bpm, ppq + p * ppqPerSample, playing);
        machine.process (L + p, R + p, len);
        for (auto& s : sm) s.v.skip (len);
    }
    if (! playing) freePpq = ppq + n * ppqPerSample;
    midi.clear();

    larm.store (machine.larmBits());
    tryck.store (machine.tryckL()); borvarde.store (machine.borvardeNu()); ventilLage.store (machine.ventilLage());
    motorVarv.store (machine.motorVarv()); grDb.store (machine.gainReductionDb()); nodstoppNu.store (machine.nodstoppAktiv());
    storningNu.store (machine.storningNu());
}

// ------------------------------------------------------------------ presets and dice
void LackagetProcessor::setPlain (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id))
    { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}

void LackagetProcessor::writeSettings (const Settings& s)
{
    setPlain (pid::medium, (float) s.medium); setPlain (pid::borvarde, (float) s.borvarde);
    setPlain (pid::hunting, s.hunting); setPlain (pid::behorighet, s.behorighet); setPlain (pid::last, s.last);
    setPlain (pid::ventil, s.ventil); setPlain (pid::forangare, s.forangare); setPlain (pid::ton, s.ton);
    setPlain (pid::resonans, s.resonans); setPlain (pid::kompressor, s.kompressor); setPlain (pid::siktglas, s.siktglas);
    setPlain (pid::oljeretur, s.oljeretur); setPlain (pid::spridning, s.spridning);
    setPlain (pid::stopptid, s.stopptid); setPlain (pid::starttid, s.starttid); setPlain (pid::seed, (float) s.seed);
    setPlain (pid::liv, s.liv); setPlain (pid::storning, s.storning); setPlain (pid::svans, s.svans);
}

void LackagetProcessor::applyPreset (int index)
{
    if (! presetAllowed (index)) return;
    demoLocked.clear();
    writeSettings (presets()[(size_t) index].s);   // MIX, UT, PRESSOSTAT och NÖDSTOPP rörs inte
    currentPreset.store (index);
    captureDemoLocks();
}

void LackagetProcessor::randomiseAll()
{
    if (isDemo) return;
    // en slumpad mall med ett slumpat köldmedium: alltid något som låter som en anläggning
    const auto& ms = mallar();
    const auto& t = ms[(size_t) rnd.nextInt ((int) ms.size())];
    writeSettings (fromMall (t, rnd.nextInt (kNumMedier), (uint32_t) rnd.nextInt (1 << 30) + 1));
    currentPreset.store (-1);
}

void LackagetProcessor::randomiseSection (int section)
{
    if (isDemo) return;
    auto r = [&] (float lo, float hi) { return lo + (hi - lo) * rnd.nextFloat(); };
    switch (section)
    {
        case 0: setPlain (pid::medium, (float) rnd.nextInt (kNumMedier)); setPlain (pid::borvarde, (float) rnd.nextInt (kNumRates));
                setPlain (pid::hunting, r (0.2f, 1.f)); setPlain (pid::behorighet, r (0.f, 0.9f)); setPlain (pid::last, r (0.2f, 0.9f));
                setPlain (pid::seed, (float) (1 + rnd.nextInt (9999))); break;
        case 1: setPlain (pid::kompressor, r (0.1f, 0.9f)); break;
        case 2: setPlain (pid::ventil, r (0.1f, 0.7f)); setPlain (pid::oljeretur, r (0.f, 0.7f)); break;
        case 3: setPlain (pid::forangare, r (0.1f, 0.9f)); setPlain (pid::ton, r (0.35f, 1.f)); setPlain (pid::resonans, r (0.f, 0.8f)); break;
        case 4: setPlain (pid::siktglas, r (0.f, 0.7f)); setPlain (pid::spridning, r (0.2f, 0.9f)); break;
        case 5: setPlain (pid::stopptid, r (0.2f, 1.5f)); setPlain (pid::starttid, r (0.3f, 1.8f)); break;
        case 6: setPlain (pid::liv, r (0.2f, 0.8f)); setPlain (pid::storning, r (0.1f, 0.7f)); setPlain (pid::svans, rnd.nextFloat() < 0.4f ? 0.f : r (0.1f, 0.6f)); break;
        default: break;
    }
    currentPreset.store (-1);
}

int LackagetProcessor::getNumPrograms() { return isDemo ? (int) demoPresets().size() : (int) presets().size(); }
int LackagetProcessor::getCurrentProgram()
{
    const int cur = currentPreset.load();
    if (! isDemo) return std::max (0, cur);
    const auto& d = demoPresets(); const auto it = std::find (d.begin(), d.end(), cur);
    return it == d.end() ? 0 : (int) (it - d.begin());
}
void LackagetProcessor::setCurrentProgram (int i)
{
    if (isDemo) { if (i >= 0 && i < (int) demoPresets().size()) applyPreset (demoPresets()[(size_t) i]); }
    else applyPreset (i);
}
const juce::String LackagetProcessor::getProgramName (int i)
{
    const int idx = isDemo ? (i >= 0 && i < (int) demoPresets().size() ? demoPresets()[(size_t) i] : 0) : i;
    if (idx < 0 || idx >= (int) presets().size()) return {};
    const auto& p = presets()[(size_t) idx];
    return juce::String::fromUTF8 ((p.cat + " / " + p.name).c_str());
}

// ------------------------------------------------------------------ editor and state
juce::AudioProcessorEditor* LackagetProcessor::createEditor() { return new LackagetEditor (*this); }

void LackagetProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void LackagetProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (isDemo) return;   // demon sparar inget: den startar alltid på fabriksinställningen
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto t = juce::ValueTree::fromXml (*xml);
            currentPreset.store ((int) t.getProperty ("preset", -1));
            apvts.replaceState (t);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LackagetProcessor(); }
