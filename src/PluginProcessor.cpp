#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Licens.h"

using namespace lackaget;

namespace
{
const char* const kSmoothRing[] = { "vrid", "djup", "slir", "drag", "kant", "svans", "farg", "chans", "spok" };
}

LackagetProcessor::LackagetProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LACKAGET2", createLayout())
{
    int k = 0;
    for (int r = 0; r < kNumRingar; ++r)
    {
        for (const auto* n : kSmoothRing) sm[(size_t) k++].raw = apvts.getRawParameterValue (pid::ring (r, n));
        ri[(size_t) r].steg = apvts.getRawParameterValue (pid::ring (r, "steg"));
        ri[(size_t) r].slag = apvts.getRawParameterValue (pid::ring (r, "slag"));
        ri[(size_t) r].takt = apvts.getRawParameterValue (pid::ring (r, "takt"));
        ri[(size_t) r].mal  = apvts.getRawParameterValue (pid::ring (r, "mal"));
        ri[(size_t) r].rull = apvts.getRawParameterValue (pid::ring (r, "rull"));
        ri[(size_t) r].vand = apvts.getRawParameterValue (pid::ring (r, "vand"));
    }
    for (const auto* id : { &pid::grepp, &pid::accent, &pid::stok, &pid::eko, &pid::mix, &pid::ut, &pid::os, &pid::motor, &pid::bredd, &pid::avfrost,
                            &pid::tidvatten, &pid::troghet, &pid::koppling, &pid::duell, &pid::kickstart, &pid::tryckvakt, &pid::platx, &pid::platy })
        sm[(size_t) k++].raw = apvts.getRawParameterValue (*id);
    jassert (k == NumSmoothed);
    pAccentSlag = apvts.getRawParameterValue (pid::accentslag);
    pLas  = apvts.getRawParameterValue (pid::las);
    pSeed = apvts.getRawParameterValue (pid::seed);
    pSpola = apvts.getRawParameterValue (pid::spola); pBroms = apvts.getRawParameterValue (pid::broms);
    pHalka = apvts.getRawParameterValue (pid::halka); pTidLangd = apvts.getRawParameterValue (pid::tidlangd);
    pFill = apvts.getRawParameterValue (pid::fill);
    pScentid = apvts.getRawParameterValue (pid::scentid); pLcmode = apvts.getRawParameterValue (pid::lcmode);
    for (auto& c : cc) c.store (-1);

   #if LACKAGET_TEST_UNLOCKED
    licens::upplast().store (true);   // bara testverktygen, aldrig det som säljs
   #else
    if (! isDemo) licens::kontrollera();   // fullversionen: finns en giltig nyckel?
   #endif
    if (isDemo) applyPreset (demoPresets().front());
    startTimerHz (30);   // demolås, SCENER och Launch Control
}

// ------------------------------------------------------------------ demo
const std::vector<int>& LackagetProcessor::demoPresets()
{
    static const std::vector<int> d = {
        0,
        findPreset ("GRUNDGATE", 0),
        findPreset ("DUBGATE", 3),
        findPreset ("HALKA", 1),
        findPreset ("BLANKIS", 0),
        findPreset ("POLYRYTM", 2),
        findPreset ("PINGPONG", 5),
        findPreset ("STÖKIGT", 4),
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
    return id == pid::ring (0, "slir") || id == pid::grepp || id == pid::mix || id == pid::ut || id == pid::las || id == pid::os
        || id == pid::spola || id == pid::broms || id == pid::halka || id == pid::platx || id == pid::platy;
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
    applyCC();
    if (const int sc = pendingScene.exchange (-1); sc >= 0) hamtaScen (sc);
    stepMorph();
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
    for (auto& s : sm) { s.v.reset (sr, 0.03); s.v.setCurrentAndTargetValue (s.raw->load()); }
    Settings st; pullSettings (st, true); machine.setSettings (st); machine.reset();
    setLatencySamples (0);
    notesLas = notesSpola = notesBroms = notesHalka = slagNote = 0;
}

void LackagetProcessor::pullSettings (Settings& s, bool snap)
{
    auto v = [&] (int i) { auto& x = sm[(size_t) i]; if (snap) x.v.setCurrentAndTargetValue (x.raw->load()); return x.v.getCurrentValue(); };
    int k = 0;
    for (int r = 0; r < kNumRingar; ++r)
    {
        auto& ring = s.ring[(size_t) r];
        ring.steg = (int) ri[(size_t) r].steg->load();
        ring.slag = std::min ((int) ri[(size_t) r].slag->load(), ring.steg);
        ring.takt = (int) ri[(size_t) r].takt->load();
        ring.mal  = (int) ri[(size_t) r].mal->load();
        ring.vrid = v (k++); ring.djup = v (k++); ring.slir = v (k++); ring.drag = v (k++); ring.kant = v (k++); ring.svans = v (k++);
        ring.farg = v (k++); ring.chans = v (k++); ring.spok = v (k++);
        ring.rull = (int) ri[(size_t) r].rull->load();
        ring.vand = ri[(size_t) r].vand->load() > 0.5f;
    }
    s.grepp = v (k++); s.accent = v (k++); s.stok = v (k++); s.eko = v (k++); s.mix = v (k++); s.ut = v (k++);
    s.os = v (k++); s.motor = v (k++); s.bredd = v (k++); s.avfrost = v (k++);
    s.tidvatten = v (k++); s.troghet = v (k++); s.koppling = v (k++); s.duell = v (k++); s.kickstart = v (k++); s.tryckvakt = v (k++);
    s.platX = v (k++); s.platY = v (k++);
    s.accentSlag = (int) pAccentSlag->load();
    s.las = pLas->load() > 0.5f || notesLas > 0;
    s.spola = pSpola->load() > 0.5f || notesSpola > 0;
    s.broms = pBroms->load() > 0.5f || notesBroms > 0;
    s.halka = pHalka->load() > 0.5f || notesHalka > 0;
    s.tidLangd = (int) pTidLangd->load(); s.fill = (int) pFill->load();
    s.slagOverride = slagNote;
    for (int r = 0; r < kNumRingar; ++r) s.ring[(size_t) r].monster = monster[(size_t) r].load();
    s.seed = (uint32_t) pSeed->load();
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
    bpmNu.store (bpm);
    const double ppqPerSample = bpm / 60.0 / sr;

    for (auto& s : sm) s.v.setTargetValue (s.raw->load());

    auto midiIt = midi.cbegin();
    float* L = buffer.getWritePointer (0);
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr && scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);
    if (R == nullptr) { scratch.copyFrom (0, 0, buffer, 0, 0, n); R = scratch.getWritePointer (0); }   // mono: höger på en kopia

    constexpr int sub = 32;
    for (int p = 0; p < n; p += sub)
    {
        const int len = std::min (sub, n - p);
        for (; midiIt != midi.cend() && (*midiIt).samplePosition < p + len; ++midiIt)
        {
            // MIDI: C#1 (37) SPOLA, D1 (38) BROMS, D#1 (39) HALKA, C3 och uppåt (60-91) = SLAG på ring A,
            // alla andra noter = LÅS. Allt gäller medan noten hålls.
            const auto msg = (*midiIt).getMessage();
            const int lc = (int) pLcmode->load();
            // Launch Control-paddar: 1-4 = LÅS, SPOLA, BROMS, HALKA. 5-8 = SCEN 1-4
            static const int lcPads[2][8] = { { 9, 10, 11, 12, 25, 26, 27, 28 }, { 41, 42, 43, 44, 57, 58, 59, 60 } };
            int pad = -1;
            if (lc > 0 && (msg.isNoteOn() || msg.isNoteOff()))
                for (int k = 0; k < 8; ++k) if (lcPads[lc - 1][k] == msg.getNoteNumber()) pad = k;
            if (msg.isController()) cc[(size_t) msg.getControllerNumber()].store (msg.getControllerValue());
            if (pad >= 4) { if (msg.isNoteOn()) pendingScene.store (pad - 4); continue; }
            if (pad < 0 && msg.isNoteOn() && msg.getNoteNumber() >= 40 && msg.getNoteNumber() <= 43 && lc == 0) { pendingScene.store (msg.getNoteNumber() - 40); continue; }
            if (pad < 0 && msg.isNoteOff() && msg.getNoteNumber() >= 40 && msg.getNoteNumber() <= 43 && lc == 0) continue;
            const int padNote[4] = { 0, 37, 38, 39 };
            auto counter = [this] (int note) -> int*
            {
                if (note == 0) return &notesLas;
                if (note == 37) return &notesSpola;
                if (note == 38) return &notesBroms;
                if (note == 39) return &notesHalka;
                if (note >= 60 && note <= 91) return nullptr;
                return &notesLas;
            };
            const int note = pad >= 0 ? padNote[pad] : msg.getNoteNumber();
            if (msg.isNoteOn())
            {
                if (auto* c = counter (note)) ++*c;
                else slagNote = note - 59;
            }
            else if (msg.isNoteOff())
            {
                if (auto* c = counter (note)) *c = std::max (0, *c - 1);
                else if (slagNote == note - 59) slagNote = 0;
            }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff()) notesLas = notesSpola = notesBroms = notesHalka = slagNote = 0;
        }
        Settings st; pullSettings (st, false);
        machine.setSettings (st);
        machine.setTransport (bpm, ppq + p * ppqPerSample, playing);
        machine.process (L + p, R + p, len);
        for (auto& s : sm) s.v.skip (len);
    }
    if (chans == 1) { for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]); }   // mono: summera
    if (! playing) freePpq = ppq + n * ppqPerSample;
    midi.clear();

    for (int r = 0; r < kNumRingar; ++r)
    {
        const auto v = machine.ringVis (r);
        vis[(size_t) r].phi.store (v.phi); vis[(size_t) r].q.store (v.q); vis[(size_t) r].env.store (v.env); vis[(size_t) r].hits.store (v.hits);
    }
    lockNu.store (machine.lockAmount());
    spolaNu.store (machine.spolaNu()); bromsNu.store (machine.bromsNu()); halkaNu.store (machine.halkaNu());
    fillNu.store (machine.fillAktiv());
    ppqNu.store (ppq + n * ppqPerSample);
}

// ------------------------------------------------------------------ presets and dice
void LackagetProcessor::setPlain (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id))
    { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}

void LackagetProcessor::writeSettings (const Settings& s)
{
    for (int r = 0; r < kNumRingar; ++r)
    {
        const auto& ring = s.ring[(size_t) r];
        setPlain (pid::ring (r, "steg"), (float) ring.steg); setPlain (pid::ring (r, "slag"), (float) ring.slag);
        setPlain (pid::ring (r, "takt"), (float) ring.takt); setPlain (pid::ring (r, "mal"), (float) ring.mal);
        setPlain (pid::ring (r, "vrid"), ring.vrid); setPlain (pid::ring (r, "djup"), ring.djup);
        setPlain (pid::ring (r, "slir"), ring.slir); setPlain (pid::ring (r, "drag"), ring.drag);
        setPlain (pid::ring (r, "kant"), ring.kant); setPlain (pid::ring (r, "svans"), ring.svans);
        setPlain (pid::ring (r, "farg"), ring.farg); setPlain (pid::ring (r, "rull"), (float) ring.rull);
        setPlain (pid::ring (r, "chans"), ring.chans); setPlain (pid::ring (r, "spok"), ring.spok);
        setPlain (pid::ring (r, "vand"), ring.vand ? 1.f : 0.f);
    }
    setPlain (pid::grepp, s.grepp); setPlain (pid::accent, s.accent); setPlain (pid::accentslag, (float) s.accentSlag);
    setPlain (pid::stok, s.stok); setPlain (pid::eko, s.eko); setPlain (pid::seed, (float) s.seed);
    setPlain (pid::motor, s.motor); setPlain (pid::bredd, s.bredd); setPlain (pid::avfrost, s.avfrost);   // ÖS rörs inte: den är din
}

void LackagetProcessor::setMonster (int ring, uint32_t mask)
{
    if (ring < 0 || ring >= kNumRingar) return;
    monster[(size_t) ring].store (mask);
    apvts.state.setProperty ("monster" + juce::String (ring + 1), (juce::int64) mask, nullptr);
}

void LackagetProcessor::applyPreset (int index)
{
    if (! presetAllowed (index)) return;
    demoLocked.clear();
    for (int r = 0; r < kNumRingar; ++r) setMonster (r, 0);
    writeSettings (presets()[(size_t) index].s);   // MIX, UT och LÅS rörs inte
    currentPreset.store (index);
    captureDemoLocks();
}

void LackagetProcessor::randomiseAll()
{
    if (isDemo) return;
    // en slumpad mall med eget frö: alltid något som grooveer
    const auto& ms = mallar();
    for (int r = 0; r < kNumRingar; ++r) setMonster (r, 0);
    writeSettings (fromMall (ms[(size_t) rnd.nextInt ((int) ms.size())], (uint32_t) rnd.nextInt (1 << 30) + 7));
    currentPreset.store (-1);
}

void LackagetProcessor::randomiseRing (int r)
{
    if (isDemo || r < 0 || r >= kNumRingar) return;
    auto f = [&] (float lo, float hi) { return lo + (hi - lo) * rnd.nextFloat(); };
    static const int stegVal[] = { 5, 7, 9, 11, 12, 13, 15, 16, 16, 16, 24, 32 };
    const int steg = stegVal[rnd.nextInt ((int) std::size (stegVal))];
    setMonster (r, 0);
    setPlain (pid::ring (r, "steg"), (float) steg);
    setPlain (pid::ring (r, "slag"), (float) juce::jlimit (1, steg - 1, juce::roundToInt ((float) steg * f (0.2f, 0.55f))));
    static const int taktVal[] = { 0, 1, 2, 2, 2, 3, 4, 4 };
    setPlain (pid::ring (r, "takt"), (float) taktVal[rnd.nextInt ((int) std::size (taktVal))]);
    setPlain (pid::ring (r, "vrid"), (float) rnd.nextInt (steg) / (float) steg);
    setPlain (pid::ring (r, "djup"), f (0.4f, 1.f));
    setPlain (pid::ring (r, "slir"), f (0.05f, 0.6f) * (rnd.nextBool() ? 1.f : -1.f));
    setPlain (pid::ring (r, "drag"), f (-0.3f, 0.3f));
    setPlain (pid::ring (r, "kant"), f (0.3f, 1.f));
    setPlain (pid::ring (r, "svans"), f (0.1f, 0.8f));
    setPlain (pid::ring (r, "farg"), f (0.1f, 0.9f));
    setPlain (pid::ring (r, "rull"), (float) (rnd.nextFloat() < 0.7f ? 1 : 2 + rnd.nextInt (3)));
    setPlain (pid::ring (r, "chans"), rnd.nextFloat() < 0.6f ? 1.f : f (0.6f, 1.f));
    setPlain (pid::ring (r, "spok"), rnd.nextFloat() < 0.6f ? 0.f : f (0.1f, 0.6f));
    setPlain (pid::ring (r, "vand"), rnd.nextFloat() < 0.12f ? 1.f : 0.f);
    currentPreset.store (-1);   // MÅL behålls: man väljer själv vad ringen ska styra
}

void LackagetProcessor::randomiseGlid()
{
    if (isDemo) return;
    auto f = [&] (float lo, float hi) { return lo + (hi - lo) * rnd.nextFloat(); };
    setPlain (pid::grepp, f (0.f, 1.f)); setPlain (pid::accent, f (0.1f, 0.6f));
    setPlain (pid::accentslag, (float) (3 + rnd.nextInt (5)));
    setPlain (pid::stok, rnd.nextFloat() < 0.5f ? f (0.f, 0.1f) : f (0.1f, 0.6f));
    setPlain (pid::eko, f (0.2f, 0.8f)); setPlain (pid::seed, (float) (1 + rnd.nextInt (9999)));
    setPlain (pid::motor, rnd.nextFloat() < 0.5f ? 0.f : f (0.1f, 0.6f)); setPlain (pid::bredd, f (0.f, 0.7f)); setPlain (pid::avfrost, f (0.f, 0.8f));
    currentPreset.store (-1);
}

void LackagetProcessor::randomiseSpela()
{
    if (isDemo) return;
    auto f = [&] (float lo, float hi) { return lo + (hi - lo) * rnd.nextFloat(); };
    setPlain (pid::tidvatten, rnd.nextFloat() < 0.4f ? 0.f : f (0.2f, 0.8f)); setPlain (pid::tidlangd, (float) rnd.nextInt (kNumTidLangd));
    setPlain (pid::troghet, f (0.f, 0.7f)); setPlain (pid::koppling, rnd.nextFloat() < 0.5f ? 0.f : f (0.1f, 0.7f));
    setPlain (pid::duell, f (0.f, 0.7f)); setPlain (pid::kickstart, rnd.nextFloat() < 0.5f ? 0.f : f (0.2f, 0.9f));
    setPlain (pid::tryckvakt, f (0.f, 0.6f)); setPlain (pid::fill, (float) rnd.nextInt (kNumFill));
    currentPreset.store (-1);
}

// ------------------------------------------------------------------ SCENER
bool LackagetProcessor::scenParam (const juce::String& id)
{
    // allt som formar ljudet. Inte MIX, UT, live-knapparna, plattan eller inställningarna
    for (const auto* x : { &pid::mix, &pid::ut, &pid::las, &pid::spola, &pid::broms, &pid::halka, &pid::platx, &pid::platy,
                           &pid::scentid, &pid::lcmode })
        if (id == *x) return false;
    return true;
}

void LackagetProcessor::sparaScen (int i)
{
    if (i < 0 || i >= 4 || isDemo) return;
    auto& sc = scener[(size_t) i];
    sc.clear();
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p); rp && scenParam (rp->getParameterID()))
            sc.push_back ({ rp->getParameterID(), rp->getValue() });
    for (int r = 0; r < kNumRingar; ++r) sc.push_back ({ "monster" + juce::String (r + 1), (double) monster[(size_t) r].load() });
    aktivScen.store (i);
}

void LackagetProcessor::hamtaScen (int i)
{
    if (! harScen (i) || isDemo) return;
    static const double takter[] = { 0.0, 1.0, 2.0, 4.0, 8.0 };
    const double bars = takter[juce::jlimit (0, 4, (int) pScentid->load())];
    morph.clear();
    for (const auto& [id, v] : scener[(size_t) i])
    {
        if (id.startsWith ("monster")) { setMonster (id.getTrailingIntValue() - 1, (uint32_t) v); continue; }
        auto* rp = apvts.getParameter (id);
        if (rp == nullptr) continue;
        const bool steg = dynamic_cast<juce::AudioParameterFloat*> (rp) == nullptr;   // heltal, val och knappar byts direkt
        if (bars <= 0.0 || steg) { rp->beginChangeGesture(); rp->setValueNotifyingHost ((float) v); rp->endChangeGesture(); }
        else morph.push_back ({ id, rp->getValue(), (float) v });
    }
    morphLen = bars * 4.0 * 60.0 / juce::jmax (20.0, bpmNu.load()) * 1000.0;
    morphStart = juce::Time::getMillisecondCounterHiRes();
    aktivScen.store (i);
    currentPreset.store (-1);
}

void LackagetProcessor::stepMorph()
{
    if (morph.empty()) return;
    const double t = morphLen <= 0 ? 1.0 : juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - morphStart) / morphLen);
    const float e = (float) (t * t * (3.0 - 2.0 * t));   // mjuk start och landning
    for (const auto& m : morph)
        if (auto* rp = apvts.getParameter (m.id)) rp->setValueNotifyingHost (m.from + (m.to - m.from) * e);
    if (t >= 1.0) morph.clear();
}

// ------------------------------------------------------------------ Launch Control
void LackagetProcessor::applyCC()
{
    const int lc = (int) pLcmode->load();
    if (lc == 0) return;
    // original: övre rattar CC 21-28, nedre CC 41-48. XL: tre rader CC 13-20, 29-36, 49-56 och reglage CC 77-84
    auto r = [] (int ring, const char* n) { return pid::ring (ring, n); };
    const juce::String row1[8] = { r (0, "slir"), r (1, "slir"), r (2, "slir"), r (3, "slir"), pid::grepp, pid::stok, pid::eko, pid::os };
    const juce::String row2[8] = { r (0, "djup"), r (1, "djup"), r (2, "djup"), r (3, "djup"), pid::motor, pid::koppling, pid::tidvatten, pid::mix };
    const juce::String row3[8] = { r (0, "farg"), r (1, "farg"), r (2, "farg"), r (3, "farg"), pid::accent, pid::avfrost, pid::duell, pid::kickstart };
    const juce::String row4[8] = { r (0, "svans"), r (1, "svans"), r (2, "svans"), r (3, "svans"), pid::bredd, pid::tryckvakt, pid::troghet, pid::ut };
    struct Row { int firstCC; const juce::String* ids; };
    const Row orig[] = { { 21, row1 }, { 41, row2 } };
    const Row xl[] = { { 13, row1 }, { 29, row2 }, { 49, row3 }, { 77, row4 } };
    const Row* rows = lc == 1 ? orig : xl;
    const int nRows = lc == 1 ? 2 : 4;
    for (int k = 0; k < nRows; ++k)
        for (int j = 0; j < 8; ++j)
        {
            const int v = cc[(size_t) (rows[k].firstCC + j)].exchange (-1);
            if (v < 0) continue;
            if (isDemo && ! demoOpen (rows[k].ids[j])) continue;
            if (auto* p = apvts.getParameter (rows[k].ids[j])) p->setValueNotifyingHost ((float) v / 127.f);
        }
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
    state.removeChild (state.getChildWithName ("SCENER"), nullptr);
    juce::ValueTree sc ("SCENER");
    for (int i = 0; i < 4; ++i)
    {
        juce::ValueTree one ("SCEN"); one.setProperty ("nr", i, nullptr);
        for (const auto& [id, v] : scener[(size_t) i]) { juce::ValueTree pv ("P"); pv.setProperty ("id", id, nullptr); pv.setProperty ("v", v, nullptr); one.appendChild (pv, nullptr); }
        sc.appendChild (one, nullptr);
    }
    state.appendChild (sc, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void LackagetProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (isDemo) return;   // demon sparar inget: den startar alltid på fabriksinställningen
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))   // LÄCKAGET 1-låtar (annan tagg) får standardläget
        {
            auto t = juce::ValueTree::fromXml (*xml);
            currentPreset.store ((int) t.getProperty ("preset", -1));
            for (int r = 0; r < kNumRingar; ++r)
                monster[(size_t) r].store ((uint32_t) (juce::int64) t.getProperty ("monster" + juce::String (r + 1), 0));
            for (auto& s : scener) s.clear();
            const auto sc = t.getChildWithName ("SCENER");
            for (int i = 0; i < sc.getNumChildren(); ++i)
            {
                const auto one = sc.getChild (i);
                const int nr = (int) one.getProperty ("nr", -1);
                if (nr < 0 || nr >= 4) continue;
                for (int k = 0; k < one.getNumChildren(); ++k)
                    scener[(size_t) nr].push_back ({ one.getChild (k).getProperty ("id").toString(), (double) one.getChild (k).getProperty ("v") });
            }
            apvts.replaceState (t);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LackagetProcessor(); }
