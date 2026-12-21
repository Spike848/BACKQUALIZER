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

    class AutoVocoderEditor : public EditorBase, public TooltipClient
    {
    public:
        explicit AutoVocoderEditor (AutoVocoder& a) : EditorBase (a, 960, 724), p (a)
        {
            // un solo menu, senza teoria: la tonalita' della canzone (maggiore e relativa minore hanno le stesse note)
            keyBox = &songKey;
            addAndMakeVisible (songKey);
            for (int k = 0; k < 12; ++k) songKey.addItem (songKeyName (k), k + 1);
            songKey.setTooltip ("Scegli la tonalita' della canzone (la trovi su internet cercando titolo + key). "
                                "Maggiore e relativa minore hanno le stesse note, quindi vanno bene tutte e due: l'effetto si adatta da solo alla scala.");
            songKey.onChange = [this]
            {
                const int id = songKey.getSelectedId();
                if (id <= 0) return;
                setChoice (*p.key, id - 1);
                setChoice (*p.scale, 0);   // Maggiore: le armonie usano le note della scala, uguali per la relativa minore
            };
            syncSongKey();
            harmBox = &combo (*a.harmony); harmBox->setTooltip ("Che accordo costruire sopra/sotto la melodia cantata: le note dell'accordo seguono da sole la tua voce.");
            waveBox = &combo (*a.wave);    waveBox->setTooltip ("Timbro del sintetizzatore interno che fa da portante (Supersaw = il classico suono pieno da vocoder).");
            big = { &knob (*a.retune, "Retune"), &knob (*a.mix, "Dry/Wet"), &knob (*a.formant, "Formante") };
            big[0]->setTooltip ("Quanto in fretta l'accordo segue la melodia: 0 = salto netto (robotico), 15-40 ms = scorrevole, oltre = glide.");
            big[1]->setTooltip ("Dry/Wet: quanto effetto mescolato alla tua voce. 0% = solo voce, 50% = voce + armonie, 100% = solo vocoder.");
            big[2]->setTooltip ("Sposta le formanti del vocoder: negativo = voce piu' scura e grande, positivo = piu' chiara e piccola.");
            big[0]->getProperties().set ("bq.big", true);
            big[1]->getProperties().set ("bq.big", true);
            row1 = { &knob (*a.octave, "Ottava"), &knob (*a.detune, "Detune"), &knob (*a.voices, "Voci per nota"), &knob (*a.width, "Larghezza"), &knob (*a.outGain, "Uscita") };
            presetBox.addItem ("Predefinito", 1);
            presetBox.addItem ("Headlights (coro vocoder a scatto)", 2);
            presetBox.addItem ("Stan SB (accordi pieni e aperti, mono, in primo piano)", 3);
            presetBox.setSelectedId (a.getCurrentProgram() + 1, dontSendNotification);
            presetBox.setTooltip ("Suoni pronti. Headlights: coro del vocoder a scatto sotto la melodia. Stan SB: accordi pieni e aperti, mono. "
                                  "Poi scegli solo la tonalita' della canzone e regola Dry/Wet. Per la voce intonata come nei brani, metti l'autotune prima del vocoder.");
            presetBox.onChange = [this] { p.setCurrentProgram (presetBox.getSelectedId() - 1); };
            addAndMakeVisible (presetBox);
            row2 = { &knob (*a.bands, "Bande"), &knob (*a.attack, "Attacco"), &knob (*a.release, "Rilascio"), &knob (*a.sibilance, "Sibilanti"), &knob (*a.noise, "Rumore portante"),
                     &knob (*a.lowCut, "Taglio bassi"), &knob (*a.presence, "Presenza"), &knob (*a.chordHold, "Tieni accordo") };
            row1[0]->setTooltip ("Sposta tutto l'accordo di ottave (-1 = piu' grave e profondo).");
            row1[1]->setTooltip ("Quanto sono stonate tra loro le voci del Supersaw: piu' alto = suono piu' largo e corale.");
            row1[2]->setTooltip ("Quanti oscillatori per ogni nota dell'accordo (piu' voci = piu' pieno, un po' piu' di CPU).");
            row1[3]->setTooltip ("Apertura stereo delle note dell'accordo (solo tracce stereo).");
            row1[4]->setTooltip ("Volume in uscita (0 dB = invariato).");
            row2[0]->setTooltip ("Numero di bande del vocoder: poche = robotico e scuro, tante = piu' intelligibile.");
            row2[1]->setTooltip ("Quanto in fretta le bande seguono la voce (attacco).");
            row2[2]->setTooltip ("Quanto in fretta le bande si spengono: alto = scia piu' lunga e morbida.");
            row2[3]->setTooltip ("Lascia passare le S e le consonanti della voce vera, per capire meglio le parole.");
            row2[5]->setTooltip ("Toglie i bassi dall'effetto (non dalla voce): piu' alto = vocoder piu' leggero e in primo piano.");
            row2[6]->setTooltip ("Spinge (o toglie) la zona 1-4 kHz dell'effetto: piu' alto = vocoder piu' presente e tagliente nel mix.");
            row2[4]->setTooltip ("Rumore nella portante sulle consonanti (sulle parti non intonate).");
            row2[7]->setTooltip ("Tiene fermo l'accordo finche' la melodia resta sulle sue note: armonia stabile, niente cambi a ogni sillaba.");
            resized();
        }
        void resized() override
        {
            auto all = content();
            auto top = all.removeFromTop (320);
            auto r = splitOrb (top, 320);
            // il vocoder ha un display tutto suo (ruota delle note + anello delle bande) al posto della sfera
            wheelArea = top.withWidth (r.getX() - top.getX()).reduced (4);
            hideOrb();
            auto bigR = r.removeFromTop (172);
            const int bw = bigR.getWidth();
            placeKnob (*big[0], bigR.removeFromLeft (bw * 38 / 100).withSizeKeepingCentre (166, 166));
            placeKnob (*big[1], bigR.removeFromRight (bw * 38 / 100).withSizeKeepingCentre (166, 166));
            placeKnob (*big[2], bigR.withSizeKeepingCentre (104, 104).translated (0, -24));
            r.removeFromTop (2);
            placeKnobs (row1, r.removeFromTop (110), 106);
            all.removeFromTop (8);
            auto strip = all.removeFromTop (54);
            const int cw = strip.getWidth() / 4;
            auto cell = [&] (ComboBox* c, Rectangle<int>& lab)
            {
                auto x = strip.removeFromLeft (cw).reduced (8, 0);
                lab = x.removeFromTop (18);
                c->setBounds (x.withHeight (32));
            };
            cell (&presetBox, presetLab); cell (keyBox, keyLab); cell (harmBox, harmLab); cell (waveBox, waveLab);
            all.removeFromTop (4);
            placeKnobs (row2, all.removeFromTop (100).reduced (10, 0), 100);
            all.removeFromTop (10);
            auto bottom = all.removeFromTop (150);
            kbArea = bottom.removeFromLeft (bottom.getWidth() * 56 / 100).reduced (6, 0);
            bottom.removeFromLeft (14);
            barsArea = bottom.reduced (6, 0);
            all.removeFromTop (8);
            info = all.removeFromTop (20).reduced (6, 0);
        }
        // ---------------------------------------------------------- tastiera: 4 ottave, note dell'accordo accese
        static bool isBlack (int k) { k = ((k % 12) + 12) % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
        static constexpr int kbLow = 36, kbHigh = 84;   // C2 .. C6
        Rectangle<float> keyRect (int m) const
        {
            int whites = 0; for (int i = kbLow; i < kbHigh; ++i) if (! isBlack (i)) ++whites;
            const float ww = (float) kbArea.getWidth() / (float) whites;
            int wi = 0; for (int i = kbLow; i < m; ++i) if (! isBlack (i)) ++wi;
            const float x0 = (float) kbArea.getX(), y0 = (float) kbArea.getY(), h = (float) kbArea.getHeight();
            if (! isBlack (m)) return { x0 + wi * ww + 0.5f, y0, ww - 1.0f, h };
            const float bw = ww * 0.6f;
            return { x0 + wi * ww - bw * 0.5f, y0, bw, h * 0.6f };
        }
        static Colour vocA() { return Colour (0xffff3d7f); }   // magenta neon: il colore del vocoder
        static String shortKey (int k)
        {
            static const char* en[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            return en[((k % 12) + 12) % 12];
        }
        void paintWheel (Graphics& g)
        {
            using namespace Palette;
            const auto a = wheelArea.toFloat();
            const auto c = a.getCentre();
            float R = jmin (a.getWidth(), a.getHeight()) * 0.5f;
            const float it = introT();
            if (it < 1.0f)
            {
                const float u = jlimit (0.0f, 1.0f, (it - 0.1f) / 0.7f), c1 = 1.70158f, c3 = c1 + 1.0f;
                R *= jmax (0.001f, 1.0f + c3 * std::pow (u - 1.0f, 3.0f) + c1 * std::pow (u - 1.0f, 2.0f));
            }
            const float gl = glow(), ph = (float) animPhase;
            // alone di fondo che pulsa con la voce
            g.setGradientFill (ColourGradient (vocA().withAlpha (0.10f + 0.28f * gl), c.x, c.y, vocA().withAlpha (0.0f), c.x + R, c.y, true));
            g.fillEllipse (Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));

            // anello delle bande: barre radiali speculari (bassi in alto, acuti in basso), come un'onda sonora circolare
            const int nb = jlimit (1, AutoVocoder::maxBands, p.activeBands.load());
            const float r0 = R * 0.60f, len = R * 0.36f;
            const float th = jmax (1.5f, MathConstants<float>::pi * r0 / (float) nb * 0.55f);
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < nb; ++i)
                {
                    const float v = jmax (0.04f, bars[(size_t) i]);
                    const float t = (float) i / (float) jmax (1, nb - 1);
                    const auto col = vocA().interpolatedWith (accent, jmin (1.0f, t * 1.6f)).interpolatedWith (fireYellow, jmax (0.0f, t * 1.6f - 1.0f) * 0.8f);
                    for (int side = -1; side <= 1; side += 2)
                    {
                        const float ang = (float) side * (0.08f + t * (MathConstants<float>::pi - 0.16f));
                        const Point<float> d (std::sin (ang), -std::cos (ang));
                        const auto p0 = c + d * r0, p1 = c + d * (r0 + len * v);
                        if (pass == 0) { g.setColour (col.withAlpha (0.22f * (0.4f + v))); g.drawLine ({ p0, p1 }, th * 2.6f); }
                        else { g.setColour (col.withAlpha (0.55f + 0.45f * v)); g.drawLine ({ p0, p1 }, th); }
                    }
                }
            // cerchio di tacche che ruota piano
            for (int i = 0; i < 72; ++i)
            {
                const float ang = ph * 0.15f + (float) i / 72.0f * MathConstants<float>::twoPi;
                const Point<float> d (std::sin (ang), -std::cos (ang));
                g.setColour ((i % 6 == 0 ? accentLight : textDim).withAlpha (i % 6 == 0 ? 0.55f : 0.22f));
                g.drawLine ({ c + d * (R * 0.985f), c + d * (R * (i % 6 == 0 ? 0.93f : 0.955f)) }, 1.2f);
            }

            // ruota delle 12 note: scala accesa piano, accordo acceso forte e unito da un poligono, melodia bianca
            const float rw = R * 0.44f;
            const int mask = currentMask();
            int chordPc[AutoVocoder::maxNotes]; int npc = 0;
            for (auto& cn : p.chordNotes) { const int v = cn.load(); if (v >= 0) { const int pc = v % 12; bool dup = false; for (int j = 0; j < npc; ++j) dup |= chordPc[j] == pc; if (! dup) chordPc[npc++] = pc; } }
            const bool voiced = p.voicing.load() > 0.3f;
            const int mel = p.melodyNote.load();
            auto posOf = [&] (int pc) { const float ang = (float) pc / 12.0f * MathConstants<float>::twoPi; return c + Point<float> (std::sin (ang), -std::cos (ang)) * rw; };
            g.setColour (Colour (0xff0d0d10).withAlpha (0.85f));
            g.fillEllipse (Rectangle<float> (rw * 2.3f, rw * 2.3f).withCentre (c));
            g.setColour (vocA().withAlpha (0.35f + 0.4f * gl));
            g.drawEllipse (Rectangle<float> (rw * 2.3f, rw * 2.3f).withCentre (c), 1.5f);
            if (voiced && npc >= 2)
            {
                std::sort (chordPc, chordPc + npc);
                Path poly;
                for (int j = 0; j < npc; ++j) { const auto q = posOf (chordPc[j]); if (j == 0) poly.startNewSubPath (q); else poly.lineTo (q); }
                poly.closeSubPath();
                g.setGradientFill (ColourGradient (vocA().withAlpha (0.45f), c.x, c.y - rw, accent.withAlpha (0.25f), c.x, c.y + rw, false));
                g.fillPath (poly);
                PluginLook::glowCurve (g, poly, 2.0f, accentLight, 0.6f + 0.4f * gl);
            }
            for (int pc = 0; pc < 12; ++pc)
            {
                const auto q = posOf (pc);
                bool inChord = false; for (int j = 0; j < npc; ++j) inChord |= chordPc[j] == pc;
                inChord &= voiced;
                const bool isMel = voiced && mel >= 0 && mel % 12 == pc;
                const bool inScale = ((mask >> pc) & 1) != 0;
                const float rr = isMel ? 13.0f : inChord ? 11.0f : inScale ? 7.0f : 3.5f;
                if (inChord || isMel)
                {
                    const float pulse = isMel ? 1.0f + 0.25f * std::sin (ph * 9.0f) : 1.0f;
                    g.setGradientFill (ColourGradient ((isMel ? Colours::white : accentLight).withAlpha (0.7f), q.x, q.y, vocA().withAlpha (0.0f), q.x + rr * 2.6f * pulse, q.y, true));
                    g.fillEllipse (Rectangle<float> (rr * 5.2f * pulse, rr * 5.2f * pulse).withCentre (q));
                }
                g.setColour (isMel ? Colours::white : inChord ? accentLight : inScale ? Colour (0xff6a5a66) : Colour (0xff2e2a30));
                g.fillEllipse (Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (q));
                if (inScale || inChord)
                {
                    g.setColour (isMel || inChord ? Colour (0xff2a0a10) : Colour (0xffd0c4cc));
                    g.setFont (uiFont (inChord || isMel ? 10.0f : 8.5f, Font::bold));
                    g.drawText (shortKey (pc), Rectangle<float> (30.0f, 14.0f).withCentre (q).toNearestInt(), Justification::centred);
                }
            }
            // centro: tonalita' in uso
            const int ek = p.effectiveKey.load(), es = p.effectiveScale.load();
            const bool minorNow = es == 1 || es == 4 || es == 5;
            const int maj = minorNow ? (ek + 3) % 12 : ek;
            g.setColour (textDim);
            g.setFont (uiFont (9.5f, Font::bold));
            g.drawText ("TONALITA'", Rectangle<float> (120.0f, 14.0f).withCentre (c.translated (0.0f, -22.0f)).toNearestInt(), Justification::centred);
            g.setColour (Colours::white);
            g.setFont (uiFont (22.0f, Font::bold));
            g.drawText (shortKey (maj), Rectangle<float> (120.0f, 26.0f).withCentre (c.translated (0.0f, -2.0f)).toNearestInt(), Justification::centred);
            g.setColour (accentLight);
            g.setFont (uiFont (11.0f, Font::bold));
            g.drawText (shortKey ((maj + 9) % 12) + "m", Rectangle<float> (120.0f, 14.0f).withCentre (c.translated (0.0f, 18.0f)).toNearestInt(), Justification::centred);
        }
        void paintExtra (Graphics& g) override
        {
            using namespace Palette;
            paintWheel (g);
            g.setColour (textDim);
            g.setFont (uiFont (12.0f, Font::bold));
            g.drawText ("PRESET", presetLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("TONALITA' DELLA CANZONE", keyLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("ARMONIA", harmLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("PORTANTE", waveLab.withTrimmedLeft (10), Justification::centredLeft);

            // tastiera
            PluginLook::panelBox (g, kbArea.toFloat().expanded (6.0f, 6.0f));
            int chord[AutoVocoder::maxNotes]; int nc = 0;
            for (auto& c : p.chordNotes) { const int v = c.load(); if (v >= 0) chord[nc++] = v; }
            const bool voiced = p.voicing.load() > 0.3f;
            const int mel = p.melodyNote.load();
            const float gl = glow();
            const int scaleMask = currentMask();
            for (int pass = 0; pass < 2; ++pass)
                for (int m = kbLow; m < kbHigh; ++m)
                {
                    const bool black = isBlack (m);
                    if (black != (pass == 1)) continue;
                    bool inChord = false; for (int i = 0; i < nc; ++i) inChord |= chord[i] == m;
                    const bool inScale = ((scaleMask >> (m % 12)) & 1) != 0;
                    const auto r = keyRect (m);
                    Path key; key.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 3.0f, 3.0f, false, false, true, true);
                    if (inChord && voiced)
                    {
                        g.setColour (vocA().withAlpha (0.35f + 0.3f * gl)); g.fillRoundedRectangle (r.expanded (4.0f), 6.0f);
                    }
                    if (black)
                        g.setGradientFill (inChord ? ColourGradient (Colour (0xffffa040), 0, r.getY(), Colour (0xff6a2206), 0, r.getBottom(), false)
                                                   : ColourGradient (Colour (0xff2c2c30), 0, r.getY(), Colour (0xff0e0e10), 0, r.getBottom(), false));
                    else
                        g.setGradientFill (inChord ? ColourGradient (Colour (0xffffe0b8), 0, r.getY(), accent, 0, r.getBottom(), false)
                                                   : ColourGradient (inScale ? Colour (0xff8a8a90) : Colour (0xff5a5a60), 0, r.getY(), Colour (0xff36363b), 0, r.getBottom(), false));
                    g.fillPath (key);
                    if (m == mel && voiced)
                    {
                        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.9f), r.getCentreX(), r.getBottom() - 6.0f, accentLight.withAlpha (0.0f), r.getCentreX(), r.getY() + r.getHeight() * 0.3f, false));
                        g.fillPath (key);
                    }
                    g.setColour (Colours::black.withAlpha (0.8f));
                    g.strokePath (key, PathStrokeType (1.0f));
                    if (! black && m % 12 == 0)
                    {
                        g.setColour (inChord ? Colour (0xff3a1204) : textDim);
                        g.setFont (uiFont (10.0f, Font::bold));
                        g.drawText ("C" + String (m / 12 - 1), r.withTrimmedBottom (4.0f).toNearestInt(), Justification::centredBottom);
                    }
                }
            // nota cantata: segno sopra la tastiera nella posizione esatta (anche tra due tasti)
            const float det = p.detectedNote.load();
            if (det >= kbLow && det < kbHigh)
            {
                const int m0 = (int) std::floor (det);
                const auto a = keyRect (m0), b = keyRect (jmin (kbHigh - 1, m0 + 1));
                const float x = a.getCentreX() + (b.getCentreX() - a.getCentreX()) * (det - (float) m0);
                g.setColour (Colours::white.withAlpha (0.9f));
                Path tri; tri.addTriangle (x - 5.0f, (float) kbArea.getY() - 9.0f, x + 5.0f, (float) kbArea.getY() - 9.0f, x, (float) kbArea.getY() - 2.0f);
                g.fillPath (tri);
            }

            // bande del vocoder: barre luminose che seguono la voce
            PluginLook::panelBox (g, barsArea.toFloat().expanded (6.0f, 6.0f));
            const int nb = jlimit (1, AutoVocoder::maxBands, p.activeBands.load());
            const auto plot = barsArea.toFloat().reduced (4.0f, 6.0f);
            const float bwid = plot.getWidth() / (float) nb;
            const int segs = 18;
            const float segH = plot.getHeight() / (float) segs;
            for (int i = 0; i < nb; ++i)
            {
                const float v = bars[(size_t) i];
                const int lit = (int) std::round (v * segs);
                const auto col = plot.withX (plot.getX() + i * bwid).withWidth (bwid);
                for (int s = 0; s < segs; ++s)
                {
                    const auto cell = Rectangle<float> (col.getX() + 1.0f, col.getBottom() - (s + 1) * segH + 1.0f, col.getWidth() - 2.0f, segH - 2.0f);
                    const float t = (float) s / (float) (segs - 1);
                    if (s < lit)
                    {
                        const auto lc = vocA().interpolatedWith (accent, jmin (1.0f, t * 1.5f)).interpolatedWith (Colour (0xffffe2a8), jmax (0.0f, t * 2.0f - 1.2f));
                        g.setColour (lc.withAlpha (0.25f));
                        g.fillRoundedRectangle (cell.expanded (1.5f), 2.0f);
                        g.setColour (lc);
                    }
                    else g.setColour (Colour (0xff26262a));
                    g.fillRoundedRectangle (cell, 1.5f);
                }
                // picco che scende piano
                const float pk = peaks[(size_t) i];
                if (pk > 0.02f)
                {
                    g.setColour (Colours::white.withAlpha (0.85f));
                    g.fillRect (col.getX() + 1.0f, col.getBottom() - pk * plot.getHeight() - 1.0f, col.getWidth() - 2.0f, 1.6f);
                }
            }
            g.setColour (textDim);
            g.setFont (uiFont (10.0f));
            g.drawText ("BANDE", barsArea.withHeight (14).translated (4, 2), Justification::topLeft);

            // riga informativa
            g.setFont (uiFont (13.0f));
            g.setColour (text);
            String s = "Nota: " + (det >= 0.0f ? PitchCorrector::noteName (det) : String ("--"));
            if (nc > 0 && voiced)
            {
                s << "   Accordo:";
                for (int i = 0; i < nc; ++i) s << " " << PitchCorrector::noteName ((float) chord[i]);
            }
            const int ek = p.effectiveKey.load(), es = p.effectiveScale.load();
            const bool minorNow = es == 1 || es == 4 || es == 5;
            s << "   Tonalita': " << songKeyName (minorNow ? (ek + 3) % 12 : ek);
            g.drawText (s, info, Justification::centredLeft);
        }
        int currentMask() const
        {
            const int k = p.effectiveKey.load(), sc = p.effectiveScale.load();
            static const int masks[6] = { 0xAB5, 0x5AD, 0xFFF, 0x295, 0x4A9, 0x4E9 };   // relativi alla tonica (bit 0 = tonica)
            const int m = masks[jlimit (0, 5, sc)];
            return ((m << k) | (m >> (12 - k))) & 0xFFF;
        }
        static String songKeyName (int k)
        {
            static const char* en[12] = { "C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B" };
            const int r = (k + 9) % 12;   // relativa minore
            return String (en[k]) + " major  =  " + en[r] + " minor";
        }
        static void setChoice (AudioParameterChoice& c, int idx)
        {
            if (c.getIndex() == idx) return;
            c.beginChangeGesture(); c.setValueNotifyingHost (c.convertTo0to1 ((float) idx)); c.endChangeGesture();
        }
        void syncSongKey()
        {
            const int k = p.key->getIndex(), sc = p.scale->getIndex();
            const bool minor = sc == 1 || sc == 4 || sc == 5;
            const int id = ((k + (minor ? 3 : 0)) % 12) + 1;
            if (songKey.getSelectedId() != id) songKey.setSelectedId (id, dontSendNotification);
        }
        void repaintChanged() override
        {
            syncSongKey();
            if (presetBox.getSelectedId() != p.getCurrentProgram() + 1) presetBox.setSelectedId (p.getCurrentProgram() + 1, dontSendNotification);
        }
        void audioChanged() override
        {
            // le barre salgono subito e scendono morbide; il picco resta un attimo e poi cade
            const int nb = jlimit (1, AutoVocoder::maxBands, p.activeBands.load());
            for (int i = 0; i < nb; ++i)
            {
                const float lv = p.bandLevels[(size_t) i].load();
                const float db = Decibels::gainToDecibels (lv * 4.0f, -60.0f);
                const float v = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                auto& b = bars[(size_t) i];
                b = v > b ? b + (v - b) * 0.6f : b + (v - b) * 0.12f;
                auto& pk = peaks[(size_t) i];
                if (b >= pk) { pk = b; hold[(size_t) i] = 20; }
                else if (hold[(size_t) i] > 0) --hold[(size_t) i];
                else pk = jmax (0.0f, pk - 0.012f);
            }
            repaint (barsArea.expanded (2));
            repaint (wheelArea);
            // tastiera e riga di testo solo quando cambia qualcosa
            int sig = p.melodyNote.load() * 31 + (int) std::round (p.detectedNote.load() * 8.0f) + (p.voicing.load() > 0.3f ? 7777 : 0) + p.effectiveKey.load() * 131 + p.effectiveScale.load() * 1009;
            for (auto& c : p.chordNotes) sig = sig * 7 + c.load();
            if (sig != lastSig) { lastSig = sig; repaint (kbArea.expanded (2, 12)); repaint (info); }
        }
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            if (keyLab.contains (m))   return keyBox->getTooltip();
            if (presetLab.contains (m)) return presetBox.getTooltip();
            if (harmLab.contains (m))  return harmBox->getTooltip();
            if (waveLab.contains (m))  return waveBox->getTooltip();
            if (kbArea.expanded (4, 12).contains (m))
                return "Le note accese sono quelle che il vocoder sta suonando: seguono da sole la melodia che canti. Il triangolo bianco indica l'intonazione esatta della voce; i tasti piu' chiari sono le note della scala.";
            if (barsArea.expanded (4).contains (m)) return "Quanto suona ogni banda del vocoder, dai bassi (sinistra) agli acuti (destra).";
            return {};
        }
    private:
        AutoVocoder& p;
        ComboBox songKey, presetBox;
        ComboBox *keyBox = nullptr, *harmBox = nullptr, *waveBox = nullptr;
        std::vector<Slider*> big, row1, row2;
        Rectangle<int> wheelArea, presetLab, keyLab, harmLab, waveLab, kbArea, barsArea, info;
        std::array<float, AutoVocoder::maxBands> bars {}, peaks {};
        std::array<int, AutoVocoder::maxBands> hold {};
        int lastSig = 0;
    };
    inline AudioProcessorEditor* AutoVocoder::createEditor()          { return new AutoVocoderEditor (*this); }

    //==============================================================================================
    // Colore retro: cassetta animata (bobine che girano con l'oscillazione), 7 moduli con la loro
    // manopola, pannello di dettaglio del modulo scelto (tutti i suoi controlli) e sezione master.
    class RetroColorEditor : public EditorBase, public TooltipClient
    {
    public:
        static Colour retroA() { return Colour (0xffffb347); }   // ambra da nastro: il colore di Colore retro
        static Colour cream()  { return Colour (0xfff3e3c3); }

        explicit RetroColorEditor (RetroColor& r) : EditorBase (r, 1040, 790), p (r)
        {
            static const char* titles[7] = { "Rumore", "Oscillazione", "Distorsione", "Digitale", "Spazio", "Perdita", "Eco" };
            AudioParameterFloat* amts[7] = { r.noiseAmt, r.wobbleAmt, r.distortAmt, r.digitalAmt, r.spaceAmt, r.lossAmt, r.echoAmt };
            static const char* modTips[7] = {
                "Fruscio di nastro e vinile, ronzio e crepitii.",
                "Wow e flutter: l'intonazione che ondeggia come un nastro o un giradischi non perfetto.",
                "Saturazione analogica: valvole, nastro, cassetta, trasformatore e altri tipi.",
                "Riduzione di frequenza e di bit: il suono sgranato dei campionatori vecchi.",
                "Riverbero d'ambiente.",
                "Usura del nastro: perdita di alti, flutter veloce e buchi.",
                "Eco a nastro sincronizzata al tempo, con ripetizioni sporche." };
            for (int i = 0; i < 7; ++i)
            {
                mods[i].amt = &knob (*amts[i], titles[i]);
                mods[i].amt->setTooltip (String (modTips[i]) + " Clicca il nome del modulo per vedere tutti i suoi controlli.");
                mods[i].amt->addMouseListener (this, false);
                mods[i].title = titles[i];
            }
            auto K = [&] (int m, AudioParameterFloat* prm, const char* name, const char* tip)
            {
                auto& s = knob (*prm, name); s.setTooltip (tip);
                mods[m].items.push_back ({ &s, nullptr, nullptr, {} });
            };
            auto C = [&] (int m, AudioParameterChoice* prm, const char* cap, const char* tip)
            {
                auto& c = combo (*prm); c.setTooltip (tip);
                mods[m].items.push_back ({ nullptr, &c, nullptr, cap });
            };
            auto T = [&] (int m, AudioParameterBool* prm, const char* text, const char* tip)
            {
                auto& t = toggle (*prm, text); t.setTooltip (tip);
                mods[m].items.push_back ({ nullptr, nullptr, &t, {} });
            };
            // Rumore
            K (0, r.noiseTone, "Tono", "Colore del fruscio: negativo = cupo, positivo = brillante.");
            K (0, r.noisePrePost, "Pre/Post", "0% = il rumore passa negli altri moduli, 100% = aggiunto alla fine.");
            K (0, r.noiseFollow, "Segue", "Quanto il rumore segue il volume del segnale.");
            K (0, r.noiseDuck, "Duck", "Abbassa il rumore quando suona il segnale.");
            K (0, r.noiseFlux, "Flux", "Variazioni casuali del livello del rumore.");
            K (0, r.noiseLo, "Taglio bassi", "Toglie i bassi dal rumore.");
            K (0, r.noiseHi, "Taglio alti", "Toglie gli acuti dal rumore.");
            // Oscillazione
            K (1, r.wowFlutter, "Wow/Flutter", "Bilancio tra ondulazione lenta (wow) e tremolio veloce (flutter).");
            K (1, r.wobbleRate, "Vel. wow", "Velocita' dell'ondulazione lenta.");
            K (1, r.flutterRate, "Vel. flutter", "Velocita' del tremolio veloce.");
            K (1, r.wobbleShape, "Forma", "Forma dell'onda di oscillazione.");
            K (1, r.wobbleWarp, "Deformazione", "Asimmetria dell'oscillazione (sale e scende a velocita' diverse).");
            K (1, r.wobbleMix, "Mix", "Quanto segnale oscillato rispetto all'originale (sotto 100% = effetto chorus).");
            K (1, r.wobbleFlux, "Flux", "Irregolarita' casuale dell'oscillazione.");
            T (1, r.wobbleStereo, "Stereo", "Oscillazione diversa a sinistra e a destra.");
            // Distorsione
            C (2, r.distType, "TIPO", "Il carattere della saturazione.");
            K (2, r.distOverload, "Sovraccarico", "Spinge di piu' dentro la saturazione.");
            K (2, r.distMix, "Mix", "Quanto segnale saturato rispetto all'originale.");
            K (2, r.distFlux, "Flux", "Variazioni casuali della saturazione.");
            K (2, r.distLo, "Filtro basso", "Limite basso della banda che viene saturata.");
            K (2, r.distHi, "Filtro alto", "Limite alto della banda che viene saturata.");
            C (2, r.distFilterMode, "FILTRO", "Focus: satura solo la banda scelta. Taglio: filtra il segnale saturato.");
            // Digitale
            K (3, r.digitalRateBits, "Frequenza/Bit", "Bilancio tra riduzione di frequenza (sgranato) e di bit (granuloso).");
            K (3, r.digitalSmooth, "Levigatura", "Ammorbidisce gli spigoli del suono digitale.");
            K (3, r.digitalSputter, "Batteria scarica", "Interruzioni e crepitii di un apparecchio con la batteria scarica.");
            K (3, r.digitalDrive, "Drive", "Spinge il segnale prima della conversione.");
            K (3, r.digitalMix, "Mix", "Quanto segnale digitale rispetto all'originale.");
            // Spazio
            K (4, r.spaceDecay, "Durata", "Lunghezza della coda del riverbero.");
            K (4, r.spacePreDelay, "Predelay", "Ritardo prima che parta il riverbero.");
            K (4, r.spaceWidth, "Larghezza", "Apertura stereo del riverbero.");
            K (4, r.spaceLo, "Taglio bassi", "Toglie i bassi dal riverbero.");
            K (4, r.spaceHi, "Taglio alti", "Toglie gli acuti dal riverbero.");
            K (4, r.spaceDuck, "Duck", "Abbassa il riverbero mentre suona il segnale.");
            // Perdita
            K (5, r.lossWearFlutter, "Usura/Flutter", "Bilancio tra usura del nastro (meno alti) e flutter veloce.");
            K (5, r.lossDropouts, "Buchi", "Cali improvvisi di volume, come un nastro rovinato.");
            K (5, r.lossFlutterRate, "Vel. flutter", "Velocita' del flutter dell'usura.");
            K (5, r.lossFlux, "Flux", "Irregolarita' casuale dell'usura.");
            T (5, r.lossStereo, "Usura stereo", "Usura diversa a sinistra e a destra.");
            // Eco
            C (6, r.echoSync, "SINCRO", "Tempo dell'eco in note (segue il BPM; Libero = usa il Tempo in ms).");
            K (6, r.echoTime, "Tempo", "Tempo dell'eco in millisecondi (solo con Sincro su Libero).");
            K (6, r.echoFeedback, "Ripetizioni", "Quante ripetizioni (oltre 100% = autooscillazione).");
            K (6, r.echoLo, "Taglio bassi", "Toglie i bassi dalle ripetizioni.");
            K (6, r.echoHi, "Taglio alti", "Toglie gli acuti dalle ripetizioni.");
            K (6, r.echoWidth, "Larghezza", "Apertura stereo delle ripetizioni.");
            K (6, r.echoPingPong, "Ping-pong", "Ripetizioni che rimbalzano tra sinistra e destra.");
            K (6, r.echoDuck, "Duck", "Abbassa l'eco mentre suona il segnale.");
            K (6, r.echoFlux, "Flux", "Irregolarita' del nastro dell'eco.");
            K (6, r.echoDistort, "Saturazione", "Saturazione dentro le ripetizioni.");

            // master
            magnitude = &knob (*r.magnitude, "Intensita'");
            magnitude->getProperties().set ("bq.big", true);
            magnitude->setTooltip ("Quantita' globale di tutti i moduli insieme: 0% = suono pulito, 100% = come regolato.");
            master = { &knob (*r.inGain, "Ingresso"), &knob (*r.outGain, "Uscita"), &knob (*r.compress, "Compressione"),
                       &knob (*r.inWidth, "Largh. in"), &knob (*r.outWidth, "Larghezza") };
            master[0]->setTooltip ("Guadagno prima dei moduli: piu' alto = satura di piu'.");
            master[1]->setTooltip ("Guadagno in uscita.");
            master[2]->setTooltip ("Compressione finale: tiene insieme il suono come un nastro.");
            master[3]->setTooltip ("Larghezza stereo prima dei moduli.");
            master[4]->setTooltip ("Larghezza stereo in uscita.");
            eqRow = { &knob (*r.cutLo, "Taglio bassi"), &knob (*r.cutHi, "Taglio alti"), &knob (*r.tone, "Tono") };
            eqRow[0]->setTooltip ("Filtro passa-alto dell'EQ finale.");
            eqRow[1]->setTooltip ("Filtro passa-basso dell'EQ finale: il tipico suono ovattato.");
            eqRow[2]->setTooltip ("Tilt: inclina tutto lo spettro. Medi: spinge o scava la zona centrale.");
            eqOn = &toggle (*r.eqEnable, "EQ master");
            eqOn->setTooltip ("Accende o spegne tutta la sezione EQ (tagli e tono).");
            loMode = &combo (*r.cutLoMode); loMode->setTooltip ("Pendenza del taglio bassi.");
            hiMode = &combo (*r.cutHiMode); hiMode->setTooltip ("Pendenza del taglio alti.");
            toneMode = &combo (*r.toneMode); toneMode->setTooltip ("Tilt = inclina lo spettro, Medi = agisce sulle frequenze centrali.");
            select (2);
            resized();
        }

        void select (int m)
        {
            sel = jlimit (0, 6, m);
            for (int i = 0; i < 7; ++i)
                for (auto& it : mods[i].items)
                {
                    const bool v = i == sel;
                    if (it.s != nullptr) it.s->setVisible (v);
                    if (it.c != nullptr) it.c->setVisible (v);
                    if (it.t != nullptr) it.t->setVisible (v);
                }
            layoutDetail();
            repaint();
        }

        void resized() override
        {
            auto all = content();
            auto top = all.removeFromTop (250);
            cassette = top.removeFromLeft (top.getWidth() * 50 / 100).reduced (4);
            hideOrb();
            top.removeFromLeft (12);
            auto t1 = top.removeFromTop (160);
            placeKnob (*magnitude, t1.removeFromLeft (170).withSizeKeepingCentre (156, 156));
            placeKnobs ({ master[2], eqRow[2] }, t1, 150);
            placeKnobs ({ master[0], master[1], master[3], master[4] }, top.removeFromTop (90), 110);
            // il tono va nella riga in alto: il suo slot nella riga EQ resta per i menu
            all.removeFromTop (10);
            modRow = all.removeFromTop (156);
            const int cw = modRow.getWidth() / 7;
            for (int i = 0; i < 7; ++i)
            {
                auto c = modRow.withX (modRow.getX() + i * cw).withWidth (cw).reduced (4, 0);
                mods[i].head = c.removeFromTop (26);
                mods[i].col = c.withTop (mods[i].head.getY());
                placeKnob (*mods[i].amt, c.withSizeKeepingCentre (112, 112).translated (0, 2));
            }
            all.removeFromTop (10);
            detail = all.removeFromTop (150);
            all.removeFromTop (10);
            auto eq = all.removeFromTop (110);
            eqArea = eq;
            auto e = eq.reduced (10, 6);
            eqOn->setBounds (e.removeFromLeft (130).withSizeKeepingCentre (126, 28));
            auto cell = [&] (Slider* s, ComboBox* c, Rectangle<int>& lab)
            {
                auto x = e.removeFromLeft (e.getWidth() / 2 > 0 ? jmin (260, e.getWidth()) : 0);
                if (s != nullptr) placeKnob (*s, x.removeFromLeft (100).withSizeKeepingCentre (94, 94));
                auto cc = x.reduced (8, 0).withSizeKeepingCentre (x.getWidth() - 16, 52);
                lab = cc.removeFromTop (18);
                c->setBounds (cc.withHeight (30));
            };
            cell (eqRow[0], loMode, loLab);
            cell (eqRow[1], hiMode, hiLab);
            cell (nullptr, toneMode, toneLab);
            layoutDetail();
        }

        void layoutDetail()
        {
            if (detail.isEmpty()) return;
            auto r = detail.reduced (14, 0).withTrimmedTop (28);
            auto& items = mods[sel].items;
            int need = 0;
            for (auto& it : items) need += it.s != nullptr ? 92 : it.c != nullptr ? 170 : 130;
            auto row = r.withSizeKeepingCentre (jmin (r.getWidth(), need), r.getHeight());
            capRects.clear();
            for (auto& it : items)
            {
                if (it.s != nullptr) placeKnob (*it.s, row.removeFromLeft (92).withSizeKeepingCentre (88, 88).translated (0, 4));
                else if (it.c != nullptr)
                {
                    auto x = row.removeFromLeft (170).reduced (8, 0).withSizeKeepingCentre (154, 52);
                    capRects.push_back ({ x.removeFromTop (18), it.cap });
                    it.c->setBounds (x.withHeight (30));
                }
                else if (it.t != nullptr) it.t->setBounds (row.removeFromLeft (130).withSizeKeepingCentre (124, 28));
            }
        }

        void mouseDown (const MouseEvent& e) override
        {
            for (int i = 0; i < 7; ++i)
            {
                if (e.eventComponent == mods[i].amt) { if (sel != i) select (i); return; }
                if (e.eventComponent == this && mods[i].head.contains (e.getPosition())) { select (i); return; }
            }
        }

        void paintExtra (Graphics& g) override
        {
            using namespace Palette;
            paintCassette (g);
            // colonne dei moduli
            for (int i = 0; i < 7; ++i)
            {
                const auto c = mods[i].col.toFloat();
                const bool on = i == sel;
                const float lv = jlimit (0.0f, 1.0f, p.moduleLevel (i));
                g.setColour (on ? retroA().withAlpha (0.10f) : Colours::white.withAlpha (0.025f));
                g.fillRoundedRectangle (c, 8.0f);
                g.setColour (on ? retroA().withAlpha (0.85f) : Colours::white.withAlpha (0.08f));
                g.drawRoundedRectangle (c.reduced (0.5f), 8.0f, on ? 1.6f : 1.0f);
                // led del modulo: si accende con la quantita' effettiva
                auto h = mods[i].head.toFloat();
                drawLed (g, Rectangle<float> (8.0f, 8.0f).withCentre ({ h.getX() + 14.0f, h.getCentreY() }), lv > 0.001f, retroA());
                g.setColour (on ? cream() : textDim);
                g.setFont (uiFont (11.5f, Font::bold));
                g.drawText (mods[i].title.toUpperCase(), h.withTrimmedLeft (24.0f).toNearestInt(), Justification::centredLeft);
                if (on)
                {
                    Path tri; const float x = c.getCentreX(), y = c.getBottom() + 2.0f;
                    tri.addTriangle (x - 7.0f, y, x + 7.0f, y, x, y + 7.0f);
                    g.setColour (retroA()); g.fillPath (tri);
                }
            }
            // pannello di dettaglio
            const auto d = detail.toFloat();
            g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (d, 10.0f);
            g.setColour (retroA().withAlpha (0.55f)); g.drawRoundedRectangle (d.reduced (0.5f), 10.0f, 1.2f);
            g.setColour (cream()); g.setFont (uiFont (12.0f, Font::bold));
            g.drawText (mods[sel].title.toUpperCase() + "  -  TUTTI I CONTROLLI", detail.reduced (16, 0).removeFromTop (28), Justification::centredLeft);
            g.setColour (textDim); g.setFont (uiFont (10.5f, Font::bold));
            for (auto& cr : capRects) g.drawText (cr.second, cr.first.withTrimmedLeft (4), Justification::centredLeft);
            // EQ master
            const auto ea = eqArea.toFloat();
            g.setColour (Colours::white.withAlpha (0.03f)); g.fillRoundedRectangle (ea, 10.0f);
            g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (ea.reduced (0.5f), 10.0f, 1.0f);
            g.setColour (textDim); g.setFont (uiFont (10.5f, Font::bold));
            g.drawText ("PENDENZA BASSI", loLab.withTrimmedLeft (4), Justification::centredLeft);
            g.drawText ("PENDENZA ALTI", hiLab.withTrimmedLeft (4), Justification::centredLeft);
            g.drawText ("MODO DEL TONO", toneLab.withTrimmedLeft (4), Justification::centredLeft);
        }

        void paintCassette (Graphics& g)
        {
            using namespace Palette;
            auto a = cassette.toFloat();
            const float it = introT();
            if (it < 1.0f) a = a.withSizeKeepingCentre (a.getWidth() * (0.9f + 0.1f * it), a.getHeight() * (0.9f + 0.1f * it));
            const float gl = glow();
            // alone caldo che respira con il segnale
            g.setGradientFill (ColourGradient (retroA().withAlpha (0.10f + 0.22f * gl), a.getCentreX(), a.getCentreY(), retroA().withAlpha (0.0f), a.getRight(), a.getCentreY(), true));
            g.fillRect (a.expanded (6.0f));
            // corpo della cassetta
            auto body = a.reduced (10.0f, 8.0f);
            g.setGradientFill (ColourGradient (Colour (0xff2a2522), body.getX(), body.getY(), Colour (0xff141210), body.getX(), body.getBottom(), false));
            g.fillRoundedRectangle (body, 12.0f);
            g.setColour (retroA().withAlpha (0.45f)); g.drawRoundedRectangle (body.reduced (0.5f), 12.0f, 1.4f);
            // etichetta
            auto label = body.reduced (18.0f, 14.0f).removeFromTop (body.getHeight() * 0.62f);
            g.setGradientFill (ColourGradient (cream(), label.getX(), label.getY(), Colour (0xffd9c39a), label.getX(), label.getBottom(), false));
            g.fillRoundedRectangle (label, 6.0f);
            auto stripe = label.withHeight (10.0f).withY (label.getY() + 26.0f);
            g.setColour (retroA()); g.fillRect (stripe);
            g.setColour (Colour (0xffe0683a)); g.fillRect (stripe.translated (0.0f, 12.0f).withHeight (6.0f));
            g.setColour (Colour (0xff3a2a1a)); g.setFont (uiFont (14.0f, Font::bold));
            g.drawText ("COLORE RETRO", label.withHeight (24.0f).reduced (10.0f, 0.0f).toNearestInt(), Justification::centredLeft);
            g.setFont (uiFont (10.0f, Font::bold));
            g.drawText ("LATO A  -  60 MIN", label.withHeight (24.0f).reduced (10.0f, 0.0f).toNearestInt(), Justification::centredRight);
            // finestra con le bobine
            auto win = label.withTrimmedTop (48.0f).reduced (label.getWidth() * 0.14f, 6.0f);
            g.setColour (Colour (0xff1a1614)); g.fillRoundedRectangle (win, win.getHeight() * 0.5f);
            const float rr = win.getHeight() * 0.42f;
            const Point<float> c1 (win.getX() + win.getHeight() * 0.5f, win.getCentreY()), c2 (win.getRight() - win.getHeight() * 0.5f, win.getCentreY());
            // nastro tra le bobine (piu' pieno a sinistra)
            g.setColour (Colour (0xff5a3a22));
            g.fillEllipse (Rectangle<float> (rr * 1.9f, rr * 1.9f).withCentre (c1));
            g.fillEllipse (Rectangle<float> (rr * 1.3f, rr * 1.3f).withCentre (c2));
            auto reel = [&] (Point<float> c, float ang)
            {
                const float r0 = rr * 0.55f;
                g.setColour (cream()); g.fillEllipse (Rectangle<float> (r0 * 2.0f, r0 * 2.0f).withCentre (c));
                g.setColour (Colour (0xff1a1614)); g.fillEllipse (Rectangle<float> (r0 * 0.9f, r0 * 0.9f).withCentre (c));
                g.setColour (cream());
                for (int k = 0; k < 6; ++k)
                {
                    const float t = ang + (float) k * MathConstants<float>::twoPi / 6.0f;
                    const auto q = c + Point<float> (std::cos (t), std::sin (t)) * (r0 * 0.42f);
                    g.fillRect (Rectangle<float> (3.0f, 3.0f).withCentre (q));
                }
            };
            reel (c1, reelAng); reel (c2, reelAng * 1.3f);
            // indicatori dei moduli sotto l'etichetta
            auto meters = body.reduced (18.0f, 12.0f).withTrimmedTop (body.getHeight() * 0.62f + 14.0f);
            const float mw = meters.getWidth() / 7.0f;
            static const char* sh[7] = { "RUM", "OSC", "DIST", "DIG", "SPAZ", "PERD", "ECO" };
            for (int i = 0; i < 7; ++i)
            {
                auto m = meters.withX (meters.getX() + i * mw).withWidth (mw).reduced (4.0f, 0.0f);
                auto txt = m.removeFromBottom (12.0f);
                const float v = jlimit (0.0f, 1.0f, p.moduleLevel (i));
                const int segs = 6;
                const float sH = m.getHeight() / segs;
                for (int s = 0; s < segs; ++s)
                {
                    const bool lit = v * segs > (float) s + 0.05f;
                    auto cell = Rectangle<float> (m.getX(), m.getBottom() - (s + 1) * sH + 1.0f, m.getWidth(), sH - 2.0f);
                    g.setColour (lit ? retroA().interpolatedWith (Colour (0xffe0683a), (float) s / segs) : Colours::white.withAlpha (0.06f));
                    g.fillRoundedRectangle (cell, 1.5f);
                }
                g.setColour (i == sel ? cream() : textDim);
                g.setFont (uiFont (9.0f, Font::bold));
                g.drawText (sh[i], txt.toNearestInt(), Justification::centred);
            }
            // compressione e saturazione finale
            g.setColour (textDim); g.setFont (uiFont (9.5f, Font::bold));
            const float cg = p.compGainDb.load();
            g.drawText ("COMP " + String (cg, 1) + " dB", Rectangle<float> (110.0f, 14.0f).withPosition (body.getX() + 18.0f, body.getBottom() - 16.0f).toNearestInt(), Justification::centredLeft);
            drawLed (g, Rectangle<float> (8.0f, 8.0f).withCentre ({ body.getRight() - 24.0f, body.getBottom() - 9.0f }), p.clipAmount.load() > 0.05f, Colour (0xffe0683a));
        }

        void repaintChanged() override { repaint(); }
        void audioChanged() override
        {
            // bobine: girano con la velocita' del nastro, che ondeggia con l'oscillazione
            const double now = Time::getMillisecondCounterHiRes();
            const float dt = lastT > 0.0 ? (float) jmin (0.1, (now - lastT) * 0.001) : 0.0f;
            lastT = now;
            reelAng += dt * 2.2f * (1.0f + p.wobbleCents.load() * 0.02f);
            if (reelAng > 1000.0f) reelAng = std::fmod (reelAng, MathConstants<float>::twoPi);
            repaint (cassette);
            repaint (modRow);
        }
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            for (int i = 0; i < 7; ++i) if (mods[i].head.contains (m)) return "Clicca per vedere tutti i controlli del modulo " + mods[i].title + ".";
            if (cassette.contains (m)) return "Le barre mostrano quanto lavora ogni modulo; le bobine girano con l'oscillazione del nastro.";
            return {};
        }
    private:
        struct Item { Slider* s; ComboBox* c; ToggleButton* t; String cap; };
        struct Module { Slider* amt = nullptr; String title; std::vector<Item> items; Rectangle<int> head, col; };
        RetroColor& p;
        Module mods[7];
        int sel = 2;
        Slider* magnitude = nullptr;
        std::vector<Slider*> master, eqRow;
        ToggleButton* eqOn = nullptr;
        ComboBox *loMode = nullptr, *hiMode = nullptr, *toneMode = nullptr;
        Rectangle<int> cassette, modRow, detail, eqArea, loLab, hiLab, toneLab;
        std::vector<std::pair<Rectangle<int>, String>> capRects;
        float reelAng = 0.0f;
        double lastT = 0.0;
    };
    inline AudioProcessorEditor* RetroColor::createEditor()          { return new RetroColorEditor (*this); }

    //==============================================================================
    class LowControlEditor : public EditorBase
    {
    public:
        explicit LowControlEditor (LowControl& l) : EditorBase (l, 1000, 340), p (l)
        {
            rows = { &knob (*l.compressBelow, "Comprimi sotto"), &knob (*l.threshold, "Soglia"), &knob (*l.lowGain, "Guadagno bassi"),
                     &knob (*l.enhanceFreq, "Frequenza enhance"), &knob (*l.enhance, "Enhance"), &knob (*l.outGain, "Guadagno di output") };
            toggles = { &toggle (*l.compOn, "Compressore"), &toggle (*l.enhOn, "Enhance"), &toggle (*l.soloLow, "Solo bassi") };
            rows[0]->setTooltip ("Incrocio a 24 dB/ottava: sotto questa frequenza c'e' la banda bassa (compressa ed arricchita).");
            rows[1]->setTooltip ("Soglia del compressore dei bassi (rapporto 4:1, ginocchio duro, attacco 35 ms, rilascio 40 ms).");
            rows[2]->setTooltip ("Guadagno di compensazione del compressore: agisce solo con il compressore acceso.");
            rows[3]->setTooltip ("Centro dell'enhancer: frequenze basse = piu' sub e peso, alte = armoniche che si sentono anche su casse piccole.");
            rows[4]->setTooltip ("Quantita' di armoniche (saturazione morbida) aggiunte alla banda bassa.");
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                const float xc = xOf (p.compressBelow->get()), xe = xOf (p.enhanceFreq->get());
                auto band = Rectangle<float>::leftTopRightBottom (r.getX(), r.getY(), xc, r.getBottom());
                g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.20f), 0, r.getY(), Palette::accent.withAlpha (0.04f), 0, r.getBottom(), false));
                g.fillRect (band);
                g.setColour (Palette::accent.withAlpha (0.8f));
                g.drawVerticalLine ((int) xc, r.getY(), r.getBottom());
                g.setColour (Colour (0xff9a5cff).withAlpha (0.85f));
                g.drawVerticalLine ((int) xe, r.getY(), r.getBottom());
                g.setFont (uiFont (11.0f, Font::bold));
                g.setColour (Palette::accentLight);
                g.drawText ("BASSI", band.withHeight (18.0f).translated (0.0f, 22.0f), Justification::centred);
                g.setColour (Colour (0xff9a5cff));
                g.drawText ("ENHANCE", Rectangle<float> (xe - 40.0f, r.getY() + 42.0f, 80.0f, 16.0f), Justification::centred);
            };
            resized();
        }
        void refresh() override
        {
            rows[1]->setEnabled (p.compOn->get()); rows[2]->setEnabled (p.compOn->get());
            rows[3]->setEnabled (p.enhOn->get());  rows[4]->setEnabled (p.enhOn->get());
        }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight() + 60, DisplayKind::spectrum);
            placeKnobs (rows, r.removeFromTop (130), 130);
            r.removeFromTop (6);
            auto t = r.removeFromTop (30);
            const int w = jmin (200, t.getWidth() / 3);
            auto tr = t.withSizeKeepingCentre (w * 3, 30);
            for (auto* b : toggles) b->setBounds (tr.removeFromLeft (w).reduced (6, 0));
            r.removeFromTop (6);
            meter = r.removeFromTop (34).reduced (40, 10).toFloat();
        }
        void paintExtra (Graphics& g) override
        {
            // riduzione del compressore dei bassi (0..-18 dB)
            const float gr = jlimit (0.0f, 18.0f, -p.meterA.load());
            PluginLook::ledBar (g, meter, 0.0f, gr / 18.0f, glow());
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawText ("riduzione bassi " + String (-gr, 1) + " dB  -  latenza 0 ms", meter.translated (0, meter.getHeight() + 1).withHeight (12), Justification::centred);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 10.0f);
            if (v != last) { last = v; repaint (meter.expanded (10.0f, 8.0f).withHeight (meter.getHeight() + 30.0f).getSmallestIntegerContainer()); }
        }
    private:
        LowControl& p;
        std::vector<Slider*> rows;
        std::vector<Button*> toggles;
        Rectangle<float> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
    };
    inline AudioProcessorEditor* LowControl::createEditor()          { return new LowControlEditor (*this); }


    inline AudioProcessorEditor* DynamicBand::createEditor()         { return new DynamicBandEditor (*this); }
    inline AudioProcessorEditor* VoiceDeepener::createEditor()       { return new VoiceDeepenerEditor (*this); }
    inline AudioProcessorEditor* StereoWider::createEditor()         { return new WiderEditor (*this); }
    inline AudioProcessorEditor* MultibandCompressor::createEditor() { return new MultibandEditor (*this); }
    inline AudioProcessorEditor* DeEsser::createEditor()             { return new DeEsserEditor (*this); }
    inline AudioProcessorEditor* NoiseReduction::createEditor()      { return new NoiseReductionEditor (*this); }
}
