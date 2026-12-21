#pragma once
// Interfacce degli effetti integrati di BACKQUALIZER (incluso da AuditionEffects.h)

namespace AuditionFx
{
    //==============================================================================
    class WiderEditor : public EditorBase
    {
    public:
        explicit WiderEditor (StereoWider& w) : EditorBase (w, 800, 306), p (w)
        {
            rows = { &knob (*w.width, "Larghezza"), &knob (*w.bassFreq, "Bassi in mono sotto"),
                     &knob (*w.outGain, "Guadagno di output") };
            monoBtn = &toggle (*w.bassMono, "Bassi in mono (consigliato: tiene compatti i bassi)");
            rows[0]->setTooltip ("100% = invariato, 0% = mono, oltre 100% = piu' largo");
            resized();
        }
        void refresh() override { rows[1]->setEnabled (p.bassMono->get()); }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight(), DisplayKind::scope);
            r.removeFromTop (6);
            placeKnobs (rows, r.removeFromTop (140), 145);
            r.removeFromTop (8);
            monoBtn->setBounds (r.removeFromTop (30).withSizeKeepingCentre (400, 30));
            meter = r.removeFromTop (40).reduced (20, 12).toFloat();
        }
        void paintExtra (Graphics& g) override
        {
            // correlazione: -1 (fase invertita) ... 0 (molto largo) ... +1 (mono)
            const float c = jlimit (-1.0f, 1.0f, p.meterA.load());
            const float pc = (c + 1.0f) * 0.5f;
            PluginLook::ledBar (g, meter, jmin (0.5f, pc) - 0.02f, jmax (0.5f, pc) + 0.02f, glow());
            const float x = meter.getX() + pc * meter.getWidth();
            g.setColour ((c < 0.0f ? Palette::danger : Colours::white).withAlpha (0.4f));
            g.fillRoundedRectangle (Rectangle<float> (x - 4.0f, meter.getY() - 4.0f, 8.0f, meter.getHeight() + 8.0f), 3.0f);
            g.setColour (c < 0.0f ? Palette::danger : Colours::white);
            g.fillRoundedRectangle (Rectangle<float> (x - 1.5f, meter.getY() - 3.0f, 3.0f, meter.getHeight() + 6.0f), 1.5f);
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawText ("correlazione " + String (c, 2) + (c < 0.0f ? "  (attenzione: fase)" : ""),
                        meter.translated (0, meter.getHeight() + 1).withHeight (12), Justification::centred);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 50.0f);
            if (v != last) { last = v; repaint (meter.expanded (10.0f, 8.0f).withHeight (meter.getHeight() + 30.0f).getSmallestIntegerContainer()); }
        }
    private:
        StereoWider& p;
        std::vector<Slider*> rows;
        ToggleButton* monoBtn = nullptr;
        Rectangle<float> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class MultibandEditor : public EditorBase
    {
    public:
        explicit MultibandEditor (MultibandCompressor& m) : EditorBase (m, 820, 740), p (m)
        {
            xl = &knob (*m.xLow, "Incrocio basse/medie");
            xh = &knob (*m.xHigh, "Incrocio medie/alte");
            out = &knob (*m.outGain, "Guadagno di output");
            kn = &knob (*m.knee, "Ginocchio (knee)");
            la = &knob (*m.lookahead, "Look-ahead");
            kn->setTooltip ("0 = compressione netta; valori alti = la compressione entra gradualmente attorno alla soglia (piu' naturale)");
            la->setTooltip ("Il compressore 'vede' i picchi in anticipo e li prende senza farli passare.\nAggiunge lo stesso ritardo all'audio (0 = nessun ritardo).");
            const char* names[] = { "Basse", "Medie", "Alte" };
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                auto& b = m.band[k];
                col[k].title = names[k];
                col[k].byp = &toggle (*b.bypass, "Escludi");
                col[k].k = { &knob (*b.threshold, "Soglia"), &knob (*b.ratio, "Rapporto"), &knob (*b.attack, "Attacco"),
                             &knob (*b.release, "Rilascio"), &knob (*b.gain, "Guadagno") };
            }
            // come FabFilter Pro-MB: si lavora direttamente sullo spettro
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                const float xs[] = { xOf (p.xLow->get()), xOf (p.xHigh->get()) };
                float prev = r.getX();
                for (int k = 0; k < 3; ++k)
                {
                    const float next = k < 2 ? xs[k] : r.getRight();
                    auto band = Rectangle<float>::leftTopRightBottom (prev, r.getY(), next, r.getBottom());
                    const bool off = p.band[k].bypass->get();
                    if (k == selBand || k == hoverBand)
                    {
                        g.setGradientFill (ColourGradient (Palette::accent.withAlpha (k == selBand ? 0.16f : 0.08f), 0, r.getY(), Palette::accent.withAlpha (0.0f), 0, r.getBottom(), false));
                        g.fillRect (band);
                    }
                    if (off) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (band); }
                    prev = next;
                }
            };
            displayOverlayTop = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                using namespace Palette;
                const float xs[] = { xOf (p.xLow->get()), xOf (p.xHigh->get()) };
                const char* names[] = { "BASSE", "MEDIE", "ALTE" };
                const float gr[] = { p.meterA.load(), p.meterB.load(), p.meterC.load() };
                auto yOfDb = [r] (float db) { return r.getY() + r.getHeight() * jlimit (0.0f, 1.0f, -db / 90.0f); };
                // curva di risposta dinamica (guadagno della banda + riduzione in tempo reale), morbida agli incroci
                const float zeroY = r.getY() + r.getHeight() * 0.58f, span = r.getHeight() * 0.22f;
                for (int k = 0; k < 3; ++k)
                {
                    const float target = p.band[k].bypass->get() ? 0.0f : p.band[k].gain->get() + gr[k];
                    grSmooth[k] += (target - grSmooth[k]) * 0.25f;
                }
                Path resp, fill;
                for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
                {
                    const float f = hzOfXCached (x, r);
                    const float w0 = 1.0f / (1.0f + std::pow (f / p.xLow->get(), 4.0f));
                    const float w2 = 1.0f / (1.0f + std::pow (p.xHigh->get() / f, 4.0f));
                    const float w1 = jmax (0.0f, 1.0f - w0 - w2);
                    const float db = w0 * grSmooth[0] + w1 * grSmooth[1] + w2 * grSmooth[2];
                    const float y = zeroY - jlimit (-1.0f, 1.0f, db / 18.0f) * span;
                    if (x == r.getX()) { resp.startNewSubPath (x, y); fill.startNewSubPath (x, zeroY); }
                    resp.lineTo (x, y); fill.lineTo (x, y);
                }
                fill.lineTo (r.getRight(), zeroY); fill.closeSubPath();
                g.setColour (textDim.withAlpha (0.35f));
                g.drawHorizontalLine ((int) zeroY, r.getX(), r.getRight());
                g.setGradientFill (ColourGradient (accentLight.withAlpha (0.35f), 0, zeroY, accent.withAlpha (0.10f), 0, zeroY + span, false));
                g.fillPath (fill);
                PluginLook::glowCurve (g, resp, 2.0f, accentLight, glow());
                // incroci trascinabili
                for (int i = 0; i < 2; ++i)
                {
                    const bool hot = hoverX == i || dragKind == 1 + i;
                    g.setColour (accent.withAlpha (hot ? 0.35f : 0.18f)); g.fillRect (xs[i] - 4.0f, r.getY(), 8.0f, r.getHeight());
                    g.setColour (hot ? Colours::white : accentLight); g.drawVerticalLine ((int) xs[i], r.getY(), r.getBottom());
                    auto knobR = Rectangle<float> (12.0f, 12.0f).withCentre ({ xs[i], r.getY() + 40.0f });
                    g.setColour (accent); g.fillEllipse (knobR);
                    g.setColour (Colours::white); g.drawEllipse (knobR, 1.2f);
                    g.setFont (uiFont (10.5f, Font::bold));
                    const float hz = i == 0 ? p.xLow->get() : p.xHigh->get();
                    g.drawText (hz >= 1000.0f ? String (hz / 1000.0f, 1) + " k" : String (roundToInt (hz)), Rectangle<float> (xs[i] - 30.0f, r.getY() + 50.0f, 60.0f, 12.0f), Justification::centred);
                }
                // soglie: linea tratteggiata e maniglia al centro di ogni banda
                float prev = r.getX();
                for (int k = 0; k < 3; ++k)
                {
                    const float next = k < 2 ? xs[k] : r.getRight();
                    const float y = yOfDb (p.band[k].threshold->get());
                    const bool hot = k == hoverBand || (dragKind == 3 && dragBand == k);
                    const float dl[] = { 5.0f, 4.0f };
                    g.setColour ((hot ? Colours::white : accentLight).withAlpha (p.band[k].bypass->get() ? 0.3f : 0.9f));
                    g.drawDashedLine ({ prev + 4.0f, y, next - 4.0f, y }, dl, 2, hot ? 1.6f : 1.1f);
                    const auto hc = Point<float> ((prev + next) * 0.5f, y);
                    if (hot) { g.setColour (accent.withAlpha (0.35f)); g.fillEllipse (Rectangle<float> (26.0f, 26.0f).withCentre (hc)); }
                    g.setColour (k == selBand ? accent : Colour (0xff2a2a2e)); g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (hc));
                    g.setColour (Colours::white); g.drawEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (hc), 1.4f);
                    g.setColour (textDim.withAlpha (0.85f)); g.setFont (uiFont (11.0f, Font::bold));
                    g.drawText (names[k], Rectangle<float>::leftTopRightBottom (prev, r.getY() + 6.0f, next, r.getY() + 20.0f), Justification::centred);
                    prev = next;
                }
                // valori della banda sotto il mouse
                const int k = dragKind == 3 ? dragBand : hoverBand;
                if (k >= 0)
                {
                    const String t = String (names[k]) + "   soglia " + String (p.band[k].threshold->get(), 1) + " dB   rapporto " + String (p.band[k].ratio->get(), 1)
                                     + ":1   guadagno " + String (p.band[k].gain->get(), 1) + " dB";
                    auto box = Rectangle<float> (r.getX() + 8.0f, r.getBottom() - 38.0f, r.getWidth() - 16.0f, 16.0f);
                    g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (box.withSizeKeepingCentre (GlyphArrangement::getStringWidth (Font (uiFont (11.5f)), t) + 20.0f, 16.0f), 8.0f);
                    g.setColour (Colours::white); g.setFont (uiFont (11.5f));
                    g.drawText (t, box, Justification::centred);
                }
                else
                {
                    g.setColour (textDim.withAlpha (0.75f)); g.setFont (uiFont (11.0f));
                    g.drawText ("trascina: soglia e incroci   rotella: rapporto   Ctrl+trascina: guadagno   doppio clic: escludi", r.withTrimmedBottom (22.0f), Justification::centredBottom);
                }
            };
            displayMouse = [this] (int type, const MouseEvent& e, Rectangle<float> r, const std::function<float (float)>& hzOfX, const MouseWheelDetails* w)
            {
                const auto pos = e.position;
                auto xOfHz = [&] (float hz) { return r.getX() + r.getWidth() * std::log (hz / spectrum.lo) / std::log (spectrum.hi / spectrum.lo); };
                const float xs[] = { xOfHz (p.xLow->get()), xOfHz (p.xHigh->get()) };
                auto bandAt = [&] (float x) { return x < xs[0] ? 0 : x < xs[1] ? 1 : 2; };
                auto setP = [] (AudioParameterFloat& prm, float v) { prm.setValueNotifyingHost (prm.convertTo0to1 (prm.getNormalisableRange().snapToLegalValue (v))); };
                if (type == 0 || type == 4)
                {
                    hoverX = -1; hoverBand = -1;
                    if (type == 0)
                    {
                        for (int i = 0; i < 2; ++i) if (std::abs (pos.x - xs[i]) < 7.0f) hoverX = i;
                        if (hoverX < 0) hoverBand = bandAt (pos.x);
                    }
                    setDisplayCursor (hoverX >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::UpDownResizeCursor);
                }
                else if (type == 1)
                {
                    dragKind = 0;
                    for (int i = 0; i < 2; ++i) if (std::abs (pos.x - xs[i]) < 7.0f) dragKind = 1 + i;
                    if (dragKind != 0)
                    {
                        dragParam = dragKind == 1 ? p.xLow : p.xHigh;
                    }
                    else
                    {
                        dragKind = 3; dragBand = bandAt (pos.x); selBand = dragBand;
                        dragParam = e.mods.isCtrlDown() ? p.band[dragBand].gain : p.band[dragBand].threshold;
                        repaint();
                    }
                    dragStart = dragParam->get();
                    dragParam->beginChangeGesture();
                }
                else if (type == 2 && dragParam != nullptr)
                {
                    if (dragKind == 1 || dragKind == 2)
                    {
                        float hz = hzOfX (pos.x);
                        if (dragKind == 1) hz = jmin (hz, p.xHigh->get() / 1.5f); else hz = jmax (hz, p.xLow->get() * 1.5f);
                        setP (*dragParam, hz);
                    }
                    else
                    {
                        const float perPx = dragParam == p.band[dragBand].gain ? 36.0f / r.getHeight() : 90.0f / r.getHeight();
                        setP (*dragParam, dragStart - (float) e.getDistanceFromDragStartY() * perPx * (e.mods.isShiftDown() ? 0.25f : 1.0f));
                    }
                }
                else if (type == 3)
                {
                    if (dragParam != nullptr) dragParam->endChangeGesture();
                    dragParam = nullptr; dragKind = 0;
                }
                else if (type == 5)
                {
                    auto& b = *p.band[bandAt (pos.x)].bypass;
                    b.beginChangeGesture(); b.setValueNotifyingHost (b.get() ? 0.0f : 1.0f); b.endChangeGesture();
                }
                else if (type == 6 && w != nullptr)
                {
                    const int k = bandAt (pos.x);
                    auto& prm = e.mods.isCtrlDown() ? *p.band[k].gain : *p.band[k].ratio;
                    const float step = (w->deltaY > 0 ? 1.0f : -1.0f) * (&prm == p.band[k].ratio ? jmax (0.1f, prm.get() * 0.1f) : 0.5f);
                    prm.beginChangeGesture(); setP (prm, prm.get() + step); prm.endChangeGesture();
                }
            };
            resized();
        }
        void resized() override
        {
            sections.clear();
            auto r = body().reduced (10);
            r.removeFromBottom (18);
            showDisplay (r.removeFromTop (270), DisplayKind::spectrum);
            placeKnobs ({ xl, xh, kn, la, out }, r.removeFromTop (108), 140);
            r.removeFromTop (6);
            const int w = r.getWidth() / MultibandCompressor::numBands;
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                auto c = r.removeFromLeft (w).reduced (4);
                sections.add (c);
                c.reduce (6, 4);
                auto head = c.removeFromTop (24);
                col[k].titleArea = head.removeFromLeft (head.getWidth() / 2);
                col[k].byp->setBounds (head);
                col[k].meter = c.removeFromTop (26).reduced (8, 4).withHeight (10).toFloat();
                const int kw = c.getWidth() / 3, kh = (c.getHeight()) / 2;
                for (int i = 0; i < 5; ++i)
                    placeKnob (*col[k].k[(size_t) i], Rectangle<int> (c.getX() + (i % 3) * kw, c.getY() + (i / 3) * kh, kw, kh).reduced (2));
            }
        }
        void paintExtra (Graphics& g) override
        {
            const float v[] = { p.meterA.load(), p.meterB.load(), p.meterC.load() };
            if (selBand >= 0 && selBand < sections.size())
            {
                auto s = sections[selBand].toFloat();
                g.setColour (Palette::accent.withAlpha (0.25f)); g.drawRoundedRectangle (s.expanded (2.0f), 12.0f, 4.0f);
                g.setColour (Palette::accent); g.drawRoundedRectangle (s, 10.0f, 1.5f);
            }
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                g.setColour (Palette::text);
                g.setFont (uiFont (14.0f, Font::bold));
                g.drawText (col[k].title, col[k].titleArea, Justification::centredLeft);
                drawGrMeter (g, col[k].meter, v[k], 24.0f);
            }
        }
        void repaintChanged() override
        {
            const float v[] = { p.meterA.load(), p.meterB.load(), p.meterC.load() };
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
                if (v[k] != col[k].last) { col[k].last = v[k]; repaint (grMeterArea (col[k].meter)); }
        }
    private:
        MultibandCompressor& p;
        Slider *xl, *xh, *out, *kn, *la;
        int selBand = 1, hoverBand = -1, hoverX = -1, dragKind = 0, dragBand = -1;
        AudioParameterFloat* dragParam = nullptr;
        float dragStart = 0.0f, grSmooth[3] {};
        float hzOfXCached (float x, Rectangle<float> r) const { return spectrum.lo * std::pow (spectrum.hi / spectrum.lo, jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
        struct Col
        {
            String title;
            Rectangle<int> titleArea;
            ToggleButton* byp = nullptr;
            std::vector<Slider*> k;
            Rectangle<float> meter;
            float last = std::numeric_limits<float>::quiet_NaN();
        } col[MultibandCompressor::numBands];
    };

    //==============================================================================
    class DeEsserEditor : public EditorBase
    {
    public:
        explicit DeEsserEditor (DeEsser& d) : EditorBase (d, 1060, 414), p (d)
        {
            detectBox = &combo (*d.detect);
            modeBox = &combo (*d.mode);
            rows = { &knob (*d.freq, "Inizio banda"), &knob (*d.freqHi, "Fine banda"),
                     &knob (*d.sens, "Sensibilita'"), &knob (*d.threshold, "Soglia (classica)"),
                     &knob (*d.range, "Riduzione massima") };
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                const float x0 = xOf (p.freq->get()), x1 = xOf (jmax (p.freq->get() * 1.01f, p.freqHi->get()));
                auto band = Rectangle<float>::leftTopRightBottom (x0, r.getY(), x1, r.getBottom());
                g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.20f), 0, r.getY(), Palette::accent.withAlpha (0.04f), 0, r.getBottom(), false));
                g.fillRect (band);
                g.setColour (Palette::accent.withAlpha (0.7f));
                g.drawVerticalLine ((int) x0, r.getY(), r.getBottom());
                g.drawVerticalLine ((int) x1, r.getY(), r.getBottom());
                g.setColour (Palette::accentLight);
                g.setFont (uiFont (11.0f, Font::bold));
                g.drawText ("SIBILANTI", band.withHeight (18.0f).translated (0.0f, 22.0f).expanded (30.0f, 0.0f), Justification::centred);
            };
            listenBtn = &toggle (*d.listen, "Ascolta cosa viene tolto (per trovare la banda)");
            detectBox->setTooltip ("Intelligente: interviene quando le \"s\" dominano sul resto della voce,\n"
                                   "qualunque sia il volume (sussurro o urlo): non serve regolare la soglia.\n"
                                   "Classico: interviene quando la banda supera una soglia fissa in dB.");
            modeBox->setTooltip ("Solo sibilanti: abbassa solo la banda scelta, il resto della voce resta identico.\n"
                                 "Tutto il segnale: abbassa tutta la voce durante le \"s\" (piu' naturale su alcune voci).");
            rows[0]->setTooltip ("Da dove partono le sibilanti: voce maschile circa 4-6 kHz, femminile circa 5-8 kHz");
            rows[1]->setTooltip ("Fin dove arrivano: lasciando fuori le frequenze piu' alte resta l'\"aria\" della voce");
            rows[2]->setTooltip ("Solo per il rilevamento intelligente: piu' alta = interviene anche su \"s\" leggere");
            rows[3]->setTooltip ("Solo per il rilevamento classico");
            resized();
        }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight() + 60, DisplayKind::spectrum);
            auto m = r.removeFromTop (36);
            detectLabel = m.removeFromLeft (100);
            detectBox->setBounds (m.reduced (6, 4));
            m = r.removeFromTop (36);
            modeLabel = m.removeFromLeft (100);
            modeBox->setBounds (m.reduced (6, 4));
            r.removeFromTop (4);
            placeKnobs (rows, r.removeFromTop (116), 120);
            listenBtn->setBounds (r.removeFromTop (32).withSizeKeepingCentre (420, 32));
            auto ml = r.removeFromTop (26);
            meterLabel = ml.removeFromLeft (100);
            meter = ml.reduced (6, 8).withHeight (10).toFloat();
            auto al = r.removeFromTop (26);
            actLabel = al.removeFromLeft (100);
            activity = al.reduced (6, 8).withHeight (10).toFloat();
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Rilevamento:", detectLabel, Justification::centredRight);
            g.drawText ("Modo:", modeLabel, Justification::centredRight);
            g.setColour (Palette::textDim);
            g.drawText ("Riduzione:", meterLabel, Justification::centredRight);
            g.drawText ("Sibilanti:", actLabel, Justification::centredRight);
            drawGrMeter (g, meter, p.meterA.load(), 24.0f);
            // quanto le sibilanti superano la soglia: verde sotto, giallo/arancio sopra (da -12 a +12 dB)
            const float a = jlimit (-12.0f, 12.0f, p.meterB.load());
            const float mid = activity.getX() + activity.getWidth() * 0.5f;
            const float pa = (a + 12.0f) / 24.0f;
            PluginLook::ledBar (g, activity, jmin (0.5f, pa), jmax (0.5f, pa), a > 0.0f ? 1.0f : 0.0f);
            g.setColour (Palette::text);
            g.fillRect (mid - 0.5f, activity.getY() - 3.0f, 1.0f, activity.getHeight() + 6.0f);
        }
        void repaintChanged() override
        {
            const float v = p.meterA.load(), a = std::round (p.meterB.load() * 2.0f) * 0.5f;
            if (v != last || a != lastAct) { last = v; lastAct = a; repaint (grMeterArea (meter)); repaint (activity.expanded (2.0f, 4.0f).toNearestInt()); }
        }
    private:
        DeEsser& p;
        std::vector<Slider*> rows;
        ComboBox *modeBox = nullptr, *detectBox = nullptr;
        ToggleButton* listenBtn = nullptr;
        Rectangle<int> modeLabel, detectLabel, meterLabel, actLabel;
        Rectangle<float> meter, activity;
        float last = std::numeric_limits<float>::quiet_NaN(), lastAct = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class NoiseReductionEditor : public EditorBase
    {
    public:
        explicit NoiseReductionEditor (NoiseReduction& n) : EditorBase (n, 1000, 414), p (n)
        {
            modeBox = &combo (*n.mode);
            levelBox = &combo (*n.intensity);
            chBox = &combo (*n.channels);
            chBox->setTooltip ("Mono: un solo calcolo per entrambi i lati (meta' CPU), adatto a un microfono");
            mix = &knob (*n.outGain, "Guadagno di output");
            gateKnob = &knob (*n.gate, "Silenzio pause");
            gateKnob->setTooltip ("Abbassa ancora il fondo che resta quando non parli (fino a -30 dB).\nPer la voce parlata: con canto o strumenti lascialo a 0.");
            postBtn = &toggle (*n.postFilter, "Pulizia extra (solo DeepFilterNet: meno rumore residuo)");
            modeBox->setTooltip ("DeepFilterNet: qualita' migliore, usa piu' CPU (circa 15% di un core in stereo).\n"
                                 "Con buffer audio molto piccoli (64-128 campioni) puo' causare interruzioni: usa Mono o RNNoise.\n"
                                 "RNNoise: leggerissimo, ottimo per voce e rumori costanti.\n"
                                 "Spettrale: non e' una rete neurale, non altera musica, canto e strumenti;\n"
                                 "ideale per fruscio, ventole e rumori costanti (impara il rumore da solo in 1-2 secondi).");
            levelBox->setTooltip ("Quanto puo' abbassare il rumore: piu' forte = piu' silenzio tra le parole,\nma la voce puo' suonare meno naturale.");
            resized();
        }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight() + 80, DisplayKind::spectrum);
            auto row = [&r] (Rectangle<int>& label) { auto x = r.removeFromTop (38); label = x.removeFromLeft (100); return x.reduced (6, 4); };
            modeBox->setBounds (row (modeLabel));
            levelBox->setBounds (row (levelLabel));
            chBox->setBounds (row (chLabel));
            postBtn->setBounds (r.removeFromTop (32).withTrimmedLeft (100));
            r.removeFromTop (4);
            placeKnobs ({ gateKnob, mix }, r.removeFromTop (124), 150);
            meter = r.removeFromTop (30).reduced (20, 8).withHeight (12).toFloat();
            info = r.removeFromTop (40).reduced (20, 0);
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Motore:", modeLabel, Justification::centredRight);
            g.drawText ("Intensita':", levelLabel, Justification::centredRight);
            g.drawText ("Canali:", chLabel, Justification::centredRight);
            drawGrMeter (g, meter, p.meterA.load(), 40.0f);
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawFittedText (p.statusText(), info, Justification::topLeft, 3);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 2.0f);
            const auto s = p.statusText();
            if (v != last || s != lastStatus) { last = v; lastStatus = s; repaint(); }
        }
    private:
        NoiseReduction& p;
        ComboBox *modeBox = nullptr, *levelBox = nullptr, *chBox = nullptr;
        Slider *mix = nullptr, *gateKnob = nullptr;
        ToggleButton* postBtn = nullptr;
        Rectangle<int> modeLabel, levelLabel, chLabel, info;
        Rectangle<float> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
        String lastStatus;
    };

    //==============================================================================
    class VoiceDeepenerEditor : public EditorBase
    {
    public:
        explicit VoiceDeepenerEditor (VoiceDeepener& v) : EditorBase (v, 780, 316), p (v)
        {
            amt = &knob (*v.amount, "Intensita'");
            amt->setTooltip ("0% = invariato. 50% = mezzo semitono sotto, bassi piu' pieni, voce piu' costante; 100% = un semitono sotto.");
            modeBox = &combo (*v.mode);
            modeBox->setTooltip ("Normale: naturale. Incisiva: circa il doppio dei bassi e del livellamento.");
            gain = &knob (*v.outGain, "Guadagno di output");
            resized();
        }
        void resized() override
        {
            auto r = splitOrb (content(), content().getHeight());
            auto x = r.removeFromTop (38); modeLabel = x.removeFromLeft (100); modeBox->setBounds (x.reduced (6, 4).withWidth (300));
            r.removeFromTop (4);
            placeKnobs ({ amt, gain }, r.removeFromTop (160), 170);
            info = r.removeFromTop (36);
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Modalita':", modeLabel, Justification::centredRight);
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            const double st = -p.amount->get() * 0.01;
            g.drawFittedText ("Intonazione " + String (st, 2) + " semitoni, voce " + (p.meterA.load() >= 0 ? "+" : "") + String (p.meterA.load(), 1)
                              + " dB. Latenza " + String (p.getLatencySamples() * 1000.0 / jmax (1.0, p.getSampleRate()), 1) + " ms.", info, Justification::topLeft, 2);
        }
        void repaintChanged() override
        {
            // il testo mostra anche semitoni e latenza: ridisegna l'area info se cambia uno dei tre
            const float v = std::round (p.meterA.load() * 2.0f);
            const float a = p.amount->get();
            const int l = p.getLatencySamples();
            if (v != last || a != lastAmt || l != lastLat) { last = v; lastAmt = a; lastLat = l; repaint (info); }
        }
    private:
        VoiceDeepener& p;
        Slider *amt = nullptr, *gain = nullptr;
        ComboBox* modeBox = nullptr;
        Rectangle<int> modeLabel, info;
        float last = std::numeric_limits<float>::quiet_NaN(), lastAmt = std::numeric_limits<float>::quiet_NaN();
        int lastLat = -1;
    };

    class DynamicBandEditor : public EditorBase
    {
    public:
        explicit DynamicBandEditor (DynamicBand& d) : EditorBase (d, 1020, 336), p (d)
        {
            rows = { &knob (*d.lowF, "Inizio banda"), &knob (*d.highF, "Fine banda"),
                     &knob (*d.threshold, "Soglia"), &knob (*d.range, "Range"),
                     &knob (*d.ratio, "Rapporto"), &knob (*d.knee, "Ginocchio (knee)"),
                     &knob (*d.attack, "Attacco"), &knob (*d.release, "Rilascio"),
                     &knob (*d.lookahead, "Look-ahead"), &knob (*d.outGain, "Guadagno di output") };
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                const float x0 = xOf (p.lowF->get()), x1 = xOf (jmax (p.lowF->get() * 1.01f, p.highF->get()));
                auto band = Rectangle<float>::leftTopRightBottom (x0, r.getY(), x1, r.getBottom());
                g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.20f), 0, r.getY(), Palette::accent.withAlpha (0.04f), 0, r.getBottom(), false));
                g.fillRect (band);
                g.setColour (Palette::accent.withAlpha (0.7f));
                g.drawVerticalLine ((int) x0, r.getY(), r.getBottom());
                g.drawVerticalLine ((int) x1, r.getY(), r.getBottom());
                g.setColour (Palette::accentLight);
                g.setFont (uiFont (11.0f, Font::bold));
                g.drawText ("BANDA", band.withHeight (18.0f).translated (0.0f, 22.0f).expanded (30.0f, 0.0f), Justification::centred);
            };
            rows[0]->setTooltip ("Banda compressa: passa-alto Linkwitz-Riley 24 dB/ottava a questa frequenza.");
            rows[1]->setTooltip ("Banda compressa: passa-basso Linkwitz-Riley 24 dB/ottava a questa frequenza.");
            rows[3]->setTooltip ("Riduzione massima della banda.");
            rows[8]->setTooltip ("Il compressore vede i picchi in anticipo. La latenza dell'effetto e' il look-ahead + 1 ms (con 1 ms: 2 ms = 96 campioni a 48 kHz; con 0 nessuna latenza).");
            resized();
        }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight() + 60, DisplayKind::spectrum);
            placeKnobs ({ rows.begin(), rows.begin() + 5 }, r.removeFromTop (118), 118);
            r.removeFromTop (4);
            placeKnobs ({ rows.begin() + 5, rows.end() }, r.removeFromTop (118), 118);
            r.removeFromTop (4);
            info = r.removeFromTop (36);
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawFittedText ("Riduzione " + String (p.meterA.load(), 1) + " dB. Latenza " + String (p.getLatencySamples() * 1000.0 / jmax (1.0, p.getSampleRate()), 2)
                              + " ms. A riposo il segnale passa intatto: la fase cambia solo mentre comprime.", info, Justification::topLeft, 2);
        }
        void repaintChanged() override
        {
            // il testo mostra anche la latenza (dipende dal look-ahead): ridisegna l'area info se cambia
            const float v = std::round (p.meterA.load() * 10.0f);
            const int l = p.getLatencySamples();
            if (v != last || l != lastLat) { last = v; lastLat = l; repaint (info); }
        }
    private:
        DynamicBand& p;
        std::vector<Slider*> rows;
        Rectangle<int> info;
        float last = std::numeric_limits<float>::quiet_NaN();
        int lastLat = -1;
    };

//==============================================================================
    class PitchCorrectorEditor : public EditorBase, public TooltipClient
    {
    public:
        explicit PitchCorrectorEditor (PitchCorrector& a) : EditorBase (a, 940, 620), p (a)
        {
            keyBox = &combo (*a.key);
            scaleBox = &combo (*a.scale);
            rangeBox = &combo (*a.range);
            keyBox->setTooltip ("Tonalita': C# e Db sono la stessa nota (es. Bb minor = A# / Bb + Minore).");
            rangeBox->setTooltip ("Nota piu' grave della voce. Piu' e' alta, piu' bassa e' la latenza (Grave ~11 ms, Media ~9 ms, Acuta ~6 ms a 48 kHz).");
            stabBox = &combo (*a.stabilizer);
            stabBox->setTooltip ("Una nota nuova viene presa solo se la voce ci resta per un po': niente salti quando la voce oscilla tra due note.");
            rows = { &knob (*a.speed, "Retune speed"), &knob (*a.sustain, "Sustain"), &knob (*a.amount, "Amount"),
                     &knob (*a.tolerance, "Tolleranza (flex)"), &knob (*a.refA, "Riferimento La"),
                     &knob (*a.dblMix, "Doubler Mix"), &knob (*a.dblWidth, "Doubler ampiezza"),
                     &knob (*a.outGain, "Guadagno di output") };
            rows[5]->setTooltip ("Aggiunge due copie della voce corretta, leggermente sfasate e stonate come due riprese cantate (0% = spento).");
            rows[6]->setTooltip ("Quanto le due copie del doubler sono aperte a sinistra e a destra (solo tracce stereo).");
            rows[0]->setTooltip ("Quanto in fretta la voce va sulla nota (costante di tempo). 0 = istantaneo (effetto robotico), 10-50 ms = naturale ma intonato, oltre = leggero.\n"
                                 "Valori negativi (fino a -3 ms): istantaneo con un piccolo scatto oltre la nota a ogni cambio.");
            rows[1]->setTooltip ("Sulle note tenute: negativo = correzione piu' lenta, passa il vibrato naturale (-100 = quasi tutto); positivo = ancora piu' rapida e piatta.");
            rows[2]->setTooltip ("Quanta correzione: 100% = fino alla nota, 50% = a meta' strada.");
            rows[3]->setTooltip ("Entro questi cent dalla nota la voce non viene toccata (come Flex-Tune): 0 = corregge sempre, 20-50 = lascia le piccole sfumature naturali.");
            rows[4]->setTooltip ("Frequenza del La di riferimento (440 Hz standard). Cambiala solo se la base e' accordata diversamente (es. 432 o 442 Hz).");
            rows[7]->setTooltip ("Volume in uscita dall'autotune (0 dB = invariato).");
            scaleBox->setTooltip (tipScale);
            rows[0]->getProperties().set ("bq.big", true);
            rows[2]->getProperties().set ("bq.big", true);
            resized();
        }
        void resized() override
        {
            auto all = content();
            auto top = all.removeFromTop (330);
            auto r = splitOrb (top, 330);
            // come metaTune: Speed e Amount grandi, Sustain piccola in mezzo
            auto big = r.removeFromTop (176);
            const int bw = big.getWidth();
            placeKnob (*rows[0], big.removeFromLeft (bw * 38 / 100).withSizeKeepingCentre (170, 170));
            placeKnob (*rows[2], big.removeFromRight (bw * 38 / 100).withSizeKeepingCentre (170, 170));
            placeKnob (*rows[1], big.withSizeKeepingCentre (104, 104).translated (0, -26));
            r.removeFromTop (2);
            placeKnobs ({ rows[3], rows[4], rows[5], rows[6], rows[7] }, r.removeFromTop (112), 108);
            all.removeFromTop (8);
            auto strip = all.removeFromTop (54);
            const int cw = strip.getWidth() / 4;
            auto cell = [&] (ComboBox* c, Rectangle<int>& lab)
            {
                auto x = strip.removeFromLeft (cw).reduced (8, 0);
                lab = x.removeFromTop (18);
                c->setBounds (x.withHeight (32));
            };
            cell (keyBox, keyLab); cell (scaleBox, scaleLab); cell (stabBox, stabLab); cell (rangeBox, rangeLab);
            all.removeFromTop (10);
            notesArea = all.removeFromTop (120).reduced (4, 0);
            notesLab = {};
            all.removeFromTop (8);
            auto bot = all.removeFromTop (30);
            noteArea = bot.removeFromLeft (bot.getWidth() / 2).withTrimmedLeft (70);
            meter = bot.withTrimmedLeft (100).reduced (6, 9).toFloat();
            info = all.removeFromTop (18).withTrimmedLeft (bot.getX() + 106 - all.getX());
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f, Font::bold));
            g.drawText ("TONALITA'", keyLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("SCALA", scaleLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("NOTE STABILIZER", stabLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("VOCE", rangeLab.withTrimmedLeft (10), Justification::centredLeft);
            // tasti delle note: pieni = attive (dalla scala scelta o personalizzate), nota rilevata sottolineata
            const int act = p.activeNotes();
            const int heard = p.meterA.load() >= 0.0f ? ((int) std::round (p.meterA.load()) % 12 + 12) % 12 : -1;
            // tastiera: tasti accesi in arancio = note attive, la nota cantata brilla
            PluginLook::panelBox (g, notesArea.toFloat().expanded (6.0f, 6.0f));
            for (int pass = 0; pass < 2; ++pass)
                for (int k = 0; k < 12; ++k)
                {
                    const bool black = isBlack (k);
                    if (black != (pass == 1)) continue;
                    drawKey (g, noteCell (k).toFloat(), k, black, ((act >> k) & 1) != 0, k == heard, k == hoverKey);
                }

            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Nota:", noteArea.withX (noteArea.getX() - 70).withWidth (62), Justification::centredRight);
            g.drawText ("Correzione:", Rectangle<float> (meter.getX() - 96.0f, meter.getCentreY() - 9.0f, 88.0f, 18.0f).toNearestInt(), Justification::centredRight);
            const float note = p.meterA.load(), target = p.meterC.load(), cents = p.meterB.load();
            g.setFont (uiFont (20.0f, Font::bold));
            String s = "--";
            if (note >= 0.0f)
            {
                const float dev = (note - std::round (note)) * 100.0f;
                s = PitchCorrector::noteName (note) + (dev >= 0 ? " +" : " ") + String (roundToInt (dev)) + " cent"
                    + (target >= 0.0f ? "  ->  " + PitchCorrector::noteName (target) : String ("  (nessuna nota attiva)"));
            }
            g.drawText (s, noteArea, Justification::centredLeft);
            // correzione applicata: -100 ... +100 cent
            const float c = jlimit (-100.0f, 100.0f, cents);
            const float p1 = 0.5f + c / 200.0f;
            PluginLook::ledBar (g, meter, jmin (0.5f, p1) - 0.01f, jmax (0.5f, p1) + 0.01f, std::abs (c) / 100.0f);
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawText ("Correzione " + String (roundToInt (cents)) + " cent. Latenza " + String (p.getLatencySamples() * 1000.0 / jmax (1.0, p.getSampleRate()), 1) + " ms.",
                        info, Justification::centredLeft);
        }
        void repaintChanged() override
        {
            const float a = std::round (p.meterA.load() * 100.0f), c = std::round (p.meterB.load()), t = p.meterC.load();
            const int l = p.getLatencySamples();
            if (a != lastA || c != lastC || t != lastT || l != lastLat)
            {
                lastA = a; lastC = c; lastT = t; lastLat = l;
                repaint (noteArea.getUnion (info).getUnion (meter.toNearestInt().expanded (2)));
            }
            const int act = p.activeNotes();
            const int heard = p.meterA.load() >= 0.0f ? ((int) std::round (p.meterA.load()) % 12 + 12) % 12 : -1;
            if (act != lastAct || heard != lastHeard) { lastAct = act; lastHeard = heard; repaint (notesArea.expanded (8)); }
        }
        void mouseDown (const MouseEvent& e) override
        {
            const int k = keyAt (e.getPosition());
            if (k >= 0) toggleNote (k);
        }
        void mouseMove (const MouseEvent& e) override
        {
            const int k = keyAt (e.getPosition());
            if (k != hoverKey) { hoverKey = k; repaint (notesArea.expanded (8)); }
        }
        void mouseExit (const MouseEvent&) override { if (hoverKey >= 0) { hoverKey = -1; repaint (notesArea.expanded (8)); } }
        static bool isBlack (int k) { return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
        int keyAt (Point<int> pos) const
        {
            for (int k = 0; k < 12; ++k) if (isBlack (k) && noteCell (k).contains (pos)) return k;
            for (int k = 0; k < 12; ++k) if (! isBlack (k) && noteCell (k).contains (pos)) return k;
            return -1;
        }
        void drawKey (Graphics& g, Rectangle<float> r, int k, bool black, bool on, bool heard, bool hot)
        {
            using namespace Palette;
            const float gl = glow();
            Path key; key.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5.0f, 5.0f, false, false, true, true);
            if (heard)
            {
                g.setColour (accent.withAlpha (0.25f + 0.25f * gl)); g.fillRoundedRectangle (r.expanded (6.0f), 10.0f);
                g.setColour (accent.withAlpha (0.45f + 0.35f * gl)); g.fillRoundedRectangle (r.expanded (2.5f), 7.0f);
            }
            if (black)
                g.setGradientFill (on ? ColourGradient (Colour (0xffd8661c), 0, r.getY(), Colour (0xff5a1e06), 0, r.getBottom(), false)
                                      : ColourGradient (Colour (0xff2c2c30), 0, r.getY(), Colour (0xff0e0e10), 0, r.getBottom(), false));
            else
                g.setGradientFill (on ? ColourGradient (Colour (0xffffd3a0), 0, r.getY(), accent.interpolatedWith (accentDeep, 0.35f), 0, r.getBottom(), false)
                                      : ColourGradient (Colour (0xff6c6c72), 0, r.getY(), Colour (0xff3a3a3f), 0, r.getBottom(), false));
            g.fillPath (key);
            if (heard)
            {
                g.setGradientFill (ColourGradient (Colour (0xffffe9cc).withAlpha (0.85f), r.getCentreX(), r.getBottom() - 8.0f, accentLight.withAlpha (0.0f), r.getCentreX(), r.getY() + r.getHeight() * 0.25f, false));
                g.fillPath (key);
            }
            if (hot) { g.setColour (Colours::white.withAlpha (0.12f)); g.fillPath (key); }
            g.setColour (Colours::black.withAlpha (0.8f));
            g.strokePath (key, PathStrokeType (1.0f));
            g.setColour (Colour (0x30ffffff));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 2.0f, r.getRight() - 2.0f);
            g.setColour (on ? (black ? Colours::white : Colour (0xff3a1204)) : (black ? textDim : Colour (0xffd8d8dc)));
            g.setFont (uiFont (black ? 11.0f : 13.0f, Font::bold));
            g.drawText (PitchCorrector::noteClass (k), r.withTrimmedBottom (6.0f).toNearestInt(), Justification::centredBottom);
        }
        /** Un clic su una nota: si passa alla scala personalizzata (partendo dalle note della scala attuale) e la nota cambia. */
        void toggleNote (int k)
        {
            auto setBool = [] (AudioParameterBool& b, bool v)
            {
                if (b.get() == v) return;
                b.beginChangeGesture(); b.setValueNotifyingHost (v ? 1.0f : 0.0f); b.endChangeGesture();
            };
            if (p.scale->getIndex() != PitchCorrector::customScale)
            {
                const int act = p.activeNotes();
                for (int j = 0; j < 12; ++j) setBool (*p.notes[(size_t) j], ((act >> j) & 1) != 0);
                p.scale->beginChangeGesture();
                p.scale->setValueNotifyingHost (p.scale->convertTo0to1 ((float) PitchCorrector::customScale));
                p.scale->endChangeGesture();
            }
            setBool (*p.notes[(size_t) k], ! p.notes[(size_t) k]->get());
            repaint (notesArea.expanded (2));
        }
        Rectangle<int> noteCell (int k) const
        {
            static const int whiteIdx[12] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
            static const int blackAfter[12] = { -1, 0, -1, 1, -1, -1, 3, -1, 4, -1, 5, -1 };
            const float ww = (float) notesArea.getWidth() / 7.0f, x0 = (float) notesArea.getX();
            if (whiteIdx[k] >= 0)
                return Rectangle<float> (x0 + (float) whiteIdx[k] * ww, (float) notesArea.getY(), ww, (float) notesArea.getHeight()).reduced (1.0f, 0.0f).toNearestInt();
            const float bw = ww * 0.58f;
            return Rectangle<float> (x0 + (float) (blackAfter[k] + 1) * ww - bw * 0.5f, (float) notesArea.getY(), bw, (float) notesArea.getHeight() * 0.6f).toNearestInt();
        }

        /** Nuvolette delle parti disegnate (etichette dei menu, tasti delle note, indicatori). */
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            if (keyLab.contains (m))   return keyBox->getTooltip();
            if (scaleLab.contains (m)) return tipScale;
            if (stabLab.contains (m))  return stabBox->getTooltip();
            if (rangeLab.contains (m)) return rangeBox->getTooltip();
            if (notesLab.contains (m) || notesArea.expanded (2).contains (m))
                return "Note su cui la voce puo' andare (piene = attive). Clic su un tasto per accenderlo o spegnerlo: si passa alla scala "
                       "Personalizzata partendo dalle note attuali. Il trattino indica la nota che stai cantando.";
            if (noteArea.withX (14).withRight (noteArea.getRight()).contains (m))
                return "Nota che stai cantando, quanti cent e' lontana dal centro e la nota su cui viene portata.";
            if (meter.toNearestInt().withX (14).withRight (meter.toNearestInt().getRight()).expanded (0, 4).contains (m) || info.contains (m))
                return "Correzione applicata in questo momento, in cent (barra a destra = verso l'alto). Sotto: latenza dell'effetto.";
            return {};
        }
        static constexpr const char* tipScale = "Note permesse: la voce va sempre su quella piu' vicina. Cromatica = tutte e 12. "
                                                "Maggiore/minore e le altre usano la tonalita' scelta sopra. Personalizzata = solo le note accese nei tasti.";
    private:
        PitchCorrector& p;
        ComboBox *keyBox = nullptr, *scaleBox = nullptr, *rangeBox = nullptr, *stabBox = nullptr;
        std::vector<Slider*> rows;
        Rectangle<int> keyLab, scaleLab, rangeLab, stabLab, noteArea, info, notesLab, notesArea;
        int lastAct = -1, lastHeard = -2, hoverKey = -1;
        Rectangle<float> meter;
        float lastA = std::numeric_limits<float>::quiet_NaN(), lastC = lastA, lastT = lastA;
        int lastLat = -1;
    };

    class VoiceRestoreEditor : public EditorBase, public TooltipClient
    {
    public:
        explicit VoiceRestoreEditor (VoiceRestore& v) : EditorBase (v, 920, 616), p (v)
        {
            algoBox = &combo (*v.algo);
            algoBox->setTooltip (tipAlgo);
            rows = { &knob (*v.mix, "Mix"), &knob (*v.mixLow, "Mix bassi"), &knob (*v.mixMid, "Mix medi"),
                     &knob (*v.mixHigh, "Mix alti"), &knob (*v.xLow, "Incrocio bassi/medi"), &knob (*v.xHigh, "Incrocio medi/alti"),
                     &knob (*v.inGain, "In"), &knob (*v.outGain, "Out") };
            enableSpectrum();
            rows[0]->getProperties().set ("bq.big", true);
            rows[0]->setTooltip ("Quanto restauro: 0% = voce originale, 100% = tutta restaurata. Se senti artefatti, abbassalo un po'.");
            rows[1]->setTooltip ("Quanto restauro nei bassi (sotto l'incrocio bassi/medi), in proporzione al Mix: qui finiscono i bassi ricostruiti.");
            rows[2]->setTooltip ("Quanto restauro nei medi (tra i due incroci), in proporzione al Mix.");
            rows[3]->setTooltip ("Quanto restauro negli alti (sopra l'incrocio medi/alti), in proporzione al Mix: qui finiscono gli alti ricostruiti.");
            rows[4]->setTooltip ("Dove finiscono i bassi e iniziano i medi, per i Mix per banda.");
            rows[5]->setTooltip ("Dove finiscono i medi e iniziano gli alti, per i Mix per banda.");
            rows[6]->setTooltip ("Volume prima del restauro: alzalo solo se la voce e' molto bassa.");
            rows[7]->setTooltip ("Volume dopo il restauro.");
            resized();
        }
        void resized() override
        {
            auto all = content();
            auto top = all.removeFromTop (300);
            auto r = splitOrb (top, 300);
            auto row1 = r.removeFromTop (156);
            auto left = row1.removeFromLeft (180).withSizeKeepingCentre (176, 56);
            algoLab = left.removeFromTop (22);
            algoBox->setBounds (left.withHeight (30));
            auto right = row1.removeFromRight (200);
            placeKnobs ({ rows[6], rows[7] }, right.withSizeKeepingCentre (right.getWidth(), 100), 100);
            placeKnob (*rows[0], row1.withSizeKeepingCentre (156, 156));
            placeKnobs ({ rows[1], rows[2], rows[3], rows[4], rows[5] }, r.removeFromTop (118), 112);
            all.removeFromTop (6);
            info = all.removeFromTop (34);
            graph = all;
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Algoritmo attivo", algoLab, Justification::centred);
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawFittedText (p.statusText(), info, Justification::topLeft, 2);
            // spettro: originale pieno, restaurato come linea
            auto gr = graph.toFloat();
            PluginLook::panelBox (g, gr);
            const float top = -20.0f, bottom = -100.0f;
            for (float db = -30.0f; db > bottom; db -= 15.0f)
            {
                g.setColour (Palette::grid);
                g.drawHorizontalLine ((int) (gr.getY() + gr.getHeight() * (top - db) / (top - bottom)), gr.getX() + 1, gr.getRight() - 1);
            }
            auto xOf = [&] (float hz) { return gr.getX() + gr.getWidth() * (float) (std::log2 (hz / 40.0f) / std::log2 (22000.0f / 40.0f)); };
            auto yOf = [&] (float db) { return gr.getY() + gr.getHeight() * jlimit (0.0f, 1.0f, (top - db) / (top - bottom)); };
            g.setFont (uiFont (10.0f));
            g.setFont (uiFont (12.0f, Font::bold));
            for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 15000.0f })
            {
                g.setColour (Palette::grid);
                g.drawVerticalLine ((int) xOf (hz), gr.getY() + 1, gr.getBottom() - 1);
                g.setColour (Palette::textDim);
                g.drawText (hz >= 1000 ? String ((int) (hz / 1000)) + " k" : String ((int) hz), Rectangle<float> (xOf (hz) - 20, gr.getY() + 4, 40, 14), Justification::centred);
            }
            drawSpectrum (g, gr.reduced (1.0f), [&xOf] (float hz) { return xOf (hz); });
            g.setColour (Palette::textDim);
            g.setFont (uiFont (11.0f));
            g.drawText ("grigio = originale, arancio = restaurata", gr.reduced (8, 4), Justification::bottomRight);
        }
        void repaintChanged() override { repaint (graph); repaint (info); }
        void audioChanged() override { repaint (graph); }
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            if (algoLab.contains (m)) return tipAlgo;
            if (graph.contains (m)) return "Spettro della voce: area piena = originale, linea = restaurata. Dove l'area manca (bassi o alti tagliati) la linea mostra le frequenze ricostruite.";
            if (info.contains (m)) return "Cosa sta ricostruendo il restauro in questo momento: bande ricostruite, eco misurata, picchi riparati e latenza.";
            return {};
        }
        static constexpr const char* tipAlgo = "Studio: toglie rumore ed eco, ricostruisce le frequenze mancanti e da' il timbro di una voce registrata in studio. "
                                               "Naturale: come Studio ma lascia il timbro originale. Delicata: pulizia leggera, resta un po' di ambiente. "
                                               "Solo ricostruzione: non toglie rumore ne' eco, ricostruisce solo le frequenze e il timbro.";
    private:
        VoiceRestore& p;
        ComboBox* algoBox = nullptr;
        std::vector<Slider*> rows;
        Rectangle<int> algoLab, info, graph;
    };

    inline AudioProcessorEditor* VoiceRestore::createEditor()        { return new VoiceRestoreEditor (*this); }

    inline AudioProcessorEditor* PitchCorrector::createEditor()      { return new PitchCorrectorEditor (*this); }

    inline AudioProcessorEditor* DynamicBand::createEditor()         { return new DynamicBandEditor (*this); }
    inline AudioProcessorEditor* VoiceDeepener::createEditor()       { return new VoiceDeepenerEditor (*this); }
    inline AudioProcessorEditor* StereoWider::createEditor()         { return new WiderEditor (*this); }
    inline AudioProcessorEditor* MultibandCompressor::createEditor() { return new MultibandEditor (*this); }
    inline AudioProcessorEditor* DeEsser::createEditor()             { return new DeEsserEditor (*this); }
    inline AudioProcessorEditor* NoiseReduction::createEditor()      { return new NoiseReductionEditor (*this); }
}
