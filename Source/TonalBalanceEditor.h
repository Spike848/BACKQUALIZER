#pragma once
// Interfaccia di "Equilibrio tonale" (TonalBalance.h). Da includere dopo BuiltinEffectsEditors.h (usa PanelEditor,
// PluginLook e Palette come gli altri effetti integrati) e dopo TonalBalance.h.
// Il grafico e' il comando principale: si trascinano le quattro zone, i bordi della zona d'azione e il limite della
// correzione. I comandi di tutti i giorni stanno a destra, quelli esperti in una sezione che si apre sotto.

namespace AuditionFx
{
    //==============================================================================
    class TonalBalanceEditor : public PanelEditor
    {
    public:
        explicit TonalBalanceEditor (TonalBalance& t) : PanelEditor (t, 1104, 720), p (t)
        {
            // ---- comandi di tutti i giorni
            amount = &knob (*t.amount, juce::String (u8"Intensit\u00e0"));
            makeBig (*amount);
            maxDb = &knob (*t.maxDb, "Correzione max"); mix = &knob (*t.mix, "Mix"); out = &knob (*t.outGain, "Uscita");
            autoVol = &toggle (*t.autoVol, "Volume uguale");
            pause = &toggle (*t.pause, "Quiete nelle pause");
            delta = &toggle (*t.delta, "Ascolta la differenza");
            for (auto* b : { autoVol, pause, delta }) b->getProperties().set ("bq.left", true);
            amount->setTooltip (juce::String (u8"Quanto l'effetto corregge il suono da solo: 0 = niente, 5 = normale, 7 = massimo. \u00c8 il comando principale."));
            maxDb->setTooltip (juce::String (u8"La correzione non supera mai questi dB, n\u00e9 in su n\u00e9 in gi\u00f9. 12 = nessun limite. Quando c'\u00e8 un limite si pu\u00f2 trascinare anche la sua linea sul grafico."));
            mix->setTooltip (juce::String (u8"Quanto suono corretto si sente rispetto all'originale: 100% = solo corretto. Il ritardo \u00e8 uguale per i due."));
            out->setTooltip ("Volume dopo l'effetto (0 dB = invariato).");
            autoVol->setTooltip (juce::String (u8"Tiene il volume percepito uguale a quello in ingresso: cos\u00ec accendendo e spegnendo l'effetto confronti il timbro, non il volume."));
            pause->setTooltip (juce::String (u8"Quando la voce si ferma l'effetto smette di alzare, cos\u00ec il rumore di fondo non sale. All'avvio la correzione entra piano."));
            delta->setTooltip ("Fa sentire solo quello che l'effetto aggiunge o toglie. Serve per controllare: spegnilo quando hai finito. Riaprendo il progetto parte sempre spento.");

            // ---- obiettivo
            goal.setTitle ("Obiettivo");
            goal.setTooltip (juce::String (u8"Che suono vuoi: porta le zone del grafico su un buon punto di partenza, poi puoi ritoccarle. Intensit\u00e0, mix e volume non cambiano."));
            for (int i = 0; i < (int) goals().size(); ++i)
            {
                if (i == 1) goal.addSectionHeading ("Voce");
                if (i == 5) goal.addSectionHeading ("Musica");
                goal.addItem (goals()[(size_t) i].name, i + 1);
            }
            goal.onChange = [this] { if (const int i = goal.getSelectedId(); i > 0) applyGoal (goals()[(size_t) i - 1]); };
            addAndMakeVisible (goal);

            // ---- comandi esperti: righe basse, meno in vista
            for (int b = 0; b < 4; ++b)
            {
                level[b] = &row (*t.level[b], "Livello", String (bandName (b)) + " - livello");
                freq[b] = &row (*t.freq[b], "Frequenza", String (bandName (b)) + " - frequenza");
                bandBtn[b] = &toggle (*t.bandOn[b], bandName (b));
                bandBtn[b]->setTitle (String (bandName (b)) + " attiva");   // per i lettori di schermo
                bandBtn[b]->getProperties().set ("bq.left", true);
                bandBtn[b]->setTooltip ("Accende il ritocco di questa zona. Da spenta, Livello e Frequenza non contano.");
                level[b]->setTooltip (juce::String (u8"Pi\u00f9 o meno presenza in questa zona, in dB indicativi con intensit\u00e0 5. Come trascinare il punto sul grafico in su o in gi\u00f9."));
                freq[b]->setTooltip ("Centro della zona. Come trascinare il punto sul grafico a destra o a sinistra.");
                showAs (*level[b], "dB", [] (double v) { return PanelEditor::dbText ((float) (v * TonalBalanceDsp::levelDb), true); }, [] (double v) { return v / TonalBalanceDsp::levelDb; });
            }
            attack = &row (*t.attack, "Attacco"); release = &row (*t.release, "Rilascio"); trim = &row (*t.trim, "Volume", "Volume effetto");
            cutLo = &row (*t.cutLo, "Sotto", "Taglia sotto"); cutHi = &row (*t.cutHi, "Sopra", "Taglia sopra");
            limLo = &row (*t.limLo, "Da", "Agisce da"); limHi = &row (*t.limHi, "Fino a", "Agisce fino a");
            link = &row (*t.link, "Legame", "Legame tra i canali"); focus = &row (*t.focus, juce::String (u8"Priorit\u00e0"));
            showTime (*attack, TonalBalanceData::tauAttack); showTime (*release, TonalBalanceData::tauRelease);
            flip = &toggle (*t.limFlip, "Inverti la zona");
            flip->getProperties().set ("bq.left", true);
            stereo = &combo (*t.stereo);
            attack->setTooltip (juce::String (u8"In quanto tempo la correzione segue un suono che cresce. Breve = pi\u00f9 pronta, lungo = pi\u00f9 naturale."));
            release->setTooltip ("In quanto tempo la correzione torna indietro quando il suono cala.");
            trim->setTooltip ("Volume del solo suono corretto, prima del mix.");
            cutLo->setTooltip ("Toglie tutto sotto questa frequenza, dopo l'effetto (18 dB per ottava). 20 Hz = spento.");
            cutHi->setTooltip ("Toglie tutto sopra questa frequenza, dopo l'effetto (18 dB per ottava). 20 kHz = spento.");
            limLo->setTooltip ("L'effetto corregge solo sopra questa frequenza (20 Hz = nessun limite). Come trascinare il bordo sinistro del grafico.");
            limHi->setTooltip ("L'effetto corregge solo sotto questa frequenza (20 kHz = nessun limite). Come trascinare il bordo destro del grafico.");
            flip->setTooltip ("L'effetto corregge fuori dalla zona invece che dentro.");
            stereo->setTooltip ("Collegato: la stessa correzione a sinistra e a destra. Separati: una correzione per il centro e una per i lati (M/S), oppure una per canale (L/R). Usa circa il doppio della CPU.");
            link->setTooltip ("Con i canali separati: quanto ognuno tiene conto anche dell'altro (100% = la stessa analisi per i due).");
            focus->setTooltip (juce::String (u8"Con i canali separati: sotto lo zero l'effetto \u00e8 pi\u00f9 leggero sul secondo canale (lati o destro), sopra lo zero sul primo (centro o sinistro)."));
            expertBtn.onClick = [this] { p.expertOpen = ! p.expertOpen; resized(); repaint(); };
            addAndMakeVisible (expertBtn);

            // ---- grafico
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { paintUnder (g, r, xOf); };
            displayOverlayTop = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf) { paintOver (g, r, xOf); };
            displayMouse = [this] (int type, const MouseEvent& e, Rectangle<float> r, const std::function<float (float)>& hzOf, const MouseWheelDetails* w) { graphMouse (type, e, r, hzOf, w); };
            graphKeys = curveKeys (1);
            graphTicks.clear();   // la scala a destra e' quella della correzione
            for (int db : { 10, 5, 0, -5, -10 }) graphTicks.push_back ({ 0.5f - 0.42f * (float) db / rangeDb, db });
            setPointerScale (rangeDb * 0.5f / 0.42f, -rangeDb * 0.5f / 0.42f);
            refresh();
            resized();
        }

        void refresh() override
        {
            const bool split = p.stereo->getIndex() != 0;
            if (const int n = jlimit (1, 2, p.engine.curvePaths.load (std::memory_order_relaxed)); (int) graphKeys.size() != n + 3) graphKeys = curveKeys (n);
            link->setEnabled (split); focus->setEnabled (split);
            for (int b = 0; b < 4; ++b) { const bool on = p.bandOn[b]->get(); level[b]->setEnabled (on); freq[b]->setEnabled (on); }
            for (auto* s : { link, focus, level[0], level[1], level[2], level[3], freq[0], freq[1], freq[2], freq[3] })
                if (auto* l = findLabelFor (s)) l->setAlpha (s->isEnabled() ? 1.0f : 0.45f);
            flip->setEnabled (loOn() || hiOn());
            // il nome dell'obiettivo segue i comandi: ritoccata una zona diventa "Personalizzato"
            const int is = matchingGoal();
            if (is != shownGoal) { shownGoal = is; if (is >= 0) goal.setSelectedId (is + 1, dontSendNotification); else goal.setText ("Personalizzato", dontSendNotification); repaint (goalNote); }
        }

        void resized() override
        {
            beginPanels();
            const bool open = p.expertOpen;
            auto r = content();
            auto top = r.removeFromTop (34);
            goalCap = top.removeFromLeft (78);
            goal.setBounds (top.removeFromLeft (230).reduced (0, 1));
            goalNote = top.withTrimmedLeft (16);
            r.removeFromTop (10);

            for (auto* c : expert()) c->setVisible (open);
            for (auto* s : rows) if (auto* l = findLabelFor (s)) l->setVisible (open);
            if (open)
            {
                auto low = r.removeFromBottom (titleH + 3 * rowH + 10);
                r.removeFromBottom (10);
                auto high = r.removeFromBottom (40 + 2 * rowH + 8);
                r.removeFromBottom (10);
                for (int b = 0; b < 4; ++b)
                {
                    const auto box = quarter (high, b);
                    auto in = panel (box).withTop (box.getY() + 5).withBottom (box.getBottom() - 6);
                    bandBtn[b]->setBounds (in.removeFromTop (32).translated (-3, 0));
                    in.removeFromTop (2);
                    place (*level[b], in); place (*freq[b], in);
                }
                auto a = panel (quarter (low, 0), juce::String (u8"Velocit\u00e0 e volume"));
                place (*attack, a); place (*release, a); place (*trim, a);
                a = panel (quarter (low, 1), "Tagli in uscita");
                place (*cutLo, a); place (*cutHi, a);
                a = panel (quarter (low, 2), "Zona d'azione");
                place (*limLo, a); place (*limHi, a);
                flip->setBounds (a.removeFromTop (rowH).translated (-3, 0));
                a = panel (quarter (low, 3), "Stereo");
                stereo->setBounds (a.removeFromTop (rowH).reduced (0, 1));
                place (*link, a); place (*focus, a);
            }

            // misure e pulsante della sezione esperta: sempre insieme
            auto strip = r.removeFromBottom (meterH + 4);
            r.removeFromBottom (10);
            expertBtn.setButtonText (open ? "Nascondi i comandi esperti" : "Mostra i comandi esperti");
            expertBtn.setTooltip (open ? juce::String ("Chiude la sezione e lascia tutto lo spazio al grafico. I valori restano.")
                                       : juce::String (u8"Apre le regolazioni fini: zone una per una, velocit\u00e0, tagli, zona d'azione, stereo."));
            expertBtn.setBounds (strip.removeFromRight (slabW).withSizeKeepingCentre (slabW - 40, 32));
            strip.removeFromRight (gap);
            strip.reduce (pad, 2);
            const int mw = (strip.getWidth() - 2 * 28) / 3;
            meterUp = strip.removeFromLeft (mw); strip.removeFromLeft (28);
            meterDown = strip.removeFromLeft (mw); strip.removeFromLeft (28);
            meterVol = strip;

            auto side = panel (r.removeFromRight (slabW), {}, Weight::primary);
            r.removeFromRight (gap);
            showGraph (r);
            if (open)
            {
                // compatta: intensita' a sinistra, interruttori accanto
                fillRow ({ maxDb, mix, out }, side.removeFromBottom (cellH (84)));
                seat (*amount, side.removeFromLeft (118).withTrimmedBottom (20), 100);
                side.removeFromLeft (8);
                auto sw = side.withSizeKeepingCentre (side.getWidth(), jmin (side.getHeight(), 96));
                for (auto* b : { autoVol, pause, delta }) b->setBounds (sw.removeFromTop (32));
            }
            else
            {
                auto sw = side.removeFromBottom (3 * 38);
                for (auto* b : { autoVol, pause, delta }) b->setBounds (sw.removeFromTop (38).reduced (0, 3));
                side.removeFromBottom (18);
                fillRow ({ maxDb, mix, out }, side.removeFromBottom (cellH (94)));
                side.removeFromBottom (10);
                seat (*amount, side.withSizeKeepingCentre (side.getWidth(), jmin (side.getHeight(), 200)), 156);
            }
        }

        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            if (g.clipRegionIntersects (goalCap))
            {
                g.setColour (Palette::text); g.setFont (EditorArt::titleFont());
                g.drawText ("Obiettivo", goalCap, Justification::centredLeft);
            }
            note (g, goalNote, shownGoal < 0 ? juce::String (u8"Hai regolato tu: scegli un obiettivo per ripartire da un suono gi\u00e0 pronto.") : goals()[(size_t) shownGoal].note, 1, Justification::centredLeft);
            note (g, goalNote, "Trascina i punti, doppio clic per azzerare", 1, Justification::centredRight);
            // correzione piu' forte in questo momento (0..12 dB) e volume restituito (-6..+6 dB)
            const float up = jlimit (0.0f, 12.0f, p.meterA.load()), dn = jlimit (0.0f, 12.0f, -p.meterB.load()), vol = p.engine.volumeDb.load();
            paintMeter (g, meterUp, "Spinta massima", dbText (up, true), 0.0f, glide (barOf (meterUp), up / 12.0f));
            paintMeter (g, meterDown, "Taglio massimo", dbText (-dn), 0.0f, glide (barOf (meterDown), dn / 12.0f));
            const float at = glide (barOf (meterVol), jlimit (0.0f, 1.0f, 0.5f + vol / 12.0f));
            paintMeter (g, meterVol, "Volume compensato", dbText (vol, true), jmin (0.5f, at), jmax (0.5f, at));
        }

        void repaintChanged() override
        {
            const float now[3] = { p.meterA.load(), p.meterB.load(), p.engine.volumeDb.load() };
            const Rectangle<int> where[3] = { meterUp, meterDown, meterVol };
            for (int i = 0; i < 3; ++i)
                if (const float v = std::round (now[i] * 10.0f); v != last[i]) { last[i] = v; repaint (meterArea (where[i])); }
        }

        // per le prove (InteractionTest.h)
        TextButton& expertButton() { return expertBtn; }
        ComboBox& goalBox() { return goal; }
        /** Posizione di una maniglia nella zona del disegno r: 0..3 zone, 4 e 5 bordi, 6 limite della correzione. */
        Point<float> handleAt (int i, Rectangle<float> r) const
        {
            auto xOf = [this, r] (float hz) { return r.getX() + r.getWidth() * std::log (hz / spectrum.lo) / std::log (spectrum.hi / spectrum.lo); };
            if (i < 4) return nodeAt (i, r, xOf);
            if (i == 6) return { r.getX() + r.getWidth() * 0.06f, yOfDb (r, p.maxDb->get()) };
            return { edgeX (i == 5, r, xOf), gripY (r) };
        }

    private:
        //------------------------------------------------------------------------------ obiettivi
        struct Goal { juce::String name, note; float attack, release, lo, hi, level[4], freq[4]; };   // livello in dB indicativi
        static const std::vector<Goal>& goals()
        {
            static const std::vector<Goal> list
            {
                { "Universale", juce::String (u8"Un equilibrio medio, adatto a qualsiasi suono."), 5, 3, 20, 20000, { 0, 0, 0, 0 }, { 100, 350, 3500, 6300 } },
                { "Voce naturale", juce::String (u8"Corregge con calma e lascia stare il rimbombo sotto gli 80 Hz."), 7, 5, 80, 20000, { 0, 0, 0, 0 }, { 100, 350, 3500, 6300 } },
                { "Voce chiara", juce::String (u8"Meno impasto, parole pi\u00f9 avanti."), 6, 4, 90, 20000, { 0, -2.7f, 1.6f, 0.5f }, { 100, 300, 3500, 9000 } },
                { "Voce calda", juce::String (u8"Pi\u00f9 corpo, presenza addolcita."), 6, 4, 70, 20000, { 2.2f, 1.6f, -2.2f, -1.6f }, { 140, 350, 3000, 8000 } },
                { "Voce meno aspra", juce::String (u8"Ammorbidisce le \u201cs\u201d e i suoni taglienti."), 3, 3, 80, 20000, { 0, 0, -3.3f, -3.8f }, { 100, 350, 3600, 7000 } },
                { "Mix bilanciato", juce::String (u8"Come Universale, ma lento: rispetta la dinamica di un brano finito."), 8, 7, 20, 20000, { 0, 0, 0, 0 }, { 100, 350, 3500, 6300 } },
                { "Mix caldo", juce::String (u8"Pi\u00f9 corpo in basso, alti pi\u00f9 morbidi."), 8, 7, 20, 20000, { 2.2f, 1.6f, -1.6f, -2.7f }, { 90, 300, 3500, 9000 } },
                { "Mix brillante", juce::String (u8"Pi\u00f9 aria e dettaglio, meno impasto."), 8, 7, 20, 20000, { 0, -1.6f, 0.5f, 2.7f }, { 100, 350, 4000, 11000 } },
                { "Bassi potenti", juce::String (u8"Pi\u00f9 spinta sotto i 100 Hz senza gonfiare i medi."), 8, 7, 20, 20000, { 4.4f, -1.6f, 0, 0 }, { 60, 300, 3500, 6300 } },
            };
            return list;
        }
        /** Tutti i parametri toccati da un obiettivo, con il valore. */
        template <typename Fn> void eachOf (const Goal& q, Fn&& fn) const
        {
            for (int b = 0; b < 4; ++b)
            {
                fn (*p.bandOn[b], 1.0f);
                fn (*p.level[b], std::round (q.level[b] / (float) TonalBalanceDsp::levelDb * 10.0f) * 0.1f);
                fn (*p.freq[b], q.freq[b]);
            }
            fn (*p.attack, q.attack); fn (*p.release, q.release);
            fn (*p.limLo, q.lo); fn (*p.limHi, q.hi); fn (*p.limFlip, 0.0f);
        }
        static bool sameAs (RangedAudioParameter& prm, float v) { return std::abs (static_cast<AudioProcessorParameter&> (prm).getValue() - prm.convertTo0to1 (v)) < 1.0e-3f; }
        void applyGoal (const Goal& q)
        {
            eachOf (q, [] (RangedAudioParameter& prm, float v)
            {
                if (sameAs (prm, v)) return;
                prm.beginChangeGesture(); EffectBase::setReal (prm, v); prm.endChangeGesture();
            });
        }
        int matchingGoal() const
        {
            for (int i = 0; i < (int) goals().size(); ++i)
            {
                bool ok = true;
                eachOf (goals()[(size_t) i], [&ok] (RangedAudioParameter& prm, float v) { ok = ok && sameAs (prm, v); });
                if (ok) return i;
            }
            return -1;
        }

        //------------------------------------------------------------------------------ righe della sezione esperta
        Slider& row (AudioParameterFloat& prm, const String& label, const String& spoken = {})
        {
            auto& s = knob (prm, label, false);
            s.setTextBoxStyle (Slider::TextBoxRight, false, 66, 22);
            if (spoken.isNotEmpty()) s.setTitle (spoken);
            if (auto* l = findLabelFor (&s)) { l->setJustificationType (Justification::centredLeft); l->setBorderSize ({ 0, 0, 0, 0 }); }
            rows.push_back (&s);
            return s;
        }
        void place (Slider& s, Rectangle<int>& r) { placeRow (s, r.removeFromTop (rowH), 66); s.setBounds (s.getBounds().expanded (6, 0)); }
        static void showAs (Slider& s, const String& unit, std::function<String (double)> text, std::function<double (double)> back)
        {
            if (auto* v = dynamic_cast<ValueSlider*> (&s)) v->showAs (unit, std::move (text), std::move (back));
        }
        /** Attacco e rilascio in ms veri (costante di tempo misurata: un blocco del modello dura 64 campioni a 48 kHz). */
        static void showTime (Slider& s, const double* table)
        {
            auto ms = [table] (double v) { return TonalBalanceDsp::tauFromKnob (v, table) * 64.0 / 48.0; };
            showAs (s, "ms", [ms] (double v) { return String (roundToInt (ms (v))) + " ms"; }, [ms] (double want)
            {
                double lo = 0.0, hi = 10.0;
                for (int i = 0; i < 40; ++i) { const double m = 0.5 * (lo + hi); (ms (m) < want ? lo : hi) = m; }
                return 0.5 * (lo + hi);
            });
        }
        std::vector<Component*> expert()
        {
            std::vector<Component*> v { flip, stereo };
            for (auto* s : rows) v.push_back (s);
            for (auto* b : bandBtn) v.push_back (b);
            return v;
        }
        Rectangle<int> quarter (Rectangle<int> r, int i) const
        {
            const int a = r.getX() + (r.getWidth() + gap) * i / 4, b = r.getX() + (r.getWidth() + gap) * (i + 1) / 4 - gap;
            return r.withX (a).withWidth (b - a);
        }

        //------------------------------------------------------------------------------ grafico
        static const char* bandName (int b) { static const char* n[4] = { "Bassi", "Medio-bassi", "Medio-alti", "Alti" }; return n[b]; }
        static std::vector<GraphFace::Key> curveKeys (int n)
        {
            std::vector<GraphFace::Key> k { { Palette::accent, "Obiettivo" }, { Colours::white, n == 2 ? "Correzione M o L" : "Correzione" } };
            if (n == 2) k.push_back ({ Colour (secondCurve), "Correzione S o R" });
            k.push_back ({ EditorArt::inputKey(), "Ingresso" }); k.push_back ({ Palette::measure, "Uscita" });
            return k;
        }
        static constexpr uint32 secondCurve = 0xffffb8e6;
        static constexpr float rangeDb = 12.0f;   // scala verticale: +-12 dB
        static float yOfDb (Rectangle<float> r, float db) { return r.getCentreY() - jlimit (-1.15f, 1.15f, db / rangeDb) * r.getHeight() * 0.42f; }
        static float dbOfY (Rectangle<float> r, float y) { return (r.getCentreY() - y) / (r.getHeight() * 0.42f) * rangeDb; }
        bool loOn() const { return TonalBalanceDsp::Engine::loCutOn (p.limLo->get()); }
        bool hiOn() const { return TonalBalanceDsp::Engine::hiCutOn (p.limHi->get()); }
        bool capOn() const { return p.maxDb->get() < (float) TonalBalanceDsp::maxDbOff - 0.01f; }
        using XOf = std::function<float (float)>;
        Point<float> nodeAt (int b, Rectangle<float> r, const XOf& xOf) const
        {
            const float db = p.bandOn[b]->get() ? p.level[b]->get() * (float) TonalBalanceDsp::levelDb : 0.0f;
            return { jlimit (r.getX(), r.getRight(), xOf (p.freq[b]->get())), yOfDb (r, db) };
        }
        /** Bordo della zona d'azione; da spento aspetta sul margine del grafico, pronto da tirare dentro. */
        float edgeX (bool high, Rectangle<float> r, const XOf& xOf) const
        {
            return jlimit (r.getX() + 5.0f, r.getRight() - 5.0f, high ? (hiOn() ? xOf (p.limHi->get()) : r.getRight()) : xOf (p.limLo->get()));
        }
        static float gripY (Rectangle<float> r) { return r.getBottom() - jmin (44.0f, r.getHeight() * 0.2f); }
        static String hzText (float hz) { return hz >= 1000.0f ? String (hz / 1000.0f, 1) + " kHz" : String (roundToInt (hz)) + " Hz"; }

        /** Forma richiesta dalle quattro zone (dB): campane larghe un'ottava, le due esterne restano piane verso i bordi. */
        float goalDb (float hz) const
        {
            float db = 0.0f;
            for (int b = 0; b < 4; ++b)
            {
                if (! p.bandOn[b]->get()) continue;
                float d = std::log2 (hz / p.freq[b]->get());
                if (b == 0) d = jmax (0.0f, d);
                if (b == 3) d = jmin (0.0f, d);
                db += p.level[b]->get() * (float) TonalBalanceDsp::levelDb * std::exp (-0.5f * d * d);
            }
            return db;
        }

        /** Sotto lo spettro: risposta dei tagli in uscita (3 poli identici ciascuno), sulla stessa scala della correzione. */
        void paintUnder (Graphics& g, Rectangle<float> r, const XOf& xOf)
        {
            using Eng = TonalBalanceDsp::Engine;
            const float cl = p.cutLo->get(), ch = p.cutHi->get();
            if (! Eng::loCutOn (cl) && ! Eng::hiCutOn (ch)) return;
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
                // esce dal fondo del grafico, non corre sul bordo
                const Point<float> q (xOf ((float) f), jmin (r.getBottom() + 40.0f, r.getCentreY() - (float) (20.0 * std::log10 (jmax (1.0e-6, mag))) / rangeDb * r.getHeight() * 0.42f));
                if (i == 0) path.startNewSubPath (q); else path.lineTo (q);
            }
            g.setColour (Palette::accent.withAlpha (0.5f));
            g.strokePath (path, PathStrokeType (1.4f));
        }

        void paintOver (Graphics& g, Rectangle<float> r, const XOf& xOf)
        {
            const float y0 = yOfDb (r, 0.0f);
            paintGoal (g, r, xOf, y0);
            // dove l'effetto non agisce: velo scuro
            const bool lo = loOn(), hi = hiOn();
            const float x0 = lo ? xOf (p.limLo->get()) : r.getX(), x1 = hi ? xOf (p.limHi->get()) : r.getRight();
            if (lo || hi)
            {
                g.setColour (Colour (0x960b0912));
                if (! p.limFlip->get())
                {
                    if (lo) g.fillRect (r.withRight (x0));
                    if (hi) g.fillRect (r.withLeft (x1));
                }
                else g.fillRect (r.withLeft (x0).withRight (jmax (x0, x1)));
            }
            // limite della correzione: due linee sottili, si trascinano
            if (capOn())
                for (float s : { 1.0f, -1.0f })
                {
                    const bool hot = hover == 6 || drag == 6;
                    g.setColour (Palette::accent.withAlpha (hot ? 0.95f : 0.5f));
                    g.fillRect (Rectangle<float> (r.getX(), yOfDb (r, s * p.maxDb->get()) - 0.6f, r.getWidth(), hot ? 1.8f : 1.2f));
                }
            paintCurves (g, r, xOf, y0);
            for (int i : { 0, 1 }) paintEdge (g, r, i == 1, xOf);
            paintNodes (g, r, xOf);
            if (p.delta->get())
            {
                const juce::String t ("Stai ascoltando solo la differenza");
                const Font f (EditorArt::titleFont (14.0f));
                const auto box = Rectangle<float> (GlyphArrangement::getStringWidth (f, t) + 28.0f, 26.0f).withCentre ({ r.getCentreX(), r.getY() + 20.0f });
                g.setColour (Palette::accent); g.fillRoundedRectangle (box, 13.0f);
                g.setColour (Colour (PluginLook::inkOnLit)); g.setFont (f);
                g.drawText (t, box, Justification::centred, false);
            }
        }

        void paintGoal (Graphics& g, Rectangle<float> r, const XOf& xOf, float y0) const
        {
            Path line;
            for (int i = 0; i <= 120; ++i)
            {
                const float hz = 20.0f * std::pow (1100.0f, (float) i / 120.0f), x = xOf (hz), y = yOfDb (r, goalDb (hz));
                if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
            }
            Path area (line);
            area.lineTo (r.getRight(), y0); area.lineTo (r.getX(), y0); area.closeSubPath();
            g.setColour (Palette::accent.withAlpha (0.10f)); g.fillPath (area);
            g.setColour (Palette::accent.withAlpha (0.75f)); g.strokePath (line, PathStrokeType (1.5f));
        }

        void paintCurves (Graphics& g, Rectangle<float> r, const XOf& xOf, float y0) const
        {
            const auto& eng = p.engine;
            const auto& f = eng.gridFreqs();
            for (int k = jlimit (1, 2, eng.curvePaths.load (std::memory_order_relaxed)) - 1; k >= 0; --k)
            {
                Path line;
                float most = 0.0f;
                for (int i = 0; i < TonalBalanceDsp::numBands; ++i)
                {
                    const float v = eng.curve[k][(size_t) i].load (std::memory_order_relaxed);
                    most = jmax (most, std::abs (v));
                    const Point<float> q (xOf ((float) f[(size_t) i]), yOfDb (r, v));
                    if (i == 0) line.startNewSubPath (q); else line.lineTo (q);
                }
                if (most < 0.02f) continue;   // ferma a zero: resta solo l'obiettivo
                Path area (line);
                area.lineTo (xOf ((float) f[TonalBalanceDsp::numBands - 1]), y0); area.lineTo (xOf ((float) f[0]), y0); area.closeSubPath();
                const auto col = k == 0 ? Colours::white : Colour (secondCurve);
                g.setColour (col.withAlpha (0.09f)); g.fillPath (area);
                g.setColour (col.withAlpha (0.55f + 0.4f * jmin (1.0f, glow() * 2.0f)));
                g.strokePath (line, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }

        void paintEdge (Graphics& g, Rectangle<float> r, bool high, const XOf& xOf) const
        {
            const int id = high ? 5 : 4;
            const bool on = high ? hiOn() : loOn(), hot = hover == id || drag == id;
            const float x = edgeX (high, r, xOf);
            if (on || hot) { g.setColour ((hot ? Colours::white : Palette::accentLight).withAlpha (hot ? 0.9f : 0.75f)); g.fillRect (x - 0.75f, r.getY(), 1.5f, r.getHeight()); }
            const auto grip = Rectangle<float> (8.0f, 30.0f).withCentre ({ x, gripY (r) });
            g.setColour (hot ? Colours::white : on ? Palette::accent : Palette::accent.withAlpha (0.55f)); g.fillRoundedRectangle (grip, 4.0f);
            g.setColour (Colour (0xaa1a0d04)); g.fillRoundedRectangle (grip.withSizeKeepingCentre (2.0f, 14.0f), 1.0f);
            if (hot) tag (g, r, { x + (high ? -90.0f : 90.0f), grip.getCentreY() - 12.0f }, on ? (high ? "Agisce fino a" : "Agisce da") : "Agisce ovunque", on ? hzText (high ? p.limHi->get() : p.limLo->get()) : String());
        }

        void paintNodes (Graphics& g, Rectangle<float> r, const XOf& xOf) const
        {
            const Font f (uiFont (12.5f));
            for (int b = 0; b < 4; ++b)
            {
                const auto c = nodeAt (b, r, xOf);
                const bool on = p.bandOn[b]->get(), hot = hover == b || drag == b;
                auto ball = [&c] (float d) { return Rectangle<float> (d, d).withCentre (c); };
                if (on)
                {
                    // due zone vicine si sommano: un filo unisce il punto alla forma che ne risulta
                    if (const float yl = yOfDb (r, goalDb (p.freq[b]->get())); std::abs (yl - c.y) > 12.0f)
                        { g.setColour (Palette::accent.withAlpha (0.4f)); g.fillRect (Rectangle<float>::leftTopRightBottom (c.x - 0.6f, jmin (yl, c.y), c.x + 0.6f, jmax (yl, c.y))); }
                    g.setColour (Palette::accent.withAlpha (hot ? 0.45f : 0.16f + 0.2f * glow())); g.fillEllipse (ball (hot ? 34.0f : 26.0f));
                    g.setColour (Palette::accent); g.fillEllipse (ball (hot ? 18.0f : 16.0f));
                    g.setColour (Colour (0xfffff3e6)); g.fillEllipse (ball (hot ? 10.0f : 8.0f));
                }
                else
                {
                    g.setColour (Colour (0xff17131f)); g.fillEllipse (ball (12.0f));
                    g.setColour ((hot ? Palette::text : Palette::textDim).withAlpha (0.85f)); g.drawEllipse (ball (12.0f), 1.4f);
                }
                if (hot) continue;
                // nome dalla parte opposta allo zero; due zone vicine: una sopra e una sotto
                const float w = GlyphArrangement::getStringWidth (f, bandName (b)) + 10.0f;
                bool above = c.y <= r.getCentreY() + 0.5f;
                if (b > 0)
                    if (const auto q = nodeAt (b - 1, r, xOf); std::abs (q.x - c.x) < 74.0f && std::abs (q.y - c.y) < 30.0f) above = ! (q.y <= r.getCentreY() + 0.5f);
                const auto box = Rectangle<float> (w, 17.0f).withCentre ({ jlimit (r.getX() + w * 0.5f + 14.0f, r.getRight() - w * 0.5f - 14.0f, c.x), c.y + (above ? -23.0f : 23.0f) });
                g.setColour (Colour (0xb00f0c17)); g.fillRoundedRectangle (box, 5.0f);
                g.setColour (on ? Palette::accentLight : Palette::textDim); g.setFont (f);
                g.drawText (bandName (b), box, Justification::centred, false);
            }
            for (int b = 0; b < 4; ++b)
                if (hover == b || drag == b)
                {
                    const auto c = nodeAt (b, r, xOf);
                    tag (g, r, { c.x, c.y + 20.0f }, bandName (b), p.bandOn[b]->get() ? hzText (p.freq[b]->get()) + "  " + dbText (p.level[b]->get() * (float) TonalBalanceDsp::levelDb, true) : String ("spenta"));
                }
            if (hover == 6 || drag == 6) tag (g, r, { r.getCentreX(), yOfDb (r, p.maxDb->get()) + 6.0f }, "Correzione massima", dbText (p.maxDb->get()));
        }

        /** Targhetta con nome e valori; sotto al punto, perche' sopra c'e' quella del puntatore. */
        static void tag (Graphics& g, Rectangle<float> r, Point<float> topCentre, const String& name, const String& value)
        {
            const Font a (uiFont (13.0f)), b (numberFont (13.5f, true));
            const float wa = GlyphArrangement::getStringWidth (a, name), wb = value.isEmpty() ? 0.0f : GlyphArrangement::getStringWidth (b, value) + 10.0f, w = wa + wb + 22.0f;
            const auto box = Rectangle<float> (jlimit (r.getX() + 4.0f, jmax (r.getX() + 4.0f, r.getRight() - 4.0f - w), topCentre.x - w * 0.5f), jmin (topCentre.y, r.getBottom() - 28.0f), w, 24.0f);
            g.setColour (Colour (0xf0140f1c)); g.fillRoundedRectangle (box, 7.0f);
            g.setColour (Palette::accent.withAlpha (0.8f)); g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
            g.setColour (Palette::text); g.setFont (a);
            g.drawText (name, box.withTrimmedLeft (11.0f), Justification::centredLeft, false);
            g.setColour (Palette::accentLight); g.setFont (b);
            g.drawText (value, box.withTrimmedRight (11.0f), Justification::centredRight, false);
        }

        //------------------------------------------------------------------------------ mouse sul grafico
        int handleUnder (Point<float> at, Rectangle<float> r) const
        {
            int best = -1;
            float d = 15.0f;
            for (int b = 0; b < 4; ++b) if (const float q = handleAt (b, r).getDistanceFrom (at); q < d) { d = q; best = b; }
            if (best >= 0) return best;
            for (int i : { 4, 5 })
            {
                const auto h = handleAt (i, r);
                if (std::abs (at.x - h.x) < 8.0f && ((i == 4 ? loOn() : hiOn()) || std::abs (at.y - h.y) < 24.0f)) return i;
            }
            if (capOn()) for (float s : { 1.0f, -1.0f }) if (std::abs (at.y - yOfDb (r, s * p.maxDb->get())) < 5.0f) return 6;
            return -1;
        }
        std::vector<AudioParameterFloat*> movedBy (int i) const
        {
            if (i < 0) return {};
            if (i < 4) return { p.freq[i], p.level[i] };
            return { i == 4 ? p.limLo : i == 5 ? p.limHi : p.maxDb };
        }
        void graphMouse (int type, const MouseEvent& e, Rectangle<float> r, const std::function<float (float)>& hzOf, const MouseWheelDetails* w)
        {
            const auto at = e.position;
            if (type == 0 || type == 4)
            {
                hover = type == 4 ? -1 : handleUnder (at, r);
                pointerHidden = hover >= 0;
                setDisplayCursor (hover < 0 ? MouseCursor::NormalCursor : hover < 4 ? MouseCursor::PointingHandCursor : hover < 6 ? MouseCursor::LeftRightResizeCursor : MouseCursor::UpDownResizeCursor);
            }
            else if (type == 1)
            {
                drag = e.mods.isPopupMenu() ? -1 : handleUnder (at, r);
                if (drag < 0) return;
                capSide = at.y > r.getCentreY() ? -1.0f : 1.0f;
                grab = (drag == 6 ? Point<float> (at.x, yOfDb (r, capSide * p.maxDb->get())) : handleAt (drag, r)) - at;   // preso di lato: non salta sotto il puntatore
                lastAt = at;
                for (auto* q : movedBy (drag)) q->beginChangeGesture();
            }
            else if (type == 2 && drag >= 0)
            {
                if (e.mods.isShiftDown()) grab -= (at - lastAt) * (1.0f - ValueSlider::fineRatio);   // Maiusc: regolazione fine, come le manopole
                lastAt = at;
                const auto to = at + grab;
                if (drag < 4)
                {
                    if (! p.bandOn[drag]->get()) { p.bandOn[drag]->beginChangeGesture(); EffectBase::setReal (*p.bandOn[drag], 1.0f); p.bandOn[drag]->endChangeGesture(); }
                    EffectBase::setReal (*p.freq[drag], hzOf (to.x));
                    EffectBase::setReal (*p.level[drag], dbOfY (r, to.y) / (float) TonalBalanceDsp::levelDb);
                }
                else if (drag == 4) EffectBase::setReal (*p.limLo, to.x <= r.getX() + 5.5f ? 20.0f : jmin (hzOf (to.x), p.limHi->get() / 1.5f));
                else if (drag == 5) EffectBase::setReal (*p.limHi, to.x >= r.getRight() - 5.5f ? 20000.0f : jmax (hzOf (to.x), p.limLo->get() * 1.5f));
                else EffectBase::setReal (*p.maxDb, capSide * dbOfY (r, to.y));
            }
            else if (type == 3 && drag >= 0)
            {
                for (auto* q : movedBy (drag)) q->endChangeGesture();
                drag = -1;
                hover = handleUnder (at, r);
                pointerHidden = hover >= 0;
            }
            else if (type == 5)
            {
                // doppio clic: zona neutra (0 dB, frequenza di partenza), bordo o limite tolto
                for (auto* q : movedBy (handleUnder (at, r)))
                {
                    q->beginChangeGesture();
                    q->setValueNotifyingHost (static_cast<AudioProcessorParameter*> (q)->getDefaultValue());
                    q->endChangeGesture();
                }
                hover = handleUnder (at, r);
            }
            else if (type == 6 && w != nullptr && drag < 0)
            {
                const int i = handleUnder (at, r);
                if (i < 0 || i > 3 || ! p.bandOn[i]->get()) return;
                p.level[i]->beginChangeGesture();
                EffectBase::setReal (*p.level[i], p.level[i]->get() + (w->deltaY > 0.0f ? 0.5f : -0.5f));
                p.level[i]->endChangeGesture();
            }
        }

        static constexpr int slabW = 340, rowH = 32;
        TonalBalance& p;
        Slider *amount = nullptr, *maxDb = nullptr, *mix = nullptr, *out = nullptr;
        Slider *level[4] {}, *freq[4] {}, *attack = nullptr, *release = nullptr, *trim = nullptr, *cutLo = nullptr, *cutHi = nullptr,
               *limLo = nullptr, *limHi = nullptr, *link = nullptr, *focus = nullptr;
        ToggleButton *autoVol = nullptr, *pause = nullptr, *delta = nullptr, *bandBtn[4] {}, *flip = nullptr;
        ComboBox* stereo = nullptr;
        ComboBox goal;
        TextButton expertBtn;
        std::vector<Slider*> rows;
        Rectangle<int> meterUp, meterDown, meterVol, goalCap, goalNote;
        int shownGoal = -2, hover = -1, drag = -1;
        float capSide = 1.0f;
        Point<float> grab, lastAt;
        float last[3] { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN() };
    };

    inline AudioProcessorEditor* TonalBalance::createEditor()        { return new TonalBalanceEditor (*this); }
}
