#include "PluginEditor.h"

using namespace juce;
namespace m = ds::aluMetrics;

//==============================================================================
// Mulde mit gecachtem Grund (wie pb::Display im FH Kit)

void WellDisplay::setLook (bool isDark, Colour pluginColour)
{
    if (isDark == dark && pluginColour == lookColour && background.isValid())
        return;
    dark = isDark;
    lookColour = pluginColour;
    background = {};
    repaint();
}

void WellDisplay::paint (Graphics& g)
{
    const auto& t = theme();
    const auto well = getLocalBounds().toFloat();
    const float radius = m::displayRadius;
    const float scale = ds::alu::pixelScale (g);

    if (background.isNull() || cachedScale != scale)
    {
        const int w = roundToInt ((float) getWidth() * scale), h = roundToInt ((float) getHeight() * scale);
        background = Image (Image::ARGB, jmax (1, w), jmax (1, h), true);
        overlay = Image (Image::ARGB, jmax (1, w), jmax (1, h), true);
        {
            Graphics bg (background);
            bg.addTransform (AffineTransform::scale (scale));
            ds::alu::drawWellBase (bg, well, radius, t);
            Path clip;
            clip.addRoundedRectangle (well, radius);
            bg.reduceClipRegion (clip);
            paintBackground (bg, well, t, lookColour);
        }
        {
            Graphics ov (overlay);
            ov.addTransform (AffineTransform::scale (scale));
            ds::alu::drawWellOverlay (ov, well, radius, t);
            ds::alu::drawGlass (ov, well, radius);
        }
        cachedScale = scale;
    }

    g.setOpacity (1.0f);
    g.drawImage (background, well);
    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (well, radius);
        g.reduceClipRegion (clip);
        paintContent (g, well, t, lookColour);
    }
    g.setOpacity (1.0f);
    g.drawImage (overlay, well);
}

//==============================================================================
void MeterDisplay::push (Index index, float value, double dt)
{
    // schnell rauf, langsam runter (~30 dB/s); Haltewert 1,5 s
    auto& mt = meters[(size_t) index];
    const float fall = (float) (30.0 * dt);

    mt.shown = value > mt.shown ? value : jmax (value, mt.shown - fall);

    if (value >= mt.hold)                 { mt.hold = value; mt.holdAge = 0.0; }
    else if ((mt.holdAge += dt) > 1.5)    mt.hold = jmax (value, mt.hold - fall);

    repaint();
}

void MeterDisplay::setMarkers (float openDb, float closeDb)
{
    if (openDb != openMarkerDb || closeDb != closeMarkerDb)
    {
        openMarkerDb = openDb;
        closeMarkerDb = closeDb;
        repaint();
    }
}

Rectangle<float> MeterDisplay::barArea (int index) const
{
    // links 26 px Skala, dann drei gleich breite Spalten mit je einer 12 px breiten Schiene (7b)
    auto r = getLocalBounds().toFloat().reduced (8.0f, 0.0f).withTrimmedTop (12.0f).withTrimmedBottom (24.0f);
    r.removeFromLeft (26.0f);
    const float colW = r.getWidth() / 3.0f;
    return { r.getX() + colW * (float) index + (colW - 12.0f) * 0.5f, r.getY(), 12.0f, r.getHeight() };
}

float MeterDisplay::levelProportion (int index, float value) const
{
    if (index == gate)
        return jlimit (0.0f, 1.0f, value / maxReductionDb);
    return jlimit (0.0f, 1.0f, (value - minDb) / (0.0f - minDb));
}

void MeterDisplay::paintBackground (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour)
{
    const auto bar = barArea (in);

    // Skala in dBFS links, Rasterlinien über die Pegelmeter
    g.setFont (ds::alu::font (10.0f, ds::Weight::regular, true));
    for (float db = 0.0f; db >= minDb; db -= 24.0f)
    {
        const float y = bar.getBottom() - bar.getHeight() * levelProportion (in, db);
        g.setColour (db == 0.0f ? t.gridStrong : t.grid);
        g.fillRect (Rectangle<float> (bar.getX() - 6.0f, y, barArea (out).getRight() - bar.getX() + 12.0f, 1.0f));
        g.setColour (t.scale);
        g.drawText (ds::alu::withRealMinus (String (roundToInt (db))),
                    Rectangle<float> (8.0f, y - 6.0f, 22.0f, 12.0f), Justification::centredRight, false);
    }

    g.setFont (ds::alu::font (10.0f));
    for (auto [index, name] : { std::pair<int, const char*> { in, "IN" }, { gate, "GATE" }, { out, "OUT" } })
    {
        const auto b = barArea (index);
        g.setColour (t.scale);
        g.drawText (name, Rectangle<float> (b.getCentreX() - 20.0f, b.getBottom() + 6.0f, 40.0f, 12.0f), Justification::centred, false);
    }
}

void MeterDisplay::paintContent (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour pc)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto b = barArea (i);
        const auto& mt = meters[(size_t) i];
        const bool reductionMeter = i == gate;

        // Pegel: LED-Peak mit Hold (grün bis 75 %, gelb bis 88 %, rot darüber); GR von oben in pc mit Hold (§6.11, 7b)
        if (reductionMeter)
            ds::alu::drawReductionBar (g, b, levelProportion (i, mt.shown), levelProportion (i, mt.hold), pc, t);
        else
            ds::alu::drawLevelBar (g, b, levelProportion (i, mt.shown), mt.hold > minDb ? levelProportion (i, mt.hold) : -1.0f, t);
    }

    // Threshold (voll, mit Glow) und Schließ-Schwelle (halb) am Eingang
    const auto b = barArea (in);
    const float oy = b.getBottom() - b.getHeight() * levelProportion (in, openMarkerDb);
    Path line;
    line.addRectangle (b.getX() - 5.0f, oy - 1.0f, b.getWidth() + 10.0f, 2.0f);
    ds::alu::fillGlow (g, line, pc, 2.0f);
    if (closeMarkerDb < openMarkerDb - 0.01f)
    {
        const float cy = b.getBottom() - b.getHeight() * levelProportion (in, closeMarkerDb);
        g.setColour (pc.withAlpha (0.55f));
        g.fillRect (b.getX() - 5.0f, cy - 0.5f, b.getWidth() + 10.0f, 1.0f);
    }
}

//==============================================================================
void LevelHistory::push (float inputDb, float outputDb, bool wasOpen)
{
    input[(size_t) writePos] = inputDb;
    output[(size_t) writePos] = outputDb;
    opened[(size_t) writePos] = wasOpen;
    writePos = (writePos + 1) % length;
    repaint();
}

void LevelHistory::setThresholds (float openDb, float closeDb)
{
    if (openDb != openThresholdDb || closeDb != closeThresholdDb)
    {
        openThresholdDb = openDb;
        closeThresholdDb = closeDb;
        repaint();
    }
}

Rectangle<float> LevelHistory::plotArea() const
{
    // links Platz für die Skala, oben für die Legende
    return getLocalBounds().toFloat().withTrimmedLeft (40.0f).withTrimmedRight (8.0f).withTrimmedTop (24.0f).withTrimmedBottom (10.0f);
}

float LevelHistory::yForLevel (float db) const
{
    const auto b = plotArea();
    return b.getY() + b.getHeight() * jlimit (0.0f, 1.0f, (topDb - db) / (topDb - bottomDb));
}

void LevelHistory::paintBackground (Graphics& g, Rectangle<float> well, const ds::AluTheme& t, Colour pc)
{
    const auto b = plotArea();

    // Raster: 0 dB als Hauptlinie, sonst alle 20 dB
    g.setFont (ds::alu::scaleFont());
    for (float db = 0.0f; db > bottomDb; db -= 20.0f)
    {
        const float y = yForLevel (db);
        g.setColour (db == 0.0f ? t.gridStrong : t.grid);
        g.fillRect (Rectangle<float> (b.getX(), y, b.getWidth(), 1.0f));
        g.setColour (t.scale);
        g.drawText (ds::alu::withRealMinus (String (roundToInt (db))),
                    Rectangle<float> (well.getX() + 4.0f, y - 6.0f, 30.0f, 13.0f), Justification::centredRight, false);
    }

    // Legende oben rechts (unten liegt das Grundrauschen)
    auto legend = well.reduced (12.0f, 0.0f).withTrimmedTop (5.0f).withHeight (14.0f);
    g.setFont (ds::alu::font (10.0f));
    for (auto [key, colour] : { std::pair<const char*, Colour> { "label.gateClosed", t.readout.withAlpha (0.12f) },
                                std::pair<const char*, Colour> { "label.output", pc },
                                std::pair<const char*, Colour> { "label.input", t.readout.withAlpha (0.25f) } })
    {
        const auto label = ds::alu::upper (pb::tr (key));
        const auto w = GlyphArrangement::getStringWidth (g.getCurrentFont(), label);
        g.setColour (t.scale);
        g.drawText (label, legend.removeFromRight (w + 2.0f), Justification::centredRight, false);
        g.setColour (colour);
        g.fillRoundedRectangle (legend.removeFromRight (14.0f).withSizeKeepingCentre (8.0f, 8.0f), 2.0f);
        legend.removeFromRight (14.0f);
    }
}

void LevelHistory::paintContent (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour pc)
{
    const auto b = plotArea();
    const auto xFor = [&b] (int i) { return b.getX() + b.getWidth() * (float) i / (float) (length - 1); };
    const auto idx = [this] (int i) { return (size_t) ((writePos + i) % length); };

    Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (b.toNearestInt());

    // Zeiten mit geschlossenem Gate hinterlegen
    g.setColour (t.cellFillOn);
    for (int i = 0; i < length; ++i)
    {
        if (opened[idx (i)])
            continue;
        int j = i;
        while (j + 1 < length && ! opened[idx (j + 1)])
            ++j;
        const auto x0 = i == 0 ? b.getX() : (xFor (i - 1) + xFor (i)) * 0.5f;
        const auto x1 = j == length - 1 ? b.getRight() : (xFor (j) + xFor (j + 1)) * 0.5f;
        g.fillRect (Rectangle<float>::leftTopRightBottom (x0, b.getY(), x1, b.getBottom()));
        i = j;
    }

    const auto levelPath = [&] (const std::array<float, length>& a, Path& line)
    {
        Path p;
        p.startNewSubPath (b.getX(), b.getBottom());
        for (int i = 0; i < length; ++i)
        {
            const float y = yForLevel (a[idx (i)]);
            p.lineTo (xFor (i), y);
            if (i == 0) line.startNewSubPath (xFor (i), y);
            else        line.lineTo (xFor (i), y);
        }
        p.lineTo (b.getRight(), b.getBottom());
        p.closeSubPath();
        return p;
    };

    // Eingang: Referenz, weiß 8 %
    Path inLine;
    g.setColour (t.reference);
    g.fillPath (levelPath (input, inLine));

    // Ausgang: Fläche pc 22 % + Linie mit Glow
    Path outLine;
    g.setColour (pc.withAlpha (0.22f));
    g.fillPath (levelPath (output, outLine));
    ds::alu::strokeGlow (g, outLine, pc, 2.0f, 2.2f);

    // Threshold (gestrichelt, mit Wert) und Schließ-Schwelle (gepunktet)
    const auto ty = yForLevel (openThresholdDb);
    g.setColour (pc);
    const float dashes[] = { 5.0f, 4.0f };
    g.drawDashedLine (Line<float> (b.getX(), ty, b.getRight(), ty), dashes, 2, 1.5f);
    // Beschriftung auf dunklem Grund, damit Kurven sie nicht durchkreuzen
    const auto label = "THRESHOLD " + ds::alu::withRealMinus (String (openThresholdDb, 1)) + " dB";
    const auto labelFont = ds::alu::font (11.0f, ds::Weight::semiBold, true);
    const float tw = GlyphArrangement::getStringWidth (Font (labelFont), label);
    const auto box = Rectangle<float> (b.getRight() - 8.0f - tw - 8.0f, ty - 18.0f, tw + 8.0f, 15.0f);
    g.setColour (t.wellTop.withAlpha (0.85f));
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (pc);
    g.setFont (labelFont);
    g.drawText (label, box, Justification::centred, false);

    if (closeThresholdDb < openThresholdDb - 0.01f)
    {
        const auto cy = yForLevel (closeThresholdDb);
        g.setColour (pc.withAlpha (0.6f));
        const float dots[] = { 1.5f, 3.5f };
        g.drawDashedLine (Line<float> (b.getX(), cy, b.getRight(), cy), dots, 2, 1.2f);
    }
}

//==============================================================================
NoiseGateEditor::NoiseGateEditor (NoiseGateProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    // Designschema Alu v2: gebürstete Platte, Plugin-Farbe nur auf dunklem Grund, Hell/Dunkel wie Windows
    lookAndFeel.setPluginColour (pluginColour());
    setLookAndFeel (&lookAndFeel);
    lookAndFeel.onThemeChanged = [this] { themeChanged(); };
    tooltips.setLookAndFeel (&lookAndFeel);

    // Reglerzeilen (7b): Bauteil je Parameter mit Tooltip (Wörterbuch Strings.cpp)
    using W = vocal::AluParamControl::Widget;
    const auto add = [this] (const char* id, W widget, const char* tip)
    {
        auto* c = controls.add (new vocal::AluParamControl (processor.params, id, widget));
        if (auto* s = c->getSlider())
            pb::setTooltipKey (*s, tip);
        else
            pb::setTooltipKey (*c, tip);
        addAndMakeVisible (c);
        return c;
    };
    row1.push_back ({ { add ("threshold", W::knob, "tip.threshold") } });
    row1.push_back ({ { hysteresis = add ("hysteresis", W::mini, "tip.hysteresis") } });
    row1.push_back ({ { add ("attack", W::knob, "tip.attack") } });
    row1.push_back ({ { add ("hold", W::knob, "tip.hold") } });
    row1.push_back ({ { add ("release", W::knob, "tip.release") } });
    row1.push_back ({ { add ("range", W::knob, "tip.range") } });
    row2.push_back ({ { add ("schp", W::knob, "tip.schp") } });
    row2.push_back ({ { add ("sclp", W::knob, "tip.sclp") } });
    row2.push_back ({ { add ("lookahead", W::mini, "tip.lookahead") } });
    row2.push_back ({ { add ("expander", W::key, "tip.expander") } });
    row2.push_back ({ { ratio = add ("expratio", W::knob, "tip.expratio") } });

    // Ratio gilt nur im Expander, Hysterese nur im Gate
    if (auto* expander = processor.params.getParameter ("expander"))
    {
        struct Watch : AudioProcessorParameter::Listener
        {
            std::function<void()> changed;
            void parameterValueChanged (int, float) override { MessageManager::callAsync (changed); }
            void parameterGestureChanged (int, bool) override {}
        };
        modeWatch = std::make_unique<Watch>();
        static_cast<Watch*> (modeWatch.get())->changed = [safe = Component::SafePointer<NoiseGateEditor> (this)]
        {
            if (safe != nullptr) safe->updateModeControls();
        };
        expander->addListener (modeWatch.get());
    }
    updateModeControls();

    pb::setTooltipKey (meters, "tip.meters");
    addAndMakeVisible (meters);
    addAndMakeVisible (history);
    addAndMakeVisible (presetBar);

    // Regler-Textboxen mit dem Alu-LookAndFeel neu anlegen (JUCE erzeugt sie beim setTextBoxStyle
    // noch mit dem Standard-LookAndFeel, bevor der Regler am Editor hängt)
    sendLookAndFeelChange();

    // Anfangsfokus beim Editor selbst, damit der Fokusring erst mit der Tab-Taste erscheint
    setWantsKeyboardFocus (true);
    themeChanged();

    setSize (680, 478);   // zwei Reglerzeilen

    // Nur für Editor-Bilder ohne DAW: PB_DEMO_PRESET=N lädt Programm N (0 = Standard)
    if (const auto demoPreset = SystemStats::getEnvironmentVariable ("PB_DEMO_PRESET", {}); demoPreset.isNotEmpty())
        processor.setCurrentProgram (demoPreset.getIntValue());

    const auto s = processor.currentSettings();
    meters.setMarkers (s.thresholdDb, s.thresholdDb - s.hysteresisDb);
    history.setThresholds (s.thresholdDb, s.thresholdDb - s.hysteresisDb);

    // Nur für Editor-Bilder ohne DAW (NG_DEMO_HISTORY=1): Verlauf mit Gesang und Grundrauschen füllen
    if (SystemStats::getEnvironmentVariable ("NG_DEMO_HISTORY", {}).isNotEmpty())
    {
        Random rng (7);
        // Schwellen und Absenkung aus den aktuellen Werten (auch mit PB_DEMO_PRESET)
        const float openDb = s.thresholdDb, closeDb = s.thresholdDb - s.hysteresisDb;
        const float depth = s.rangeDb <= NoiseGate::minRangeDb ? 60.0f : -s.rangeDb;
        bool isOpen = false;
        int below = 0;
        float att = depth;
        for (int i = 0; i < 150; ++i)
        {
            const bool phrase = std::sin ((float) i * 0.11f) > -0.1f;
            const float r = rng.nextFloat();
            const float noise = -62.0f + 3.0f * rng.nextFloat();
            const float level = phrase ? -22.0f + 6.0f * std::sin ((float) i * 0.7f) + 10.0f * r * r : noise;
            if (level >= openDb)       { isOpen = true; below = 0; }
            else if (level < closeDb && isOpen && ++below >= 2) isOpen = false;
            att = isOpen ? 0.0f : jmin (depth, att + 14.0f);
            history.push (level, level - att, isOpen);
        }
        setOpen (true);
        meters.push (MeterDisplay::in, -14.0f, 0.0);
        meters.push (MeterDisplay::out, -14.0f, 0.0);
    }

    startTimerHz (30);
}

NoiseGateEditor::~NoiseGateEditor()
{
    stopTimer();
    if (auto* expander = processor.params.getParameter ("expander"))
        expander->removeListener (modeWatch.get());
    controls.clear();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void NoiseGateEditor::languageChanged()
{
    // Beschriftungen und Tooltips neu; applyLanguage ruft resized() für alle (Mulden zeichnen ihren Grund neu)
    for (auto* c : controls)
        c->updateTexts();
    pb::applyLanguage (*this);
    resized();
    repaint();
}

void NoiseGateEditor::themeChanged()
{
    meters.setLook (lookAndFeel.isDark(), lookAndFeel.getPluginColour());
    history.setLook (lookAndFeel.isDark(), lookAndFeel.getPluginColour());
    repaint();
}

void NoiseGateEditor::setOpen (bool shouldBeOpen)
{
    if (open != shouldBeOpen)
    {
        open = shouldBeOpen;
        repaint (lampWell().getSmallestIntegerContainer().expanded (14));
    }
}

void NoiseGateEditor::setAttenuationText (const String& text)
{
    if (text != attenuationText)
    {
        attenuationText = text;
        repaint (getLocalBounds().removeFromTop (m::headerH));
    }
}

String NoiseGateEditor::getTooltip()
{
    // Tooltip nur über der Gate-Anzeige im Kopf
    if (lampWell().expanded (4.0f).contains (getMouseXYRelative().toFloat()))
        return pb::tr ("tip.lamp");
    return {};
}

void NoiseGateEditor::timerCallback()
{
    const auto now = Time::getMillisecondCounterHiRes() * 0.001;
    const auto dt = lastTime > 0.0 ? jlimit (0.0, 0.5, now - lastTime) : 1.0 / 30.0;
    lastTime = now;

    auto& gateDsp = processor.getGate();
    const auto inDb  = Decibels::gainToDecibels (gateDsp.getAndResetInputPeak(), -100.0f);
    const auto outDb = Decibels::gainToDecibels (gateDsp.getAndResetOutputPeak(), -100.0f);
    const auto attDb = gateDsp.getAndResetAttenuationDb();
    const bool wasOpen = gateDsp.getAndResetWasOpen();

    const auto s = processor.currentSettings();
    const float closeDb = s.thresholdDb - s.hysteresisDb;
    meters.setMarkers (s.thresholdDb, closeDb);
    meters.push (MeterDisplay::in, inDb, dt);
    meters.push (MeterDisplay::gate, attDb, dt);
    meters.push (MeterDisplay::out, outDb, dt);
    history.setThresholds (s.thresholdDb, closeDb);
    history.push (inDb, outDb, wasOpen);

    // Lampe: kurzes Aufgehen mindestens 0,1 s zeigen, damit man es sieht
    openShownFor = wasOpen ? 0.1 : openShownFor - dt;
    setOpen (openShownFor > 0.0);

    setAttenuationText (attDb >= -NoiseGate::minRangeDb - 0.01f ? String::fromUTF8 ("−∞ dB")
                                                                : (attDb < 0.05f ? String ("0.0") : String::fromUTF8 ("−") + String (attDb, 1)) + " dB");
}

Rectangle<float> NoiseGateEditor::lampWell() const
{
    // Kein Bypass in diesem Plugin: Statusanzeige (LED + OFFEN/ZU) am rechten Rand.
    // Breite nach dem längeren Wort der aktuellen Sprache (mind. 72 px).
    const float right = (float) (getWidth() - m::margin);
    const Font f (lampFont());
    const float textW = jmax (GlyphArrangement::getStringWidth (f, ds::alu::upper (pb::tr ("label.open"))),
                              GlyphArrangement::getStringWidth (f, ds::alu::upper (pb::tr ("label.closed"))));
    const float width = jmax (72.0f, std::ceil (24.0f + textW + 10.0f));
    return Rectangle<float> (width, (float) m::latencyReadoutH + 4.0f)
               .withPosition (right - width, ((float) m::headerH - (float) m::latencyReadoutH - 4.0f) * 0.5f);
}

juce::FontOptions NoiseGateEditor::lampFont()
{
    return ds::alu::font (11.0f, ds::Weight::bold, false, 0.06f);
}

float NoiseGateEditor::paintHeadExtras (Graphics* g) const
{
    // Kopf rechts (7b): ABSENKUNG + Mulde 64 x 20, davor 8 px; Statusanzeige ganz rechts
    const auto lamp = lampWell();
    const float right = lamp.getX() - (float) m::headGap;
    const auto caption = pb::tr ("label.attenuation");
    if (g == nullptr)
        return right - vocal::headReadoutWidth (64.0f, caption);

    const auto& t = lookAndFeel.theme();
    const auto pc = lookAndFeel.getPluginColour();
    ds::alu::drawWell (*g, lamp, (float) m::readoutRadius + 2.0f, t);
    ds::alu::drawLed (*g, { lamp.getX() + 13.0f, lamp.getCentreY() }, open, pc, t);
    g->setFont (lampFont());
    g->setColour (open ? t.readout : t.scale);
    g->drawText (ds::alu::upper (pb::tr (open ? "label.open" : "label.closed")), lamp.withTrimmedLeft (24.0f).withTrimmedRight (6.0f),
                 Justification::centred, false);
    return vocal::drawHeadReadout (*g, right, 64.0f, caption, attenuationText, t);
}

void NoiseGateEditor::paint (Graphics& g)
{
    vocal::paintHead (g, lookAndFeel, getLocalBounds(), displayName());
    paintHeadExtras (&g);
    ds::alu::drawSeam (g, rowSeam.getY(), rowSeam.getX(), rowSeam.getRight(), lookAndFeel.theme());
}

String NoiseGateEditor::displayName()
{
    // "FH Vocal Gate" -> "Vocal Gate" ("PB" wird blasser davor gezeichnet); Test-Build ohne "(test)"
    String name (JucePlugin_Name);
    if (name.startsWith ("PB "))
        name = name.substring (3);
    return name.upToFirstOccurrenceOf (" (test)", false, false);
}

void NoiseGateEditor::updateModeControls()
{
    // Ratio gilt nur im Expander, Hysterese nur im Gate: sonst inaktiv (45 %, entsättigt, 7b)
    const bool expander = processor.params.getRawParameterValue ("expander")->load() > 0.5f;
    if (ratio != nullptr)      ratio->setActive (expander);
    if (hysteresis != nullptr) hysteresis->setActive (! expander);
}

void NoiseGateEditor::resized()
{
    const int w = getWidth(), h = getHeight();

    // Kopf (§6.1): Preset-Leiste mittig im freien Platz zwischen Name und Kopf-Extras, Feld nach Fensterbreite
    {
        const int left = m::margin + (int) m::tagW + m::headGap + (int) std::ceil (vocal::headTitleWidth (displayName())) + m::headGap;
        const int right = (int) paintHeadExtras (nullptr) - m::headGap;
        const int arrows = 2 * (m::presetArrowW + 4);
        const int field = jlimit (60, m::presetFieldW (w), right - left - arrows);
        const int barW = arrows + field;
        const int x = jmax (left, left + (right - left - barW) / 2);
        presetBar.setBounds (x - ds::AluLookAndFeel::insetSide, 0, barW + 2 * ds::AluLookAndFeel::insetSide, m::headerH);
    }

    // zwei Reglerzeilen à 118 px mit 10 px Abstand und Naht dazwischen, 16 px über dem unteren Rand; darüber die Anzeigen
    const int row2Top = h - m::margin - m::rowH;
    const int rowTop = row2Top - m::rowGap - m::rowH;
    const int top = m::headerH + m::displayGapTop;
    auto displays = Rectangle<int> (m::margin, top, w - 2 * m::margin, rowTop - m::displayGapBottom - top);
    meters.setBounds (displays.removeFromLeft (130));
    displays.removeFromLeft (10);
    history.setBounds (displays);

    vocal::layoutRow (row1, m::margin, w - 2 * m::margin, rowTop);
    vocal::layoutRow (row2, m::margin, w - 2 * m::margin, row2Top);
    rowSeam = { (float) m::seamInset, (float) (row2Top - m::rowGap / 2 - 1), (float) (w - 2 * m::seamInset), 2.0f };
    repaint();
}
