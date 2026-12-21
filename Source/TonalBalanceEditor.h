#pragma once
// Interfaccia di "Equilibrio tonale" (TonalBalance.h). Da includere dopo BuiltinEffectsEditors.h (usa EditorBase,
// PluginLook e Palette come gli altri effetti integrati) e dopo TonalBalance.h.

namespace AuditionFx
{
    //==============================================================================
    class TonalBalanceEditor : public EditorBase
    {
    public:
        explicit TonalBalanceEditor (TonalBalance& t) : EditorBase (t, 1300, 520), p (t)
        {
            static const char* bandNames[4] = { "Bassi", "Medio-bassi", "Medio-alti", "Alti" };
            mainKnobs = { &knob (*t.amount, "Quantita'"), &knob (*t.attack, "Attacco"), &knob (*t.release, "Rilascio"),
                          &knob (*t.mix, "Mix"), &knob (*t.trim, "Livello effetto"), &knob (*t.outGain, "Guadagno di output") };
            for (int b = 0; b < 4; ++b)
            {
                toneKnobs.push_back (&knob (*t.level[b], bandNames[b]));
                toneKnobs.push_back (&knob (*t.freq[b], String (bandNames[b]) + " Hz"));
                bandBtn[b] = &toggle (*t.bandOn[b], String (bandNames[b]) + " attiva");
            }
            extraKnobs = { &knob (*t.cutLo, "Taglio bassi"), &knob (*t.cutHi, "Taglio alti"), &knob (*t.limLo, "Limite basso"),
                           &knob (*t.limHi, "Limite alto"), &knob (*t.link, "Collegamento"), &knob (*t.focus, "Fuoco") };
            flipBtn = &toggle (*t.limFlip, "Inverti limite");
            stereoBox = &combo (*t.stereo);

            mainKnobs[0]->setTooltip ("Quanto la curva porta il suono verso un equilibrio tonale medio: 0 = nessun effetto, 5 = normale, 7 = massimo.");
            mainKnobs[1]->setTooltip ("Velocita' con cui la curva segue un aumento di energia in una zona dello spettro (0 = rapido, 10 = lento).");
            mainKnobs[2]->setTooltip ("Velocita' con cui la curva torna quando l'energia cala (0 = rapido, 10 = lento).");
            mainKnobs[3]->setTooltip ("Miscela tra segnale originale e trattato (latenza uguale su entrambi).");
            mainKnobs[4]->setTooltip ("Livello del solo segnale trattato, prima del mix.");
            for (int b = 0; b < 4; ++b)
            {
                toneKnobs[(size_t) (2 * b)]->setTooltip ("Sposta l'obiettivo tonale in questa zona: positivo = piu' presenza, negativo = meno. Non e' un equalizzatore fisso: la curva resta adattiva.");
                toneKnobs[(size_t) (2 * b + 1)]->setTooltip ("Centro della zona di tono.");
            }
            extraKnobs[0]->setTooltip ("Passa-alto in uscita (3 poli, 18 dB/ottava). 20 Hz = spento.");
            extraKnobs[1]->setTooltip ("Passa-basso in uscita (3 poli, 18 dB/ottava). 20 kHz = spento.");
            extraKnobs[2]->setTooltip ("L'effetto agisce solo sopra questa frequenza (20 Hz = nessun limite).");
            extraKnobs[3]->setTooltip ("L'effetto agisce solo sotto questa frequenza (20 kHz = nessun limite).");
            extraKnobs[4]->setTooltip ("Modi separati: quanto l'analisi di un canale tiene conto dell'altro (100% = analisi comune).");
            extraKnobs[5]->setTooltip ("Modi separati: negativo riduce l'effetto sul secondo canale (S o R), positivo sul primo (M o L).");
            flipBtn->setTooltip ("Inverte il limite di frequenza: l'effetto agisce fuori dalla zona invece che dentro.");
            stereoBox->setTooltip ("Collegato: una sola curva per i due canali. M/S o L/R separati: una curva per canale (doppio carico di CPU).");

            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { paintUnder (g, r, xOf); };
            displayOverlayTop = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { paintCurve (g, r, xOf); };
            resized();
        }

        void refresh() override
        {
            const bool split = p.stereo->getIndex() != 0;
            extraKnobs[4]->setEnabled (split);
            extraKnobs[5]->setEnabled (split);
            for (int b = 0; b < 4; ++b)
            {
                toneKnobs[(size_t) (2 * b)]->setEnabled (p.bandOn[b]->get());
                toneKnobs[(size_t) (2 * b + 1)]->setEnabled (p.bandOn[b]->get());
            }
            flipBtn->setEnabled (TonalBalanceDsp::Engine::loCutOn (p.limLo->get()) || TonalBalanceDsp::Engine::hiCutOn (p.limHi->get()));
        }

        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight() + 40, DisplayKind::spectrum);
            placeKnobs (mainKnobs, r.removeFromTop (104), 112);
            r.removeFromTop (6);
            placeKnobs (toneKnobs, r.removeFromTop (100), 96);
            auto tb = r.removeFromTop (26);
            {
                // interruttori delle bande sotto le rispettive coppie di manopole
                const int w = jmin (96, tb.getWidth() / 8) * 2;
                auto row = tb.withSizeKeepingCentre (w * 4, 26);
                for (auto* b : bandBtn) b->setBounds (row.removeFromLeft (w).reduced (10, 0));
            }
            r.removeFromTop (6);
            placeKnobs (extraKnobs, r.removeFromTop (100), 112);
            r.removeFromTop (6);
            auto row = r.removeFromTop (30);
            stereoLabel = row.removeFromLeft (110);
            stereoBox->setBounds (row.removeFromLeft (190).reduced (4, 2));
            row.removeFromLeft (20);
            flipBtn->setBounds (row.removeFromLeft (200).reduced (4, 0));
            r.removeFromTop (8);
            auto m = r.removeFromTop (34);
            meterBoost = m.removeFromLeft (m.getWidth() / 2).reduced (24, 10).toFloat();
            meterCut = m.reduced (24, 10).toFloat();
        }

        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Modo stereo:", stereoLabel, Justification::centredRight);
            // spinta e taglio massimi della curva corrente (0..12 dB)
            const float up = jlimit (0.0f, 12.0f, p.meterA.load()), dn = jlimit (0.0f, 12.0f, -p.meterB.load());
            PluginLook::ledBar (g, meterBoost, 0.0f, up / 12.0f, glow());
            PluginLook::ledBar (g, meterCut, 0.0f, dn / 12.0f, glow());
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            const double ms = p.getLatencySamples() * 1000.0 / jmax (1.0, p.getSampleRate() > 0.0 ? p.getSampleRate() : 48000.0);
            g.drawText ("spinta massima +" + String (up, 1) + " dB", meterBoost.translated (0, meterBoost.getHeight() + 1).withHeight (12), Justification::centred);
            g.drawText ("taglio massimo -" + String (dn, 1) + " dB  -  latenza " + String (ms, 2) + " ms",
                        meterCut.translated (0, meterCut.getHeight() + 1).withHeight (12), Justification::centred);
        }

        void repaintChanged() override
        {
            const float a = std::round (p.meterA.load() * 10.0f), b = std::round (p.meterB.load() * 10.0f);
            if (a != lastA || b != lastB)
            {
                lastA = a; lastB = b;
                repaint (meterBoost.getUnion (meterCut).expanded (10.0f, 8.0f).withHeight (meterBoost.getHeight() + 30.0f).getSmallestIntegerContainer());
            }
        }

    private:
        static constexpr float rangeDb = 15.0f;   // scala verticale della curva: +-15 dB
        static float yOfDb (Rectangle<float> r, float db)
        {
            return r.getCentreY() - jlimit (-1.1f, 1.1f, db / rangeDb) * r.getHeight() * 0.42f;
        }

        /** Sotto lo spettro: zona del limite di frequenza e risposta dei tagli in uscita. */
        void paintUnder (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
        {
            using Eng = TonalBalanceDsp::Engine;
            const float lo = p.limLo->get(), hi = p.limHi->get();
            const bool loOn = Eng::loCutOn (lo), hiOn = Eng::hiCutOn (hi), flip = p.limFlip->get();
            if (loOn || hiOn)
            {
                const float x0 = loOn ? jlimit (r.getX(), r.getRight(), xOf (lo)) : r.getX();
                const float x1 = hiOn ? jlimit (r.getX(), r.getRight(), xOf (hi)) : r.getRight();
                const auto shade = Colour (0xff9a5cff).withAlpha (0.10f);
                g.setColour (shade);
                if (! flip) g.fillRect (Rectangle<float>::leftTopRightBottom (x0, r.getY(), jmax (x0, x1), r.getBottom()));
                else
                {
                    g.fillRect (Rectangle<float>::leftTopRightBottom (r.getX(), r.getY(), x0, r.getBottom()));
                    g.fillRect (Rectangle<float>::leftTopRightBottom (x1, r.getY(), r.getRight(), r.getBottom()));
                }
                g.setColour (Colour (0xff9a5cff).withAlpha (0.7f));
                if (loOn) g.drawVerticalLine ((int) x0, r.getY(), r.getBottom());
                if (hiOn) g.drawVerticalLine ((int) x1, r.getY(), r.getBottom());
            }
            // tagli: modulo di 3 poli identici, sulla stessa scala della curva
            const float cl = p.cutLo->get(), ch = p.cutHi->get();
            if (Eng::loCutOn (cl) || Eng::hiCutOn (ch))
            {
                const double fs = p.getSampleRate() > 0.0 ? p.getSampleRate() : 48000.0;
                double ha = 0.0, hg = 0.0, la = 0.0, lg = 0.0;
                if (Eng::loCutOn (cl)) Eng::hpCoef (cl, fs, ha, hg);
                if (Eng::hiCutOn (ch)) Eng::lpCoef (ch, fs, la, lg);
                Path path;
                for (int i = 0; i <= 200; ++i)
                {
                    const double f = 20.0 * std::pow (1100.0, i / 200.0);
                    if (f >= fs * 0.5) break;
                    const std::complex<double> z1 = std::polar (1.0, -2.0 * MathConstants<double>::pi * f / fs);
                    double mag = 1.0;
                    if (Eng::loCutOn (cl)) mag *= std::pow (std::abs (hg * (1.0 - z1) / (1.0 - ha * z1)), 3.0);
                    if (Eng::hiCutOn (ch)) mag *= std::pow (std::abs (lg / (1.0 - la * z1)), 3.0);
                    const float x = xOf ((float) f), y = yOfDb (r, (float) (20.0 * std::log10 (jmax (1.0e-6, mag))));
                    if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
                }
                g.setColour (Palette::accent.withAlpha (0.55f));
                g.strokePath (path, PathStrokeType (1.5f));
            }
        }

        /** Sopra lo spettro: curva di guadagno corrente (una o due) e posizione delle bande di tono. */
        void paintCurve (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
        {
            const auto& eng = p.engine;
            const auto& f = eng.gridFreqs();
            const float y0 = yOfDb (r, 0.0f);
            g.setColour (Palette::textDim.withAlpha (0.35f));
            g.drawHorizontalLine ((int) y0, r.getX(), r.getRight());
            const int paths = jlimit (1, 2, eng.curvePaths.load (std::memory_order_relaxed));
            for (int k = paths - 1; k >= 0; --k)
            {
                Path line, area;
                for (int i = 0; i < TonalBalanceDsp::numBands; ++i)
                {
                    const float x = xOf ((float) f[(size_t) i]);
                    const float y = yOfDb (r, eng.curve[k][(size_t) i].load (std::memory_order_relaxed));
                    if (i == 0) { line.startNewSubPath (x, y); area.startNewSubPath (x, y0); area.lineTo (x, y); }
                    else { line.lineTo (x, y); area.lineTo (x, y); }
                }
                area.lineTo (xOf ((float) f[TonalBalanceDsp::numBands - 1]), y0);
                area.closeSubPath();
                const auto col = k == 0 ? Colours::white : Colour (0xff9a5cff);
                g.setColour (col.withAlpha (0.10f));
                g.fillPath (area);
                g.setColour (col.withAlpha (0.25f + 0.5f * jmin (1.0f, glow() * 2.0f + 0.4f)));
                g.strokePath (line, PathStrokeType (2.0f));
            }
            // bande di tono: segno sulla frequenza, verso l'alto o il basso secondo il livello
            g.setFont (uiFont (10.5f, Font::bold));
            for (int b = 0; b < 4; ++b)
            {
                if (! p.bandOn[b]->get()) continue;
                const float lv = p.level[b]->get();
                const float x = xOf (p.freq[b]->get());
                if (x < r.getX() || x > r.getRight()) continue;
                const float h = 6.0f + std::abs (lv) * 1.6f, dir = lv >= 0.0f ? -1.0f : 1.0f;
                Path tri;
                tri.addTriangle (x - 5.0f, y0, x + 5.0f, y0, x, y0 + dir * h);
                g.setColour ((std::abs (lv) < 0.05f ? Palette::textDim : Palette::accentLight).withAlpha (0.85f));
                g.fillPath (tri);
                g.drawText (String (b + 1), Rectangle<float> (x - 8.0f, y0 - dir * 4.0f - (dir < 0 ? -2.0f : 14.0f), 16.0f, 12.0f), Justification::centred);
            }
            g.setColour (Palette::textDim.withAlpha (0.8f));
            g.setFont (uiFont (10.5f));
            g.drawText (String ("bianco") + (paths == 2 ? " / viola" : "") + " = curva dell'effetto (+-15 dB)   grigio/arancio = spettro ingresso/uscita",
                        r.reduced (8.0f, 5.0f), Justification::topLeft);
        }

        TonalBalance& p;
        std::vector<Slider*> mainKnobs, toneKnobs, extraKnobs;
        ToggleButton* bandBtn[4] {};
        ToggleButton* flipBtn = nullptr;
        ComboBox* stereoBox = nullptr;
        Rectangle<int> stereoLabel;
        Rectangle<float> meterBoost, meterCut;
        float lastA = std::numeric_limits<float>::quiet_NaN(), lastB = std::numeric_limits<float>::quiet_NaN();
    };

    inline AudioProcessorEditor* TonalBalance::createEditor()        { return new TonalBalanceEditor (*this); }
}
