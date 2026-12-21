#pragma once
// Interfacce degli effetti integrati di BACKQUALIZER (incluso da AuditionEffects.h)

namespace AuditionFx
{
    //==============================================================================
    class WiderEditor : public EditorBase
    {
    public:
        explicit WiderEditor (StereoWider& w) : EditorBase (w, 560, 240), p (w)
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
            auto r = body().reduced (14);
            r.removeFromBottom (22);
            placeKnobs (rows, r.removeFromTop (112), 140);
            r.removeFromTop (6);
            monoBtn->setBounds (r.removeFromTop (28).withSizeKeepingCentre (380, 28));
            meter = r.removeFromTop (36).reduced (40, 10).toFloat();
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
            g.setFont (uiFont (12.0f));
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
        explicit MultibandEditor (MultibandCompressor& m) : EditorBase (m, 760, 460), p (m)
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
            resized();
        }
        void resized() override
        {
            sections.clear();
            auto r = body().reduced (10);
            r.removeFromBottom (18);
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
        explicit DeEsserEditor (DeEsser& d) : EditorBase (d, 620, 370), p (d)
        {
            detectBox = &combo (*d.detect);
            modeBox = &combo (*d.mode);
            rows = { &knob (*d.freq, "Inizio banda"), &knob (*d.freqHi, "Fine banda"),
                     &knob (*d.sens, "Sensibilita'"), &knob (*d.threshold, "Soglia (classica)"),
                     &knob (*d.range, "Riduzione massima") };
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
            auto r = body().reduced (14);
            r.removeFromBottom (18);
            auto m = r.removeFromTop (34);
            detectLabel = m.removeFromLeft (150);
            detectBox->setBounds (m.reduced (6, 4).withWidth (400));
            m = r.removeFromTop (34);
            modeLabel = m.removeFromLeft (150);
            modeBox->setBounds (m.reduced (6, 4).withWidth (400));
            r.removeFromTop (6);
            placeKnobs (rows, r.removeFromTop (112), 120);
            listenBtn->setBounds (r.removeFromTop (30).withSizeKeepingCentre (380, 30));
            auto ml = r.removeFromTop (26);
            meterLabel = ml.removeFromLeft (150);
            meter = ml.reduced (6, 8).withHeight (10).toFloat();
            auto al = r.removeFromTop (26);
            actLabel = al.removeFromLeft (150);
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
            g.setColour (Palette::panelLight);
            g.fillRect (activity);
            const float mid = activity.getX() + activity.getWidth() * 0.5f;
            const float x = activity.getX() + (a + 12.0f) / 24.0f * activity.getWidth();
            g.setColour (a > 0.0f ? Palette::fireOrange : Colour (0xff3dd68c));
            g.fillRect (Rectangle<float>::leftTopRightBottom (jmin (mid, x), activity.getY(), jmax (mid, x), activity.getBottom()));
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
        explicit NoiseReductionEditor (NoiseReduction& n) : EditorBase (n, 600, 420), p (n)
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
            auto r = body().reduced (14);
            r.removeFromBottom (18);
            auto row = [&r] (Rectangle<int>& label) { auto x = r.removeFromTop (38); label = x.removeFromLeft (150); return x.reduced (6, 5); };
            modeBox->setBounds (row (modeLabel).withWidth (370));
            levelBox->setBounds (row (levelLabel).withWidth (370));
            chBox->setBounds (row (chLabel).withWidth (370));
            postBtn->setBounds (r.removeFromTop (30).withTrimmedLeft (156));
            r.removeFromTop (6);
            placeKnobs ({ gateKnob, mix }, r.removeFromTop (112), 140);
            meter = r.removeFromTop (30).reduced (60, 8).withHeight (12).toFloat();
            info = r.removeFromTop (40).reduced (60, 0);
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
        explicit VoiceDeepenerEditor (VoiceDeepener& v) : EditorBase (v, 520, 250), p (v)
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
            auto r = body().reduced (14);
            r.removeFromBottom (18);
            auto x = r.removeFromTop (38); modeLabel = x.removeFromLeft (150); modeBox->setBounds (x.reduced (6, 5).withWidth (300));
            r.removeFromTop (6);
            placeKnobs ({ amt, gain }, r.removeFromTop (112), 150);
            r.removeFromTop (6);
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
        explicit DynamicBandEditor (DynamicBand& d) : EditorBase (d, 600, 330), p (d)
        {
            rows = { &knob (*d.lowF, "Inizio banda"), &knob (*d.highF, "Fine banda"),
                     &knob (*d.threshold, "Soglia"), &knob (*d.range, "Range"),
                     &knob (*d.ratio, "Rapporto"), &knob (*d.knee, "Ginocchio (knee)"),
                     &knob (*d.attack, "Attacco"), &knob (*d.release, "Rilascio"),
                     &knob (*d.lookahead, "Look-ahead"), &knob (*d.outGain, "Guadagno di output") };
            rows[0]->setTooltip ("Banda compressa: passa-alto Linkwitz-Riley 24 dB/ottava a questa frequenza.");
            rows[1]->setTooltip ("Banda compressa: passa-basso Linkwitz-Riley 24 dB/ottava a questa frequenza.");
            rows[3]->setTooltip ("Riduzione massima della banda.");
            rows[8]->setTooltip ("Il compressore vede i picchi in anticipo. La latenza dell'effetto e' il look-ahead + 1 ms (con 1 ms: 2 ms = 96 campioni a 48 kHz; con 0 nessuna latenza).");
            resized();
        }
        void resized() override
        {
            auto r = body().reduced (14);
            r.removeFromBottom (18);
            placeKnobs ({ rows.begin(), rows.begin() + 5 }, r.removeFromTop (112), 112);
            r.removeFromTop (8);
            placeKnobs ({ rows.begin() + 5, rows.end() }, r.removeFromTop (112), 112);
            r.removeFromTop (8);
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
        explicit PitchCorrectorEditor (PitchCorrector& a) : EditorBase (a, 640, 540), p (a)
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
            resized();
        }
        void resized() override
        {
            auto r = body().reduced (14);
            r.removeFromBottom (18);
            auto comboRow = [&] (ComboBox* c, Rectangle<int>& lab)
            {
                auto x = r.removeFromTop (34); lab = x.removeFromLeft (150); c->setBounds (x.reduced (6, 4).withWidth (300));
            };
            comboRow (keyBox, keyLab); comboRow (scaleBox, scaleLab);
            {
                auto x = r.removeFromTop (34); notesLab = x.removeFromLeft (150);
                notesArea = x.reduced (6, 4).withWidth (12 * 34);
            }
            comboRow (stabBox, stabLab); comboRow (rangeBox, rangeLab);
            r.removeFromTop (6);
            placeKnobs ({ rows.begin(), rows.begin() + 4 }, r.removeFromTop (108), 130);
            r.removeFromTop (4);
            placeKnobs ({ rows.begin() + 4, rows.end() }, r.removeFromTop (108), 130);
            r.removeFromTop (6);
            noteArea = r.removeFromTop (30).withTrimmedLeft (156);
            meter = r.removeFromTop (16).withTrimmedLeft (156).withWidth (370).reduced (6, 2).toFloat();
            info = r.removeFromTop (18).withTrimmedLeft (156);
        }
        void paintExtra (Graphics& g) override
        {
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Tonalita':", keyLab, Justification::centredRight);
            g.drawText ("Scala:", scaleLab, Justification::centredRight);
            g.drawText ("Note stabilizer:", stabLab, Justification::centredRight);
            g.drawText ("Note attive:", notesLab, Justification::centredRight);
            // tasti delle note: pieni = attive (dalla scala scelta o personalizzate), nota rilevata sottolineata
            const int act = p.activeNotes();
            const int heard = p.meterA.load() >= 0.0f ? ((int) std::round (p.meterA.load()) % 12 + 12) % 12 : -1;
            for (int k = 0; k < 12; ++k)
            {
                const auto cell = noteCell (k).toFloat();
                const bool on = ((act >> k) & 1) != 0;
                g.setColour (on ? Palette::accent : Colour (0xff0a0a0a)); g.fillRoundedRectangle (cell.reduced (1.0f), 3.0f);
                g.setColour (on ? Palette::accentLight : Colour (0xff4a4a4a)); g.drawRoundedRectangle (cell.reduced (1.0f), 3.0f, 1.0f);
                g.setColour (on ? Colours::black : Palette::textDim);
                g.setFont (uiFont (12.0f, Font::bold));
                g.drawText (PitchCorrector::noteClass (k), cell.toNearestInt(), Justification::centred);
                if (k == heard) { g.setColour (on ? Colours::black : Palette::text); g.fillRect (cell.reduced (5.0f, 0.0f).removeFromBottom (3.0f).translated (0.0f, -2.0f)); }
            }
            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Voce:", rangeLab, Justification::centredRight);

            g.setColour (Palette::text);
            g.setFont (uiFont (13.0f));
            g.drawText ("Nota:", noteArea.withX (14).withWidth (136), Justification::centredRight);
            g.drawText ("Correzione:", meter.toNearestInt().withX (14).withWidth (136).withSizeKeepingCentre (136, 18), Justification::centredRight);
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
            g.setColour (Colours::black); g.fillRect (meter);
            g.setColour (Colour (0xff3a3a3a)); g.drawRect (meter, 1.0f);
            g.setColour (Palette::textDim); g.drawVerticalLine ((int) meter.getCentreX(), meter.getY(), meter.getBottom());
            const float c = jlimit (-100.0f, 100.0f, cents);
            const float x0 = meter.getCentreX(), x1 = meter.getCentreX() + c / 100.0f * meter.getWidth() * 0.5f;
            g.setColour (Palette::accent);
            g.fillRect (Rectangle<float> (jmin (x0, x1), meter.getY() + 2.0f, jmax (2.0f, std::abs (x1 - x0)), meter.getHeight() - 4.0f));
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
            if (act != lastAct || heard != lastHeard) { lastAct = act; lastHeard = heard; repaint (notesArea.expanded (2)); }
        }
        void mouseDown (const MouseEvent& e) override
        {
            for (int k = 0; k < 12; ++k)
                if (noteCell (k).contains (e.getPosition())) { toggleNote (k); return; }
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
        Rectangle<int> noteCell (int k) const { return notesArea.withWidth (32).translated (k * 34, 0); }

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
        int lastAct = -1, lastHeard = -2;
        Rectangle<float> meter;
        float lastA = std::numeric_limits<float>::quiet_NaN(), lastC = lastA, lastT = lastA;
        int lastLat = -1;
    };

    class VoiceRestoreEditor : public EditorBase, public TooltipClient
    {
    public:
        explicit VoiceRestoreEditor (VoiceRestore& v) : EditorBase (v, 660, 560), p (v)
        {
            algoBox = &combo (*v.algo);
            algoBox->setTooltip (tipAlgo);
            rows = { &knob (*v.mix, "Mix"), &knob (*v.mixLow, "Mix bassi"), &knob (*v.mixMid, "Mix medi"),
                     &knob (*v.mixHigh, "Mix alti"), &knob (*v.xLow, "Incrocio bassi/medi"), &knob (*v.xHigh, "Incrocio medi/alti"),
                     &knob (*v.inGain, "In"), &knob (*v.outGain, "Out") };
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
            auto r = body().reduced (14);
            r.removeFromBottom (18);
            graph = r.removeFromTop (230);
            r.removeFromTop (4);
            info = r.removeFromTop (34);
            // come nei restauratori da studio: algoritmo a sinistra, Mix grande al centro, guadagni a destra
            auto row1 = r.removeFromTop (130);
            auto left = row1.removeFromLeft (190).withSizeKeepingCentre (180, 56);
            algoLab = left.removeFromTop (22);
            algoBox->setBounds (left.withHeight (28));
            auto right = row1.removeFromRight (190);
            placeKnobs ({ rows[6], rows[7] }, right.withSizeKeepingCentre (right.getWidth(), 100), 90);
            placeKnob (*rows[0], row1.withSizeKeepingCentre (130, 130));
            r.removeFromTop (6);
            placeKnobs ({ rows[1], rows[2], rows[3], rows[4], rows[5] }, r.removeFromTop (100), 120);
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
            Path in, out;
            in.startNewSubPath (gr.getX(), gr.getBottom());
            for (int b = 0; b < VoiceRestore::numBands; ++b)
            {
                const float x0 = xOf (VoiceRestore::bandHz[b]);
                in.lineTo (x0, yOf (p.specIn[(size_t) b].load()));
                if (b == 0) out.startNewSubPath (x0, yOf (p.specOut[(size_t) b].load()));
                else out.lineTo (x0, yOf (p.specOut[(size_t) b].load()));
            }
            in.lineTo (xOf (VoiceRestore::bandHz[VoiceRestore::numBands - 1]), gr.getBottom());
            in.closeSubPath();
            g.setGradientFill (ColourGradient (Colour (0x55ffffff), 0, gr.getY(), Colour (0x14ffffff), 0, gr.getBottom(), false));
            g.fillPath (in);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (gr.reduced (1.0f).toNearestInt());
                PluginLook::glowCurve (g, out, 2.2f);
            }
            g.setColour (Palette::textDim);
            g.setFont (uiFont (11.0f));
            g.drawText ("grigio = originale, arancio = restaurata", gr.reduced (8, 4), Justification::bottomRight);
        }
        void repaintChanged() override { repaint (graph); repaint (info); }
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
