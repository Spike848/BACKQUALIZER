#pragma once
// Interfaccia di "Pulisci voce" (VoiceClean.h). Va inclusa dopo BuiltinEffectsEditors.h (usa PanelEditor, Palette,
// PluginLook e uiFont), per esempio in fondo ad AuditionEffects.h: #include "VoiceCleanEditor.h".

namespace AuditionFx
{
    //==============================================================================
    class VoiceCleanEditor : public PanelEditor
    {
    public:
        explicit VoiceCleanEditor (VoiceClean& v) : PanelEditor (v, 1014, 470), p (v)
        {
            rows = { &knob (*v.amount, "Riduzione"), &knob (*v.outGain, "Uscita") };
            makeBig (*rows[0]);
            deltaBtn = &toggle (*v.listen, "Ascolta cosa viene tolto");
            rows[0]->setTooltip (juce::String (u8"Quanto pulire. 0% = pulizia di base; aumentando toglie anche rimbombi (sotto 60 Hz) e fruscio (sopra 16 kHz) e rende pi\u00f9 silenziose le pause."));
            rows[1]->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            deltaBtn->setTooltip ("Fa sentire solo quello che l'effetto toglie: utile per regolare la Riduzione senza mangiare la voce.");
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { drawCurve (g, r, xOf); };
            graphKeys.push_back ({ Colours::white, "Guadagno" });
            graphTicks.clear();   // la scala a destra e' quella del guadagno
            for (int db : { 0, -12, -24, -36 }) graphTicks.push_back ({ zeroAt + spanAt * (float) -db / curveRange, db });
            setPointerScale (curveRange * zeroAt / spanAt, -curveRange * (1.0f - zeroAt) / spanAt);
            resized();
        }

        void resized() override
        {
            beginPanels();
            auto r = content();
            showGraph (r.removeFromLeft (480));
            r.removeFromLeft (gap);
            auto k = panel (r.removeFromTop (cellH (152) + 24), {}, Weight::primary);
            seat (*rows[0], k.removeFromLeft (k.getWidth() / 2), 152);
            // a destra: ascolto in alto, guadagno sotto con il nome allineato a quello della manopola grande
            deltaBtn->setBounds (k.removeFromTop (32));
            seat (*rows[1], k, 104);
            r.removeFromTop (gap);
            meters = panel (r, "Riduzione per banda", Weight::bare);
        }

        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            if (! g.clipRegionIntersects (meters.expanded (8, 34))) return;
            // riduzione di ogni banda (0..-30 dB), dall'alto verso il basso; nome acceso quando nella banda c'e' voce (cancello aperto)
            const int mask = p.openMask.load (std::memory_order_relaxed);
            for (int k = 0; k < VoiceClean::numBands; ++k)
            {
                const int x0 = meters.getX() + meters.getWidth() * k / VoiceClean::numBands, x1 = meters.getX() + meters.getWidth() * (k + 1) / VoiceClean::numBands;
                auto cell = meters.withX (x0).withWidth (x1 - x0);
                const float db = p.bandDb[k].load (std::memory_order_relaxed);
                const bool open = ((mask >> k) & 1) != 0;
                g.setColour (open ? EditorArt::measureLight() : Palette::text.withAlpha (0.8f));
                g.setFont (numberFont (12.5f, open));
                g.drawText (bandHz (k), cell.removeFromBottom (18), Justification::centred);
                g.setColour (Palette::text);
                g.setFont (numberFont (13.5f, true));
                g.drawText (dbText (db), cell.removeFromTop (20), Justification::centred);
                const auto bar = cell.toFloat().reduced (0.0f, 5.0f).withSizeKeepingCentre (22.0f, (float) cell.getHeight() - 10.0f);
                const float shown = glide (bar, jlimit (0.0f, 1.0f, -db / 30.0f));
                EditorArt::measureBar (g, bar, 1.0f - shown, 1.0f, true);
            }
        }

        void repaintChanged() override
        {
            float key = (float) p.openMask.load (std::memory_order_relaxed);
            for (int k = 0; k < VoiceClean::numBands; ++k)
                key += std::round (p.bandDb[k].load (std::memory_order_relaxed) * 10.0f) * (float) (k + 2) * 97.0f;
            if (key != last) { last = key; repaint (meters.withTop (meters.getY() - titleH + 6).expanded (6, 4)); }
        }

    private:
        static constexpr float zeroAt = 0.12f, spanAt = 0.80f;   // riga dello 0 dB e altezza della scala, in parti del grafico
        static constexpr float curveRange = 36.0f;   // fondo scala della curva di guadagno (dB)
        static String bandHz (int k)
        {
            static const char* names[] { "60 Hz", "180 Hz", "560 Hz", "1.7 kHz", "5.2 kHz", "16 kHz" };
            return names[jlimit (0, VoiceClean::numBands - 1, k)];
        }

        /** Curva del guadagno attuale dell'effetto (bande + filtro di bordo) sopra lo spettro, con i centri delle bande. */
        void drawCurve (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
        {
            const auto curveCol = Colours::white;   // bianca come la curva di Equilibrio tonale: il viola e' lo spettro
            double vLin[VoiceClean::numBands];
            for (int k = 0; k < VoiceClean::numBands; ++k)
                vLin[k] = std::pow (10.0, (double) p.bandDb[k].load (std::memory_order_relaxed) / 20.0);
            const double amt = jlimit (0.0, 1.0, (double) p.amount->get() / 100.0);
            const float y0 = r.getY() + r.getHeight() * zeroAt, span = r.getHeight() * spanAt, rangeDb = curveRange;
            auto yOf = [=] (double db) { return y0 + span * jlimit (0.0f, 1.0f, (float) -db / rangeDb); };

            Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (r.toNearestInt());
            Path curve, fill;
            bool started = false;
            float xFirst = 0.0f, xLast = 0.0f;
            for (int i = 0; i <= 240; ++i)
            {
                const double hz = 15.0 * std::pow (24000.0 / 15.0, i / 240.0);
                const float x = xOf ((float) hz), y = yOf (jmin (0.0, VoiceClean::responseDb (hz, vLin, amt)));
                if (! started) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, y0); fill.lineTo (x, y); xFirst = x; started = true; }
                else { curve.lineTo (x, y); fill.lineTo (x, y); }
                xLast = x;
            }
            fill.lineTo (xLast, y0);
            fill.closeSubPath();
            g.setGradientFill (ColourGradient (curveCol.withAlpha (0.04f), 0.0f, y0, curveCol.withAlpha (0.14f), 0.0f, y0 + span, false));
            g.fillPath (fill);
            g.setColour (Palette::textDim.withAlpha (0.45f));
            g.drawHorizontalLine ((int) y0, jmax (r.getX(), xFirst), jmin (r.getRight(), xLast));
            g.setColour (curveCol.withAlpha (0.30f * glow()));
            g.strokePath (curve, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (curveCol.withAlpha (0.9f));
            g.strokePath (curve, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

            // centri delle bande: punto acceso quando la banda e' aperta (voce), spento quando il cancello e' chiuso
            const int mask = p.openMask.load (std::memory_order_relaxed);
            for (int k = 0; k < VoiceClean::numBands; ++k)
            {
                const float x = xOf ((float) jmin (VoiceClean::k_FC[k], 20000.0));
                const bool open = ((mask >> k) & 1) != 0;
                auto dot = Rectangle<float> (8.0f, 8.0f).withCentre ({ x, y0 - 9.0f });
                if (open) { g.setColour (EditorArt::measure().withAlpha (0.45f)); g.fillEllipse (dot.expanded (3.0f)); }
                g.setColour (open ? EditorArt::measureLight() : Palette::panelLight);
                g.fillEllipse (dot);
            }
        }

        VoiceClean& p;
        std::vector<Slider*> rows;
        ToggleButton* deltaBtn = nullptr;
        Rectangle<int> meters;
        float last = std::numeric_limits<float>::quiet_NaN();
    };
    inline AudioProcessorEditor* VoiceClean::createEditor() { return new VoiceCleanEditor (*this); }
}
