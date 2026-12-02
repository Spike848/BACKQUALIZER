#pragma once
// Interfacce grafiche degli effetti compatibili Audition (incluso da AuditionEffects.h)

namespace AuditionFx
{
    //==============================================================================
    class EditorBase : public AudioProcessorEditor, private Timer
    {
    public:
        EditorBase (EffectBase& p, int w, int h) : AudioProcessorEditor (p), fx (p)
        {
            setSize (w, h);
            startTimerHz (20);
        }

        void paint (Graphics& g) override
        {
            g.fillAll (Palette::panel);
            g.setColour (Palette::outline);
            for (auto& r : sections) g.drawRoundedRectangle (r.toFloat(), 6.0f, 1.0f);
            g.setColour (Palette::textDim);
            g.setFont (FontOptions (12.0f));
            g.drawText (fx.info.audition ? "Compatibile con Adobe Audition: \"" + String (fx.info.name) + "\""
                                          : String ("Compatibile con i file di Equalizer APO (.txt)"), getLocalBounds().removeFromBottom (22).reduced (10, 0),
                        Justification::centredLeft);
            paintExtra (g);
        }

    protected:
        virtual void paintExtra (Graphics&) {}
        virtual void refresh() {}

        Slider& knob (AudioParameterFloat& p, const String& label, bool rotary = true)
        {
            auto* s = sliders.add (new Slider (rotary ? Slider::RotaryHorizontalVerticalDrag : Slider::LinearHorizontal,
                                               rotary ? Slider::TextBoxBelow : Slider::TextBoxRight));
            s->setTextBoxStyle (rotary ? Slider::TextBoxBelow : Slider::TextBoxRight, false, rotary ? 76 : 84, 20);
            s->setColour (Slider::textBoxTextColourId, Palette::fireYellow);
            s->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            attachments.add (new SliderParameterAttachment (p, *s));
            addAndMakeVisible (s);
            auto* l = labels.add (new Label ({}, label));
            l->setJustificationType (rotary ? Justification::centred : Justification::centredRight);
            l->setColour (Label::textColourId, Palette::text);
            l->setFont (FontOptions (13.0f));
            addAndMakeVisible (l);
            labelFor[s] = l;
            return *s;
        }

        ToggleButton& toggle (AudioParameterBool& p, const String& text)
        {
            auto* b = toggles.add (new ToggleButton (text));
            b->setColour (ToggleButton::tickColourId, Palette::fireOrange);
            b->setColour (ToggleButton::textColourId, Palette::text);
            buttonAttachments.add (new ButtonParameterAttachment (p, *b));
            addAndMakeVisible (b);
            return *b;
        }

        ComboBox& combo (AudioParameterChoice& p)
        {
            auto* c = combos.add (new ComboBox());
            c->addItemList (p.choices, 1);
            comboAttachments.add (new ComboBoxParameterAttachment (p, *c));
            addAndMakeVisible (c);
            return *c;
        }

        /** Posiziona una manopola con l'etichetta sotto. */
        void placeKnob (Slider& s, Rectangle<int> r)
        {
            auto* l = labelFor[&s];
            l->setBounds (r.removeFromBottom (18));
            s.setBounds (r);
        }

        /** Posiziona uno slider orizzontale con l'etichetta a sinistra. */
        void placeRow (Slider& s, Rectangle<int> r, int labelW = 150)
        {
            labelFor[&s]->setBounds (r.removeFromLeft (labelW));
            s.setBounds (r.reduced (6, 0));
        }

        Label* findLabelFor (Slider* s) { auto it = labelFor.find (s); return it != labelFor.end() ? it->second : nullptr; }

        static void drawGrMeter (Graphics& g, Rectangle<float> r, float grDb, float rangeDb = 30.0f)
        {
            g.setColour (Colour (0xff050304));
            g.fillRect (r);
            const float frac = jlimit (0.0f, 1.0f, -grDb / rangeDb);
            auto lit = r.withTrimmedLeft (r.getWidth() * (1.0f - frac));
            g.setGradientFill (ColourGradient (Palette::fireYellow, r.getX(), 0, Palette::fireRed, r.getRight(), 0, false));
            g.fillRect (lit);
            g.setColour (Palette::textDim);
            g.setFont (FontOptions (10.0f));
            g.drawText ("riduzione " + String (grDb, 1) + " dB", r.translated (0, r.getHeight() + 1).withHeight (12), Justification::centred);
        }

        static void drawLed (Graphics& g, Rectangle<float> r, bool on, Colour c)
        {
            g.setColour (on ? c : Colour (0xff1a0d0d));
            g.fillRect (r);
            g.setColour (Palette::outline);
            g.drawRect (r);
        }

        EffectBase& fx;
        Array<Rectangle<int>> sections;
        float peakHoldA = 0, peakHoldB = 0, peakHoldC = 0, peakHoldD = 0;

    private:
        void timerCallback() override
        {
            refresh();
            repaint();
        }

        OwnedArray<Slider> sliders;
        OwnedArray<Label> labels;
        OwnedArray<ToggleButton> toggles;
        OwnedArray<ComboBox> combos;
        OwnedArray<SliderParameterAttachment> attachments;
        OwnedArray<ButtonParameterAttachment> buttonAttachments;
        OwnedArray<ComboBoxParameterAttachment> comboAttachments;
    protected:
        std::map<Slider*, Label*> labelFor;
    };

    //==============================================================================
    class CompressorEditor : public EditorBase
    {
    public:
        explicit CompressorEditor (Compressor& c) : EditorBase (c, 560, 280), p (c)
        {
            rows = { &knob (*c.threshold, "Soglia:", false), &knob (*c.ratio, "Rapporto:", false), &knob (*c.attack, "Attacco:", false),
                     &knob (*c.release, "Rilascio:", false), &knob (*c.outGain, "Guadagno di output:", false) };
            resized();
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            r.removeFromBottom (18);
            meter = r.removeFromBottom (26).withTrimmedLeft (150).reduced (6, 4).toFloat();
            for (auto* s : rows) placeRow (*s, r.removeFromTop (40));
        }
        void paintExtra (Graphics& g) override { drawGrMeter (g, meter.withHeight (10), p.meterA.load()); }
    private:
        Compressor& p;
        std::vector<Slider*> rows;
        Rectangle<float> meter;
    };

    //==============================================================================
    class LimiterEditor : public EditorBase
    {
    public:
        explicit LimiterEditor (HardLimiter& l) : EditorBase (l, 560, 330), p (l)
        {
            peakBtn.setRadioGroupId (77); tpBtn.setRadioGroupId (77);
            for (auto* b : { &peakBtn, &tpBtn })
            {
                b->setColour (ToggleButton::tickColourId, Palette::fireOrange);
                addAndMakeVisible (b);
            }
            peakBtn.onClick = [this] { if (peakBtn.getToggleState()) *p.truePeak = false; };
            tpBtn.onClick   = [this] { if (tpBtn.getToggleState())   *p.truePeak = true; };
            rows = { &knob (*l.ceiling, "Ampiezza massima:", false), &knob (*l.boost, "Incrementa input:", false),
                     &knob (*l.lookahead, "Tempo look-ahead:", false), &knob (*l.release, "Tempo di rilascio:", false) };
            linkBtn = &toggle (*l.link, "Collega canali");
            refresh();
            resized();
        }
        void refresh() override
        {
            const bool tp = p.truePeak->get();
            peakBtn.setToggleState (! tp, dontSendNotification);
            tpBtn.setToggleState (tp, dontSendNotification);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            r.removeFromBottom (18);
            auto top = r.removeFromTop (28).withSizeKeepingCentre (260, 28);
            peakBtn.setBounds (top.removeFromLeft (110));
            tpBtn.setBounds (top);
            for (auto* s : rows) placeRow (*s, r.removeFromTop (40));
            auto bottom = r.removeFromTop (30);
            linkBtn->setBounds (bottom.removeFromLeft (bottom.getWidth() / 2).withTrimmedLeft (150));
            meter = bottom.reduced (6, 8).toFloat();
        }
        void paintExtra (Graphics& g) override { drawGrMeter (g, meter.withHeight (10), p.meterA.load(), 20.0f); }
    private:
        HardLimiter& p;
        ToggleButton peakBtn { "Picco" }, tpBtn { "Picco effettivo" };
        ToggleButton* linkBtn = nullptr;
        std::vector<Slider*> rows;
        Rectangle<float> meter;
    };

    //==============================================================================
    class DynamicsEditor : public EditorBase
    {
    public:
        explicit DynamicsEditor (Dynamics& d) : EditorBase (d, 700, 520), p (d)
        {
            gateT = &toggle (*d.gateOn, "Controllo gate automatico");
            compT = &toggle (*d.compOn, "Compressore");
            expT  = &toggle (*d.expOn, "Espansore");
            limT  = &toggle (*d.limOn, "Limitatore");
            gThr = &knob (*d.gateThr, "Soglia");   gAtk = &knob (*d.gateAtk, "Attacco");
            gRel = &knob (*d.gateRel, "Rilascio"); gHold = &knob (*d.gateHold, "Blocco");
            cThr = &knob (*d.compThr, "Soglia");   cRat = &knob (*d.compRatio, "Rapporto");
            cAtk = &knob (*d.compAtk, "Attacco");  cRel = &knob (*d.compRel, "Rilascio");
            cMk  = &knob (*d.compMakeup, "Make-up");
            eThr = &knob (*d.expThr, "Soglia");    eRat = &knob (*d.expRatio, "Rapporto");
            lThr = &knob (*d.limThr, "Soglia");    lRel = &knob (*d.limRel, "Rilascio");
            resized();
        }

        void resized() override
        {
            sections.clear();
            auto r = getLocalBounds().reduced (10);
            r.removeFromBottom (18);
            const int colW = r.getWidth() / 3;
            auto c1 = r.removeFromLeft (colW).reduced (4);
            auto c2 = r.removeFromLeft (colW).reduced (4);
            auto c3 = r.reduced (4);
            sections.add (c1); sections.add (c2); sections.add (c3);

            auto grid = [this] (Rectangle<int> area, std::initializer_list<Slider*> ks)
            {
                const int kw = area.getWidth() / 2, kh = 96;
                int i = 0;
                for (auto* k : ks)
                {
                    placeKnob (*k, Rectangle<int> (area.getX() + (i % 2) * kw, area.getY() + (i / 2) * kh, kw, kh).reduced (4));
                    ++i;
                }
            };

            c1.reduce (6, 6);
            gateT->setBounds (c1.removeFromTop (26));
            leds = c1.removeFromTop (26).withSizeKeepingCentre (90, 14).toFloat();
            c1.removeFromTop (8);
            grid (c1, { gThr, gAtk, gRel, gHold });

            c2.reduce (6, 6);
            compT->setBounds (c2.removeFromTop (26));
            compMeter = c2.removeFromTop (32).reduced (10, 4).withHeight (10).toFloat();
            c2.removeFromTop (8);
            grid (c2, { cThr, cRat, cAtk, cRel, cMk });

            c3.reduce (6, 6);
            auto top = c3.removeFromTop (c3.getHeight() / 2);
            expT->setBounds (top.removeFromTop (26));
            expMeter = top.removeFromTop (32).reduced (10, 4).withHeight (10).toFloat();
            grid (top, { eThr, eRat });
            limT->setBounds (c3.removeFromTop (26));
            limLed = c3.removeFromTop (24).withSizeKeepingCentre (30, 14).toFloat();
            grid (c3, { lThr, lRel });
        }

        void paintExtra (Graphics& g) override
        {
            const int st = (int) p.meterA.load();
            const bool gOn = p.gateOn->get();
            auto l = leds;
            const float w = l.getWidth() / 3.0f;
            drawLed (g, l.removeFromLeft (w).reduced (2, 0), gOn && st == 1, Palette::fireYellow);   // aperto
            drawLed (g, l.removeFromLeft (w).reduced (2, 0), gOn && st == 2, Palette::fireOrange);   // attacco
            drawLed (g, l.reduced (2, 0), gOn && st == 3, Palette::fireRed);                         // rilascio
            g.setColour (Palette::textDim);
            g.setFont (FontOptions (10.0f));
            g.drawText ("aperto  attacco  rilascio", leds.translated (0, 14).withHeight (12).expanded (20, 0), Justification::centred);
            drawGrMeter (g, compMeter, p.meterB.load());
            drawGrMeter (g, expMeter, p.meterC.load(), 60.0f);
            drawLed (g, limLed, p.limOn->get() && p.meterD.load() > 0.5f, Palette::fireRed);
        }

    private:
        Dynamics& p;
        ToggleButton *gateT, *compT, *expT, *limT;
        Slider *gThr, *gAtk, *gRel, *gHold, *cThr, *cRat, *cAtk, *cRel, *cMk, *eThr, *eRat, *lThr, *lRel;
        Rectangle<float> leds, compMeter, expMeter, limLed;
    };

    //==============================================================================
    class EQEditor : public EditorBase
    {
    public:
        explicit EQEditor (ParametricEQ& e) : EditorBase (e, 900, 600), p (e)
        {
            master = &knob (*e.masterGain, "Guadagno", false);
            master->setSliderStyle (Slider::LinearVertical);
            master->setTextBoxStyle (Slider::TextBoxBelow, false, 70, 20);

            auto col = [this] (const String& name, AudioParameterBool* on, AudioParameterFloat* f, AudioParameterFloat* g,
                               AudioParameterFloat* q, AudioParameterFloat* w, AudioParameterChoice* ch)
            {
                Column c;
                c.on = &toggle (*on, name);
                c.freq = bar (*f);
                if (g != nullptr) c.gain = bar (*g);
                if (q != nullptr) c.q = bar (*q);
                if (w != nullptr) c.width = bar (*w);
                if (ch != nullptr) c.choice = &combo (*ch);
                columns.push_back (c);
            };
            col ("HP", e.hpOn, e.hpFreq, nullptr, nullptr, nullptr, e.hpSlope);
            col ("L", e.lsOn, e.lsFreq, e.lsGain, nullptr, nullptr, e.lsOrder);
            for (int b = 0; b < ParametricEQ::numBands; ++b)
                col (String (b + 1), e.bOn[b], e.bFreq[b], e.bGain[b], e.bQ[b], e.bWidth[b], nullptr);
            col ("H", e.hsOn, e.hsFreq, e.hsGain, nullptr, nullptr, e.hsOrder);
            col ("PB", e.lpOn, e.lpFreq, nullptr, nullptr, nullptr, e.lpSlope);

            qBtn.setRadioGroupId (91); wBtn.setRadioGroupId (91);
            for (auto* b : { &qBtn, &wBtn }) { b->setColour (ToggleButton::tickColourId, Palette::fireOrange); addAndMakeVisible (b); }
            qBtn.onClick = [this] { if (qBtn.getToggleState()) *p.constQ = true; };
            wBtn.onClick = [this] { if (wBtn.getToggleState()) *p.constQ = false; };
            quiet = &toggle (*e.ultraQuiet, "Ultrasilenzioso");
            r30.setRadioGroupId (92); r96.setRadioGroupId (92);
            for (auto* b : { &r30, &r96 }) { b->setColour (ToggleButton::tickColourId, Palette::fireOrange); addAndMakeVisible (b); }
            r30.onClick = [this] { if (r30.getToggleState()) *p.range30 = true; };
            r96.onClick = [this] { if (r96.getToggleState()) *p.range30 = false; };
            for (auto* t : { &rowF, &rowG, &rowQ })
            {
                t->setColour (Label::textColourId, Palette::textDim);
                t->setJustificationType (Justification::centredRight);
                addAndMakeVisible (t);
            }
            refresh();
            resized();
        }

        void refresh() override
        {
            const bool cq = p.constQ->get();
            qBtn.setToggleState (cq, dontSendNotification);
            wBtn.setToggleState (! cq, dontSendNotification);
            r30.setToggleState (p.range30->get(), dontSendNotification);
            r96.setToggleState (! p.range30->get(), dontSendNotification);
            rowQ.setText (cq ? "Q" : "Larghezza", dontSendNotification);
            for (auto& c : columns)
            {
                if (c.q != nullptr) c.q->setVisible (cq);
                if (c.width != nullptr) c.width->setVisible (! cq);
                const bool on = c.on->getToggleState();
                for (auto* s : { c.freq, c.gain, c.q, c.width })
                    if (s != nullptr) s->setAlpha (on ? 1.0f : 0.45f);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            r.removeFromBottom (18);
            auto bottom = r.removeFromBottom (30);
            auto rest = bottom;
            rest.removeFromLeft (150);
            qBtn.setBounds (rest.removeFromLeft (60)); wBtn.setBounds (rest.removeFromLeft (110));
            quiet->setBounds (rest.removeFromLeft (150));
            rest.removeFromLeft (30);
            r30.setBounds (rest.removeFromLeft (80)); r96.setBounds (rest.removeFromLeft (80));

            auto table = r.removeFromBottom (150);
            auto head = table.removeFromLeft (80);
            rowF.setBounds (head.removeFromTop (28)); rowG.setBounds (head.removeFromTop (28)); rowQ.setBounds (head.removeFromTop (28));
            const int cw = table.getWidth() / (int) columns.size();
            for (auto& c : columns)
            {
                auto cr = table.removeFromLeft (cw).reduced (3, 0);
                c.freq->setBounds (cr.removeFromTop (28).reduced (0, 2));
                auto gr = cr.removeFromTop (28).reduced (0, 2);
                if (c.gain != nullptr) c.gain->setBounds (gr);
                auto qr = cr.removeFromTop (28).reduced (0, 2);
                if (c.q != nullptr) c.q->setBounds (qr);
                if (c.width != nullptr) c.width->setBounds (qr);
                if (c.choice != nullptr) c.choice->setBounds (c.gain == nullptr ? gr : qr);
                c.on->setBounds (cr.removeFromTop (30).withSizeKeepingCentre (54, 26));
            }

            r.removeFromBottom (8);
            auto left = r.removeFromLeft (80);
            placeKnob (*master, left.withTrimmedTop (4));
            if (auto* l = findLabelFor (master)) l->setBounds (left.removeFromTop (18));
            master->setBounds (left.withTrimmedTop (22));
            graph = r;
        }

        void paintExtra (Graphics& g) override
        {
            auto gr = graph.toFloat();
            g.setColour (Colour (0xff070405));
            g.fillRect (gr);
            g.setColour (Palette::outline);
            g.drawRect (gr);

            const float range = p.range30->get() ? 15.0f : 48.0f;
            g.setFont (FontOptions (10.0f));
            for (double f : { 30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
            {
                const float x = xFor (f);
                g.setColour (Palette::outline.withAlpha (0.7f));
                g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
                g.setColour (Palette::textDim);
                if (x < gr.getRight() - 40)
                    g.drawText (f >= 1000 ? String (f / 1000.0) + "k" : String ((int) f), Rectangle<float> (x - 15, gr.getBottom() - 13, 30, 12), Justification::centred);
            }
            for (float d = -range; d <= range + 0.1f; d += (range > 20 ? 12.0f : 5.0f))
            {
                const float y = yFor (d, range);
                g.setColour (d == 0 ? Palette::textDim.withAlpha (0.6f) : Palette::outline.withAlpha (0.5f));
                g.drawHorizontalLine ((int) y, gr.getX(), gr.getRight());
                g.setColour (Palette::textDim);
                const float ly = jlimit (gr.getY() + 1.0f, gr.getBottom() - 13.0f, y - 6.0f);
                g.drawText (String ((int) d), Rectangle<float> (gr.getRight() - 28, ly, 26, 12), Justification::centredRight);
            }

            // curva (ricalcolata solo quando cambia qualcosa)
            std::vector<float> snap;
            for (auto* prm : p.getParameters()) snap.push_back (prm->getValue());
            if (snap != curveSnap || graph != curveArea)
            {
                curveSnap = snap; curveArea = graph;
                const double sr = jmax (44100.0, p.getSampleRateForUi());
                auto filters = p.design (sr);
                const double master = p.masterGain->get();
                curve.clear();
                for (float x = gr.getX(); x <= gr.getRight(); x += 1.0f)
                {
                    const double f = freqFor (x);
                    std::complex<double> h (1.0, 0.0);
                    const double w = MathConstants<double>::twoPi * jmin (f, sr * 0.499) / sr;
                    for (auto& q : filters) h *= q.response (w);
                    const float y = yFor ((float) (20.0 * std::log10 (jmax (1.0e-9, std::abs (h))) + master), range);
                    const float yc = jlimit (gr.getY(), gr.getBottom(), y);
                    if (x == gr.getX()) curve.startNewSubPath (x, yc); else curve.lineTo (x, yc);
                }
            }
            g.setColour (Palette::fireOrange.withAlpha (0.12f));
            {
                Path fill (curve);
                fill.lineTo (gr.getRight(), yFor (0.0f, range));
                fill.lineTo (gr.getX(), yFor (0.0f, range));
                fill.closeSubPath();
                g.fillPath (fill);
            }
            g.setColour (Palette::fireOrange);
            g.strokePath (curve, PathStrokeType (2.0f));

            // punti trascinabili
            g.setFont (FontOptions (11.0f, Font::bold));
            std::vector<Rectangle<float>> usedLabels;
            for (int i = 0; i < (int) columns.size(); ++i)
            {
                auto pt = nodePos (i, range);
                const bool on = columns[(size_t) i].on->getToggleState();
                g.setColour (on ? Palette::fireYellow : Palette::textDim.withAlpha (0.5f));
                g.fillRect (Rectangle<float> (7, 7).withCentre (pt));
                // etichetta sopra il punto; se si sovrappone a un'altra la sposta più in alto
                auto lr = Rectangle<float> (22, 12).withCentre (pt.translated (0, -12));
                for (int tries = 0; tries < 4; ++tries)
                {
                    bool hit = false;
                    for (auto& u : usedLabels) if (u.intersects (lr)) { hit = true; break; }
                    if (! hit) break;
                    lr = lr.translated (0, -12);
                }
                usedLabels.push_back (lr);
                g.drawText (columns[(size_t) i].on->getButtonText(), lr, Justification::centred);
            }
        }

        void mouseDown (const MouseEvent& e) override
        {
            dragging = -1;
            if (! graph.contains (e.getPosition())) return;
            const float range = p.range30->get() ? 15.0f : 48.0f;
            float best = 12.0f;
            for (int i = 0; i < (int) columns.size(); ++i)
            {
                const float d = nodePos (i, range).getDistanceFrom (e.position);
                if (d < best) { best = d; dragging = i; }
            }
            if (dragging >= 0)
            {
                auto& c = columns[(size_t) dragging];
                if (! c.on->getToggleState()) c.on->setToggleState (true, sendNotification);   // come Audition: trascinare attiva la banda
                param (c.freq)->beginChangeGesture();
                if (c.gain != nullptr) param (c.gain)->beginChangeGesture();
            }
        }

        void mouseDrag (const MouseEvent& e) override
        {
            if (dragging < 0) return;
            auto& c = columns[(size_t) dragging];
            const float range = p.range30->get() ? 15.0f : 48.0f;
            EffectBase::setReal (*param (c.freq), (float) freqFor (jlimit ((float) graph.getX(), (float) graph.getRight(), e.position.x)));
            if (c.gain != nullptr)
            {
                const float db = jmap (e.position.y, (float) graph.getY(), (float) graph.getBottom(), range, -range);
                EffectBase::setReal (*param (c.gain), jlimit (-range, range, db));
            }
        }

        void mouseUp (const MouseEvent&) override
        {
            if (dragging < 0) return;
            auto& c = columns[(size_t) dragging];
            param (c.freq)->endChangeGesture();
            if (c.gain != nullptr) param (c.gain)->endChangeGesture();
            dragging = -1;
        }

        void mouseDoubleClick (const MouseEvent& e) override
        {
            const float range = p.range30->get() ? 15.0f : 48.0f;
            for (int i = 0; i < (int) columns.size(); ++i)
                if (nodePos (i, range).getDistanceFrom (e.position) < 12.0f)
                {
                    auto& c = columns[(size_t) i];
                    c.on->setToggleState (! c.on->getToggleState(), sendNotification);   // doppio clic: attiva/disattiva banda
                    return;
                }
        }

        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
        {
            const float range = p.range30->get() ? 15.0f : 48.0f;
            for (int i = 0; i < (int) columns.size(); ++i)
            {
                auto& c = columns[(size_t) i];
                if (c.q == nullptr || nodePos (i, range).getDistanceFrom (e.position) > 14.0f) continue;
                auto* prm = param (p.constQ->get() ? c.q : c.width);
                const float factor = w.deltaY > 0 ? 1.1f : 1.0f / 1.1f;
                EffectBase::setReal (*prm, prm->get() * (p.constQ->get() ? factor : 1.0f / factor));
                return;
            }
        }

    private:
        struct Column { ToggleButton* on = nullptr; Slider *freq = nullptr, *gain = nullptr, *q = nullptr, *width = nullptr; ComboBox* choice = nullptr; };

        Slider* bar (AudioParameterFloat& prm)
        {
            auto& s = knob (prm, {}, false);
            s.setSliderStyle (Slider::LinearBar);
            s.setColour (Slider::trackColourId, Palette::fireRed.withAlpha (0.35f));
            s.setColour (Slider::textBoxTextColourId, Palette::fireYellow);
            paramFor[&s] = &prm;
            return &s;
        }
        AudioParameterFloat* param (Slider* s) { return paramFor[s]; }

        float xFor (double f) const
        {
            return (float) jmap (std::log10 (f), std::log10 (20.0), std::log10 (22050.0), (double) graph.getX(), (double) graph.getRight());
        }
        double freqFor (float x) const
        {
            return std::pow (10.0, jmap ((double) x, (double) graph.getX(), (double) graph.getRight(), std::log10 (20.0), std::log10 (22050.0)));
        }
        float yFor (float db, float range) const
        {
            return jmap (db, range, -range, (float) graph.getY(), (float) graph.getBottom());
        }
        Point<float> nodePos (int i, float range) const
        {
            auto& c = columns[(size_t) i];
            const float f = paramFor.at (c.freq)->get();
            const float g = c.gain != nullptr ? paramFor.at (c.gain)->get() : 0.0f;
            return { xFor (f), jlimit ((float) graph.getY(), (float) graph.getBottom(), yFor (g, range)) };
        }

        ParametricEQ& p;
        Slider* master = nullptr;
        std::vector<Column> columns;
        std::map<Slider*, AudioParameterFloat*> paramFor;
        ToggleButton qBtn { "Q" }, wBtn { "Larghezza" }, r30 { "30 dB" }, r96 { "96 dB" };
        ToggleButton* quiet = nullptr;
        Label rowF { {}, "Frequenza" }, rowG { {}, "Guadagno" }, rowQ { {}, "Q" };
        Rectangle<int> graph, curveArea;
        std::vector<float> curveSnap;
        Path curve;
        int dragging = -1;
    };

    //==============================================================================
    class ApoEditor : public EditorBase
    {
    public:
        explicit ApoEditor (ApoEQ& e) : EditorBase (e, 820, 600), p (e)
        {
            gain = &knob (*e.outGain, "Guadagno di uscita:", false);
            text.setMultiLine (true, false);
            text.setReturnKeyStartsNewLine (true);
            text.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::plain));
            text.setColour (TextEditor::backgroundColourId, Colour (0xff070405));
            text.setColour (TextEditor::textColourId, Palette::text);
            text.setText (p.getConfig(), false);
            addAndMakeVisible (text);
            for (auto* b : { &importBtn, &applyBtn, &exportBtn }) addAndMakeVisible (b);
            importBtn.onClick = [this]
            {
                chooser = std::make_unique<FileChooser> ("Importa preset Equalizer APO",
                    File ("C:\Program Files\EqualizerAPO\config"), "*.txt;*.cfg;*.peace");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    auto f = fc.getResult();
                    if (f == File()) return;
                    showResult (p.importFile (f));
                    text.setText (p.getConfig(), false);
                });
            };
            applyBtn.onClick = [this] { showResult (p.setConfig (text.getText())); };
            exportBtn.onClick = [this]
            {
                chooser = std::make_unique<FileChooser> ("Esporta configurazione Equalizer APO", File::getSpecialLocation (File::userDocumentsDirectory), "*.txt");
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting | FileBrowserComponent::canSelectFiles,
                                      [this] (const FileChooser& fc)
                {
                    auto f = fc.getResult();
                    if (f != File()) f.withFileExtension ("txt").replaceWithText (p.getConfig());
                });
            };
            info.setColour (Label::textColourId, Palette::textDim);
            addAndMakeVisible (info);
            showResult (p.lastWarnings);
            resized();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            r.removeFromBottom (18);
            graph = r.removeFromTop (230);
            r.removeFromTop (8);
            auto bar = r.removeFromTop (28);
            importBtn.setBounds (bar.removeFromLeft (110)); bar.removeFromLeft (6);
            applyBtn.setBounds (bar.removeFromLeft (90));   bar.removeFromLeft (6);
            exportBtn.setBounds (bar.removeFromLeft (100)); bar.removeFromLeft (10);
            placeRow (*gain, bar, 130);
            r.removeFromTop (6);
            info.setBounds (r.removeFromBottom (22));
            text.setBounds (r);
        }

        void paintExtra (Graphics& g) override
        {
            auto gr = graph.toFloat();
            g.setColour (Colour (0xff070405)); g.fillRect (gr);
            g.setColour (Palette::outline);    g.drawRect (gr);
            auto prog = p.getProgram();
            if (prog == nullptr) return;
            const double sr = 48000.0;
            double lo = -12, hi = 12;
            std::vector<double> resp[2];
            for (int c = 0; c < 2; ++c)
                for (float x = gr.getX(); x <= gr.getRight(); x += 2.0f)
                {
                    const double f = std::pow (10.0, jmap ((double) x, (double) gr.getX(), (double) gr.getRight(), std::log10 (20.0), std::log10 (20000.0)));
                    std::complex<double> h (1.0, 0.0);
                    for (auto& q : prog->ch[c].filters) h *= q.response (MathConstants<double>::twoPi * f / sr);
                    const double d = 20.0 * std::log10 (jmax (1.0e-9, std::abs (h))) + prog->graphicDb (c, f) + prog->ch[c].gainDb + p.outGain->get();
                    resp[c].push_back (d);
                    lo = jmin (lo, d - 3); hi = jmax (hi, d + 3);
                }
            lo = jmax (lo, -60.0); hi = jmin (hi, 30.0);
            g.setFont (FontOptions (10.0f));
            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                const float x = (float) jmap (std::log10 (f), std::log10 (20.0), std::log10 (20000.0), (double) gr.getX(), (double) gr.getRight());
                g.setColour (Palette::outline.withAlpha (0.7f)); g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
                g.setColour (Palette::textDim);
                g.drawText (f >= 1000 ? String (f / 1000) + "k" : String ((int) f), Rectangle<float> (x - 15, gr.getBottom() - 13, 30, 12), Justification::centred);
            }
            for (int d = (int) std::ceil (lo / 6) * 6; d <= hi; d += 6)
            {
                const float y = (float) jmap ((double) d, lo, hi, (double) gr.getBottom(), (double) gr.getY());
                g.setColour (d == 0 ? Palette::textDim.withAlpha (0.6f) : Palette::outline.withAlpha (0.5f));
                g.drawHorizontalLine ((int) y, gr.getX(), gr.getRight());
                g.setColour (Palette::textDim);
                g.drawText (String (d), Rectangle<float> (gr.getRight() - 28, y - 6, 26, 12), Justification::centredRight);
            }
            const Colour cols[2] = { Palette::fireOrange, Palette::fireYellow.withAlpha (0.8f) };
            for (int c = 1; c >= 0; --c)
            {
                Path path;
                for (size_t k = 0; k < resp[c].size(); ++k)
                {
                    const float x = gr.getX() + (float) k * 2.0f;
                    const float y = (float) jmap (resp[c][k], lo, hi, (double) gr.getBottom(), (double) gr.getY());
                    if (k == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
                }
                g.setColour (cols[c]);
                g.strokePath (path, PathStrokeType (c == 0 ? 2.0f : 1.2f));
            }
            g.setColour (Palette::textDim);
            g.drawText ("L arancio  -  R giallo", gr.reduced (6).removeFromTop (14), Justification::topLeft);
        }

    private:
        void showResult (const StringArray& warnings)
        {
            auto prog = p.getProgram();
            String s = (p.getSourceName().isNotEmpty() ? p.getSourceName() + "  -  " : String())
                     + String (prog != nullptr ? prog->numFilters : 0) + " filtri";
            if (! warnings.isEmpty()) s << "  |  " << warnings.joinIntoString ("; ");
            info.setText (s, dontSendNotification);
            repaint();
        }

        ApoEQ& p;
        Slider* gain = nullptr;
        TextEditor text;
        TextButton importBtn { "Importa..." }, applyBtn { "Applica" }, exportBtn { "Esporta..." };
        Label info;
        Rectangle<int> graph;
        std::unique_ptr<FileChooser> chooser;
    };

    //==============================================================================
    inline AudioProcessorEditor* Compressor::createEditor()   { return new CompressorEditor (*this); }
    inline AudioProcessorEditor* HardLimiter::createEditor()  { return new LimiterEditor (*this); }
    inline AudioProcessorEditor* Dynamics::createEditor()     { return new DynamicsEditor (*this); }
    inline AudioProcessorEditor* ParametricEQ::createEditor() { return new EQEditor (*this); }
    inline AudioProcessorEditor* ApoEQ::createEditor()        { return new ApoEditor (*this); }
}
