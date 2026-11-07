#include "PluginProcessor.h"

using namespace lackaget;

LackagetProcessor::LackagetProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LACKAGET", createLayout())
{
    const juce::String ids[NumSmoothed] = { pid::hunting, pid::behorighet, pid::last, pid::ventil, pid::forangare, pid::ton,
        pid::resonans, pid::kompressor, pid::siktglas, pid::oljeretur, pid::spridning, pid::pressostat, pid::mix, pid::ut,
        pid::stopptid, pid::starttid };
    for (int i = 0; i < NumSmoothed; ++i) sm[(size_t) i].raw = apvts.getRawParameterValue (ids[i]);
    pMedium   = apvts.getRawParameterValue (pid::medium);
    pBorvarde = apvts.getRawParameterValue (pid::borvarde);
    pNodstopp = apvts.getRawParameterValue (pid::nodstopp);
    pSeed     = apvts.getRawParameterValue (pid::seed);
}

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
}

void LackagetProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
    for (int c = getTotalNumInputChannels(); c < chans; ++c) buffer.clear (c, 0, n);
    if (n == 0) return;

    // ---- tempo and position from the host (free running when there is none)
    double bpm = 120.0, ppq = freePpq; bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition(); q && pos->getIsPlaying()) { ppq = *q; playing = true; }
        }
    const double ppqPerSample = bpm / 60.0 / sr;

    // ---- targets for the smoothed knobs
    for (auto& s : sm) s.v.setTargetValue (s.raw->load());

    // MIDI notes: any held note = NÖDSTOPP. Handled at the sub-block where it lands.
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
    midi.clear();   // effect: MIDI stops here

    larm.store (machine.larmBits());
    tryck.store (machine.tryckL()); borvarde.store (machine.borvardeNu()); ventilLage.store (machine.ventilLage());
    motorVarv.store (machine.motorVarv()); grDb.store (machine.gainReductionDb()); nodstoppNu.store (machine.nodstoppAktiv());
}

juce::AudioProcessorEditor* LackagetProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);   // steg 3 byter till den riktiga panelen
}

void LackagetProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void LackagetProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LackagetProcessor(); }
