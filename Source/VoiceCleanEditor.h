#pragma once
// Interfaccia di "Pulisci voce" (VoiceClean.h). Va inclusa dopo BuiltinEffectsEditors.h (usa EditorBase, Palette,
// PluginLook e uiFont), per esempio in fondo ad AuditionEffects.h: #include "VoiceCleanEditor.h".

namespace AuditionFx
{
    //==============================================================================
    class VoiceCleanEditor : public EditorBase
    {
    public:
        explicit VoiceCleanEditor (VoiceClean& v) : EditorBase (v, 1000, 340), p (v)
        {
            rows = { &knob (*v.amount, "Riduzione"), &knob (*v.outGain, "Guadagno di output") };
            deltaBtn = &toggle (*v.listen, "Ascolta rimosso");
            rows[0]->setTooltip ("0 % = comportamento di riferimento. Aumentando: taglio dei rimbombi sotto ~60 Hz e del fruscio "
                                 "sopra ~16 kHz, e pause piu' silenziose (fondo fino a circa -31 dB al 100 %).");
            rows[1]->setTooltip ("Guadagno applicato all'uscita dell'effetto.");
            deltaBtn->setTooltip ("Fa sentire solo quello che l'effetto toglie: utile per regolare la Riduzione senza mangiare la voce.");
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { drawCurve (g, r, xOf); };
            resized();
        }

        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight() + 60, DisplayKind::spectrum);
            placeKnobs (rows, r.removeFromTop (130), 130);
            r.removeFromTop (6);
            auto t = r.removeFromTop (30);
            deltaBtn->setBounds (t.withSizeKeepingCentre (jmin (220, t.getWidth()), 30).reduced (6, 0));
            r.removeFromTop (8);
            meters = r.removeFromTop (42).toFloat();
        }

        void paintExtra (Graphics& g) override
        {
            // riduzione di ogni banda (0..-30 dB); etichetta accesa quando nella banda c'e' voce (cancello aperto)
            const int mask = p.openMask.load (std::memory_order_relaxed);
            const float w = meters.getWidth() / (float) VoiceClean::numBands;
            for (int k = 0; k < VoiceClean::numBands; ++k)
            {
                const float db = p.bandDb[k].load (std::memory_order_relaxed);
                const float frac = jlimit (0.0f, 1.0f, -db / 30.0f);
                auto cell = Rectangle<float> (meters.getX() + w * (float) k, meters.getY(), w, meters.getHeight()).reduced (6.0f, 0.0f);
                PluginLook::ledBar (g, cell.withHeight (8.0f), 1.0f - frac, 1.0f, frac);
                const bool open = ((mask >> k) & 1) != 0;
                g.setColour (open ? Palette::accentLight : Palette::textDim);
                g.setFont (uiFont (11.0f, open ? Font::bold : Font::plain));
                g.drawText (bandName (k) + "  " + String (db, 1) + " dB", cell.withTrimmedTop (10.0f).withHeight (13.0f), Justification::centred);
            }
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawText ("riduzione massima " + String (p.meterA.load(), 1) + " dB  -  latenza 0 ms",
                        meters.withTrimmedTop (27.0f).withHeight (14.0f), Justification::centred);
        }

        void repaintChanged() override
        {
            float key = (float) p.openMask.load (std::memory_order_relaxed);
            for (int k = 0; k < VoiceClean::numBands; ++k)
                key += std::round (p.bandDb[k].load (std::memory_order_relaxed) * 10.0f) * (float) (k + 2) * 97.0f;
            if (key != last) { last = key; repaint (meters.expanded (8.0f, 4.0f).getSmallestIntegerContainer()); }
        }

    private:
        static String bandName (int k)
        {
            static const char* names[] { "60 Hz", "180 Hz", "560 Hz", "1,7 kHz", "5,2 kHz", "16 kHz" };
            return names[jlimit (0, VoiceClean::numBands - 1, k)];
        }

        /** Curva del guadagno attuale dell'effetto (bande + filtro di bordo) sopra lo spettro, con i centri delle bande. */
        void drawCurve (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
        {
            const Colour violet (0xff9a5cff);
            double vLin[VoiceClean::numBands];
            for (int k = 0; k < VoiceClean::numBands; ++k)
                vLin[k] = std::pow (10.0, (double) p.bandDb[k].load (std::memory_order_relaxed) / 20.0);
            const double amt = jlimit (0.0, 1.0, (double) p.amount->get() / 100.0);
            const float y0 = r.getY() + r.getHeight() * 0.20f, span = r.getHeight() * 0.62f, rangeDb = 36.0f;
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
            g.setGradientFill (ColourGradient (violet.withAlpha (0.10f), 0.0f, y0, violet.withAlpha (0.38f), 0.0f, y0 + span, false));
            g.fillPath (fill);
            g.setColour (Palette::textDim.withAlpha (0.45f));
            g.drawHorizontalLine ((int) y0, jmax (r.getX(), xFirst), jmin (r.getRight(), xLast));
            g.setColour (violet.withAlpha (0.35f + 0.5f * glow()));
            g.strokePath (curve, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (violet.brighter (0.3f));
            g.strokePath (curve, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

            // centri delle bande: punto acceso quando la banda e' aperta (voce), spento quando il cancello e' chiuso
            const int mask = p.openMask.load (std::memory_order_relaxed);
            for (int k = 0; k < VoiceClean::numBands; ++k)
            {
                const float x = xOf ((float) jmin (VoiceClean::k_FC[k], 20000.0));
                const bool open = ((mask >> k) & 1) != 0;
                auto dot = Rectangle<float> (8.0f, 8.0f).withCentre ({ x, y0 - 9.0f });
                if (open) { g.setColour (Palette::accentLight.withAlpha (0.35f)); g.fillEllipse (dot.expanded (3.0f)); }
                g.setColour (open ? Palette::accentLight : Palette::panelLight);
                g.fillEllipse (dot);
            }
            g.setFont (uiFont (10.5f, Font::bold));
            g.setColour (violet);
            g.drawText ("GUADAGNO  0 / -" + String ((int) rangeDb) + " dB", r.reduced (8.0f, 5.0f), Justification::topRight);
        }

        VoiceClean& p;
        std::vector<Slider*> rows;
        ToggleButton* deltaBtn = nullptr;
        Rectangle<float> meters;
        float last = std::numeric_limits<float>::quiet_NaN();
    };
    inline AudioProcessorEditor* VoiceClean::createEditor() { return new VoiceCleanEditor (*this); }
}
