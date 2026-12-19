#pragma once
// Interfacce degli effetti integrati di BACKQUALIZER (incluso da AuditionEffects.h)

namespace AuditionFx
{
    //==============================================================================
    class WiderEditor : public EditorBase
    {
    public:
        explicit WiderEditor (StereoWider& w) : EditorBase (w, 560, 270), p (w)
        {
            rows = { &knob (*w.width, "Larghezza:", false), &knob (*w.bassFreq, "Bassi in mono sotto:", false),
                     &knob (*w.outGain, "Guadagno di output:", false) };
            monoBtn = &toggle (*w.bassMono, "Bassi in mono (consigliato: tiene compatti i bassi)");
            rows[0]->setTooltip ("100% = invariato, 0% = mono, oltre 100% = piu' largo");
            resized();
        }
        void refresh() override { rows[1]->setEnabled (p.bassMono->get()); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            r.removeFromBottom (18);
            placeRow (*rows[0], r.removeFromTop (40));
            monoBtn->setBounds (r.removeFromTop (30).withTrimmedLeft (150));
            placeRow (*rows[1], r.removeFromTop (40));
            placeRow (*rows[2], r.removeFromTop (40));
            meter = r.removeFromTop (34).withTrimmedLeft (150).reduced (6, 10).toFloat();
        }
        void paintExtra (Graphics& g) override
        {
            // correlazione: -1 (fase invertita) ... 0 (molto largo) ... +1 (mono)
            g.setColour (Colour (0xff050304));
            g.fillRect (meter);
            g.setColour (Palette::outline);
            g.drawRect (meter, 1.0f);
            const float c = jlimit (-1.0f, 1.0f, p.meterA.load());
            const float x = meter.getX() + (c + 1.0f) * 0.5f * meter.getWidth();
            g.setColour (Palette::outline.brighter (0.5f));
            g.drawVerticalLine ((int) meter.getCentreX(), meter.getY(), meter.getBottom());
            g.setColour (c < 0.0f ? Palette::danger : Palette::text);
            g.fillRect (Rectangle<float> (x - 2.0f, meter.getY(), 4.0f, meter.getHeight()));
            g.setColour (Palette::textDim);
            g.setFont (FontOptions (12.0f));
            g.drawText ("correlazione " + String (c, 2) + (c < 0.0f ? "  (attenzione: fase)" : ""),
                        meter.translated (0, meter.getHeight() + 1).withHeight (12), Justification::centred);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 50.0f);
            if (v != last) { last = v; repaint (grMeterArea (meter)); }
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
        explicit MultibandEditor (MultibandCompressor& m) : EditorBase (m, 760, 546), p (m)
        {
            xl = &knob (*m.xLow, "Incrocio basse/medie:", false);
            xh = &knob (*m.xHigh, "Incrocio medie/alte:", false);
            out = &knob (*m.outGain, "Guadagno di output:", false);
            kn = &knob (*m.knee, "Ginocchio (knee):", false);
            la = &knob (*m.lookahead, "Look-ahead:", false);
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
            resized();
        }
        void resized() override
        {
            sections.clear();
            auto r = getLocalBounds().reduced (10);
            r.removeFromBottom (18);
            auto top = r.removeFromTop (196);
            placeRow (*xl, top.removeFromTop (38));
            placeRow (*xh, top.removeFromTop (38));
            placeRow (*kn, top.removeFromTop (38));
            placeRow (*la, top.removeFromTop (38));
            placeRow (*out, top.removeFromTop (38));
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
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                g.setColour (Palette::text);
                g.setFont (FontOptions (14.0f, Font::bold));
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
        explicit DeEsserEditor (DeEsser& d) : EditorBase (d, 560, 300), p (d)
        {
            rows = { &knob (*d.freq, "Frequenza:", false), &knob (*d.threshold, "Soglia:", false), &knob (*d.range, "Riduzione massima:", false) };
            modeBox = &combo (*d.mode);
            listenBtn = &toggle (*d.listen, "Ascolta solo le sibilanti (per trovare la frequenza)");
            rows[0]->setTooltip ("Voce maschile circa 4-7 kHz, femminile circa 6-9 kHz");
            resized();
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            r.removeFromBottom (18);
            auto m = r.removeFromTop (34);
            modeLabel = m.removeFromLeft (150);
            modeBox->setBounds (m.reduced (6, 4).withWidth (260));
            for (auto* s : rows) placeRow (*s, r.removeFromTop (40));
            listenBtn->setBounds (r.removeFromTop (30).withTrimmedLeft (150));
            meter = r.removeFromTop (30).withTrimmedLeft (150).reduced (6, 8).withHeight (10).toFloat();
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (FontOptions (13.0f));
            g.drawText ("Modo:", modeLabel, Justification::centredRight);
            drawGrMeter (g, meter, p.meterA.load(), 24.0f);
        }
        void repaintChanged() override
        {
            const float v = p.meterA.load();
            if (v != last) { last = v; repaint (grMeterArea (meter)); }
        }
    private:
        DeEsser& p;
        std::vector<Slider*> rows;
        ComboBox* modeBox = nullptr;
        ToggleButton* listenBtn = nullptr;
        Rectangle<int> modeLabel;
        Rectangle<float> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class NoiseReductionEditor : public EditorBase
    {
    public:
        explicit NoiseReductionEditor (NoiseReduction& n) : EditorBase (n, 560, 300), p (n)
        {
            modeBox = &combo (*n.mode);
            levelBox = &combo (*n.intensity);
            chBox = &combo (*n.channels);
            chBox->setTooltip ("Mono: un solo calcolo per entrambi i lati (meta' CPU), adatto a un microfono");
            mix = &knob (*n.outGain, "Guadagno di output:", false);
            modeBox->setTooltip ("DeepFilterNet: qualita' migliore, usa piu' CPU (circa 15% di un core in stereo).\n"
                                 "Con buffer audio molto piccoli (64-128 campioni) puo' causare interruzioni: usa Mono o RNNoise.\n"
                                 "RNNoise: leggerissimo, ottimo per voce e rumori costanti.");
            levelBox->setTooltip ("Quanto puo' abbassare il rumore: piu' forte = piu' silenzio tra le parole,\nma la voce puo' suonare meno naturale.");
            resized();
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            r.removeFromBottom (18);
            auto row = [&r] (Rectangle<int>& label) { auto x = r.removeFromTop (38); label = x.removeFromLeft (150); return x.reduced (6, 5); };
            modeBox->setBounds (row (modeLabel).withWidth (370));
            levelBox->setBounds (row (levelLabel).withWidth (370));
            chBox->setBounds (row (chLabel).withWidth (370));
            placeRow (*mix, r.removeFromTop (40));
            meter = r.removeFromTop (30).withTrimmedLeft (150).reduced (6, 8).withHeight (10).toFloat();
            info = r.removeFromTop (40).withTrimmedLeft (156);
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (FontOptions (13.0f));
            g.drawText ("Motore:", modeLabel, Justification::centredRight);
            g.drawText ("Intensita':", levelLabel, Justification::centredRight);
            g.drawText ("Canali:", chLabel, Justification::centredRight);
            drawGrMeter (g, meter, p.meterA.load(), 40.0f);
            g.setColour (p.isAvailable() ? Palette::textDim : Palette::fireYellow);
            g.setFont (FontOptions (12.0f));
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
        Slider* mix = nullptr;
        Rectangle<int> modeLabel, levelLabel, chLabel, info;
        Rectangle<float> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
        String lastStatus;
    };

    inline AudioProcessorEditor* StereoWider::createEditor()         { return new WiderEditor (*this); }
    inline AudioProcessorEditor* MultibandCompressor::createEditor() { return new MultibandEditor (*this); }
    inline AudioProcessorEditor* DeEsser::createEditor()             { return new DeEsserEditor (*this); }
    inline AudioProcessorEditor* NoiseReduction::createEditor()      { return new NoiseReductionEditor (*this); }
}
