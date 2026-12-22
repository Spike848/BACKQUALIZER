#pragma once
// Interfaccia di "Equilibrio tonale" (TonalBalance.h). Da includere dopo BuiltinEffectsEditors.h (usa PanelEditor,
// PluginLook e Palette come gli altri effetti integrati) e dopo TonalBalance.h.

namespace AuditionFx
{
    //==============================================================================
    class TonalBalanceEditor : public PanelEditor
    {
    public:
        explicit TonalBalanceEditor (TonalBalance& t) : PanelEditor (t, 1104, 720), p (t)
        {
            static const char* bandNames[4] = { "Bassi", "Medio-bassi", "Medio-alti", "Alti" };
            mainKnobs = { &knob (*t.amount, juce::String (u8"Intensit\u00e0")), &knob (*t.attack, "Attacco"), &knob (*t.release, "Rilascio"),
                          &knob (*t.mix, "Mix"), &knob (*t.trim, "Livello effetto"), &knob (*t.outGain, "Uscita") };
            for (int b = 0; b < 4; ++b)
            {
                toneKnobs.push_back (&knob (*t.level[b], bandNames[b]));
                toneKnobs.push_back (&knob (*t.freq[b], String (bandNames[b]) + " Hz"));
                bandBtn[b] = &toggle (*t.bandOn[b], bandNames[b]);
                bandBtn[b]->setTitle (String (bandNames[b]) + " attiva");   // per i lettori di schermo
            }
            extraKnobs = { &knob (*t.cutLo, "Taglio bassi"), &knob (*t.cutHi, "Taglio alti"), &knob (*t.limLo, "Limite basso"),
                           &knob (*t.limHi, "Limite alto"), &knob (*t.link, "Collegamento"), &knob (*t.focus, "Fuoco") };
            flipBtn = &toggle (*t.limFlip, "Inverti limite");
            stereoBox = &combo (*t.stereo);
            makeBig (*mainKnobs[0]);
            for (int b = 0; b < 4; ++b)
            {
                // dentro la colonna della banda bastano nomi corti (i lettori di schermo leggono ancora quelli completi)
                toneKnobs[(size_t) (2 * b)]->getProperties().set ("bq.name", "Livello");
                toneKnobs[(size_t) (2 * b + 1)]->getProperties().set ("bq.name", "Frequenza");
                bandBtn[b]->getProperties().set ("bq.left", true);
            }

            mainKnobs[0]->setTooltip ("Quanto la curva porta il suono verso un equilibrio tonale medio: 0 = nessun effetto, 5 = normale, 7 = massimo.");
            mainKnobs[1]->setTooltip (juce::String (u8"Velocit\u00e0 con cui la curva segue un aumento di energia in una zona dello spettro (0 = rapido, 10 = lento)."));
            mainKnobs[2]->setTooltip (juce::String (u8"Velocit\u00e0 con cui la curva torna quando l'energia cala (0 = rapido, 10 = lento)."));
            mainKnobs[3]->setTooltip ("Miscela tra segnale originale e trattato (latenza uguale su entrambi).");
            mainKnobs[5]->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            mainKnobs[4]->setTooltip ("Livello del solo segnale trattato, prima del mix.");
            for (int b = 0; b < 4; ++b)
            {
                bandBtn[b]->setTooltip ("Accende il ritocco di questa zona. Da spenta, Livello e Frequenza non contano.");
                toneKnobs[(size_t) (2 * b)]->setTooltip (juce::String (u8"Sposta l'obiettivo tonale in questa zona: positivo = pi\u00f9 presenza, negativo = meno. Non \u00e8 un equalizzatore fisso: la curva resta adattiva."));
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
            graphKeys = curveKeys (1);
            graphTicks.clear();   // la scala a destra e' quella della curva
            for (int db : { 10, 5, 0, -5, -10 }) graphTicks.push_back ({ 0.5f - 0.42f * (float) db / rangeDb, db });
            setPointerScale (rangeDb * 0.5f / 0.42f, -rangeDb * 0.5f / 0.42f);   // la scala della curva (yOfDb)
            resized();
        }

        void refresh() override
        {
            const bool split = p.stereo->getIndex() != 0;
            if (const int n = jlimit (1, 2, p.engine.curvePaths.load (std::memory_order_relaxed)); (int) graphKeys.size() != n + 2) graphKeys = curveKeys (n);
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
            beginPanels();
            auto r = content();
            // quattro colonne uguali: grafico ed effetto ne occupano due ciascuno, le bande una, tagli/limite/stereo sotto
            const int x0 = r.getX(), total = r.getWidth();
            auto cols = [x0, total] (Rectangle<int> row, int from, int n)
            {
                const int a = x0 + (total + gap) * from / 4, b = x0 + (total + gap) * (from + n) / 4 - gap;
                return row.withX (a).withWidth (b - a);
            };
            const int kh = cellH (98);
            auto low = r.removeFromBottom (titleH + 4 + kh + 12);
            r.removeFromBottom (gap);
            auto mid = r.removeFromBottom (44 + kh + 12);
            r.removeFromBottom (gap);

            auto left = cols (r, 0, 2);
            auto m = panel (left.removeFromBottom (meterH + 8), {}, Weight::bare);
            meterBoost = m.removeFromLeft ((m.getWidth() - 24) / 2);
            m.removeFromLeft (24);
            meterCut = m;
            left.removeFromBottom (gap);
            showGraph (left);

            auto main = panel (cols (r, 2, 2), {}, Weight::primary);
            fillRow ({ mainKnobs[3], mainKnobs[4], mainKnobs[5] }, main.removeFromBottom (cellH (100)));
            main.removeFromBottom (6);
            {
                const int w = main.getWidth() / 3;
                seat (*mainKnobs[0], main.removeFromLeft (w), 132);
                fillRow ({ mainKnobs[1], mainKnobs[2] }, main.removeFromBottom (cellH (100)));
            }
            for (int b = 0; b < 4; ++b)
            {
                const auto box = cols (mid, b, 1);
                auto in = panel (box);
                bandBtn[b]->setBounds (in.withY (box.getY() + 8).withHeight (32).withX (in.getX() - 3).withTrimmedRight (26));
                badge[b] = Rectangle<int> (20, 20).withCentre ({ in.getRight() - 10, box.getY() + 24 }).toFloat();
                fillRow ({ toneKnobs[(size_t) (2 * b)], toneKnobs[(size_t) (2 * b + 1)] }, in.removeFromBottom (kh));
            }
            fillRow ({ extraKnobs[0], extraKnobs[1] }, panel (cols (low, 0, 1), "Tagli in uscita", Weight::bare).removeFromBottom (kh));
            const auto lim = cols (low, 1, 1);
            fillRow ({ extraKnobs[2], extraKnobs[3] }, panel (lim, "Limite", Weight::bare).removeFromBottom (kh));
            flipBtn->setBounds (lim.getRight() - pad - 140 + 3, lim.getY() + 3, 140, 32);
            auto st = panel (cols (low, 2, 2), "Stereo", Weight::bare);
            const int right = cols (low, 3, 1).getX() + pad;
            fillRow ({ extraKnobs[4], extraKnobs[5] }, st.withLeft (right).removeFromBottom (kh));
            stereoBox->setBounds (st.withRight (right - 24).withSizeKeepingCentre (right - 24 - st.getX(), 32).translated (0, -6));
        }

        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            // numero della banda, lo stesso del segno sul grafico
            for (int b = 0; b < 4; ++b)
                if (g.clipRegionIntersects (badge[b].toNearestInt())) paintBadge (g, badge[b], b, p.bandOn[b]->get());
            // spinta e taglio massimi della curva corrente (0..12 dB)
            const float up = jlimit (0.0f, 12.0f, p.meterA.load()), dn = jlimit (0.0f, 12.0f, -p.meterB.load());
            paintMeter (g, meterBoost, "Spinta massima", dbText (up, true), 0.0f, glide (barOf (meterBoost), up / 12.0f));
            paintMeter (g, meterCut, "Taglio massimo", dbText (-dn), 0.0f, glide (barOf (meterCut), dn / 12.0f));
        }

        void repaintChanged() override
        {
            const float a = std::round (p.meterA.load() * 10.0f), b = std::round (p.meterB.load() * 10.0f);
            if (a != lastA) { lastA = a; repaint (meterArea (meterBoost)); }
            if (b != lastB) { lastB = b; repaint (meterArea (meterCut)); }
            int on = 0;
            for (int k = 0; k < 4; ++k) on |= p.bandOn[k]->get() ? 1 << k : 0;
            if (on != lastOn) { lastOn = on; for (auto& q : badge) repaint (q.getSmallestIntegerContainer().expanded (2)); }
        }

    private:
        static std::vector<GraphFace::Key> curveKeys (int n)
        {
            std::vector<GraphFace::Key> k { { Colours::white, n == 2 ? "Curva M o L" : "Curva" } };
            if (n == 2) k.push_back ({ Colour (0xffffb8e6), "Curva S o R" });
            k.push_back ({ EditorArt::inputKey(), "Ingresso" }); k.push_back ({ Palette::measure, "Uscita" });
            return k;
        }
        static void paintBadge (Graphics& g, Rectangle<float> r, int b, bool on)
        {
            g.setColour (Colour (0xff14111d)); g.fillEllipse (r);
            g.setColour (on ? Palette::accentLight : Palette::textDim.withAlpha (0.6f)); g.drawEllipse (r.reduced (0.75f), 1.5f);
            g.setFont (numberFont (12.5f, true));
            g.drawText (String (b + 1), r, Justification::centred);
        }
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
                const auto shade = Palette::accent.withAlpha (0.10f);   // il limite lo sceglie chi usa
                g.setColour (shade);
                if (! flip) g.fillRect (Rectangle<float>::leftTopRightBottom (x0, r.getY(), jmax (x0, x1), r.getBottom()));
                else
                {
                    g.fillRect (Rectangle<float>::leftTopRightBottom (r.getX(), r.getY(), x0, r.getBottom()));
                    g.fillRect (Rectangle<float>::leftTopRightBottom (x1, r.getY(), r.getRight(), r.getBottom()));
                }
                g.setColour (Palette::accent.withAlpha (0.7f));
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
                const auto col = k == 0 ? Colours::white : Colour (0xffffb8e6);
                g.setColour (col.withAlpha (0.10f));
                g.fillPath (area);
                g.setColour (col.withAlpha (0.25f + 0.5f * jmin (1.0f, glow() * 2.0f + 0.4f)));
                g.strokePath (line, PathStrokeType (2.0f));
            }
            // bande di tono: cerchio numerato alla frequenza della banda, con uno stelo alto quanto il livello
            for (int b = 0; b < 4; ++b)
            {
                if (! p.bandOn[b]->get()) continue;
                const float x = xOf (p.freq[b]->get());
                if (x < r.getX() || x > r.getRight()) continue;
                const float y = yOfDb (r, p.level[b]->get());
                if (std::abs (y - y0) > 1.0f)
                {
                    g.setColour (Palette::accentLight.withAlpha (0.55f));
                    g.fillRoundedRectangle (Rectangle<float>::leftTopRightBottom (x - 1.5f, jmin (y, y0), x + 1.5f, jmax (y, y0)), 1.5f);
                }
                paintBadge (g, Rectangle<float> (20.0f, 20.0f).withCentre ({ x, y }), b, true);
            }
        }

        TonalBalance& p;
        std::vector<Slider*> mainKnobs, toneKnobs, extraKnobs;
        ToggleButton* bandBtn[4] {};
        ToggleButton* flipBtn = nullptr;
        ComboBox* stereoBox = nullptr;
        Rectangle<int> meterBoost, meterCut;
        Rectangle<float> badge[4];
        int lastOn = -1;
        float lastA = std::numeric_limits<float>::quiet_NaN(), lastB = std::numeric_limits<float>::quiet_NaN();
    };

    inline AudioProcessorEditor* TonalBalance::createEditor()        { return new TonalBalanceEditor (*this); }
}
