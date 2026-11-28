#include "PluginEditor.h"
#include "Sprak.h"

using namespace ArmColours;
using namespace lackaget;
using juce::String;
using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

namespace
{
constexpr float kTau = juce::MathConstants<float>::twoPi;

juce::Colour ringFarg (int i)
{
    static const juce::Colour c[] = { sodium, cold, concrete };
    return c[(size_t) juce::jlimit (0, 2, i)];
}

const char* ringNamn (int i)
{
    static const char* n[] = { "RING A", "RING B", "RING C" };
    return n[juce::jlimit (0, 2, i)];
}

//==============================================================================
class DiceButton : public juce::Button
{
public:
    explicit DiceButton (const String& tip = {}, const String& text = {}) : juce::Button ("dice"), label (text) { setTooltip (tip); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        if (label.isNotEmpty())
        {
            g.setColour (down ? raised.brighter (0.15f) : (over ? raised.brighter (0.06f) : raised)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (over ? sodium : line2); g.drawRoundedRectangle (r, 4.0f, 1.0f);
            g.setColour (ArmColours::text); g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            g.drawText (sprak::tr (label), r.withTrimmedLeft (r.getHeight()), juce::Justification::centred);
            r = r.removeFromLeft (r.getHeight()).reduced (4.0f);
        }
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        auto d = juce::Rectangle<float> (s, s).withCentre (r.getCentre());
        g.setColour (down ? sodium.brighter (0.2f) : (over ? sodium : sodiumDk)); g.fillRoundedRectangle (d, s * 0.22f);
        g.setColour (ground); const float pr = s * 0.09f;
        auto pip = [&] (float fx, float fy) { g.fillEllipse (d.getX() + d.getWidth() * fx - pr, d.getY() + d.getHeight() * fy - pr, pr * 2, pr * 2); };
        if (face % 2 == 1) pip (0.5f, 0.5f);
        if (face >= 2) { pip (0.27f, 0.27f); pip (0.73f, 0.73f); }
        if (face >= 4) { pip (0.73f, 0.27f); pip (0.27f, 0.73f); }
        if (face == 6) { pip (0.27f, 0.5f); pip (0.73f, 0.5f); }
    }
    void roll() { face = juce::Random::getSystemRandom().nextInt (6) + 1; repaint(); }
    int face = 5; String label;
};

//==============================================================================
// LÅS: stor skylt. Orange när ringarna är låsta till rutnätet.
class LasButton : public juce::Button
{
public:
    LasButton() : juce::Button ("las") { setClickingTogglesState (true); }
    float lit = 0.f;   // hur låst det är just nu (även via MIDI)
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const auto bg = raised.interpolatedWith (sodium, lit);
        g.setColour (down ? bg.brighter (0.15f) : (over ? bg.brighter (0.06f) : bg));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (lit > 0.5f ? sodium.brighter (0.3f) : (over ? sodium : line2));
        g.drawRoundedRectangle (r, 6.0f, 1.2f);
        // hänglås
        auto ic = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.26f);
        const auto fg = lit > 0.5f ? ground : ArmColours::text;
        g.setColour (fg);
        auto body = ic.withTrimmedTop (ic.getHeight() * 0.42f);
        g.fillRoundedRectangle (body, 2.0f);
        juce::Path sh;
        const float open = lit > 0.5f ? 0.f : ic.getWidth() * 0.22f;
        sh.addCentredArc (body.getCentreX() + open, body.getY(), body.getWidth() * 0.32f, ic.getHeight() * 0.32f, 0.f,
                          -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        g.strokePath (sh, juce::PathStrokeType (2.0f));
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (sprak::trU (lit > 0.5f ? "LÅST" : "LÅS"), r.withTrimmedRight (8.0f), juce::Justification::centred);
    }
};

//==============================================================================
// Läser ringens inställningar direkt ur parametrarna (för ritningen)
struct RingLas
{
    int steg = 16, slag = 4, takt = 2; float drag = 0;
    static RingLas from (LackagetProcessor& p, int r)
    {
        auto v = [&] (const char* n) { return p.apvts.getRawParameterValue (pid::ring (r, n))->load(); };
        RingLas x;
        x.steg = juce::jlimit (1, kMaxSteg, (int) v ("steg"));
        x.slag = juce::jlimit (0, x.steg, (int) v ("slag"));
        x.takt = juce::jlimit (0, kNumTakt - 1, (int) v ("takt"));
        x.drag = v ("drag");
        return x;
    }
    // samma förskjutning som motorn (DRAG och STÖK)
    float off (long long k, int ring, uint32_t seed, float stok) const
    {
        float o = (k & 1) ? drag * 0.45f : 0.f;
        o += (hashF (seed, (uint32_t) ring * 7 + 1, (uint32_t) (k & 0xffffffff)) - 0.5f) * stok * 0.35f;
        return o;
    }
};

//==============================================================================
// RINGARNA: tre ringar som snurrar. Strecken är rutnätet, prickarna är slagen.
class RingView : public juce::Component
{
public:
    explicit RingView (LackagetProcessor& p) : proc (p) {}
    void tick() { ++frame; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const auto c = b.getCentre();
        const float rMax = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 6.0f;
        const uint32_t seed = (uint32_t) proc.apvts.getRawParameterValue (pid::seed)->load();
        const float stok = proc.apvts.getRawParameterValue (pid::stok)->load();
        const float lock = proc.lockNu.load();
        const double ppq = proc.ppqNu.load();

        for (int i = 0; i < kNumRingar; ++i)
        {
            const auto col = ringFarg (i);
            const auto rs = RingLas::from (proc, i);
            const float rad = rMax * (1.0f - 0.27f * (float) i);
            const float phi = proc.vis[(size_t) i].phi.load();
            const float env = proc.vis[(size_t) i].env.load();
            const float djup = proc.apvts.getRawParameterValue (pid::ring (i, "djup"))->load();

            // bana
            g.setColour (line);
            g.drawEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c), 9.0f);
            g.setColour (col.withAlpha (0.10f + 0.25f * env * djup));
            g.drawEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c), 9.0f);

            // rutnätet: ett streck per steg
            for (int s = 0; s < rs.steg; ++s)
            {
                const float a = kTau * (float) s / (float) rs.steg;
                const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
                g.setColour (s == 0 ? muted : line2);
                g.drawLine ({ c + dir * (rad - 6.0f), c + dir * (rad + 6.0f) }, s == 0 ? 2.0f : 1.0f);
            }

            // spelhuvudet
            const double stepPpq = kTaktPpq[rs.takt];
            const double pos = std::fmod (ppq / stepPpq, (double) rs.steg);
            {
                const float a = kTau * (float) pos / (float) rs.steg;
                const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
                g.setColour (ArmColours::text.withAlpha (0.55f));
                g.drawLine ({ c + dir * (rad - 10.0f), c + dir * (rad + 10.0f) }, 2.0f);
            }

            // slagen: var de hamnar just nu (vridna av SLIR och GREPP)
            const long long base = (long long) std::floor (ppq / stepPpq - phi);
            const long long varv0 = base - (base % rs.steg + rs.steg) % rs.steg;
            for (int s = 0; s < rs.steg; ++s)
            {
                if (! euklid (s, rs.steg, rs.slag)) continue;
                const long long k = varv0 + s;
                const float pk = (float) s + rs.off (k, i, seed, stok) + phi;
                const float a = kTau * pk / (float) rs.steg;
                const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
                const auto pt = c + dir * rad;
                // hur nära spelhuvudet: lyser upp när slaget går
                float dist = std::fmod ((float) pos - pk + 4.0f * (float) rs.steg, (float) rs.steg);
                const float glow = dist < 1.2f ? (1.0f - dist / 1.2f) : 0.f;
                const float ds = 9.0f + 3.0f * glow;
                if (glow > 0.f) { g.setColour (col.withAlpha (0.35f * glow)); g.fillEllipse (juce::Rectangle<float> (ds * 2.2f, ds * 2.2f).withCentre (pt)); }
                g.setColour (col.brighter (0.25f * glow));
                g.fillEllipse (juce::Rectangle<float> (ds, ds).withCentre (pt));
                g.setColour (ground.withAlpha (0.6f));
                g.drawEllipse (juce::Rectangle<float> (ds, ds).withCentre (pt), 1.0f);
            }
        }

        // mitten: hur långt från rutnätet ringarna är
        auto mid = juce::Rectangle<float> (rMax * 0.8f, rMax * 0.6f).withCentre (c);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
        if (lock > 0.5f)
        {
            g.setColour (sodium);
            g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
            g.drawText (sprak::trU ("LÅST"), mid, juce::Justification::centred);
            return;
        }
        auto row = mid.withSizeKeepingCentre (mid.getWidth(), 54.0f);
        for (int i = 0; i < kNumRingar; ++i)
        {
            const float phi = proc.vis[(size_t) i].phi.load();
            float fr = phi - std::round (phi);
            auto rr = row.removeFromTop (18.0f);
            g.setColour (ringFarg (i));
            g.drawText (String::charToString ((juce::juce_wchar) ('A' + i)), rr.removeFromLeft (rr.getWidth() * 0.35f), juce::Justification::centredRight);
            g.setColour (std::abs (fr) < 0.04f ? muted : ArmColours::text);
            g.drawText ((fr >= 0 ? " +" : " ") + String (fr, 2), rr, juce::Justification::centredLeft);
        }
    }

private:
    LackagetProcessor& proc;
    int frame = 0;
};

//==============================================================================
// SPÅRET: en takt per ring. Grå streck = där slagen skulle ligga på rutnätet, färg = där de ligger nu.
class SparView : public juce::Component
{
public:
    explicit SparView (LackagetProcessor& p) : proc (p) {}
    void tick() { repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0f1011)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (line); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        auto plot = r.reduced (10.0f, 8.0f);
        const double ppq = proc.ppqNu.load();
        const double bar = std::floor (ppq / 4.0) * 4.0;
        const uint32_t seed = (uint32_t) proc.apvts.getRawParameterValue (pid::seed)->load();
        const float stok = proc.apvts.getRawParameterValue (pid::stok)->load();
        auto xOf = [&] (double p) { return plot.getX() + plot.getWidth() * (float) ((p - bar) / 4.0); };

        // 16-delar
        for (int s = 0; s <= 16; ++s)
        {
            g.setColour (s % 4 == 0 ? line2 : line);
            const float x = plot.getX() + plot.getWidth() * (float) s / 16.0f;
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        }

        const float lh = plot.getHeight() / (float) kNumRingar;
        for (int i = 0; i < kNumRingar; ++i)
        {
            const auto rs = RingLas::from (proc, i);
            const double stepPpq = kTaktPpq[rs.takt];
            const float phi = proc.vis[(size_t) i].phi.load();
            const double rot = std::floor ((double) proc.apvts.getRawParameterValue (pid::ring (i, "vrid"))->load() * rs.steg + 0.5);
            auto lane = juce::Rectangle<float> (plot.getX(), plot.getY() + lh * (float) i, plot.getWidth(), lh).reduced (0.0f, 3.0f);
            const long long k0 = (long long) std::floor (bar / stepPpq - phi) - 2, k1 = (long long) std::ceil ((bar + 4.0) / stepPpq - phi) + 2;
            // där slagen hade legat utan glid
            const long long g0 = (long long) std::floor (bar / stepPpq - rot) - 1, g1 = (long long) std::ceil ((bar + 4.0) / stepPpq - rot) + 1;
            g.setColour (muted.withAlpha (0.7f));
            for (long long k = g0; k <= g1; ++k)
                if (euklid ((int) (((k % rs.steg) + rs.steg) % rs.steg), rs.steg, rs.slag))
                {
                    const double p = ((double) k + rot) * stepPpq;
                    if (p >= bar && p < bar + 4.0) g.fillRect (juce::Rectangle<float> (xOf (p) - 1.0f, lane.getY() + lane.getHeight() * 0.55f, 2.0f, lane.getHeight() * 0.45f));
                }
            g.setColour (ringFarg (i));
            for (long long k = k0; k <= k1; ++k)
                if (euklid ((int) (((k % rs.steg) + rs.steg) % rs.steg), rs.steg, rs.slag))
                {
                    const double p = ((double) k + rs.off (k, i, seed, stok) + phi) * stepPpq;
                    if (p >= bar && p < bar + 4.0) g.fillRoundedRectangle (juce::Rectangle<float> (xOf (p) - 2.0f, lane.getY(), 4.0f, lane.getHeight() * 0.6f), 1.5f);
                }
        }
        // spelhuvud
        g.setColour (ArmColours::text.withAlpha (0.7f));
        g.drawVerticalLine ((int) xOf (ppq), plot.getY(), plot.getBottom());
    }

private:
    LackagetProcessor& proc;
};

//==============================================================================
// En ring: färgad flik, MÅL och TAKT, åtta rattar och en tärning.
class RingPanel : public juce::Component
{
public:
    RingPanel (LackagetProcessor& p, int ringIndex) : proc (p), idx (ringIndex)
    {
        const auto col = ringFarg (idx);
        struct K { const char* id; const char* label; const char* tip; };
        const K ks[] = {
            { "steg",  "STEG",  "Hur många steg ringen har. Olika längd på ringarna ger polyrytmer" },
            { "slag",  "SLAG",  "Hur många slag som sprids ut så jämnt som möjligt över stegen" },
            { "vrid",  "VRID",  "Ringens startläge: var första slaget hamnar" },
            { "djup",  "DJUP",  "Hur mycket ringen påverkar ljudet" },
            { "slir",  "SLIR",  "Hur fort ringen glider och åt vilket håll. Slagen halkar av rutnätet och hittar hem igen" },
            { "drag",  "DRAG",  "Vartannat steg släpar (höger) eller rusar (vänster)" },
            { "kant",  "KANT",  "Mjuk eller hård start på varje slag" },
            { "svans", "SVANS", "Hur länge varje slag ringer ut" },
            { "farg",  "FÄRG",  "Ringens extraratt. Den gör olika saker för olika MÅL: namnet under ratten visar vad" },
            { "rull",  "RULL",  "Varje slag blir 1 till 4 snabba upprepningar, som en trumvirvel" },
            { "chans", "CHANS", "Hur stor chans varje slag har att spela. Samma slag spelar varje varv (seedat)" },
            { "spok",  "SPÖK",  "Svaga extraslag i pauserna mellan de riktiga slagen" },
        };
        for (const auto& k : ks)
        {
            auto kn = std::make_unique<Knob>();
            kn->attach (p.apvts, pid::ring (idx, k.id), sprak::trU (k.label));
            kn->setAccent (col);
            kn->slider.setTooltip (sprak::trU (k.tip));
            addAndMakeVisible (*kn);
            knobs.push_back (std::move (kn));
        }
        for (const auto* m : kMalNamn) malBox.addItem (sprak::trU (m), malBox.getNumItems() + 1);
        for (const auto* t : kTaktNamn) taktBox.addItem (t, taktBox.getNumItems() + 1);
        malAtt = std::make_unique<ComboAtt> (p.apvts, pid::ring (idx, "mal"), malBox);
        taktAtt = std::make_unique<ComboAtt> (p.apvts, pid::ring (idx, "takt"), taktBox);
        malBox.setTooltip (sprak::trU ("Vad ringen styr. Forma ljudet: VOLYM, PAN, SMUTS, EKO, FILTER, PUMP, KROSS, SUB. Hacka om ljudet: ISPROPP, BAKLÄNGES, HOPPA, HALVFART, OMKAST, TRYCKFALL. Kylljud: FLASHGAS, KONDENS"));
        vandBtn.setButtonText (sprak::trU ("VÄND"));
        vandBtn.setClickingTogglesState (true);
        vandBtn.setTooltip (sprak::trU ("VÄND: slag blir paus och paus blir slag"));
        vandAtt = std::make_unique<ButtonAtt> (p.apvts, pid::ring (idx, "vand"), vandBtn);
        addAndMakeVisible (vandBtn);
        uppdateraFarg();
        taktBox.setTooltip (sprak::trU ("Hur långt ett steg är"));
        addAndMakeVisible (malBox); addAndMakeVisible (taktBox);
        dice.onClick = [this] { dice.roll(); proc.randomiseRing (idx); };
        addAndMakeVisible (dice);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        drawPanel (g, r, "");
        const auto col = ringFarg (idx);
        g.setColour (col); g.fillRoundedRectangle (r.removeFromLeft (4).toFloat(), 2.0f);
        auto tr = tagArea.toFloat();
        g.setColour (col); g.fillRoundedRectangle (tr, 4.0f);
        g.setColour (ground); g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.drawText (sprak::trU (ringNamn (idx)), tr, juce::Justification::centred);
        // liten lampa som blinkar med slagen
        const float env = proc.vis[(size_t) idx].env.load();
        auto led = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ tr.getRight() - 9.0f, tr.getCentreY() });
        g.setColour (ground.interpolatedWith (juce::Colours::white, env)); g.fillEllipse (led);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 6);
        r.removeFromLeft (4);
        auto col = r.removeFromLeft (100);
        tagArea = col.removeFromTop (22);
        col.removeFromTop (5);
        malBox.setBounds (col.removeFromTop (23));
        col.removeFromTop (5);
        auto row = col.removeFromTop (23);
        taktBox.setBounds (row.removeFromLeft (56));
        row.removeFromLeft (4);
        vandBtn.setBounds (row);
        r.removeFromLeft (8);
        dice.setBounds (r.removeFromRight (26).withHeight (26));
        r.removeFromRight (4);
        const int w = r.getWidth() / (int) knobs.size();
        for (auto& k : knobs) k->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, juce::jmin (r.getHeight(), 90)));
    }

    // FÄRG får namn efter vad den gör för ringens MÅL
    void uppdateraFarg()
    {
        const int m = juce::jlimit (0, kNumMal - 1, (int) proc.apvts.getRawParameterValue (pid::ring (idx, "mal"))->load());
        if (m != shownMal) { shownMal = m; knobs[8]->setLabel (sprak::trU (kFargNamn[m])); }
    }

    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox malBox, taktBox;
    juce::TextButton vandBtn;
    DiceButton dice { sprak::trU ("Slumpa den här ringen (MÅL behålls)") };

private:
    LackagetProcessor& proc;
    int idx, shownMal = -1;
    std::unique_ptr<ComboAtt> malAtt, taktAtt;
    std::unique_ptr<ButtonAtt> vandAtt;
    juce::Rectangle<int> tagArea;
};

} // namespace

//==============================================================================
class LackagetContent : public juce::Component, private juce::Timer
{
public:
    explicit LackagetContent (LackagetProcessor& p) : proc (p), ringView (p), sparView (p)
    {
        addAndMakeVisible (ringView);
        addAndMakeVisible (sparView);

        refreshPresetBox();
        presetBox.onChange = [this] { const int id = presetBox.getSelectedId(); if (id > 0) proc.applyPreset (id - 1); };
        presetBox.setTextWhenNothingSelected (sprak::trU ("Eget läge"));
        addAndMakeVisible (presetBox);
        prev.setButtonText ("<"); next.setButtonText (">");
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        addAndMakeVisible (prev); addAndMakeVisible (next);
        allt.onClick = [this] { allt.roll(); proc.randomiseAll(); presetBox.setSelectedId (0, juce::dontSendNotification); };
        addAndMakeVisible (allt);

        mix.attach (proc.apvts, pid::mix, "MIX");
        ut.attach (proc.apvts, pid::ut, "UT");
        for (auto* k : { &mix, &ut }) addAndMakeVisible (*k);

        for (int i = 0; i < kNumRingar; ++i) { rings[(size_t) i] = std::make_unique<RingPanel> (p, i); addAndMakeVisible (*rings[(size_t) i]); }

        // ---- GLID
        struct G { Knob* k; const juce::String* id; const char* label; const char* tip; };
        const G gs[] = {
            { &grepp,  &pid::grepp,      "GREPP",         "Rutnätet drar i slagen. Högt: slagen stannar kvar på rutan och slinker sedan snabbt vidare" },
            { &accent, &pid::accent,     "ACCENT",        "Hur mycket starkare accentslagen är än de andra" },
            { &accMon, &pid::accentslag, "MÖNSTER",       "Hur många accenter på 16 steg. Mönstret vrider sig ett steg varannan takt" },
            { &stok,   &pid::stok,       "STÖK",          "Slag som hoppas över och små timingfel. Samma ställe i takten låter likadant varje varv" },
            { &eko,    &pid::eko,        "EKO",           "Pingpong-ekot på 3/16 som EKO-ringarna skickar till: längd och nivå" },
            { &fro,    &pid::seed,       "SERIENR",       "Vilket STÖK-mönster. Byt för ett nytt mönster med samma känsla" },
            { &os,     &pid::os,         "ÖS",            "En ratt som skruvar upp allt: djup, fart, stök, smuts, eko och motor" },
            { &motor,  &pid::motor,      "MOTOR",         "Bandmättning på hela utgången. Fetare och lite mörkare" },
            { &bredd,  &pid::bredd,      "BREDD",         "Stereobredd på det som kommer ut" },
            { &avfrost,&pid::avfrost,    "AVFROST",       "Hur länge ISPROPP, HOPPA, OMKAST och de andra minnesmålen hänger kvar efter slaget" },
        };
        for (const auto& x : gs)
        {
            x.k->attach (proc.apvts, *x.id, sprak::trU (x.label));
            x.k->setAccent (x.k == &os ? larmRod : sodium);
            x.k->slider.setTooltip (sprak::trU (x.tip));
            addAndMakeVisible (*x.k);
        }
        lasAtt = std::make_unique<ButtonAtt> (proc.apvts, pid::las, lasBtn);
        lasBtn.setTooltip (sprak::trU ("LÅS: alla ringar tillbaka till rutnätet direkt. Bra till ett drop. En hållen MIDI-not gör samma sak"));
        addAndMakeVisible (lasBtn);
        glidDice.onClick = [this] { glidDice.roll(); proc.randomiseGlid(); };
        addAndMakeVisible (glidDice);

        about = std::make_unique<AboutOverlay> (sprak::trU ("LÄCKAGET"), sprak::trU ("euklidisk glidmaskin"));
        addChildComponent (*about);

        if (LackagetProcessor::isDemo) setupDemo();
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (ground);
        auto top = getLocalBounds().removeFromTop (60).reduced (18, 8);
        g.setColour (sodium);
        g.setFont (juce::FontOptions (40.0f, juce::Font::bold).withHorizontalScale (0.82f));
        g.drawText (sprak::trU ("LÄCKAGET"), top.removeFromLeft (190), juce::Justification::centredLeft);
        auto sub = top.removeFromLeft (200);
        g.setColour (LackagetProcessor::isDemo ? sodium : muted);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (LackagetProcessor::isDemo ? sprak::trU ("DEMO · MASKINHALLEN") : sprak::trU ("MASKINHALLEN"), sub.removeFromTop (sub.getHeight() / 2), juce::Justification::bottomLeft);
        g.setColour (muted);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (sprak::trU ("euklidisk glidmaskin"), sub, juce::Justification::topLeft);

        drawPanel (g, ringArea, sprak::trU ("RINGARNA"), sprak::trU ("streck = rutnät, prickar = slag"));
        drawPanel (g, sparArea, sprak::trU ("SPÅRET"), sprak::trU ("grått = rutnätet, färg = där slagen ligger nu"));
        drawPanel (g, glidArea, "GLID", "");
        g.setColour (muted); g.setFont (juce::FontOptions (10.0f));
        g.drawFittedText (sprak::trU ("Håll en MIDI-not på spåret = LÅS. Släpp = ringarna slirar igen."), hintArea, juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (56).reduced (18, 12);
        logoArea = juce::Rectangle<int> (18, 8, 330, 44);
        top.removeFromLeft (410);
        top.removeFromRight (190);   // MIX och UT
        allt.setBounds (top.removeFromRight (90));
        if (LackagetProcessor::isDemo) { buyBtn.setBounds (allt.getBounds().withLeft (allt.getX() - 70)); top.removeFromRight (70); }
        top.removeFromRight (12);
        next.setBounds (top.removeFromRight (30));
        top.removeFromRight (4);
        presetBox.setBounds (top.removeFromRight (LackagetProcessor::isDemo ? 170 : 230));
        top.removeFromRight (4);
        prev.setBounds (top.removeFromRight (30));
        auto mu = getLocalBounds().removeFromTop (56).removeFromRight (196).reduced (10, 2);
        ut.setBounds (mu.removeFromRight (80));
        mix.setBounds (mu.removeFromRight (80));

        r.reduce (14, 0);
        r.removeFromBottom (12);
        r.removeFromTop (4);
        auto left = r.removeFromLeft (370);
        r.removeFromLeft (12);

        ringArea = left.removeFromTop (390);
        ringView.setBounds (ringArea.reduced (12, 10).withTrimmedTop (22));
        left.removeFromTop (8);
        sparArea = left;
        sparView.setBounds (sparArea.reduced (12, 10).withTrimmedTop (22));

        const int rh = 114;
        for (auto& rp : rings) { rp->setBounds (r.removeFromTop (rh)); r.removeFromTop (8); }
        glidArea = r;
        {
            auto a = glidArea.reduced (12, 8);
            auto head = a.removeFromTop (18);
            glidDice.setBounds (head.removeFromRight (26).withHeight (24));
            a.removeFromTop (2);
            auto lasCol = a.removeFromRight (150);
            lasBtn.setBounds (lasCol.removeFromTop (54).reduced (0, 4));
            hintArea = lasCol.reduced (0, 2);
            a.removeFromRight (10);
            Knob* ks[] = { &os, &grepp, &accent, &accMon, &stok, &eko, &motor, &bredd, &avfrost, &fro };
            const int w = a.getWidth() / 10;
            for (auto* k : ks) k->setBounds (a.removeFromLeft (w).withSizeKeepingCentre (w, juce::jmin (a.getHeight(), 86)));
        }
        about->setBounds (getLocalBounds());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (logoArea.contains (e.getPosition())) { about->setVisible (true); about->toFront (false); }
    }

private:
    void timerCallback() override
    {
        ringView.tick();
        sparView.tick();
        for (auto& rp : rings) { rp->uppdateraFarg(); rp->repaint (0, 0, 140, 40); }
        const float l = proc.lockNu.load();
        if (std::abs (l - lasBtn.lit) > 0.02f) { lasBtn.lit = l; lasBtn.repaint(); }
        const int cur = proc.currentPreset.load();
        if (presetBox.getSelectedId() != cur + 1)
            presetBox.setSelectedId (cur >= 0 ? cur + 1 : 0, juce::dontSendNotification);
    }

    void refreshPresetBox()
    {
        presetBox.clear (juce::dontSendNotification);
        const auto& all = presets();
        for (const auto& cat : presetCats())
        {
            bool heading = false;
            for (int i = 0; i < (int) all.size(); ++i)
                if (all[(size_t) i].cat == cat && LackagetProcessor::presetAllowed (i))
                {
                    if (! heading) { presetBox.addSectionHeading (sprak::trU (cat.c_str())); heading = true; }
                    presetBox.addItem (sprak::trU (all[(size_t) i].name.c_str()), i + 1);
                }
        }
    }

    void step (int d)
    {
        if (LackagetProcessor::isDemo)
        {
            const auto& v = LackagetProcessor::demoPresets();
            const int n = (int) v.size();
            const auto it = std::find (v.begin(), v.end(), proc.currentPreset.load());
            const int pos = it == v.end() ? (d > 0 ? -1 : 0) : (int) (it - v.begin());
            proc.applyPreset (v[(size_t) ((pos + d + n) % n)]);
            return;
        }
        const int n = (int) presets().size();
        int cur = proc.currentPreset.load();
        cur = cur < 0 ? (d > 0 ? 0 : n - 1) : (cur + d + n) % n;
        proc.applyPreset (cur);
    }

    void setupDemo()
    {
        std::vector<juce::Component*> l { &accent, &accMon, &stok, &eko, &fro, &motor, &bredd, &avfrost, &glidDice };
        for (int i = 0; i < kNumRingar; ++i)
        {
            auto& rp = *rings[(size_t) i];
            for (int k = 0; k < (int) rp.knobs.size(); ++k)
                if (! (i == 0 && k == 4)) l.push_back (rp.knobs[(size_t) k].get());   // RING A SLIR är öppen
            l.push_back (&rp.malBox); l.push_back (&rp.taktBox); l.push_back (&rp.vandBtn); l.push_back (&rp.dice);
        }
        demoLocked = l;
        const auto tip = sprak::trU ("Finns i fullversionen");
        for (auto* c : demoLocked)
        {
            c->setEnabled (false);
            c->setAlpha (0.35f);
            if (auto* k = dynamic_cast<Knob*> (c)) k->slider.setTooltip (tip);
            else if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (c)) t->setTooltip (tip);
        }
        allt.setVisible (false);
        buyBtn.setButtonText (sprak::trU ("KÖP FULLVERSION"));
        buyBtn.setTooltip (sprak::trU ("Lås upp allt i LÄCKAGET: alla rattar, 201 lägen och tärningarna"));
        buyBtn.setColour (juce::TextButton::buttonColourId, sodium);
        buyBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::black);
        buyBtn.onClick = [] { juce::URL (licens::kKopUrl).launchInDefaultBrowser(); };
        addAndMakeVisible (buyBtn);
        prev.setTooltip (sprak::trU ("Förra demoläget"));
        next.setTooltip (sprak::trU ("Nästa demoläge"));
    }

    static bool visibleUpTo (const juce::Component* c, const juce::Component* root)
    {
        for (; c != nullptr && c != root; c = c->getParentComponent()) if (! c->isVisible()) return false;
        return c == root;
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! LackagetProcessor::isDemo || about->isVisible()) return;
        for (auto* c : demoLocked)
        {
            if (! visibleUpTo (c, this) || c->getWidth() < 12) continue;
            const auto b = getLocalArea (c->getParentComponent(), c->getBounds()).toFloat();
            const float w = 8.0f, h = 6.0f;
            juce::Rectangle<float> body (b.getRight() - w - 1.0f, b.getY() + 5.0f, w, h);
            g.setColour (sodium);
            g.fillRoundedRectangle (body, 1.2f);
            juce::Path shackle;
            shackle.addCentredArc (body.getCentreX(), body.getY(), w * 0.32f, w * 0.38f, 0.0f,
                                   -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath (shackle, juce::PathStrokeType (1.3f));
        }
    }

    LackagetProcessor& proc;
    RingView ringView;
    SparView sparView;
    juce::ComboBox presetBox;
    juce::TextButton prev, next, buyBtn;
    DiceButton allt { sprak::trU ("Slumpa en helt ny glidning"), "ALLT" };
    DiceButton glidDice { sprak::trU ("Slumpa GLID") };
    Knob mix, ut, grepp, accent, accMon, stok, eko, fro, os, motor, bredd, avfrost;
    std::array<std::unique_ptr<RingPanel>, kNumRingar> rings;
    LasButton lasBtn;
    std::unique_ptr<ButtonAtt> lasAtt;
    std::vector<juce::Component*> demoLocked;
    std::unique_ptr<AboutOverlay> about;
    juce::TooltipWindow tips { this, 600 };
    juce::Rectangle<int> ringArea, sparArea, glidArea, logoArea, hintArea;
};

//==============================================================================
LackagetEditor::LackagetEditor (LackagetProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    sprak::laddaOm();
    byggPanel();
    sprakKnapp.accent = sodium;
    sprakKnapp.onClick = [this]
    {
        sprak::sattEngelska (! sprak::engelska());
        juce::Component::SafePointer<LackagetEditor> self (this);
        juce::MessageManager::callAsync ([self] { if (self != nullptr) self->byggPanel(); });
    };
    addAndMakeVisible (sprakKnapp);
    if (! LackagetProcessor::isDemo) addChildComponent (licensRuta);
    setSize (kW, kH);
}

LackagetEditor::~LackagetEditor() { setLookAndFeel (nullptr); }

void LackagetEditor::byggPanel()
{
    content.reset();
    content = std::make_unique<LackagetContent> (proc);
    sprak::oversattAllt (*content);
    addAndMakeVisible (*content);
    sprakKnapp.toFront (false);
    licensRuta.texter();
    licensRuta.toFront (false);
    sprakKnapp.repaint();
    if (getWidth() > 0) resized();
}

void LackagetEditor::resized()
{
    content->setBounds (getLocalBounds());
    sprakKnapp.setTransform (juce::AffineTransform());
    sprakKnapp.setBounds (18 + 350, 8 + 4, 38, 14);
    licensRuta.setBounds (getLocalBounds());
    licensRuta.toFront (false);
}
