#include "PluginEditor.h"
#include "Sprak.h"

using namespace ArmColours;
using namespace lackaget;
using juce::String;
using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

namespace
{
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
// Den stora röda nödstoppsknappen (svamp i gul ring). Klick = stopp, klick igen = start.
class NodstoppButton : public juce::Button
{
public:
    NodstoppButton() : juce::Button ("nodstopp") { setClickingTogglesState (true); }
    bool lit = false;   // maskinen står still (även via MIDI)
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat();
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        auto c = juce::Rectangle<float> (s, s).withCentre (r.getCentre());
        g.setColour (yellow); g.fillEllipse (c);
        g.setColour (ground.withAlpha (0.7f)); g.drawEllipse (c.reduced (1.0f), 1.5f);
        auto m = c.reduced (s * (down ? 0.2f : 0.16f));
        juce::ColourGradient grad (larmRod.brighter (lit ? 0.5f : (over ? 0.2f : 0.0f)), m.getCentreX(), m.getY(),
                                   larmRodDk, m.getCentreX(), m.getBottom(), false);
        g.setGradientFill (grad); g.fillEllipse (m);
        if (lit) { g.setColour (larmRod.withAlpha (0.35f)); g.drawEllipse (c.expanded (2.0f), 3.0f); }
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.setFont (juce::FontOptions (s * 0.13f, juce::Font::bold));
        g.drawText (lit ? sprak::trU ("START") : sprak::trU ("STOPP"), m, juce::Justification::centred);
    }
};

//==============================================================================
// Larmen, i samma ordning som lampraden
struct LarmInfo { uint32_t bit; const char* kod; const char* namn; };
const LarmInfo kLarm[] = {
    { LarmHogtryck,   "A1",  "HÖGTRYCK" },
    { LarmLagtryck,   "A2",  "LÅGTRYCK" },
    { LarmPressostat, "A3",  "PRESSOSTAT" },
    { LarmFlashgas,   "A12", "FLASHGAS" },
    { LarmPendling,   "A17", "PENDLING" },
    { LarmBrand,      "A30", "BRANDRISK" },
    { LarmNodstopp,   "A99", "NÖDSTOPP" },
};
constexpr int kNumLarm = (int) (sizeof (kLarm) / sizeof (kLarm[0]));

//==============================================================================
// ANLÄGGNINGEN: Danfoss-displayen, tryckkurvan och lampraden.
class AnlaggningView : public juce::Component
{
public:
    explicit AnlaggningView (LackagetProcessor& p) : proc (p) { trace.fill ({ 0.f, 0.f }); }

    void tick()
    {
        const float y = proc.tryck.load(), r = proc.borvarde.load();
        trace[(size_t) head] = { y, r };
        head = (head + 1) % (int) trace.size();
        const uint32_t l = proc.larm.load();
        for (int i = 0; i < kNumLarm; ++i)
            glow[(size_t) i] = (l & kLarm[i].bit) ? 1.0f : glow[(size_t) i] * 0.88f;
        if (l != 0) { for (int i = kNumLarm - 1; i >= 0; --i) if (l & kLarm[i].bit) { shownLarm = i; holdLarm = 45; break; } }
        else if (holdLarm > 0) --holdLarm; else shownLarm = -1;
        ++frame;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        // ---- LCD
        auto lcdR = r.removeFromTop (86).toFloat();
        g.setColour (juce::Colour (0xff0b0c0d)); g.fillRoundedRectangle (lcdR, 6.0f);
        g.setColour (line2); g.drawRoundedRectangle (lcdR.reduced (0.5f), 6.0f, 1.0f);
        auto lcd = lcdR.reduced (8.0f);
        g.setColour (lcdBg); g.fillRoundedRectangle (lcd, 4.0f);
        auto in = lcd.reduced (10.0f, 3.0f);

        const int med = (int) proc.apvts.getRawParameterValue (pid::medium)->load();
        const auto& m = kMedier[juce::jlimit (0, kNumMedier - 1, med)];
        auto left = in.removeFromLeft (in.getWidth() * 0.42f);
        g.setColour (lcdRed);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 34.0f, juce::Font::bold));
        g.drawText (juce::String::fromUTF8 (m.namn), left.removeFromTop (36), juce::Justification::centredLeft);
        g.setColour (lcdRed.withAlpha (0.75f));
        g.setFont (juce::FontOptions (11.5f));
        g.drawFittedText (juce::String::fromUTF8 (sprak::engelska() ? m.en : m.sv), left.toNearestInt(), juce::Justification::topLeft, 2);

        // right: pressure, setpoint, motor and the larmRod code
        const float y = proc.tryck.load(), sp = proc.borvarde.load();
        const float bar = 34.0f + 9.0f * y, spBar = 34.0f + 9.0f * sp;   // R744-ish bar numbers, just for show
        auto right = in;
        auto row = [&] (const char* lab, const juce::String& val, float h)
        {
            auto rr = right.removeFromTop (h);
            g.setColour (lcdRed.withAlpha (0.6f)); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (sprak::trU (lab), rr.removeFromLeft (64.0f), juce::Justification::centredLeft);
            g.setColour (lcdRed); g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 16.0f, juce::Font::bold));
            g.drawText (val, rr.removeFromLeft (90.0f), juce::Justification::centredLeft);
        };
        auto codeArea = right.removeFromRight (78.0f);
        row ("TRYCK", juce::String (bar, 1) + " bar", 16.0f);
        row ("BÖRVÄRDE", juce::String (spBar, 1) + " bar", 16.0f);
        row ("MOTOR", juce::String (juce::roundToInt (proc.motorVarv.load() * 100.0f)) + " %", 16.0f);
        {   // STÖRNING: vilket kort haveri som pågår just nu
            static const char* namn[4] = { "VENTILHACK", "ISBILDNING", "FLASHGAS", "HICKA" };
            const int st = proc.storningNu.load();
            if (st >= 0) storHold = 12, storShown = st; else if (storHold > 0) --storHold;
            auto rr = right.removeFromTop (16.0f);
            g.setColour (lcdRed.withAlpha (0.6f)); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (sprak::trU ("STÖRNING"), rr.removeFromLeft (64.0f), juce::Justification::centredLeft);
            g.setColour (storHold > 0 ? lcdRed : lcdRed.withAlpha (0.35f));
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
            g.drawText (storHold > 0 ? sprak::trU (namn[storShown]) : juce::String ("-"), rr, juce::Justification::centredLeft);
        }
        // larmRod code, blinking
        const bool blink = (frame / 8) % 2 == 0;
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 30.0f, juce::Font::bold));
        if (shownLarm >= 0)
        {
            g.setColour (blink ? lcdRed : lcdRed.withAlpha (0.35f));
            g.drawText (kLarm[shownLarm].kod, codeArea.removeFromTop (44.0f), juce::Justification::centred);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText (sprak::trU (kLarm[shownLarm].namn), codeArea.removeFromTop (14.0f), juce::Justification::centred);
        }
        else
        {
            g.setColour (lcdRed.withAlpha (0.8f));
            g.drawText ("OK", codeArea.removeFromTop (44.0f), juce::Justification::centred);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText (sprak::trU ("I DRIFT"), codeArea.removeFromTop (14.0f), juce::Justification::centred);
        }

        // ---- pressure trace
        r.removeFromTop (8);
        auto ledArea = r.removeFromBottom (42);
        r.removeFromBottom (6);
        auto gr = r.toFloat();
        g.setColour (juce::Colour (0xff0f1011)); g.fillRoundedRectangle (gr, 5.0f);
        g.setColour (line); g.drawRoundedRectangle (gr.reduced (0.5f), 5.0f, 1.0f);
        auto plot = gr.reduced (10.0f, 12.0f);
        g.setColour (line);
        for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * (float) i / 4.0f), plot.getX(), plot.getRight());
        g.setColour (muted); g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (sprak::trU ("TRYCK"), plot.withHeight (12.0f), juce::Justification::topLeft);
        g.setColour (cold.withAlpha (0.8f));
        g.drawText (sprak::trU ("BÖRVÄRDE"), plot.withHeight (12.0f).withTrimmedLeft (52.0f), juce::Justification::topLeft);
        auto mapY = [&] (float v) { return plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, v / 3.2f) * plot.getHeight() * 0.48f; };
        const int n = (int) trace.size();
        juce::Path pr, ps;
        for (int i = 0; i < n; ++i)
        {
            const auto& s = trace[(size_t) ((head + i) % n)];
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (n - 1);
            if (i == 0) { pr.startNewSubPath (x, mapY (s.first)); ps.startNewSubPath (x, mapY (s.second)); }
            else        { pr.lineTo (x, mapY (s.first)); ps.lineTo (x, mapY (s.second)); }
        }
        g.setColour (cold.withAlpha (0.55f)); g.strokePath (ps, juce::PathStrokeType (1.4f));
        g.setColour (sodium); g.strokePath (pr, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));

        // ---- larmRod lamps
        const float lw = (float) ledArea.getWidth() / (float) kNumLarm;
        for (int i = 0; i < kNumLarm; ++i)
        {
            auto cell = ledArea.toFloat().withX ((float) ledArea.getX() + lw * (float) i).withWidth (lw).reduced (3.0f, 0.0f);
            auto led = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ cell.getCentreX(), cell.getY() + 9.0f });
            const float gl = glow[(size_t) i];
            g.setColour (larmRodDk.interpolatedWith (larmRod.brighter (0.3f), gl)); g.fillEllipse (led);
            if (gl > 0.05f) { g.setColour (larmRod.withAlpha (0.3f * gl)); g.fillEllipse (led.expanded (5.0f)); }
            g.setColour (gl > 0.05f ? ArmColours::text : muted);
            g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            g.drawText (kLarm[i].kod, cell.withTrimmedTop (18.0f).withHeight (11.0f), juce::Justification::centred);
            g.setFont (juce::FontOptions (8.5f));
            g.drawText (sprak::trU (kLarm[i].namn), cell.withTrimmedTop (29.0f).withHeight (11.0f), juce::Justification::centred);
        }
    }

private:
    LackagetProcessor& proc;
    std::array<std::pair<float, float>, 220> trace;
    int head = 0, frame = 0, shownLarm = -1, holdLarm = 0, storHold = 0, storShown = 0;
    std::array<float, kNumLarm> glow {};
};

//==============================================================================
// En del av kylkretsen: färgad flik, förklaring, tärning och rattar.
class StagePanel : public juce::Component
{
public:
    struct K { const char* id; const char* label; const char* tip; };
    StagePanel (LackagetProcessor& p, const char* tagText, const char* desc, juce::Colour c, int section, std::vector<K> knobs)
        : proc (p), tag (tagText), info (desc), colour (c), sec (section)
    {
        for (auto& k : knobs)
        {
            auto kn = std::make_unique<Knob>();
            kn->attach (p.apvts, k.id, sprak::trU (k.label));
            kn->setAccent (colour);
            kn->slider.setTooltip (sprak::trU (k.tip));
            addAndMakeVisible (*kn);
            ids.push_back (k.id);
            knobsList.push_back (std::move (kn));
        }
        dice.onClick = [this] { dice.roll(); proc.randomiseSection (sec); };
        addAndMakeVisible (dice);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        drawPanel (g, r, "");
        g.setColour (colour); g.fillRoundedRectangle (r.removeFromLeft (4).toFloat(), 2.0f);
        auto tr = tagArea.toFloat();
        g.setColour (colour); g.fillRoundedRectangle (tr, 4.0f);
        g.setColour (ground); g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.drawText (sprak::trU (tag), tr, juce::Justification::centred);
        g.setColour (muted); g.setFont (juce::FontOptions (9.5f));
        g.drawFittedText (sprak::trU (info), infoArea, juce::Justification::topLeft, 3, 1.0f);
    }

    void resized() override
    {
        // kompakt: flik och förklaring till vänster, rattar med värdet bredvid till höger
        auto r = getLocalBounds().reduced (10, 8);
        r.removeFromLeft (4);
        auto col = r.removeFromLeft (140);
        tagArea = col.removeFromTop (24);
        col.removeFromTop (4);
        infoArea = col;
        r.removeFromLeft (10);
        dice.setBounds (r.removeFromRight (26).withHeight (26));
        r.removeFromRight (6);
        const int kh = juce::jmin (50, r.getHeight());
        for (auto& k : knobsList) { k->sida = true; k->setBounds (r.removeFromLeft (116).withSizeKeepingCentre (116, kh)); r.removeFromLeft (2); }
        extraArea = r;
    }

    juce::Rectangle<int> extraArea;
    std::vector<std::unique_ptr<Knob>> knobsList;
    std::vector<juce::String> ids;
    DiceButton dice { sprak::trU ("Slumpa den här delen") };

private:
    LackagetProcessor& proc;
    const char* tag; const char* info;
    juce::Colour colour;
    int sec;
    juce::Rectangle<int> tagArea, infoArea;
};

//==============================================================================
// liten stapel: GR (dB) eller motorvarv
class Meter : public juce::Component
{
public:
    Meter (const char* l, juce::Colour c) : label (l), colour (c) {}
    float value = 0.0f;   // 0..1
    String text;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto lab = r.removeFromBottom (26.0f);
        g.setColour (juce::Colour (0xff0f1011)); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (line2); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        auto f = r.reduced (3.0f);
        g.setColour (colour); g.fillRoundedRectangle (f.removeFromBottom (f.getHeight() * juce::jlimit (0.0f, 1.0f, value)), 2.0f);
        g.setColour (muted); g.setFont (juce::FontOptions (9.5f));
        g.drawText (sprak::trU (label), lab.removeFromTop (12.0f), juce::Justification::centred);
        g.setColour (ArmColours::text); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (text, lab, juce::Justification::centred);
    }
private:
    const char* label; juce::Colour colour;
};

} // namespace

//==============================================================================
class LackagetContent : public juce::Component, private juce::Timer
{
public:
    explicit LackagetContent (LackagetProcessor& p) : proc (p), view (p)
    {
        addAndMakeVisible (view);

        // presets, grupperade per driftläge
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

        // ---- REGULATOR
        for (const auto& m : kMedier) mediumBox.addItem (juce::String::fromUTF8 (m.namn), mediumBox.getNumItems() + 1);
        for (const auto* r : kRateName) rateBox.addItem (r, rateBox.getNumItems() + 1);
        mediumAtt = std::make_unique<ComboAtt> (proc.apvts, pid::medium, mediumBox);
        rateAtt = std::make_unique<ComboAtt> (proc.apvts, pid::borvarde, rateBox);
        mediumBox.setTooltip (sprak::trU ("Köldmediet ger hela anläggningen sin karaktär: snabb och nervös, eller seg och djup"));
        rateBox.setTooltip (sprak::trU ("Hur ofta börvärdet hoppar. Pendlingen landar alltid i takten"));
        addAndMakeVisible (mediumBox); addAndMakeVisible (rateBox);
        behorighet.attach (proc.apvts, pid::behorighet, sprak::trU ("BEHÖRIGHET"));
        hunting.attach (proc.apvts, pid::hunting, "HUNTING");
        last.attach (proc.apvts, pid::last, sprak::trU ("VÄRMELAST"));
        behorighet.setAccent (larmRod); hunting.setAccent (sodium); last.setAccent (sodium);
        behorighet.slider.setTooltip (sprak::trU ("Vem som har ställt in anläggningen. Vänster: kat 1-tekniker, stabilt och rent. Höger: lärling, fredag 15:30"));
        hunting.slider.setTooltip (sprak::trU ("Hur mycket regulatorn överkompenserar och pendlar runt börvärdet"));
        last.slider.setTooltip (sprak::trU ("Hur mycket låten själv stör. Mycket ljud in: anläggningen tappar greppet. I breaket lugnar den sig"));
        for (auto* k : { &behorighet, &hunting, &last }) addAndMakeVisible (*k);
        regDice.onClick = [this] { regDice.roll(); proc.randomiseSection (0); };
        addAndMakeVisible (regDice);

        // ---- kylkretsen
        stages[0] = std::make_unique<StagePanel> (p, "KOMPRESSOR", "Mättnad och värme. PRESSOSTAT är taket: inget kommer över.", sodium, 1,
            std::vector<StagePanel::K> { { pid::kompressor.toRawUTF8(), "KOMPRESSOR", "Mättar och värmer. Nivån hålls automatiskt" },
                                          { pid::pressostat.toRawUTF8(), "PRESSOSTAT", "Högsta nivå ut. En limiter som aldrig klipper hårt" } });
        stages[1] = std::make_unique<StagePanel> (p, "EXPANSIONSVENTIL", "Svaj i tonhöjd, och OLJERETUR: offbeats som kommer sent.", cold, 2,
            std::vector<StagePanel::K> { { pid::ventil.toRawUTF8(), "VENTIL", "Hur mycket tonhöjden svajar med trycket" },
                                          { pid::oljeretur.toRawUTF8(), "OLJERETUR", "Offbeat-16-delarna kommer sent och modulationen kletar: slappt sväng" } });
        stages[2] = std::make_unique<StagePanel> (p, "FÖRÅNGARE", "Filtret som följer ventilen. Ljudet andas i takt.", yellow, 3,
            std::vector<StagePanel::K> { { pid::forangare.toRawUTF8(), "FÖRÅNGARE", "Hur mycket filtret öppnar och stänger med ventilen" },
                                          { pid::ton.toRawUTF8(), "TON", "Filtrets grundläge. Längst upp: helt öppet" },
                                          { pid::resonans.toRawUTF8(), "RESONANS", "Topp vid filtret. Sänks automatiskt så den aldrig visslar ut" } });
        stages[3] = std::make_unique<StagePanel> (p, "SIKTGLAS", "Bubblor av flashgas, och hur olika vänster och höger pendlar.", violet, 4,
            std::vector<StagePanel::K> { { pid::siktglas.toRawUTF8(), "SIKTGLAS", "Bubblor: korta gurgel som mörknar och stryper ljudet" },
                                          { pid::spridning.toRawUTF8(), "SPRIDNING", "Vänster och höger förångare pendlar olika: bredare stereo" } });
        stages[4] = std::make_unique<StagePanel> (p, "NÖDSTOPP", "Kompressorn varvar ner och skär ihop. Håll en MIDI-not, eller tryck.", larmRod, 5,
            std::vector<StagePanel::K> { { pid::stopptid.toRawUTF8(), "STOPPTID", "Hur länge kompressorn varvar ner" },
                                          { pid::starttid.toRawUTF8(), "STARTTID", "Hur länge den varvar upp igen" } });
        stages[5] = std::make_unique<StagePanel> (p, "LEVANDE STÖK", "Lever sitt eget liv inom ramar. Samma takt låter likadant varje loop.", gron, 6,
            std::vector<StagePanel::K> { { pid::liv.toRawUTF8(), "LIV", "Rattarna vandrar själva inom ramar: nytt läge varje takt, i en loop på 8 takter som byts var 32:a" },
                                          { pid::storning.toRawUTF8(), "STÖRNING", "Korta haverier i takt: ventilhack, isbildning, flashgas och hicka. Samma ställe i loopen varje varv" },
                                          { pid::svans.toRawUTF8(), "SVANS", "Mörkt pingpong-eko. Störningarna stänker in i det och klingar ut" } });
        for (auto& s : stages) addAndMakeVisible (*s);
        stages[0]->addAndMakeVisible (grMeter);
        stages[4]->addAndMakeVisible (rpmMeter);
        stages[4]->addAndMakeVisible (stopBtn);
        stopAtt = std::make_unique<ButtonAtt> (proc.apvts, pid::nodstopp, stopBtn);
        stopBtn.setTooltip (sprak::trU ("NÖDSTOPP: klicka för att stanna, klicka igen för att starta. En hållen MIDI-not gör samma sak"));

        about = std::make_unique<AboutOverlay> (sprak::trU ("LÄCKAGET"), sprak::trU ("trasig kylanläggning"));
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
        auto sub = top.removeFromLeft (190);
        g.setColour (LackagetProcessor::isDemo ? sodium : muted);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (LackagetProcessor::isDemo ? sprak::tr ("DEMO · MASKINHALLEN") : sprak::tr ("MASKINHALLEN"), sub.removeFromTop (sub.getHeight() / 2), juce::Justification::bottomLeft);
        g.setColour (muted);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (sprak::trU ("trasig kylanläggning"), sub, juce::Justification::topLeft);

        drawPanel (g, viewArea, sprak::trU ("ANLÄGGNINGEN"), sprak::trU ("tryck, börvärde och larm"));
        drawPanel (g, regArea, "REGULATOR", "");
        g.setColour (muted); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (sprak::trU ("KÖLDMEDIUM"), mediumBox.getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft);
        g.drawText (sprak::trU ("BÖRVÄRDE"), rateBox.getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft);
        // BEHÖRIGHET: från tekniker till lärling
        auto b = behorighet.getBounds();
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.setColour (cold);
        g.drawFittedText (sprak::trU ("KAT 1-TEKNIKER"), juce::Rectangle<int> (b.getX() - 70, b.getBottom() - 74, 74, 28), juce::Justification::centredRight, 2);
        g.setColour (larmRod);
        g.drawFittedText (sprak::trU ("LÄRLING, FREDAG 15:30"), juce::Rectangle<int> (b.getRight() - 4, b.getBottom() - 74, 72, 28), juce::Justification::centredLeft, 2);
        g.setColour (muted); g.setFont (juce::FontOptions (10.5f));
        g.drawFittedText (sprak::trU ("Håll en MIDI-not på spåret = NÖDSTOPP. Släpp = ÅTERSTART."), hintArea, juce::Justification::centredLeft, 1);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (56).reduced (18, 12);
        logoArea = juce::Rectangle<int> (18, 8, 380, 44);
        top.removeFromLeft (400);
        top.removeFromRight (190);   // MIX och UT
        allt.setBounds (top.removeFromRight (90));
        if (LackagetProcessor::isDemo) { buyBtn.setBounds (allt.getBounds().withLeft (allt.getX() - 70)); top.removeFromRight (70); }
        top.removeFromRight (12);
        next.setBounds (top.removeFromRight (30));
        top.removeFromRight (4);
        presetBox.setBounds (top.removeFromRight (LackagetProcessor::isDemo ? 170 : 240));
        top.removeFromRight (4);
        prev.setBounds (top.removeFromRight (30));
        auto mu = getLocalBounds().removeFromTop (56).removeFromRight (196).reduced (10, 2);
        ut.setBounds (mu.removeFromRight (80));
        mix.setBounds (mu.removeFromRight (80));

        r.reduce (14, 0);
        r.removeFromBottom (12);
        r.removeFromTop (4);
        auto left = r.removeFromLeft (430);
        r.removeFromLeft (12);

        viewArea = left.removeFromTop (262);
        view.setBounds (viewArea.reduced (12, 10).withTrimmedTop (24));
        left.removeFromTop (8);
        regArea = left;
        {
            auto a = regArea.reduced (14, 10);
            auto head = a.removeFromTop (20);
            regDice.setBounds (head.removeFromRight (26).withHeight (24));
            a.removeFromTop (16);
            auto row = a.removeFromTop (26);
            mediumBox.setBounds (row.removeFromLeft (190));
            row.removeFromLeft (12);
            rateBox.setBounds (row.removeFromLeft (96));
            hintArea = a.removeFromBottom (18);
            a.removeFromTop (6);
            auto knobs = a;
            const int bh = juce::jmin (170, knobs.getHeight());
            behorighet.setBounds (knobs.withSizeKeepingCentre (bh - 30, bh - 10).withX (knobs.getX() + 70));
            hunting.sida = last.sida = true;
            const int sx = knobs.getRight() - 112;
            hunting.setBounds (juce::Rectangle<int> (sx, knobs.getCentreY() - 58, 112, 52));
            last.setBounds (juce::Rectangle<int> (sx, knobs.getCentreY() + 6, 112, 52));
        }

        const int h = (r.getHeight() - 5 * 8) / 6;
        for (int i : { 5, 0, 1, 2, 3, 4 }) { stages[(size_t) i]->setBounds (r.removeFromTop (h)); r.removeFromTop (8); }
        {
            auto e = stages[0]->extraArea;
            grMeter.setBounds (e.removeFromRight (34).withSizeKeepingCentre (34, e.getHeight()));
        }
        {
            auto e = stages[4]->extraArea;
            stopBtn.setBounds (e.removeFromRight (72).withSizeKeepingCentre (68, 68));
            e.removeFromRight (8);
            rpmMeter.setBounds (e.removeFromRight (34).withSizeKeepingCentre (34, e.getHeight()));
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
        view.tick();
        const float gr = proc.grDb.load();
        grMeter.value = gr / 12.0f; grMeter.text = juce::String (gr, 1) + " dB"; grMeter.repaint();
        const float rpm = proc.motorVarv.load();
        rpmMeter.value = rpm; rpmMeter.text = juce::String (juce::roundToInt (rpm * 100.0f)) + " %"; rpmMeter.repaint();
        const bool lit = proc.nodstoppNu.load();
        if (lit != stopBtn.lit) { stopBtn.lit = lit; stopBtn.repaint(); }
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

    // ---------------- demo ----------------
    void setupDemo()
    {
        std::vector<juce::Component*> l { &mediumBox, &rateBox, &hunting, &last, &regDice };
        for (auto& s : stages) { for (auto& k : s->knobsList) l.push_back (k.get()); l.push_back (&s->dice); }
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
        buyBtn.setTooltip (sprak::trU ("Lås upp allt i LÄCKAGET: alla rattar, 321 lägen och tärningarna"));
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
    AnlaggningView view;
    juce::ComboBox presetBox, mediumBox, rateBox;
    std::unique_ptr<ComboAtt> mediumAtt, rateAtt;
    juce::TextButton prev, next, buyBtn;
    DiceButton allt { sprak::trU ("Slumpa en helt ny anläggning"), "ALLT" };
    DiceButton regDice { sprak::trU ("Slumpa regulatorn") };
    Knob mix, ut, behorighet, hunting, last;
    std::array<std::unique_ptr<StagePanel>, 6> stages;
    Meter grMeter { "GR", sodium }, rpmMeter { "MOTOR", larmRod };
    NodstoppButton stopBtn;
    std::unique_ptr<ButtonAtt> stopAtt;
    std::vector<juce::Component*> demoLocked;
    std::unique_ptr<AboutOverlay> about;
    juce::TooltipWindow tips { this, 600 };
    juce::Rectangle<int> viewArea, regArea, logoArea, hintArea;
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
    sprakKnapp.setBounds (18 + 340, 8 + 4, 38, 14);
    licensRuta.setBounds (getLocalBounds());
    licensRuta.toFront (false);
}
