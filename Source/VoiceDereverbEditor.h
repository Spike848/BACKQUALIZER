#pragma once
// Interfaccia di "Togli riverbero" (VoiceDereverb.h). Da includere dopo BuiltinEffectsEditors.h.

namespace AuditionFx
{
    class VoiceDereverbEditor : public PanelEditor
    {
    public:
        explicit VoiceDereverbEditor (VoiceDereverb& v) : PanelEditor (v, 1014, 470), p (v)
        {
            amt = &knob (*v.amount, juce::String (u8"Quantit\u00e0")); makeBig (*amt);
            out = &knob (*v.outGain, "Uscita");
            zone = { &knob (*v.low, "Rimbombo"), &knob (*v.mid, "Stanza"), &knob (*v.high, "Scia degli alti") };
            listenBtn = &toggle (*v.listen, "Ascolta cosa viene tolto");
            amt->setTooltip (juce::String (u8"Quanto riverbero togliere. 0% = voce originale, 50% = met\u00e0 stanza, 100% = voce asciutta. Se la voce perde corpo, abbassala un po'."));
            out->setTooltip ("Volume dopo l'effetto (0 dB = invariato).");
            zone[0]->setTooltip (juce::String (u8"Sotto i 250 Hz: il rimbombo delle stanze piccole. Abbassa se la voce diventa troppo magra. Puoi anche trascinare la zona sul grafico."));
            zone[1]->setTooltip ("Tra 250 Hz e 4 kHz: l'effetto \"stanza\" attorno alle parole. Puoi anche trascinare la zona sul grafico.");
            zone[2]->setTooltip ("Sopra i 4 kHz: la scia che resta dopo le \"s\" e le \"t\". Puoi anche trascinare la zona sul grafico.");
            listenBtn->setTooltip (juce::String (u8"Fa sentire solo quello che l'effetto toglie. Se ci senti dentro le parole, abbassa la Quantit\u00e0."));
            graphKeys.push_back ({ Colours::white, "Quanto passa" });
            graphKeys.push_back ({ Palette::accent, "Zone" });
            graphTicks.clear();
            for (int db : { 0, -10, -20, -30 }) graphTicks.push_back ({ zeroAt + spanAt * (float) -db / rangeDb, db });
            setPointerScale (rangeDb * zeroAt / spanAt, -rangeDb * (1.0f - zeroAt) / spanAt);
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { drawZones (g, r, xOf); };
            displayOverlayTop = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { drawCurve (g, r, xOf); };
            displayMouse = [this] (int type, const MouseEvent& e, Rectangle<float> r, const std::function<float (float)>& hzOf, const MouseWheelDetails* w) { mouse (type, e, r, hzOf, w); };
            resized();
        }

        void resized() override
        {
            beginPanels();
            auto r = content();
            showGraph (r.removeFromLeft (520));
            r.removeFromLeft (gap);
            auto k = panel (r.removeFromTop (cellH (152) + 24), {}, Weight::primary);
            seat (*amt, k.removeFromLeft (k.getWidth() / 2), 152);
            auto side = k;
            listenBtn->setBounds (side.removeFromTop (32));
            seat (*out, side, 104);
            r.removeFromTop (gap);
            auto m = r.removeFromBottom (meterH + 8);
            r.removeFromBottom (gap);
            auto z = panel (r, "Quanto togliere, zona per zona");
            fillRow ({ zone[0], zone[1], zone[2] }, z);
            m = panel (m, {}, Weight::bare);
            meter = m;
        }

        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            const float v = p.meterA.load();
            paintMeter (g, meter, "Riverbero tolto", dbText (v), 1.0f - glide (barOf (meter), jlimit (0.0f, 1.0f, -v / 18.0f)), 1.0f);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 10.0f);
            if (v != last) { last = v; repaint (meterArea (meter)); }
        }

    private:
        static constexpr float zeroAt = 0.12f, spanAt = 0.80f, rangeDb = 40.0f;
        AudioParameterFloat* param (int z) const { return z == 0 ? p.low : z == 1 ? p.mid : p.high; }
        static int zoneAt (float hz) { return hz < VoiceDereverb::lowHz ? 0 : hz < VoiceDereverb::highHz ? 1 : 2; }
        static float yOf (Rectangle<float> r, float percent) { return r.getY() + r.getHeight() * (zeroAt + spanAt * percent * 0.01f); }

        void mouse (int type, const MouseEvent& e, Rectangle<float> r, const std::function<float (float)>& hzOf, const MouseWheelDetails* w)
        {
            const int z = zoneAt (hzOf (e.position.x));
            if (type == 4) { hover = -1; return; }
            if (type == 0) { hover = z; return; }
            if (type == 1) { hover = drag = z; param (z)->beginChangeGesture(); }
            if ((type == 1 || type == 2) && drag >= 0) param (drag)->setValueNotifyingHost (param (drag)->convertTo0to1 (jlimit (0.0f, 100.0f, 100.0f * ((e.position.y - r.getY()) / r.getHeight() - zeroAt) / spanAt)));
            if (type == 3 && drag >= 0) { param (drag)->endChangeGesture(); drag = -1; }
            if (type == 5) param (z)->setValueNotifyingHost (static_cast<AudioProcessorParameter*> (param (z))->getDefaultValue());
            if (type == 6 && w != nullptr && drag < 0) param (z)->setValueNotifyingHost (param (z)->convertTo0to1 (jlimit (0.0f, 100.0f, param (z)->get() - w->deltaY * 20.0f)));
        }
        /** Le tre zone: velo arancio fin dove si toglie, con nome e percentuale. */
        void drawZones (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
        {
            static const char* names[] { "Rimbombo", "Stanza", "Scia" };
            const float x[4] = { r.getX(), xOf (VoiceDereverb::lowHz), xOf (VoiceDereverb::highHz), r.getRight() };
            Graphics::ScopedSaveState s (g); g.reduceClipRegion (r.toNearestInt());
            for (int z = 0; z < 3; ++z)
            {
                const bool hot = (drag >= 0 ? drag : hover) == z;
                const float y = yOf (r, param (z)->get()), y0 = yOf (r, 0.0f);
                const auto q = Rectangle<float>::leftTopRightBottom (x[z] + (z > 0 ? 1.5f : 0.0f), y0, x[z + 1] - (z < 2 ? 1.5f : 0.0f), jmax (y0 + 1.0f, y));
                g.setGradientFill (ColourGradient (Palette::accent.withAlpha (hot ? 0.16f : 0.08f), 0.0f, y0, Palette::accent.withAlpha (hot ? 0.10f : 0.04f), 0.0f, y, false));
                g.fillRect (q);
                g.setColour (Palette::accent.withAlpha (hot ? 1.0f : 0.75f));
                g.fillRoundedRectangle (Rectangle<float>::leftTopRightBottom (q.getX() + 2.0f, y - 1.25f, q.getRight() - 2.0f, y + 1.25f), 1.25f);
                g.fillRoundedRectangle (Rectangle<float> (34.0f, 6.0f).withCentre ({ q.getCentreX(), y }), 3.0f);
                bandName (g, r, q.getCentreX(), hot ? String (names[z]) + " " + String (roundToInt (param (z)->get())) + "%" : String (names[z]), Justification::centred);
            }
        }
        /** Quanto lascia passare la rete adesso, banda per banda. */
        void drawCurve (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
        {
            const auto& f = VoiceDereverb::bandHz();
            const float y0 = r.getY() + r.getHeight() * zeroAt, span = r.getHeight() * spanAt;
            Path line, fill; bool started = false; float x0 = 0.0f, x1 = 0.0f;
            for (int k = 1; k < VoiceNet::bands; ++k)
            {
                // media su bande vicine: si legge la forma, non il pettine delle armoniche
                float s = 0.0f, w = 0.0f; const int m = k < 144 ? 3 + k / 12 : 3;
                for (int j = jmax (0, k - m); j <= jmin (VoiceNet::bands - 1, k + m); ++j) { const float u = 1.0f - std::abs ((float) (j - k)) / (float) (m + 1); const float v = p.shown[(size_t) j].load (std::memory_order_relaxed); s += u * v * v; w += u; }
                const float db = 10.0f * std::log10 (s / w + 1.0e-6f), x = xOf (f[(size_t) k]), y = y0 + span * jlimit (0.0f, 1.0f, -db / rangeDb);
                if (! started) { line.startNewSubPath (x, y); fill.startNewSubPath (x, y0); fill.lineTo (x, y); x0 = x; started = true; } else { line.lineTo (x, y); fill.lineTo (x, y); }
                x1 = x;
            }
            fill.lineTo (x1, y0); fill.closeSubPath();
            Graphics::ScopedSaveState s (g); g.reduceClipRegion (r.toNearestInt());
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.03f), 0.0f, y0, Colours::white.withAlpha (0.13f), 0.0f, y0 + span, false)); g.fillPath (fill);
            g.setColour (Palette::textDim.withAlpha (0.45f)); g.drawHorizontalLine ((int) y0, jmax (r.getX(), x0), r.getRight());
            g.setColour (Colours::white.withAlpha (0.9f)); g.strokePath (line, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        }

        VoiceDereverb& p;
        Slider *amt = nullptr, *out = nullptr; std::vector<Slider*> zone;
        ToggleButton* listenBtn = nullptr;
        Rectangle<int> meter; int hover = -1, drag = -1;
        float last = std::numeric_limits<float>::quiet_NaN();
    };
    inline AudioProcessorEditor* VoiceDereverb::createEditor() { return new VoiceDereverbEditor (*this); }
}
