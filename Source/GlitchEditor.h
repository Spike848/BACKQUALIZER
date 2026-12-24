#pragma once
// Interfaccia di "Voce a scatti" (Glitch.h). Da includere dopo BuiltinEffectsEditors.h.
// In alto la scelta dello schema e la linea del tempo, sotto i tasti dal vivo, in fondo i comandi del solo blocco scelto.

namespace AuditionFx
{
    //============================================================================== segni e forme degli effetti
    struct GlitchArt
    {
        /** Segno dell'effetto, a linee, dentro r. */
        static Path icon (int kind, Rectangle<float> r)
        {
            using namespace GlitchDsp;
            Path p;
            auto line = [&p] (std::initializer_list<Point<float>> l) { bool first = true; for (auto q : l) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; } };
            switch (kind)
            {
                case repeat:  for (int i = 0; i < 4; ++i) { const float x = 4.0f + 5.3f * (float) i, h = 8.0f - 1.9f * (float) i; line ({ { x, 12 - h }, { x, 12 + h } }); } break;
                case tape:    p.addEllipse (2.5f, 6, 8, 8); p.addEllipse (13.5f, 6, 8, 8); line ({ { 5, 18 }, { 19, 18 } }); break;
                case reverse: line ({ { 11, 5 }, { 3, 12 }, { 11, 19 }, { 11, 5 } }); line ({ { 21, 5 }, { 13, 12 }, { 21, 19 }, { 21, 5 } }); break;
                case shuffle: line ({ { 3, 6 }, { 8, 6 }, { 16, 18 }, { 21, 18 } }); line ({ { 3, 18 }, { 8, 18 }, { 16, 6 }, { 21, 6 } }); line ({ { 18, 3 }, { 21, 6 }, { 18, 9 } }); line ({ { 18, 15 }, { 21, 18 }, { 18, 21 } }); break;
                case hold:    line ({ { 3, 5 }, { 3, 19 } }); line ({ { 21, 5 }, { 21, 19 } }); line ({ { 6, 12 }, { 18, 12 } }); line ({ { 9, 9 }, { 6, 12 }, { 9, 15 } }); line ({ { 15, 9 }, { 18, 12 }, { 15, 15 } }); break;
                case pitch:   line ({ { 7, 20 }, { 7, 4 } }); line ({ { 3, 8 }, { 7, 4 }, { 11, 8 } }); line ({ { 17, 4 }, { 17, 20 } }); line ({ { 13, 16 }, { 17, 20 }, { 21, 16 } }); break;
                case robot:   p.addRoundedRectangle (4, 7, 16, 13, 3); line ({ { 12, 7 }, { 12, 3 } }); p.addEllipse (8, 11, 2, 2.5f); p.addEllipse (14, 11, 2, 2.5f); line ({ { 9, 17 }, { 15, 17 } }); break;
                case ring:    p.addEllipse (2.5f, 5.5f, 13, 13); p.addEllipse (8.5f, 5.5f, 13, 13); break;
                case scratch: line ({ { 2, 15 }, { 6, 7 }, { 9, 17 }, { 13, 5 }, { 16, 18 }, { 19, 8 }, { 22, 13 } }); break;
                case gate:    line ({ { 2, 18 }, { 5, 18 }, { 5, 6 }, { 10, 6 }, { 10, 18 }, { 14, 18 }, { 14, 6 }, { 19, 6 }, { 19, 18 }, { 22, 18 } }); break;
                case crush:   line ({ { 2, 19 }, { 6, 19 }, { 6, 14 }, { 11, 14 }, { 11, 9 }, { 16, 9 }, { 16, 5 }, { 22, 5 } }); break;
                case dist:    line ({ { 2, 12 }, { 4, 6 }, { 10, 6 }, { 14, 18 }, { 20, 18 }, { 22, 12 } }); break;
                case filter:  p.startNewSubPath (2, 11); p.lineTo (9, 11); p.quadraticTo (13, 11, 14, 5); p.quadraticTo (16, 12, 21, 20); break;
                case echo:    p.startNewSubPath (4, 5); p.quadraticTo (10, 12, 4, 19); p.startNewSubPath (11, 7); p.quadraticTo (15.5f, 12, 11, 17); p.startNewSubPath (17.5f, 9); p.quadraticTo (20.5f, 12, 17.5f, 15); break;
                default:      p.addRoundedRectangle (4, 4, 16, 16, 3.5f); p.addEllipse (8, 8, 1.4f, 1.4f); p.addEllipse (14.5f, 8, 1.4f, 1.4f); p.addEllipse (8, 14.5f, 1.4f, 1.4f); p.addEllipse (14.5f, 14.5f, 1.4f, 1.4f); break;
            }
            p.applyTransform (AffineTransform::scale (r.getWidth() / 24.0f, r.getHeight() / 24.0f).translated (r.getX(), r.getY()));
            return p;
        }
        static void drawIcon (Graphics& g, int kind, Rectangle<float> r, Colour c)
        {
            g.setColour (c);
            g.strokePath (icon (kind, r), PathStrokeType (jmax (1.2f, r.getWidth() * 0.085f), PathStrokeType::curved, PathStrokeType::rounded));
        }
        static float beatsOf (float v, double bpm) { const auto& t = GlitchDsp::times()[(size_t) jlimit (0, 25, roundToInt (v))]; return t.ms > 0 ? (float) (t.ms * 0.001 * bpm / 60.0) : t.beats; }

        /** Quello che il blocco fa alla voce, come altezza 0..1 lungo la sua durata (u = 0..1, beats = durata). */
        static float shape (const GlitchDsp::Block& b, float u, float beats, double bpm)
        {
            using namespace GlitchDsp;
            const float x = u * beats, tw = MathConstants<float>::twoPi;
            auto fract = [] (float q) { return q - std::floor (q); };
            switch (b.kind)
            {
                case repeat:
                {
                    // colpi veri: durata da Inizio a Fine, volume che cala
                    const float d0 = beatsOf (b.v[0], bpm), d1 = beatsOf (b.v[1], bpm); float at = 0, d = d0; int n = 0;
                    while (at + d < x && n < 200) { at += d; ++n; d = jmax (0.01f, d0 * std::pow (d1 / d0, jmin (1.0f, at / jmax (0.01f, beats * b.v[2] * 0.01f)))); }
                    const float q = (x - at) / d;
                    return std::pow (1.0f - b.v[3] * 0.01f, (float) n) * (0.25f + 0.75f * std::pow (1.0f - q, 0.7f));
                }
                case tape:
                {
                    const int mode = roundToInt (b.v[0]); const float dn = beatsOf (b.v[1], bpm), up = beatsOf (b.v[2], bpm), c = std::exp2 (-b.v[3] * 0.015f);
                    auto fall = [&] (float q) { return std::pow (jmax (0.0f, 1.0f - q / dn), c); };
                    auto rise = [&] (float q) { return std::pow (jmin (1.0f, q / up), c); };
                    if (mode == 0) return fall (x);
                    if (mode == 1) return rise (x);
                    const float q = std::fmod (x, dn + up);
                    return mode == 2 ? (q < dn ? fall (q) : rise (q - dn)) : (q < up ? rise (q) : fall (q - up));
                }
                case reverse: { const float d = beatsOf (b.v[0], bpm); const int n = (int) (x / d); const float q = fract (x / d); return b.v[1] > 0.5f && n % 2 == 0 ? 1.0f - 0.75f * q : 0.2f + 0.8f * q * q; }
                case shuffle: { const float d = beatsOf (b.v[0], bpm); const int n = (int) (x / d); const float q = fract (x / d), a = hash01 ((uint32) b.start + 31u * b.lane, (uint32) n); return (0.3f + 0.7f * a) * (1.0f - 0.35f * q); }
                case hold:    return 0.72f + 0.10f * std::sin (tw * x * 2.0f) * (0.3f + b.v[3] * 0.01f);
                case pitch:   return jlimit (0.06f, 1.0f, 0.5f + (b.v[0] + b.v[1] * u) / 40.0f);
                case robot:   return 0.55f + 0.35f * std::pow (0.5f + 0.5f * std::cos (tw * x * jmap (b.v[0], 50.0f, 400.0f, 6.0f, 16.0f)), 2.0f);
                case ring:    return 0.55f + 0.38f * std::sin (tw * x * jmap (std::log2 (b.v[0]), 4.3f, 12.0f, 3.0f, 14.0f)) * b.v[1] * 0.01f;
                case scratch: { const float d = beatsOf (b.v[0], bpm); return 0.5f - jmin (0.45f, 0.18f + b.v[1] * 0.0015f) * std::cos (tw * x / d); }
                case gate:
                {
                    const float d = beatsOf (b.v[0], bpm); const int ns = jlimit (1, 16, roundToInt (b.v[1])), n = (int) (x / d) % ns; const float q = fract (x / d), op = b.v[2] * 0.01f, e = jmax (0.05f, b.v[3] * 0.0045f);
                    const float a = b.gate[n] * 0.01f, z = b.gate[(n + 1) % ns] * 0.01f;
                    if (op > 0.995f) return q < 1.0f - e ? a : a + (z - a) * smooth01 ((q - 1.0f + e) / e);
                    const float on = jlimit (0.0f, 1.0f - 2.0f * e, op);
                    return jmax (0.03f, q < on ? a : q < on + e ? a * (1.0f - smooth01 ((q - on) / e)) : q < 1.0f - e ? 0.0f : z * smooth01 ((q - 1.0f + e) / e));
                }
                case crush:   { const float n = jlimit (3.0f, 12.0f, b.v[1] / 1500.0f + 2.0f), s = std::floor (fract (x * 1.5f) * n) / n; return 0.35f + 0.6f * std::abs (std::sin (s * MathConstants<float>::pi)); }
                case dist:    return 0.5f + 0.42f * std::tanh (std::sin (tw * x * 3.0f) * (1.0f + b.v[1] * 0.12f));
                case filter:  { const float a = std::log (b.v[1] / 80.0f), c = std::log (b.v[2] / 80.0f); return jlimit (0.06f, 1.0f, (a + (c - a) * u) / std::log (200.0f)); }
                case echo:    { const float d = beatsOf (b.v[0], bpm); const int n = (int) (x / d); return jmax (0.05f, std::pow (jmin (0.95f, 0.25f + b.v[4] * 0.008f), (float) n) * std::pow (1.0f - fract (x / d), 0.8f)); }
                default:      return 0.5f + 0.18f * std::sin (tw * x * 1.7f) + 0.14f * std::sin (tw * x * 2.9f + 1.0f);
            }
        }
    };

    //==============================================================================
    class GlitchEditor : public PanelEditor
    {
        using Bank = GlitchDsp::Bank;
        using Block = GlitchDsp::Block;
        using Scene = GlitchDsp::Scene;
    public:
        explicit GlitchEditor (Glitch& t) : PanelEditor (t, 1200, 720), p (t), view (t.copyBank()), list (*this), line (*this), steps (*this)
        {
            playBtn = &toggle (*t.play, "In moto");
            playBtn->setTooltip (u8"Acceso: lo schema scorre e i blocchi colpiscono la voce. Spento: la voce passa intatta e restano solo i tasti dal vivo.");
            loopBtn = &toggle (*t.loop, "Ricomincia");
            loopBtn->setTooltip ("Acceso: finito lo schema, si riparte da capo. Spento: un giro solo, poi serve \"Dall'inizio\".");
            waitBtn = &toggle (*t.wait, "Aspetta la voce");
            waitBtn->setTooltip (u8"Un blocco che comincia nel silenzio aspetta la prima parola e parte insieme a lei: nessun effetto va sprecato.");
            launchBox = &combo (*t.launch);
            launchBox->setTooltip ("Quando scattano i tasti dal vivo e il cambio di scena: subito, oppure a tempo (al passo, al battito o alla battuta dopo).");
            modeBox = &combo (*t.mode);
            modeBox->setTooltip (u8"Segue il tempo: lo schema gira ai BPM scelti.\nRiparte a ogni frase: dopo una pausa ricomincia dal primo blocco, insieme alla voce.\n"
                                 u8"Un blocco a sillaba: ogni sillaba fa scattare il blocco dopo. Non serve nessun tempo.");
            tempo = &knob (*t.tempo, "BPM");
            tempo->setTooltip ("Battiti al minuto. Se il tempo arriva da chi ospita l'effetto, comanda quello.");
            swing = &knob (*t.swing, "Swing");
            swing->setTooltip ("Ritarda un passo su due: ritmo dondolante. Solo con un numero pari di parti per battito.");
            amount = &knob (*t.amount, "Quanto");
            amount->setTooltip (u8"Quanti blocchi suonano: abbassalo per lasciare pi\u00f9 voce pulita. I blocchi zittiti restano in trasparenza.");
            vary = &knob (*t.vary, "Varia");
            vary->setTooltip (u8"Quanto cambia lo schema a ogni giro: 0% = sempre uguale. I cambi dipendono dal Seme.");
            mix = &knob (*t.mix, "Mix");
            mix->setTooltip (u8"Voce originale (0%) o voce con gli effetti (100%).");
            smooth = &knob (*t.smooth, "Bordi");
            smooth->setTooltip (u8"Dissolvenza all'inizio e alla fine dei blocchi e tra un pezzo e l'altro: corta = secco, lunga = morbido.");
            out = &knob (*t.outGain, "Uscita");
            out->setTooltip ("Volume dopo l'effetto (0 dB = invariato).");
            seed = &knob (*t.seed, "Seme", false);
            seed->setSliderStyle (Slider::LinearBar);
            seed->setTooltip (u8"Numero da cui nasce il caso: stesso Seme = stesso risultato. Cambialo per averne un altro. Doppio clic per scriverlo.");
            makeBig (*amount);

            for (int k = 0; k < GlitchDsp::numKinds; ++k)
                for (int c = 0; c < GlitchDsp::numVals; ++c)
                {
                    if (p.edit[k][c] == nullptr) continue;
                    const auto& q = GlitchDsp::ctl (k, c);
                    auto& s = knob (*p.edit[k][c], q.name);
                    s.setTooltip (q.tip);
                    s.getProperties().set ("bq.block", true);   // non e' un parametro dell'host
                    s.onDragStart = [this] { pushUndo(); };
                    s.onValueChange = [this, k, c] { valueEdited (k, c); };
                    if (q.type == GlitchDsp::Unit::words) s.setMouseDragSensitivity (jmin (220, 45 * q.words.size()));   // poche scelte: basta un movimento corto
                    if (q.type != GlitchDsp::Unit::plain)
                        static_cast<ValueSlider&> (s).parse = [&q] (const String& text, double& v)
                        {
                            for (int i = 0; i <= roundToInt (q.hi); ++i)
                                if (q.text ((float) i).startsWithIgnoreCase (text.trim()) && text.trim().isNotEmpty()) { v = i; if (q.text ((float) i).equalsIgnoreCase (text.trim())) return true; }
                            for (int i = 0; i <= roundToInt (q.hi); ++i)
                                if (q.text ((float) i).startsWithIgnoreCase (text.trim()) && text.trim().isNotEmpty()) { v = i; return true; }
                            return false;
                        };
                    val[k][c] = &s;
                }

            auto button = [this] (TextButton& b, const String& text, const String& tip, std::function<void()> f)
            {
                b.setButtonText (text); b.setTooltip (tip); b.onClick = std::move (f); addAndMakeVisible (b);
            };
            button (restartBtn, "Dall'inizio", "Riporta lo schema al primo passo, adesso.", [this] { ++p.restartCount; });
            button (newBtn, "Genera", "Crea uno schema nuovo in questa scena. Ogni clic ne fa uno diverso; si torna indietro con Annulla.", [this] { generate(); });
            button (mutateBtn, "Cambia un po'", "Ritocca circa un blocco su quattro e lascia il resto com'" + String (u8"\u00e8") + ".", [this] { edit ([this] (Bank& b) { GlitchDsp::mutate (b, scene(), rng); }); });
            button (undoBtn, "Annulla", u8"Torna a prima dell'ultima modifica allo schema (Ctrl+Z; Ctrl+Y per rifare).", [this] { undo(); });
            button (clearBtn, "Svuota", "Toglie tutti i blocchi di questa scena.", [this] { edit ([this] (Bank& b) { b.s[scene()].count = 0; b.s[scene()].origin = -1; }); });
            button (tapBtn, "Tap", "Batti qui a tempo: i BPM seguono i tuoi colpi.", [this] { tap(); });
            button (beatsBtn, {}, "Quanti battiti dura lo schema.", [this] { gridMenu (true); });
            button (divsBtn, {}, "In quante parti si divide ogni battito: 4 = sedicesimi, 3 = terzine.", [this] { gridMenu (false); });
            button (dieBtn, "Suono a caso", "Inventa un altro suono per questo effetto.", [this] { edit ([this] (Bank& b) { if (auto* q = target (b)) { const auto keep = *q; GlitchDsp::randomSound (*q, rng); q->start = keep.start; } }); });
            button (soloBtn, "Solo questo", "Fa suonare soltanto i blocchi di questo effetto, per sentirlo bene.", [this] { const int k = shownKind; p.changeBank ([k] (Bank& b) { b.solo = (uint8) (b.solo == k ? 0 : k); }); reload(); });
            button (copyBtn, "Copia sugli altri", "Copia questo suono su tutti i blocchi dello stesso effetto e sul suo tasto.", [this] { copyToAll(); });
            for (int i = 0; i < GlitchDsp::numScenes; ++i)
            {
                auto& b = scenes[i];
                b.setButtonText (String (i + 1)); b.setTitle ("Scena " + String (i + 1));
                b.setTooltip ("Scena " + String (i + 1) + ". Clic: passa a questa scena, anche mentre suona. Clic destro: copia e incolla.");
                b.onClick = [this, i] { setChoice (*p.scene, i); selected = 0; reload(); };
                b.onMenu = [this, i] { sceneMenu (i); };
                addAndMakeVisible (b);
            }
            for (int k = 1; k < GlitchDsp::numKinds; ++k)
            {
                auto& b = pads[k];
                b.kind = k;
                b.setTitle (GlitchDsp::kinds()[(size_t) k].name + ", tasto dal vivo");
                b.setTooltip (GlitchDsp::kinds()[(size_t) k].tip + "\nTieni premuto: suona adesso. Clic: diventa l'effetto dei blocchi nuovi. Clic destro: altre scelte.");
                b.onHold = [this, k] (bool on) { padHeld (k, on); };
                b.onMenu = [this, k] { padMenu (k); };
                addAndMakeVisible (b);
            }
            addAndMakeVisible (list); addAndMakeVisible (line); addChildComponent (steps);
            resized();
            reload();
        }
        ~GlitchEditor() override { if (held != 0) setChoice (*p.pad, 0); }

        // ------------------------------------------------------------ prove
        Component& testLine() { return line; }
        Component& testList() { return list; }
        Component& testPad (int k) { return pads[k]; }
        int testSelected() const { return selected; }
        void testSelect (int id) { select (id); }
        Rectangle<float> testBlock (int id) const { const auto* b = view.s[scene()].find (id); return b != nullptr ? line.boundsOf (*b) : Rectangle<float>(); }
        void testUndo() { undo(); }

        void resized() override
        {
            beginPanels();
            auto r = content();
            auto low = r.removeFromBottom (212);
            r.removeFromBottom (gap);
            auto live = r.removeFromBottom (82);
            r.removeFromBottom (10);
            listTitle = r.withWidth (176).withHeight (24);
            list.setBounds (r.removeFromLeft (176).withTrimmedTop (26));
            r.removeFromLeft (gap);

            auto top = r.removeFromTop (32);
            r.removeFromTop (8);
            line.setBounds (r);
            auto put = [&top] (Component& c, int w, int space = 4) { c.setBounds (top.removeFromLeft (w)); top.removeFromLeft (space); };
            put (*playBtn, 100); put (*loopBtn, 114); put (restartBtn, 96, 12);
            sceneLabel = top.removeFromLeft (46);
            for (auto& b : scenes) { b.setBounds (top.removeFromLeft (34)); top.removeFromLeft (1); }
            auto right = [&top] (Component& c, int w) { c.setBounds (top.removeFromRight (w)); top.removeFromRight (4); };
            right (clearBtn, 72); right (undoBtn, 78); right (mutateBtn, 112); right (newBtn, 80);

            auto head = live.removeFromTop (28);
            launchBox->setBounds (head.removeFromRight (132).reduced (0, 1));
            head.removeFromRight (8);
            launchLabel = head.removeFromRight (96);
            padLabel = head;
            live.removeFromTop (2);
            const int n = GlitchDsp::numKinds - 1;
            for (int k = 1; k <= n; ++k)
            {
                const int x0 = live.getX() + (live.getWidth() + 6) * (k - 1) / n, x1 = live.getX() + (live.getWidth() + 6) * k / n - 6;
                pads[k].setBounds (live.withX (x0).withWidth (x1 - x0));
            }

            auto global = panel (low.removeFromRight (300), {}, Weight::primary);
            low.removeFromRight (gap);
            auto time = panel (low.removeFromRight (250));
            low.removeFromRight (gap);
            {
                auto a = global.removeFromLeft (124);
                auto s = a.removeFromBottom (26);
                seedLabel = s.removeFromLeft (42);
                placeRow (*seed, s.expanded (6, 0), 0);
                seed->setBounds (s);
                a.removeFromBottom (6);
                seat (*amount, a, 126);
                global.removeFromLeft (4);
                fillRow ({ vary, mix }, global.removeFromTop (global.getHeight() / 2), 64);
                fillRow ({ smooth, out }, global, 64);
            }
            {
                auto a = time.removeFromTop (86);
                tapBtn.setBounds (a.removeFromRight (64).withSizeKeepingCentre (64, 34).translated (0, -8));
                fillRow ({ tempo, swing }, a, 66);
                time.removeFromTop (6);
                auto g2 = time.removeFromTop (30);
                beatsBtn.setBounds (g2.removeFromLeft (g2.getWidth() / 2 - 2)); g2.removeFromLeft (4); divsBtn.setBounds (g2);
                time.removeFromTop (3);
                modeBox->setBounds (time.removeFromTop (30).reduced (2, 1));
                time.removeFromTop (3);
                waitBtn->setBounds (time.removeFromTop (30));
            }
            blockTitle = low.withHeight (titleH).reduced (pad, 0).withTrimmedTop (4);
            auto in = panel (low, " ").withTrimmedTop (0);
            side = in.removeFromRight (128);
            in.removeFromRight (6);
            ownRow = in.removeFromTop (in.getHeight() / 2);
            comRow = in;
            auto sb = side.withTop (comRow.getY() + 1);
            for (auto* b : { &dieBtn, &soloBtn, &copyBtn }) b->setBounds (sb.removeFromTop (28));
            tipArea = side.withHeight (ownRow.getHeight() - 4);
            layoutBlock();
        }

        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            auto title = [&g] (Rectangle<int> r, const String& t)
            {
                if (! g.clipRegionIntersects (r)) return;
                g.setColour (Palette::text); g.setFont (EditorArt::titleFont()); g.drawText (t, r, Justification::centredLeft);
            };
            title (listTitle, "Schemi pronti");
            caption (g, sceneLabel, "Scena", Justification::centred);
            caption (g, launchLabel, "Quando scatta", Justification::centredRight);
            caption (g, seedLabel, "Seme");
            if (g.clipRegionIntersects (padLabel))
            {
                title (padLabel.withWidth (120), "Tasti dal vivo");
                note (g, padLabel.withTrimmedLeft (116), "tieni premuto per colpire la voce adesso; il tasto scelto disegna anche i blocchi nuovi", 1, Justification::centredLeft);
            }
            if (g.clipRegionIntersects (blockTitle))
            {
                const auto& k = GlitchDsp::kinds()[(size_t) shownKind];
                GlitchArt::drawIcon (g, shownKind, Rectangle<float> (18, 18).withCentre ({ (float) blockTitle.getX() + 9.0f, (float) blockTitle.getCentreY() }), Palette::accentLight);
                auto r = blockTitle.withTrimmedLeft (26);
                title (r, k.name);
                const int w = roundToInt (GlyphArrangement::getStringWidth (Font (EditorArt::titleFont()), k.name)) + 12;
                note (g, r.withTrimmedLeft (w), selected != 0 ? "blocco scelto" : "tasto dal vivo e blocchi nuovi", 1, Justification::centredLeft);
            }
            if (! steps.isVisible() && g.clipRegionIntersects (tipWide()))
            {
                g.setColour (Palette::textDim); g.setFont (uiFont (12.5f));
                g.drawFittedText (GlitchDsp::kinds()[(size_t) shownKind].tip + (shownKind == GlitchDsp::chance ? " Usa il suono dei tasti dal vivo." : ""), tipWide(), Justification::topLeft, 6, 0.85f);
            }
            // scena che suona davvero (puo' aspettare la battuta): sottolineata in viola
            const auto b = scenes[lastPlaying].getBounds().toFloat();
            g.setColour (Palette::measure); g.fillRoundedRectangle (b.withTop (b.getBottom() - 1.0f).withHeight (2.5f).reduced (8.0f, 0.0f), 1.25f);
        }
        void refresh() override
        {
            if (p.version.load() != seenVersion || scene() != shownScene) reload();
            const float hb = p.hostBpm.load (std::memory_order_relaxed);
            tempo->setEnabled (hb <= 0.0f);
            swing->setEnabled (view.s[scene()].divs % 2 == 0);
            const int seedNow = roundToInt (p.seed->get()); const float am = p.amount->get();
            if (seedNow != shownSeed || am != shownAmount) { shownSeed = seedNow; shownAmount = am; line.repaint(); }
            if (const float bpm = p.tempo->get(); bpm != shownBpm || p.play->get() != shownPlay) { shownBpm = bpm; shownPlay = p.play->get(); line.repaint(); }
            const int down = p.pad->getIndex();
            for (int k = 1; k < GlitchDsp::numKinds; ++k) pads[k].show (k == brush, k == down, view.s[scene()].weight[k] == 0);
            if (const int ps = jlimit (0, GlitchDsp::numScenes - 1, p.engine.uiScene.load (std::memory_order_relaxed)); ps != lastPlaying)
            {
                for (int q : { ps, lastPlaying }) repaint (scenes[q].getBounds().expanded (2));
                lastPlaying = ps;
            }
        }
        void audioChanged() override
        {
            line.advance (frameDt, glow() > 0.0f || lvIn > 0.0f);
            const int k = glow() > 0.0f || lvIn > 0.0f ? p.engine.uiPad.load (std::memory_order_relaxed) : 0;
            for (int q = 1; q < GlitchDsp::numKinds; ++q) pads[q].sounding (q == k);
        }
        // A/B e Reset comprendono anche le scene
        void extraValues (std::vector<float>& v, bool defaults) const override
        {
            auto b = std::make_unique<Bank>();
            if (defaults) Glitch::factoryBank (*b); else *b = p.copyBank();
            auto block = [&v] (const Block& q) { for (int x : { (int) q.start, (int) q.len, (int) q.lane, (int) q.kind }) v.push_back ((float) x); for (float x : q.v) v.push_back (x); for (auto x : q.gate) v.push_back ((float) x); };
            for (auto& s : b->s)
            {
                for (int x : { (int) s.beats, (int) s.divs, (int) s.origin, (int) s.count }) v.push_back ((float) x);
                for (auto w : s.weight) v.push_back ((float) w);
                for (int k = 1; k < GlitchDsp::numKinds; ++k) block (s.brush[k]);
                for (int i = 0; i < s.count; ++i) block (s.b[i]);
            }
        }
        void applyExtraValues (const std::vector<float>& v, size_t at) override
        {
            auto nb = std::make_unique<Bank>();
            bool ok = true;
            auto next = [&] { if (at >= v.size()) { ok = false; return 0.0f; } return v[at++]; };
            auto block = [&] (Block& q) { q.start = (uint8) next(); q.len = (uint8) next(); q.lane = (uint8) next(); q.kind = (uint8) next(); for (auto& x : q.v) x = next(); for (auto& x : q.gate) x = (uint8) next(); };
            for (int i = 0; i < GlitchDsp::numScenes && ok; ++i)
            {
                auto& s = nb->s[i];
                s.beats = (uint8) next(); s.divs = (uint8) next(); s.origin = (int16) next(); const int n = jlimit (0, GlitchDsp::maxBlocks, (int) next());
                for (auto& w : s.weight) w = (uint8) next();
                for (int k = 1; k < GlitchDsp::numKinds; ++k) block (s.brush[k]);
                for (int q = 0; q < n && ok; ++q) { Block t; block (t); if (ok) nb->add (i, t); }
                s.clean();
            }
            if (! ok) return;
            p.changeBank ([&] (Bank& b) { b = *nb; });
            selected = 0;
            reload();
        }

    private:
        // ------------------------------------------------------------ modifiche, con Annulla
        int scene() const { return p.scene->getIndex(); }
        static void setChoice (AudioParameterChoice& c, int i)
        {
            if (c.getIndex() == i) return;
            c.beginChangeGesture(); c.setValueNotifyingHost (c.convertTo0to1 ((float) i)); c.endChangeGesture();
        }
        Block* target (Bank& b) const { return selected != 0 ? b.s[scene()].find (selected) : &b.s[scene()].brush[brush]; }
        void pushUndo()
        {
            if (undoList.size() >= 40) undoList.erase (undoList.begin());
            undoList.push_back (std::make_unique<Bank> (p.copyBank())); redoList.clear();
            undoBtn.setEnabled (true);
        }
        template <typename F> void edit (F&& f) { pushUndo(); p.changeBank (f); reload(); }
        void swapWith (std::vector<std::unique_ptr<Bank>>& from, std::vector<std::unique_ptr<Bank>>& to)
        {
            if (from.empty()) return;
            to.push_back (std::make_unique<Bank> (p.copyBank()));
            const auto b = std::move (from.back()); from.pop_back();
            p.changeBank ([&b] (Bank& q) { const auto solo = q.solo; q = *b; q.solo = solo; });
            reload();
        }
        void undo() { swapWith (undoList, redoList); }
        void redo() { swapWith (redoList, undoList); }
        void generate()
        {
            const int s = 1 + rng.nextInt (999999);
            edit ([this, s] (Bank& b) { GlitchDsp::generate (b, scene(), s); });
        }
        void copyToAll()
        {
            edit ([this] (Bank& b)
            {
                const auto* t = target (b); if (t == nullptr) return;
                const Block src = *t; auto& s = b.s[scene()];
                auto put = [&src] (Block& q) { if (q.kind != src.kind) return; std::copy (std::begin (src.v), std::end (src.v), q.v); std::copy (std::begin (src.gate), std::end (src.gate), q.gate); };
                for (int i = 0; i < s.count; ++i) put (s.b[i]);
                put (s.brush[src.kind]);
            });
        }
        /** Manopola del blocco mossa: il valore va nel blocco scelto o nel suono del tasto. */
        void valueEdited (int k, int c)
        {
            if (loading) return;
            const float v = p.edit[k][c]->get();
            p.changeBank ([&] (Bank& b) { if (auto* t = target (b)) t->v[c] = v; });
            view = p.copyBank(); seenVersion = p.version.load();
            if (c == GlitchDsp::cType) enableCommon();
            if (selected != 0) line.repaint();
            if (steps.isVisible()) steps.repaint();
        }
        void select (int id)
        {
            if (id != selected) { selected = id; if (const auto* b = view.s[scene()].find (id)) brush = b->kind; line.repaint(); }
            showBlock();
        }
        /** Rilegge le scene dall'effetto e aggiorna tutto quello che le mostra. */
        void reload()
        {
            seenVersion = p.version.load(); view = p.copyBank(); shownScene = scene();
            if (view.s[shownScene].find (selected) == nullptr) selected = 0;
            showBlock();
            const auto& s = view.s[shownScene];
            for (int i = 0; i < GlitchDsp::numScenes; ++i) scenes[i].setToggleState (i == shownScene, dontSendNotification);
            beatsBtn.setButtonText (s.beats == 1 ? "1 battito" : String (s.beats) + " battiti");
            divsBtn.setButtonText (s.divs == 1 ? String ("intero") : "diviso in " + String (s.divs));
            undoBtn.setEnabled (! undoList.empty()); clearBtn.setEnabled (s.count > 0); mutateBtn.setEnabled (s.count > 0);
            for (int k = 1; k < GlitchDsp::numKinds; ++k) pads[k].show (k == brush, k == p.pad->getIndex(), s.weight[k] == 0);
            line.repaint(); list.repaint();
        }
        void showBlock()
        {
            const auto* t = target (view);
            if (t == nullptr) return;
            if (shownKind != t->kind || shownSel != (selected != 0)) { shownKind = t->kind; shownSel = selected != 0; layoutBlock(); repaint (blockTitle); repaint (tipWide()); }
            const ScopedValueSetter<bool> guard (loading, true);
            for (int c = 0; c < GlitchDsp::numVals; ++c)
                if (auto* q = p.edit[c < GlitchDsp::numOwn ? shownKind : 0][c].get(); q != nullptr && q->get() != t->v[c]) q->setValueNotifyingHost (q->convertTo0to1 (t->v[c]));
            enableCommon();
            soloBtn.setToggleState (view.solo == shownKind, dontSendNotification);
            steps.repaint();
        }
        Block* target (const Bank& b) const { return target (const_cast<Bank&> (b)); }
        void enableCommon() { for (int c : { (int) GlitchDsp::cFreq, (int) GlitchDsp::cQ }) val[0][c]->setEnabled (p.edit[0][GlitchDsp::cType]->get() > 0.5f); }
        Rectangle<int> tipWide() const { return shownKind == GlitchDsp::chance ? tipArea.withLeft (ownRow.getX()).withRight (side.getRight()) : tipArea; }
        void layoutBlock()
        {
            using namespace GlitchDsp;
            const int cw = ownRow.getWidth() / numOwn, d = 64;
            for (int k = 0; k < numKinds; ++k)
                for (int c = 0; c < numVals; ++c)
                {
                    if (val[k][c] == nullptr) continue;
                    const bool own = c < numOwn, on = own ? k == shownKind : shownKind != chance;
                    const auto row = own ? ownRow : comRow; const int i = own ? c : c - numOwn;
                    seat (*val[k][c], row.withX (row.getX() + cw * i).withWidth (cw), d);
                    val[k][c]->setVisible (on);
                }
            steps.setBounds (ownRow.withLeft (ownRow.getX() + cw * 5 + 4).withRight (side.getRight()).withTrimmedBottom (4));
            steps.setVisible (shownKind == gate);
            for (auto* b : { &dieBtn, &copyBtn, &soloBtn }) b->setVisible (shownKind != chance);
        }

        // ------------------------------------------------------------ comandi
        void padHeld (int k, bool on)
        {
            if (on)
            {
                brush = k; held = k;
                if (selected != 0) { selected = 0; line.repaint(); }
                showBlock();
                for (int q = 1; q < GlitchDsp::numKinds; ++q) pads[q].show (q == brush, q == k, view.s[scene()].weight[q] == 0);
                setChoice (*p.pad, k);
            }
            else if (held == k) { held = 0; setChoice (*p.pad, 0); }
        }
        void tap()
        {
            const double now = Time::getMillisecondCounterHiRes();
            if (! taps.empty() && now - taps.back() > 2000.0) taps.clear();
            taps.push_back (now);
            if (taps.size() > 6) taps.erase (taps.begin());
            if (taps.size() < 2) return;
            const double bpm = jlimit (40.0, 240.0, 60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front()));
            p.tempo->beginChangeGesture(); p.tempo->setValueNotifyingHost (p.tempo->convertTo0to1 ((float) (std::round (bpm * 2.0) * 0.5))); p.tempo->endChangeGesture();
        }
        template <typename F> void menu (PopupMenu& m, F f)
        {
            m.setLookAndFeel (&PluginLook::get());
            m.showMenuAsync (PopupMenu::Options().withMousePosition().withDeletionCheck (*this), [safe = Component::SafePointer<GlitchEditor> (this), f] (int r) { if (safe != nullptr && r > 0) f (*safe, r); });
        }
        void gridMenu (bool beats)
        {
            PopupMenu m; const auto& s = view.s[scene()];
            for (int i = 1; i <= 8; ++i)
                m.addItem (i, beats ? (i == 1 ? String ("1 battito") : String (i) + " battiti") : i == 1 ? String ("intero") : "diviso in " + String (i) + (i == 3 ? " (terzine)" : i == 4 ? " (sedicesimi)" : i == 2 ? " (ottavi)" : i == 8 ? " (trentaduesimi)" : ""), true, i == (beats ? s.beats : s.divs));
            menu (m, [beats] (GlitchEditor& e, int r) { e.edit ([&] (Bank& b) { regrid (b.s[e.scene()], beats ? r : 0, beats ? 0 : r); }); });
        }
        /** Cambia la griglia lasciando i blocchi dove si sentono. */
        static void regrid (Scene& s, int beats, int divs)
        {
            if (divs > 0 && divs != s.divs)
            {
                const double q = (double) divs / s.divs;
                for (int i = 0; i < s.count; ++i)
                {
                    auto& b = s.b[i];
                    const int a = roundToInt (std::floor (b.start * q + 0.5)), e = jmax (a + 1, roundToInt (std::floor (b.end() * q + 0.5)));
                    b.start = (uint8) jmin (63, a); b.len = (uint8) jmin (64, e - a);
                }
                s.divs = (uint8) divs;
                // due blocchi finiti sullo stesso passo: resta il primo
                for (int i = 0; i < s.count; ++i)
                    for (int j = i + 1; j < s.count; ++j)
                        if (s.b[i].lane == s.b[j].lane && s.b[j].start < s.b[i].end() && s.b[i].start < s.b[j].end())
                        {
                            if (s.b[j].start > s.b[i].start) s.b[i].len = (uint8) (s.b[j].start - s.b[i].start);
                            else if (s.b[j].start < s.b[i].start) s.b[j].len = (uint8) (s.b[i].start - s.b[j].start);
                            else { s.remove (s.b[j].id); --j; }
                        }
            }
            if (beats > 0) s.beats = (uint8) beats;
            s.clean();
        }
        void sceneMenu (int i)
        {
            PopupMenu m;
            m.addItem (1, "Copia la scena " + String (i + 1));
            m.addItem (2, "Incolla nella scena " + String (i + 1), clip != nullptr);
            m.addItem (3, "Svuota la scena " + String (i + 1), view.s[i].count > 0);
            menu (m, [i] (GlitchEditor& e, int r)
            {
                if (r == 1) { e.clip = std::make_unique<Scene> (e.view.s[i]); return; }
                e.edit ([&] (Bank& b)
                {
                    if (r == 3) { b.s[i].count = 0; b.s[i].origin = -1; return; }
                    const Scene src = *e.clip; b.s[i] = src; b.s[i].count = 0;
                    for (int q = 0; q < src.count; ++q) b.add (i, src.b[q]);
                });
            });
        }
        void padMenu (int k)
        {
            PopupMenu m, w;
            const char* names[] { "Mai", "Poco", "Normale", "Spesso" };
            for (int i = 0; i < 4; ++i) w.addItem (10 + i, names[i], k != GlitchDsp::chance, view.s[scene()].weight[k] == i);
            m.addSubMenu ("Quanto spesso esce a caso", w, k != GlitchDsp::chance);
            m.addItem (1, "Ascolta solo questo effetto", k != GlitchDsp::chance, view.solo == k);
            m.addItem (2, "Suono a caso", k != GlitchDsp::chance);
            m.addItem (3, "Suono predefinito", k != GlitchDsp::chance);
            menu (m, [k] (GlitchEditor& e, int r)
            {
                if (r == 1) { e.p.changeBank ([k] (Bank& b) { b.solo = (uint8) (b.solo == k ? 0 : k); }); e.reload(); return; }
                e.edit ([&] (Bank& b)
                {
                    auto& s = b.s[e.scene()];
                    if (r >= 10) s.weight[k] = (uint8) (r - 10);
                    else if (r == 2) GlitchDsp::randomSound (s.brush[k], e.rng);
                    else s.brush[k].defaults (k);
                });
            });
        }
        void blockMenu (int id)
        {
            const auto* b = view.s[scene()].find (id); if (b == nullptr) return;
            PopupMenu m, w;
            for (int k = 1; k < GlitchDsp::numKinds; ++k) w.addItem (10 + k, GlitchDsp::kinds()[(size_t) k].name, true, b->kind == k);
            m.addSubMenu ("Cambia effetto", w);
            m.addItem (1, "Suono a caso", b->kind != GlitchDsp::chance);
            m.addItem (2, "Ascolta solo questo effetto", b->kind != GlitchDsp::chance, view.solo == b->kind);
            m.addSeparator();
            m.addItem (3, "Elimina (Canc)");
            menu (m, [id] (GlitchEditor& e, int r)
            {
                const auto* q = e.view.s[e.scene()].find (id); if (q == nullptr) return;
                if (r == 2) { const int k = q->kind; e.p.changeBank ([k] (Bank& x) { x.solo = (uint8) (x.solo == k ? 0 : k); }); e.reload(); return; }
                e.edit ([&] (Bank& x)
                {
                    auto& s = x.s[e.scene()]; auto* t = s.find (id); if (t == nullptr) return;
                    s.origin = -1;
                    if (r == 3) s.remove (id);
                    else if (r == 1) GlitchDsp::randomSound (*t, e.rng);
                    else { const auto& br = s.brush[r - 10]; t->kind = br.kind; std::copy (std::begin (br.v), std::end (br.v), t->v); std::copy (std::begin (br.gate), std::end (br.gate), t->gate); }
                });
            });
        }

        // ------------------------------------------------------------ pulsanti
        struct SceneButton : public TextButton
        {
            std::function<void()> onMenu;
            void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; } TextButton::mouseDown (e); }
            void mouseUp (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) TextButton::mouseUp (e); }
        };
        /** Tasto dal vivo: suona finche' resta premuto (mouse, tocco o barra spaziatrice). */
        struct Pad : public Button
        {
            Pad() : Button ({}) {}
            int kind = 1;
            std::function<void (bool)> onHold;
            std::function<void()> onMenu;
            void show (bool sel, bool hold, bool never) { if (sel != chosen || hold != lit || never != off) { chosen = sel; lit = hold; off = never; repaint(); } }
            void sounding (bool s) { if (s != live) { live = s; repaint(); } }
            void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; } Button::mouseDown (e); }
            void mouseUp (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) Button::mouseUp (e); }
            void buttonStateChanged() override { if (const bool d = isDown(); d != was) { was = d; if (onHold) onHold (d); } }
            void paintButton (Graphics& g, bool hot, bool) override
            {
                using namespace Palette;
                const auto r = getLocalBounds().toFloat().reduced (1.5f);
                const float rad = 10.0f;
                if (live) g.setGradientFill (ColourGradient (measureLight, 0, r.getY(), measureDeep, 0, r.getBottom(), false));
                else if (lit) g.setGradientFill (ColourGradient (accentLight, 0, r.getY(), accentDeep, 0, r.getBottom(), false));
                else g.setGradientFill (ColourGradient (Colour (hot ? 0xff332b47 : 0xff262036), 0, r.getY(), Colour (0xff15111f), 0, r.getBottom(), false));
                g.fillRoundedRectangle (r, rad);
                g.setColour (chosen ? accentLight : outline.brighter (hot ? 0.4f : 0.1f)); g.drawRoundedRectangle (r, rad, chosen ? 1.8f : 1.0f);
                if (hasKeyboardFocus (false)) PluginLook::focusRing (g, r.reduced (2.5f), rad - 2.0f);
                const auto ink = live ? Colours::white : lit ? Colour (PluginLook::inkOnLit) : chosen ? accentLight : Palette::text;
                GlitchArt::drawIcon (g, kind, Rectangle<float> (20, 20).withCentre ({ r.getCentreX(), r.getY() + 17.0f }), ink);
                g.setColour (live || lit ? ink : Palette::text); g.setFont (uiFont (12.5f, chosen ? Font::bold : Font::plain));
                g.drawFittedText (GlitchDsp::kinds()[(size_t) kind].name, r.withTop (r.getBottom() - 21.0f).reduced (2.0f, 0.0f).toNearestInt(), Justification::centred, 1, 0.8f);
                if (off) { g.setColour (textDim.withAlpha (0.8f)); g.fillRoundedRectangle (Rectangle<float> (8, 2).withCentre ({ r.getRight() - 10.0f, r.getY() + 9.0f }), 1.0f); }   // mai scelto a caso
            }
            bool chosen = false, lit = false, live = false, off = false, was = false;
        };

        // ------------------------------------------------------------ schemi pronti
        struct List : public Component, public SettableTooltipClient
        {
            explicit List (GlitchEditor& e) : ed (e) { setWantsKeyboardFocus (true); setTitle ("Schemi pronti"); setMouseCursor (MouseCursor::PointingHandCursor); }
            int count() const { return (int) GlitchDsp::factories().size(); }
            Rectangle<float> row (int i) const { const float h = (float) getHeight() / (float) count(); return { 0.0f, h * (float) i, (float) getWidth(), h }; }
            int at (float y) const { return jlimit (0, count() - 1, (int) (y * (float) count() / (float) jmax (1, getHeight()))); }
            String getTooltip() override { return hot >= 0 ? GlitchDsp::factories()[(size_t) hot].tip + "\nClic: lo mette nella scena scelta (Annulla per tornare indietro)." : String(); }
            void setHot (int i) { if (i == hot) return; for (int q : { hot, i }) if (q >= 0) repaint (row (q).getSmallestIntegerContainer()); hot = i; }
            void mouseMove (const MouseEvent& e) override { setHot (at (e.position.y)); }
            void mouseExit (const MouseEvent&) override { setHot (-1); }
            void mouseDown (const MouseEvent& e) override { load (at (e.position.y)); }
            void load (int i) { ed.selected = 0; ed.edit ([this, i] (Bank& b) { GlitchDsp::loadFactory (b, ed.scene(), i); }); }
            void focusGained (FocusChangeType) override { repaint(); }
            void focusLost (FocusChangeType) override { repaint(); }
            bool keyPressed (const KeyPress& k) override
            {
                const int d = k.isKeyCode (KeyPress::downKey) ? 1 : k.isKeyCode (KeyPress::upKey) ? -1 : 0;
                if (d == 0) return false;
                const int now = ed.view.s[ed.scene()].origin;
                load (now < 0 || now >= count() ? 0 : (now + d + count()) % count());
                return true;
            }
            void paint (Graphics& g) override
            {
                using namespace Palette;
                const int now = ed.view.s[ed.scene()].origin;
                for (int i = 0; i < count(); ++i)
                {
                    const auto r = row (i);
                    if (! g.clipRegionIntersects (r.getSmallestIntegerContainer())) continue;
                    if (i == now) { g.setGradientFill (ColourGradient (accentLight, 0, r.getY(), accent, 0, r.getBottom(), false)); g.fillRoundedRectangle (r.reduced (1.0f, 0.5f), r.getHeight() * 0.45f); }
                    else if (i == hot) { g.setColour (accent.withAlpha (0.16f)); g.fillRoundedRectangle (r.reduced (1.0f, 0.5f), r.getHeight() * 0.45f); }
                    g.setColour (i == now ? Colour (PluginLook::inkOnLit) : i == hot ? text : text.withAlpha (0.82f));
                    g.setFont (uiFont (13.5f, i == now ? Font::bold : Font::plain));
                    g.drawText (GlitchDsp::factories()[(size_t) i].name, r.withTrimmedLeft (12.0f), Justification::centredLeft, false);
                }
                if (hasKeyboardFocus (false)) { g.setColour (focus); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.8f), 8.0f, 1.4f); }
            }
            GlitchEditor& ed;
            int hot = -1;
        };

        // ------------------------------------------------------------ livelli dei passi di "Taglia"
        struct Steps : public Component, public SettableTooltipClient
        {
            explicit Steps (GlitchEditor& e) : ed (e) { setTooltip (u8"Livello di ogni passo: disegna con il mouse. Doppio clic: tutti al massimo."); setTitle ("Livelli dei passi"); }
            int count() const { const auto* b = ed.target (ed.view); return b != nullptr ? jlimit (1, 16, roundToInt (b->v[1])) : 1; }
            Rectangle<float> inner() const { return getLocalBounds().toFloat().reduced (6.0f, 6.0f); }
            void set (const MouseEvent& e)
            {
                const auto r = inner(); const int n = count(), i = jlimit (0, n - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) n));
                const auto v = (uint8) jlimit (0, 100, roundToInt ((r.getBottom() - e.position.y) / r.getHeight() * 100.0f));
                ed.p.changeBank ([&] (Bank& b) { if (auto* t = ed.target (b)) t->gate[i] = v; });
                refreshAll();
            }
            void refreshAll() { ed.view = ed.p.copyBank(); ed.seenVersion = ed.p.version.load(); repaint(); ed.line.repaint(); }
            void mouseDown (const MouseEvent& e) override { ed.pushUndo(); set (e); }
            void mouseDrag (const MouseEvent& e) override { set (e); }
            void mouseDoubleClick (const MouseEvent&) override { ed.p.changeBank ([this] (Bank& b) { if (auto* t = ed.target (b)) for (auto& g : t->gate) g = 100; }); refreshAll(); }
            void paint (Graphics& g) override
            {
                using namespace Palette;
                const auto b = getLocalBounds().toFloat(), r = inner();
                PluginLook::panelBox (g, b);
                const auto* t = ed.target (ed.view); if (t == nullptr) return;
                const int n = count();
                Path wave; wave.startNewSubPath (r.getX(), r.getBottom());
                const float w = r.getWidth() / (float) n, e = jmin (6.0f, w * 0.22f);
                for (int i = 0; i < n; ++i)
                {
                    const float x = r.getX() + w * (float) i, y = r.getBottom() - r.getHeight() * jmax (0.02f, (float) t->gate[i] * 0.01f), mid = x + w * 0.5f;
                    const float open = w * jlimit (0.45f, 0.94f, 0.25f + 0.75f * t->v[2] * 0.01f) * 0.5f;
                    const float a = mid - open, z = mid + open, base = r.getBottom();
                    wave.lineTo (a, base); wave.cubicTo (a + e * 0.5f, base, a, y, a + e, y); wave.lineTo (z - e, y); wave.cubicTo (z, y, z - e * 0.5f, base, z, base);
                }
                wave.lineTo (r.getRight(), r.getBottom()); wave.closeSubPath();
                g.setGradientFill (ColourGradient (accentLight, 0, r.getY(), accentDeep.withAlpha (0.55f), 0, r.getBottom(), false));
                g.fillPath (wave);
            }
            GlitchEditor& ed;
        };

        // ------------------------------------------------------------ linea del tempo
        struct Line : public Component, public SettableTooltipClient
        {
            static constexpr float rulerH = 24.0f;
            explicit Line (GlitchEditor& e) : ed (e) { setWantsKeyboardFocus (true); setTitle ("Linea del tempo"); }
            const Scene& sc() const { return ed.view.s[ed.scene()]; }
            Rectangle<float> grid() const { return getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedTop (rulerH).withTrimmedBottom (8.0f); }
            float laneH() const { return grid().getHeight() / (float) GlitchDsp::numLanes; }
            float xOf (float step) const { const auto r = grid(); return r.getX() + r.getWidth() * step / (float) sc().steps(); }
            Rectangle<float> boundsOf (const Block& b) const
            {
                const auto r = grid();
                return Rectangle<float>::leftTopRightBottom (xOf ((float) b.start), r.getY() + laneH() * (float) b.lane, xOf ((float) b.end()), r.getY() + laneH() * (float) (b.lane + 1)).reduced (1.5f, 3.0f);
            }
            int stepAt (float x) const { const auto r = grid(); return jlimit (0, sc().steps() - 1, (int) std::floor ((x - r.getX()) / r.getWidth() * (float) sc().steps())); }
            int laneAt (float y) const { return jlimit (0, GlitchDsp::numLanes - 1, (int) std::floor ((y - grid().getY()) / laneH())); }
            const Block* hit (Point<float> q) const { const auto& s = sc(); for (int i = 0; i < s.count; ++i) if (boundsOf (s.b[i]).expanded (1.5f, 3.0f).contains (q)) return s.b + i; return nullptr; }
            enum Zone { empty, body, left, right };
            Zone zone (const Block& b, float x) const { const auto r = boundsOf (b); const float e = jmin (9.0f, r.getWidth() * 0.25f); return x < r.getX() + e ? left : x > r.getRight() - e ? right : body; }

            String getTooltip() override
            {
                const auto* b = hit (getMouseXYRelative().toFloat());
                const auto& k = GlitchDsp::kinds();
                if (b == nullptr) return String (u8"Trascina per aggiungere \u00ab") + k[(size_t) ed.brush].name + String (u8"\u00bb. Le quattro piste possono sovrapporsi: la voce le attraversa dall'alto in basso.");
                return k[(size_t) b->kind].name + ": " + k[(size_t) b->kind].tip + "\nTrascina per spostare, i bordi per allungare. Rotella: quanto effetto. Ctrl+trascina: copia. Doppio clic: elimina.";
            }

            // ---- gesti
            void mouseMove (const MouseEvent& e) override
            {
                const auto* b = hit (e.position);
                const auto z = b == nullptr ? empty : zone (*b, e.position.x);
                setMouseCursor (z == left || z == right ? MouseCursor::LeftRightResizeCursor : z == body ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
                setHot (b != nullptr ? b->id : 0);
            }
            void mouseExit (const MouseEvent&) override { setHot (0); }
            void setHot (int id)
            {
                if (id == hot) return;
                for (int q : { hot, id }) if (const auto* b = sc().find (q)) repaint (boundsOf (*b).expanded (4.0f).getSmallestIntegerContainer());
                hot = id;
            }
            void mouseDown (const MouseEvent& e) override
            {
                const auto* b = hit (e.position);
                drag = empty; dragging = false; made = false;
                if (e.mods.isPopupMenu()) { if (b != nullptr) { const int id = b->id; ed.select (id); ed.blockMenu (id); } return; }
                if (e.position.y < rulerH) { ed.select (0); return; }
                before = ed.p.copyBank(); base = before;
                from = stepAt (e.position.x); fromLane = laneAt (e.position.y);
                if (b == nullptr)
                {
                    if (e.getNumberOfClicks() > 1) { ed.select (0); return; }   // secondo clic su un blocco appena tolto: niente
                    Block n = base.s[ed.scene()].brush[ed.brush];
                    n.start = (uint8) from; n.len = 1; n.lane = (uint8) fromLane;
                    auto* t = base.add (ed.scene(), n);
                    if (t == nullptr) return;   // scena piena
                    dragId = t->id; drag = right; made = true; dragging = true;
                    apply (e);
                }
                else { dragId = b->id; drag = zone (*b, e.position.x); }
                ed.select (dragId);
            }
            void mouseDrag (const MouseEvent& e) override
            {
                if (drag == empty) return;
                if (! dragging && e.getDistanceFromDragStart() < 4) return;
                if (! dragging && drag == body && e.mods.isCtrlDown())
                {
                    if (const auto* o = base.s[ed.scene()].find (dragId)) { const Block c = *o; if (auto* t = base.add (ed.scene(), c)) dragId = t->id; }
                    ed.selected = dragId;
                }
                dragging = true;
                apply (e);
            }
            /** Riparte sempre dallo schema di quando si e' premuto: passando sopra a un altro blocco e tornando indietro, quello riappare. */
            void apply (const MouseEvent& e)
            {
                const auto r = grid();
                const int n = sc().steps(), now = stepAt (e.position.x), d = roundToInt ((e.position.x - e.mouseDownPosition.x) / r.getWidth() * (float) n), id = dragId, scene = ed.scene();
                ed.p.changeBank ([&] (Bank& b)
                {
                    const auto solo = b.solo; b = base; b.solo = solo;
                    auto& s = b.s[scene]; auto* t = s.find (id); if (t == nullptr) return;
                    s.origin = -1;
                    if (made)               { t->start = (uint8) jmin (from, now); t->len = (uint8) (std::abs (now - from) + 1); }
                    else if (drag == body)  { t->start = (uint8) jlimit (0, n - t->len, t->start + d); t->lane = (uint8) jlimit (0, GlitchDsp::numLanes - 1, t->lane + laneAt (e.position.y) - fromLane); }
                    else if (drag == left)  { const int en = t->end(), st = jlimit (0, en - 1, t->start + d); t->start = (uint8) st; t->len = (uint8) (en - st); }
                    else                    t->len = (uint8) jlimit (1, n - t->start, t->len + d);
                    b.carve (scene, id);
                });
                ed.reload();
            }
            void mouseUp (const MouseEvent&) override
            {
                if (dragging)
                {
                    if (ed.undoList.size() >= 40) ed.undoList.erase (ed.undoList.begin());
                    ed.undoList.push_back (std::make_unique<Bank> (before)); ed.redoList.clear(); ed.undoBtn.setEnabled (true);
                }
                drag = empty; dragging = false;
            }
            void mouseDoubleClick (const MouseEvent& e) override { if (const auto* b = hit (e.position); b != nullptr && ! made && ! e.mods.isPopupMenu()) removeBlock (b->id); }
            void removeBlock (int id) { ed.edit ([this, id] (Bank& b) { b.s[ed.scene()].remove (id); b.s[ed.scene()].origin = -1; }); }
            void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
            {
                const auto* b = hit (e.position);
                if (b == nullptr || w.deltaY == 0.0f) { Component::mouseWheelMove (e, w); return; }
                const int id = b->id; const float d = w.deltaY > 0 ? 5.0f : -5.0f;
                if (const auto now = Time::getMillisecondCounter(); wheelId != id || now - wheelAt > 800) { ed.pushUndo(); wheelId = id; wheelAt = now; } else wheelAt = now;
                ed.p.changeBank ([&] (Bank& q) { if (auto* t = q.s[ed.scene()].find (id)) t->v[GlitchDsp::cMix] = jlimit (0.0f, 100.0f, std::round (t->v[GlitchDsp::cMix] / 5.0f) * 5.0f + d); });
                ed.selected = id; ed.reload();
            }
            void focusGained (FocusChangeType) override { repaint(); }
            void focusLost (FocusChangeType) override { repaint(); }
            bool keyPressed (const KeyPress& k) override
            {
                if (k == KeyPress ('z', ModifierKeys::ctrlModifier, 0)) { ed.undo(); return true; }
                if (k == KeyPress ('y', ModifierKeys::ctrlModifier, 0)) { ed.redo(); return true; }
                const auto& s = sc();
                if (k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) { if (ed.selected == 0) return false; removeBlock (ed.selected); return true; }
                if (k.isKeyCode (KeyPress::escapeKey) && ed.selected != 0) { ed.select (0); return true; }
                if (k.isKeyCode (KeyPress::returnKey) && ed.selected == 0 && s.count > 0) { ed.select (s.b[0].id); return true; }
                const int dx = k.isKeyCode (KeyPress::rightKey) ? 1 : k.isKeyCode (KeyPress::leftKey) ? -1 : 0, dy = k.isKeyCode (KeyPress::downKey) ? 1 : k.isKeyCode (KeyPress::upKey) ? -1 : 0;
                if ((dx == 0 && dy == 0) || ed.selected == 0) return false;
                const bool stretch = k.getModifiers().isShiftDown(); const int id = ed.selected, n = s.steps();
                ed.edit ([&] (Bank& b)
                {
                    auto& z = b.s[ed.scene()]; auto* t = z.find (id); if (t == nullptr) return;
                    z.origin = -1;
                    if (stretch) t->len = (uint8) jlimit (1, n - t->start, t->len + dx);
                    else { t->start = (uint8) jlimit (0, n - t->len, t->start + dx); t->lane = (uint8) jlimit (0, GlitchDsp::numLanes - 1, t->lane + dy); }
                    b.carve (ed.scene(), id);
                });
                return true;
            }

            // ---- movimento: solo con l'audio, e si ridisegna solo dove qualcosa cambia
            void advance (float dt, bool sounding)
            {
                auto& en = ed.p.engine;
                const float ui = en.uiPos.load (std::memory_order_relaxed), rate = en.uiRate.load (std::memory_order_relaxed), old = shown;
                shown += rate * dt;
                float err = ui - shown; err -= std::round (err);
                if (rate <= 0.0f || std::abs (err) > rate * 0.12f + 1.0e-4f) shown = ui; else shown += err * jmin (1.0f, dt * 6.0f);
                shown -= std::floor (shown);
                const auto& s = sc();
                for (int l = 0; l < GlitchDsp::numLanes; ++l)
                {
                    const int id = sounding ? en.uiPlaying[l].load (std::memory_order_relaxed) : 0;
                    if (id == playing[l]) continue;
                    for (int q : { id, playing[l] }) if (const auto* b = s.find (q)) repaint (boundsOf (*b).expanded (4.0f).getSmallestIntegerContainer());
                    playing[l] = id;
                }
                if (shown < old && old - shown > 0.02f) { repaint(); return; }
                const auto r = grid();
                const float a = r.getX() + r.getWidth() * old, z = r.getX() + r.getWidth() * shown;
                repaint (Rectangle<float>::leftTopRightBottom (jmin (a, z) - trail - 14.0f, 0.0f, jmax (a, z) + 8.0f, (float) getHeight()).getSmallestIntegerContainer());
            }

            void paint (Graphics& g) override
            {
                using namespace Palette;
                const auto all = getLocalBounds().toFloat(), r = grid();
                const auto& s = sc();
                const int n = s.steps();
                PluginLook::panelBox (g, all);
                // battiti alterni appena piu' chiari, righe sottili dei passi
                for (int b = 0; b < s.beats; ++b)
                {
                    const float x0 = xOf ((float) (b * s.divs)), x1 = xOf ((float) ((b + 1) * s.divs));
                    if (b % 2 == 0) { g.setColour (Colours::white.withAlpha (0.022f)); g.fillRect (Rectangle<float>::leftTopRightBottom (x0, r.getY(), x1, r.getBottom())); }
                    g.setColour (text.withAlpha (0.8f)); g.setFont (numberFont (14.0f, true));
                    g.drawText (String (b + 1), Rectangle<float> (x0 + 5.0f, 3.0f, 30.0f, rulerH - 4.0f), Justification::centredLeft, false);
                }
                for (int i = 0; i <= n; ++i)
                {
                    const bool beat = i % s.divs == 0;
                    g.setColour (Colours::white.withAlpha (beat ? 0.16f : 0.055f));
                    g.fillRect (Rectangle<float> (xOf ((float) i) - 0.5f, beat ? 6.0f : r.getY(), 1.0f, r.getBottom() - (beat ? 6.0f : r.getY())));
                }
                g.setColour (Colours::white.withAlpha (0.07f));
                for (int l = 1; l < GlitchDsp::numLanes; ++l) g.fillRect (Rectangle<float> (r.getX(), r.getY() + laneH() * (float) l - 0.5f, r.getWidth(), 1.0f));

                paintVoice (g, r);
                for (int i = 0; i < s.count; ++i) paintBlock (g, s.b[i]);
                if (s.count == 0)
                {
                    g.setColour (text.withAlpha (0.9f)); g.setFont (uiFont (17.0f));
                    g.drawFittedText (String (u8"Trascina qui per aggiungere \u00ab") + GlitchDsp::kinds()[(size_t) ed.brush].name + String (u8"\u00bb"), r.withTrimmedBottom (r.getHeight() * 0.5f).toNearestInt(), Justification::centredBottom, 1);
                    g.setColour (textDim); g.setFont (uiFont (14.0f));
                    g.drawFittedText ("oppure scegli uno schema pronto a sinistra, o premi Genera", r.withTrimmedTop (r.getHeight() * 0.5f + 6.0f).toNearestInt(), Justification::centredTop, 1);
                }
                // testina: linea chiara con una scia viola
                const float x = r.getX() + r.getWidth() * shown;
                if (ed.p.play->get())
                {
                    if (ed.glow() > 0.0f)
                    {
                        const auto tr = Rectangle<float>::leftTopRightBottom (jmax (r.getX(), x - trail), r.getY(), x, r.getBottom());
                        g.setGradientFill (ColourGradient (measureLight.withAlpha (0.0f), x - trail, 0, measureLight.withAlpha (0.20f), x, 0, false)); g.fillRect (tr);
                    }
                    g.setColour (Colours::white.withAlpha (0.92f)); g.fillRoundedRectangle (Rectangle<float> (x - 1.0f, 8.0f, 2.0f, r.getBottom() - 8.0f), 1.0f);
                    Path tip; tip.addTriangle (x - 5.0f, 4.0f, x + 5.0f, 4.0f, x, 11.0f); g.fillPath (tip);
                }
                if (hasKeyboardFocus (false)) { g.setColour (focus); g.drawRoundedRectangle (all.reduced (0.8f), 10.0f, 1.4f); }
            }
            /** Voce che entra (chiara) e voce che esce (viola piena), sull'ultimo giro. */
            void paintVoice (Graphics& g, Rectangle<float> r)
            {
                constexpr int N = GlitchDsp::Engine::columns;
                const auto area = g.getClipBounds().toFloat();
                const float dx = r.getWidth() / (float) N, mid = r.getCentreY(), hh = r.getHeight() * 0.47f;
                const int c0 = jlimit (0, N - 1, (int) ((area.getX() - r.getX()) / dx) - 2), c1 = jlimit (0, N - 1, (int) ((area.getRight() - r.getX()) / dx) + 2);
                auto level = [] (float a) { return jlimit (0.0f, 1.0f, std::pow (jmin (1.0f, a), 0.55f)); };
                auto draw = [&] (std::atomic<float>* w, Colour c)
                {
                    Path pth; bool some = false;
                    auto y = [&] (int i) { const float v = level (w[i].load (std::memory_order_relaxed)); some = some || v > 0.02f; return v * hh; };
                    pth.startNewSubPath (r.getX() + dx * (float) c0, mid);
                    for (int i = c0; i <= c1; ++i) pth.lineTo (r.getX() + dx * ((float) i + 0.5f), mid - y (i));
                    pth.lineTo (r.getX() + dx * (float) (c1 + 1), mid);
                    for (int i = c1; i >= c0; --i) pth.lineTo (r.getX() + dx * ((float) i + 0.5f), mid + y (i));
                    pth.closeSubPath();
                    if (some) { g.setColour (c); g.fillPath (pth); }
                };
                draw (ed.p.engine.waveIn, Colour (0x20ffffff));
                draw (ed.p.engine.waveOut, Palette::measure.withAlpha (0.29f));
            }
            void paintBlock (Graphics& g, const Block& b)
            {
                using namespace Palette;
                const auto r = boundsOf (b);
                if (! g.clipRegionIntersects (r.expanded (4.0f).getSmallestIntegerContainer())) return;
                const bool sel = b.id == ed.selected, over = b.id == hot, live = playing[b.lane] == b.id;
                const float am = ed.p.amount->get() * 0.01f;
                const bool ghost = (am < 0.9999f && GlitchDsp::Engine::rank (b, roundToInt (ed.p.seed->get())) >= am) || (ed.view.solo != 0 && ed.view.solo != b.kind);
                const float rad = jmin (11.0f, r.getWidth() * 0.4f), beats = (float) b.len / (float) sc().divs, k = ghost ? 0.30f : 1.0f;
                Path box; box.addRoundedRectangle (r, rad);
                g.setGradientFill (ColourGradient (Colour (live ? 0xff3a2470 : 0xff40250f).withAlpha (0.90f * k), 0, r.getY(), Colour (live ? 0xff1f1440 : 0xff221307).withAlpha (0.90f * k), 0, r.getBottom(), false));
                g.fillPath (box);
                {
                    // forma dell'effetto lungo il blocco; l'altezza segue il mix
                    Graphics::ScopedSaveState save (g);
                    g.reduceClipRegion (box);
                    const float top = 20.0f, h = r.getHeight() - top, mx = b.kind == GlitchDsp::echo ? b.v[GlitchDsp::cMix] * 0.01f * jmin (1.0f, 0.4f + b.v[5] * 0.006f) : b.v[GlitchDsp::cMix] * 0.01f;
                    const int pts = jlimit (12, 400, (int) (r.getWidth() * 0.6f));
                    Path sh; sh.startNewSubPath (r.getX(), r.getBottom());
                    for (int i = 0; i <= pts; ++i)
                    {
                        const float u = (float) i / (float) pts;
                        sh.lineTo (r.getX() + r.getWidth() * u, r.getBottom() - h * (0.05f + 0.93f * mx * GlitchArt::shape (b, jmin (0.9999f, u), beats, ed.p.tempo->get())));
                    }
                    sh.lineTo (r.getBottomRight()); sh.closeSubPath();
                    const auto c0 = live ? measureLight : accentLight, c1 = live ? measureDeep : accentDeep;
                    g.setGradientFill (ColourGradient (c0.withAlpha (0.95f * k), 0, r.getY() + top, c1.withAlpha (0.45f * k), 0, r.getBottom(), false));
                    g.fillPath (sh);
                }
                g.setColour ((sel ? Colours::white : live ? measureLight : over ? accentLight : accent.withAlpha (0.65f)).withMultipliedAlpha (ghost && ! sel ? 0.45f : 1.0f));
                g.strokePath (box, PathStrokeType (sel ? 2.0f : 1.2f));
                // segno e nome; se il blocco e' stretto resta il segno
                const auto ink = Colours::white.withAlpha (ghost ? 0.45f : 0.96f);
                const auto& name = GlitchDsp::kinds()[b.kind].name;
                const Font f (uiFont (12.5f, Font::bold));
                const float nw = GlyphArrangement::getStringWidth (f, name);
                const float ic = jmin (14.0f, r.getWidth() - 6.0f);
                const bool full = r.getWidth() >= nw + 28.0f, only = ! full && r.getWidth() >= nw + 8.0f;
                if (! only && ic > 9.0f) GlitchArt::drawIcon (g, b.kind, Rectangle<float> (ic, ic).withCentre ({ full ? r.getX() + 13.0f : r.getCentreX(), r.getY() + 11.0f }), ink);
                if (full || only) { g.setColour (ink); g.setFont (f); g.drawText (name, only ? r.withHeight (22.0f) : r.withTrimmedLeft (23.0f).withHeight (22.0f), only ? Justification::centred : Justification::centredLeft, false); }
                if (sel && r.getWidth() > 24.0f)
                    for (float x : { r.getX() + 4.0f, r.getRight() - 4.0f }) { g.setColour (Colours::white.withAlpha (0.85f)); g.fillRoundedRectangle (Rectangle<float> (2.5f, 18.0f).withCentre ({ x, r.getCentreY() + 8.0f }), 1.25f); }
            }

            static constexpr float trail = 46.0f;
            GlitchEditor& ed;
            Bank before, base;
            Zone drag = empty;
            bool dragging = false, made = false;
            int dragId = 0, from = 0, fromLane = 0, hot = 0, wheelId = 0, playing[GlitchDsp::numLanes] {};
            uint32 wheelAt = 0;
            float shown = 0.0f;
        };

        Glitch& p;
        Bank view;                                  // copia mostrata
        int selected = 0, brush = GlitchDsp::repeat, held = 0, shownKind = GlitchDsp::repeat, shownScene = -1, seenVersion = -1, lastPlaying = 0, shownSeed = -1;
        bool shownSel = false, loading = false, shownPlay = true;
        float shownAmount = -1.0f, shownBpm = -1.0f;
        Random rng;
        std::vector<std::unique_ptr<Bank>> undoList, redoList;
        std::unique_ptr<Scene> clip;
        std::vector<double> taps;
        ToggleButton *playBtn = nullptr, *loopBtn = nullptr, *waitBtn = nullptr;
        ComboBox *launchBox = nullptr, *modeBox = nullptr;
        Slider *tempo = nullptr, *swing = nullptr, *amount = nullptr, *vary = nullptr, *mix = nullptr, *smooth = nullptr, *out = nullptr, *seed = nullptr;
        Slider* val[GlitchDsp::numKinds][GlitchDsp::numVals] {};
        TextButton restartBtn, newBtn, mutateBtn, undoBtn, clearBtn, tapBtn, beatsBtn, divsBtn, dieBtn, soloBtn, copyBtn;
        SceneButton scenes[GlitchDsp::numScenes];
        Pad pads[GlitchDsp::numKinds];
        List list;
        Line line;
        Steps steps;
        Rectangle<int> listTitle, sceneLabel, launchLabel, padLabel, seedLabel, blockTitle, side, ownRow, comRow, tipArea;
    };

    inline AudioProcessorEditor* Glitch::createEditor() { return new GlitchEditor (*this); }
}
