#pragma once
// Interfacce grafiche degli effetti compatibili Audition (incluso da AuditionEffects.h)

namespace AuditionFx
{
    //==============================================================================
    class EditorBase : public AudioProcessorEditor, private Timer
    {
    public:
        static constexpr int headerH = 56, footerH = 20;

        EditorBase (EffectBase& p, int w, int h) : AudioProcessorEditor (p), fx (p)
        {
            setLookAndFeel (&PluginLook::get());
            setOpaque (true);   // paint() riempie tutto lo sfondo
            setSize (w, h + headerH - 8);
            ++fx.editorsOpen;
            // prove dell'interfaccia: BQ_UI_GLOW=0..1 simula l'audio che passa
            const auto forced = SystemStats::getEnvironmentVariable ("BQ_UI_GLOW", {});
            if (forced.isNotEmpty()) { lvIn = lvOut = jlimit (0.0f, 1.0f, forced.getFloatValue()); glowFixed = true; }
            getProperties().set ("bq.glow", lvOut);
            getProperties().set ("bq.phase", 0.0);
            addChildComponent (display);
            startTimerHz (30);
        }
        // l'effetto deve sapere che l'editor non c'e' piu': altrimenti alla riapertura non ne crea uno nuovo (e si vedrebbero i controlli generici)
        ~EditorBase() override { --fx.editorsOpen; fx.editorBeingDeleted (this); setLookAndFeel (nullptr); }

        /** Zona utile sotto la testata e sopra la barra in basso. */
        Rectangle<int> content() const { return body().reduced (10, 8).withTrimmedBottom (footerH - 4); }

        /** Sfera animata (a sinistra) e lastra delle manopole (a destra): r viene diviso, restituisce la zona dei comandi. */
        enum class DisplayKind { orb, spectrum, scope };
        /** Display a sinistra (sfera, spettro o vettorscopio) e lastra delle manopole a destra: restituisce la zona dei comandi. */
        Rectangle<int> splitDisplay (Rectangle<int> r, int w, DisplayKind k)
        {
            orbArea = r.removeFromLeft (w);
            showDisplay (orbArea, k);
            slabArea = r;
            return r.withTrimmedLeft (46).reduced (6, 10);
        }
        Rectangle<int> splitOrb (Rectangle<int> r, int w) { return splitDisplay (r, w, DisplayKind::orb); }
        void showDisplay (Rectangle<int> area, DisplayKind k)
        {
            display.kind = k;
            display.setInterceptsMouseClicks ((bool) displayMouse, false);
            display.setBounds (area);
            display.setVisible (true);
            if (k != DisplayKind::orb) enableSpectrum();
        }
        /** Attiva l'analisi dell'audio (spettro fluido calcolato a ogni fotogramma). */
        void enableSpectrum() { fx.enableAnalysis(); wantSpectrum = true; }
        void setDisplayCursor (const MouseCursor& c) { display.setMouseCursor (c); }
        /** Per gli editor che disegnano un display proprio al posto della sfera. */
        void hideOrb() { display.setVisible (false); }

        // ------------------------------------------------------------ analizzatore di spettro
        struct Spectrum
        {
            static constexpr int order = 12, size = 1 << order, pts = 256;
            dsp::FFT fft { order };
            std::vector<float> win, buf;
            float in[pts], out[pts];
            float lo = 20.0f, hi = 22000.0f;
            bool live = false;
            Spectrum()
            {
                win.resize (size); buf.resize (size * 2);
                for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) (size - 1));
                std::fill (std::begin (in), std::end (in), -120.0f);
                std::fill (std::begin (out), std::end (out), -120.0f);
            }
            float hzAt (int j) const { return lo * std::pow (hi / lo, (float) j / (float) (pts - 1)); }
            /** Pesi gaussiani (in ottave) dei bin FFT per ogni punto del grafico: curva morbida, senza gradini. */
            void buildWeights (double sr)
            {
                weightsSr = sr;
                const float binHz = (float) sr / (float) size, sigma = 1.0f / 7.0f;   // ~1/3 d'ottava di larghezza
                wStart.assign (pts, 0); wBins.clear(); wVals.clear();
                for (int j = 0; j < pts; ++j)
                {
                    const float f = hzAt (j);
                    const float fLo = f * std::exp2 (-3.0f * sigma), fHi = f * std::exp2 (3.0f * sigma);
                    int k0 = jmax (1, (int) std::floor (fLo / binHz)), k1 = jmin (size / 2 - 1, (int) std::ceil (fHi / binHz));
                    if (k1 < k0 + 1) { k0 = jmax (1, k0 - 1); k1 = jmin (size / 2 - 1, k0 + 2); }
                    wStart[(size_t) j] = (int) wBins.size();
                    float sum = 0.0f;
                    const auto first = wVals.size();
                    for (int k = k0; k <= k1; ++k)
                    {
                        const float o = std::log2 (jmax (1.0f, (float) k * binHz) / f) / sigma;
                        // a bassa frequenza i bin sono radi: un peso minimo evita buchi tra un bin e l'altro
                        const float w = std::exp (-0.5f * o * o) + 1.0e-3f;
                        wBins.push_back (k); wVals.push_back (w); sum += w;
                    }
                    for (auto i = first; i < wVals.size(); ++i) wVals[i] /= sum;
                }
                wStart.push_back ((int) wBins.size());
            }
            void analyse (const float* a, const float* b, uint32 pos, double sr, float* dst, float dt)
            {
                constexpr uint32 N = EffectBase::Analysis::N;
                if (sr != weightsSr) buildWeights (sr);
                for (int i = 0; i < size; ++i)
                {
                    const uint32 idx = (pos - (uint32) size + (uint32) i) & (N - 1);
                    buf[(size_t) i] = (b != nullptr ? 0.5f * (a[idx] + b[idx]) : a[idx]) * win[(size_t) i];
                }
                std::fill (buf.begin() + size, buf.end(), 0.0f);
                fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                const float norm = 4.0f / (float) size;
                const float up = 1.0f - std::exp (-dt / 0.035f), down = 1.0f - std::exp (-dt / 0.30f);
                for (int j = 0; j < pts; ++j)
                {
                    float pw = 0.0f;
                    for (int q = wStart[(size_t) j]; q < wStart[(size_t) j + 1]; ++q)
                    {
                        const float m = buf[(size_t) wBins[(size_t) q]] * norm;
                        pw += wVals[(size_t) q] * m * m;
                    }
                    // inclinazione di 3 dB/ottava (come gli analizzatori da studio: voce e musica appaiono piatte)
                    const float db = 10.0f * std::log10 (pw + 1.0e-12f) + 3.0f * std::log2 (hzAt (j) / 1000.0f);
                    float& v = dst[j];
                    v += (jmax (-120.0f, db) - v) * (db > v ? up : down);
                }
            }
            double weightsSr = 0.0;
            std::vector<int> wStart, wBins;
            std::vector<float> wVals;
            /** Aggiorna gli spettri; false se tutto e' gia' sceso al silenzio (niente da ridisegnare). */
            bool update (EffectBase& e, float dt)
            {
                auto* an = e.analysis.load (std::memory_order_acquire);
                if (an == nullptr) return false;
                const double sr = e.getSampleRate() > 0.0 ? e.getSampleRate() : 48000.0;
                hi = (float) jmin (22000.0, sr * 0.49);
                const uint32 pos = an->pos.load (std::memory_order_acquire);
                const bool moving = pos != lastPos;
                lastPos = pos;
                if (! moving && ! live) return false;
                analyse (an->inM, nullptr, pos, sr, in, dt);
                analyse (an->outL, an->outR, pos, sr, out, dt);
                if (! moving)
                {
                    // audio fermo: lo spettro scende dolcemente fino a sparire
                    const float down = 1.0f - std::exp (-dt / 0.30f);
                    for (int j = 0; j < pts; ++j) { in[j] += (-120.0f - in[j]) * down; out[j] += (-120.0f - out[j]) * down; }
                }
                float mx = -120.0f;
                for (int j = 0; j < pts; ++j) mx = jmax (mx, in[j], out[j]);
                live = moving || mx > -100.0f;
                return true;
            }
            uint32 lastPos = 0;
        };
        Spectrum spectrum;
        bool wantSpectrum = false;

        /** Disegna lo spettro (ingresso grigio pieno, uscita arancio luminosa) con le funzioni di posizione date. */
        void drawSpectrum (Graphics& g, Rectangle<float> area, const std::function<float (float)>& xOfHz, float dbTop = 0.0f, float dbBottom = -90.0f, bool showIn = true, bool subtle = false)
        {
            using namespace Palette;
            auto yOf = [&] (float db) { return area.getY() + area.getHeight() * jlimit (0.0f, 1.0f, (dbTop - db) / (dbTop - dbBottom)); };
            // curve morbide: Bezier quadratiche che passano per i punti medi (niente spigoli)
            auto smooth = [&] (const float* v, Path& p, bool startAtBottom)
            {
                Point<float> prev (xOfHz (spectrum.hzAt (0)), yOf (v[0]));
                if (startAtBottom) { p.startNewSubPath (prev.x, area.getBottom()); p.lineTo (prev); }
                else p.startNewSubPath (prev);
                for (int j = 1; j < Spectrum::pts; ++j)
                {
                    const Point<float> cur (xOfHz (spectrum.hzAt (j)), yOf (v[j]));
                    const auto mid = (prev + cur) * 0.5f;
                    p.quadraticTo (prev, mid);
                    prev = cur;
                }
                p.lineTo (prev);
            };
            Path pin, pout;
            smooth (spectrum.in, pin, true);
            pin.lineTo (xOfHz (spectrum.hzAt (Spectrum::pts - 1)), area.getBottom());
            pin.closeSubPath();
            smooth (spectrum.out, pout, false);
            Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (area.toNearestInt());
            if (showIn)
            {
                g.setGradientFill (ColourGradient (Colour (0x3cffffff), 0, area.getY(), Colour (0x08ffffff), 0, area.getBottom(), false));
                g.fillPath (pin);
            }
            Path fill (pout);
            fill.lineTo (xOfHz (spectrum.hzAt (Spectrum::pts - 1)), area.getBottom());
            fill.lineTo (xOfHz (spectrum.hzAt (0)), area.getBottom());
            fill.closeSubPath();
            if (subtle)
            {
                // sotto la curva di un equalizzatore: presente ma discreto
                g.setGradientFill (ColourGradient (accentLight.withAlpha (0.16f), 0, area.getY(), accentLight.withAlpha (0.01f), 0, area.getBottom(), false));
                g.fillPath (fill);
                g.setColour (accentLight.withAlpha (0.45f));
                g.strokePath (pout, PathStrokeType (1.1f));
                return;
            }
            g.setGradientFill (ColourGradient (accent.withAlpha (0.26f + 0.2f * lvOut), 0, area.getY(), accent.withAlpha (0.02f), 0, area.getBottom(), false));
            g.fillPath (fill);
            g.setColour (accent.withAlpha (0.10f + 0.12f * lvOut)); g.strokePath (pout, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (accentLight.withAlpha (0.95f)); g.strokePath (pout, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }

        void paint (Graphics& g) override
        {
            using namespace Palette;
            const auto b = getLocalBounds().toFloat();
            const float glow = lvOut;
            // fondo grafite con una lastra diagonale piu' chiara (come i plugin da studio moderni)
            g.fillAll (Colour (0xff18181a));
            if (! slabArea.isEmpty())
                PluginLook::drawSlab (g, slabArea.toFloat().withTrimmedRight (-30.0f).withTrimmedBottom (-30.0f).withTrimmedTop (-1.0f));
            else
            {
                const float top = (float) headerH, bot = b.getBottom() - (float) footerH, w = b.getWidth();
                Path slab;
                slab.startNewSubPath (w * 0.52f, top);
                slab.lineTo (w, top);
                slab.lineTo (w, bot);
                slab.lineTo (w * 0.80f, bot);
                slab.closeSubPath();
                slab = slab.createPathWithRoundedCorners (48.0f);
                g.setGradientFill (ColourGradient (Colour (0x16ffffff), w * 0.75f, top, Colour (0x05ffffff), w * 0.9f, bot, false));
                g.fillPath (slab);
                g.setColour (Colour (0x10ffffff));
                g.strokePath (slab, PathStrokeType (1.0f));
            }
            paintHeader (g, glow);
            // sezioni: pannelli incassati
            for (auto& r : sections)
            {
                auto f = r.toFloat();
                g.setColour (Colour (0x14ffffff)); g.drawRoundedRectangle (f.translated (0, 1.0f), 10.0f, 1.0f);
                g.setColour (Colour (0x55000000)); g.fillRoundedRectangle (f, 10.0f);
                g.setColour (Colour (0xff0a0a0b)); g.drawRoundedRectangle (f, 10.0f, 1.0f);
            }
            // barra in basso
            auto foot = b.withTop (b.getBottom() - (float) footerH);
            g.setColour (Colour (0xff0e0e10));
            g.fillRect (foot);
            g.setColour (Colour (0xff050506));
            g.drawHorizontalLine ((int) foot.getY(), 0.0f, b.getWidth());
            g.setColour (textDim);
            g.setFont (uiFont (11.5f));
            g.drawText (fx.info.audition ? "Compatibile con Adobe Audition: \"" + String (fx.info.name) + "\""
                                          : fx.info.kind == Kind::apoEQ ? String ("Compatibile con i file di Equalizer APO (.txt)")
                                                                         : String ("Effetto integrato di BACKQUALIZER"), foot.reduced (10.0f, 0.0f),
                        Justification::centredLeft);
            g.setColour (accent.withAlpha (0.8f));
            g.setFont (uiFont (11.5f, Font::bold));
            g.drawText ("BACKQUALIZER", foot.reduced (10.0f, 0.0f), Justification::centredRight);
            paintExtra (g);
        }

        void paintHeader (Graphics& g, float glow)
        {
            using namespace Palette;
            const float phase = (float) animPhase;
            const auto head = getLocalBounds().toFloat().withHeight ((float) headerH);
            g.setGradientFill (ColourGradient (Colour (0xff27272b), 0, 0, Colour (0xff18181b), 0, head.getBottom(), false));
            g.fillRect (head);
            g.setColour (Colours::black);
            g.drawHorizontalLine (headerH - 1, 0.0f, head.getWidth());
            g.setColour (Colour (0x12ffffff));
            g.drawHorizontalLine (0, 0.0f, head.getWidth());
            // logo con anello che si accende con l'audio
            const auto logoR = Rectangle<float> (40.0f, 40.0f).withPosition (10.0f, 8.0f);
            if (glow > 0.02f)
            {
                g.setGradientFill (ColourGradient (accent.withAlpha (0.55f * glow), logoR.getCentreX(), logoR.getCentreY(), accent.withAlpha (0.0f), logoR.getRight() + 8.0f, logoR.getCentreY(), true));
                g.fillEllipse (logoR.expanded (8.0f));
            }
            g.setColour (Colours::black); g.fillEllipse (logoR);
            static const Image logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
            {
                Graphics::ScopedSaveState s (g);
                Path clip; clip.addEllipse (logoR.reduced (2.0f));
                g.reduceClipRegion (clip);
                g.drawImage (logo, logoR.reduced (2.5f), RectanglePlacement::centred);
            }
            g.setColour (accent.brighter (0.4f * glow)); g.drawEllipse (logoR.reduced (0.8f), 1.4f + glow);
            g.setColour (Colours::black); g.drawVerticalLine (60, 6.0f, head.getBottom() - 6.0f);
            g.setColour (Colour (0x10ffffff)); g.drawVerticalLine (61, 6.0f, head.getBottom() - 6.0f);
            g.setColour (Colours::black); g.drawVerticalLine ((int) head.getRight() - 162, 6.0f, head.getBottom() - 6.0f);
            g.setColour (Colour (0x10ffffff)); g.drawVerticalLine ((int) head.getRight() - 161, 6.0f, head.getBottom() - 6.0f);
            // targa centrale col nome, con il "nucleo" che pulsa
            const Font tf (uiFont (19.0f, Font::bold));
            const float tw = GlyphArrangement::getStringWidth (tf, fx.info.name);
            const float pw = jmin (head.getWidth() - 260.0f, tw + 70.0f);
            auto plate = Rectangle<float> (pw, 38.0f).withCentre (head.getCentre());
            g.setGradientFill (ColourGradient (Colour (0xff0d0d0f), plate.getX(), 0, Colour (0xff0d0d0f), plate.getRight(), 0, false));
            g.fillRoundedRectangle (plate, 8.0f);
            {
                // fumo arancio che si muove dentro la targa
                Graphics::ScopedSaveState s (g);
                Path clip; clip.addRoundedRectangle (plate, 8.0f);
                g.reduceClipRegion (clip);
                for (int k = 0; k < 3; ++k)
                {
                    const float cx = plate.getX() + plate.getWidth() * (0.5f + 0.42f * std::sin (phase * (0.35f + 0.17f * (float) k) + (float) k * 2.1f));
                    const float cy = plate.getBottom() - 4.0f + 6.0f * std::sin (phase * 0.6f + (float) k);
                    g.setGradientFill (ColourGradient (accent.withAlpha (0.16f + 0.30f * glow), cx, cy, accent.withAlpha (0.0f), cx + plate.getHeight() * 1.6f, cy, true));
                    g.fillRect (plate);
                }
                g.setGradientFill (ColourGradient (Colour (0x26ffffff), 0, plate.getY(), Colour (0x00ffffff), 0, plate.getCentreY(), false));
                g.fillRect (plate.withHeight (plate.getHeight() * 0.5f));
            }
            g.setColour (Colour (0x18ffffff)); g.drawRoundedRectangle (plate.translated (0, 1.0f), 8.0f, 1.0f);
            g.setColour (Colours::black); g.drawRoundedRectangle (plate, 8.0f, 1.0f);
            const auto orbC = Point<float> (plate.getX() + 22.0f, plate.getCentreY());
            const float orbR = 6.0f + 3.0f * glow + 0.8f * std::sin (phase * 2.0f);
            g.setGradientFill (ColourGradient (Colour (0xffffe0b0), orbC.x, orbC.y, accent.withAlpha (0.0f), orbC.x + orbR * 2.2f, orbC.y, true));
            g.fillEllipse (Rectangle<float> (orbR * 4.4f, orbR * 4.4f).withCentre (orbC));
            g.setColour (accentLight.withAlpha (0.9f)); g.drawEllipse (Rectangle<float> (orbR * 2.0f, orbR * 2.0f).withCentre (orbC), 1.2f);
            g.setColour (Colours::white);
            g.setFont (tf);
            g.drawFittedText (fx.info.name, plate.withTrimmedLeft (40.0f).withTrimmedRight (12.0f).toNearestInt(), Justification::centred, 1, 0.8f);
            // misure di ingresso e uscita a LED
            auto mr = Rectangle<float> (head.getRight() - 150.0f, 15.0f, 136.0f, 26.0f);
            g.setColour (textDim); g.setFont (uiFont (9.5f, Font::bold));
            g.drawText ("IN", mr.withWidth (20.0f).withHeight (12.0f), Justification::centredLeft);
            g.drawText ("OUT", mr.withWidth (24.0f).withY (mr.getY() + 14.0f).withHeight (12.0f), Justification::centredLeft);
            PluginLook::ledBar (g, Rectangle<float> (mr.getX() + 26.0f, mr.getY() + 2.0f, mr.getWidth() - 26.0f, 8.0f), 0.0f, lvIn, lvIn);
            PluginLook::ledBar (g, Rectangle<float> (mr.getX() + 26.0f, mr.getY() + 16.0f, mr.getWidth() - 26.0f, 8.0f), 0.0f, lvOut, lvOut);
        }

        /** Zona sotto la testata, dove ogni effetto mette i suoi comandi. */
        Rectangle<int> body() const { return getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH - 18); }

    protected:
        virtual void paintExtra (Graphics&) {}
        virtual void refresh() {}
        /** Chiamata dal timer dopo refresh(): ridisegna solo le zone il cui stato dinamico e' cambiato. */
        virtual void repaintChanged() {}
        /** Chiamata quando cambia il livello dell'audio (glow()): ridisegnare grafici e curve che si illuminano. */
        virtual void audioChanged() {}
        float glow() const { return lvOut; }
        float lvIn = 0.0f, lvOut = 0.0f;
        double animPhase = 0.0;
        Rectangle<int> orbArea, slabArea;
        bool glowFixed = false;

        /** Zona occupata da drawGrMeter (barra + scritta sotto), con margine per l'antialiasing. */
        static Rectangle<int> grMeterArea (Rectangle<float> r)
        {
            return r.withHeight (r.getHeight() + 13.0f).expanded (4.0f).getSmallestIntegerContainer();
        }
        static Rectangle<int> ledArea (Rectangle<float> r) { return r.expanded (5.0f).getSmallestIntegerContainer(); }

        Slider& knob (AudioParameterFloat& p, const String& label, bool rotary = true)
        {
            auto* s = sliders.add (new Slider (rotary ? Slider::RotaryHorizontalVerticalDrag : Slider::LinearHorizontal,
                                               rotary ? Slider::NoTextBox : Slider::TextBoxRight));
            s->setTextBoxStyle (rotary ? Slider::NoTextBox : Slider::TextBoxRight, false, rotary ? 76 : 84, 20);
            s->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
            s->setDoubleClickReturnValue (true, p.convertFrom0to1 (static_cast<AudioProcessorParameter&> (p).getDefaultValue()));
            s->setColour (Slider::textBoxTextColourId, Palette::text);
            s->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            attachments.add (new SliderParameterAttachment (p, *s));
            s->setTitle (label.trimCharactersAtEnd (": "));   // nome letto dai lettori di schermo
            if (rotary) s->getProperties().set ("bq.name", label.trimCharactersAtEnd (": "));
            s->setMouseDragSensitivity (220);
            addAndMakeVisible (s);
            auto* l = labels.add (new Label ({}, rotary ? label.trimCharactersAtEnd (": ") : label));
            l->setJustificationType (rotary ? Justification::centred : Justification::centredRight);
            l->setColour (Label::textColourId, Palette::text);
            l->setFont (uiFont (13.0f));
            addAndMakeVisible (l);
            labelFor[s] = l;
            return *s;
        }

        ToggleButton& toggle (AudioParameterBool& p, const String& text)
        {
            auto* b = toggles.add (new ToggleButton (text));
            b->setColour (ToggleButton::tickColourId, Palette::text);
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

        /** Posiziona una manopola con l'etichetta sopra (il valore e' scritto dentro l'anello). */
        void placeKnob (Slider& s, Rectangle<int> r)
        {
            // il nome e' scritto dentro la manopola, sotto il valore
            labelFor[&s]->setVisible (false);
            s.setBounds (r);
        }
        /** Una fila di manopole distribuite in parti uguali. */
        void placeKnobs (const std::vector<Slider*>& ks, Rectangle<int> r, int maxW = 110)
        {
            if (ks.empty()) return;
            const int w = jmin (maxW, r.getWidth() / (int) ks.size());
            auto row = r.withSizeKeepingCentre (w * (int) ks.size(), r.getHeight());
            for (auto* s : ks) placeKnob (*s, row.removeFromLeft (w).reduced (6, 0));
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
            const float frac = jlimit (0.0f, 1.0f, -grDb / rangeDb);
            PluginLook::ledBar (g, r, 1.0f - frac, 1.0f, frac);
            g.setColour (Palette::textDim);
            g.setFont (uiFont (12.0f));
            g.drawText ("riduzione " + String (grDb, 1) + " dB", r.translated (0, r.getHeight() + 1).withHeight (12), Justification::centred);
        }

        static void drawLed (Graphics& g, Rectangle<float> r, bool on, Colour c)
        {
            const auto led = Rectangle<float> (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())).withCentre (r.getCentre());
            if (on)
            {
                g.setColour (c.withAlpha (0.35f)); g.fillEllipse (led.expanded (3.0f));
                g.setGradientFill (ColourGradient (Colour (0xffffffff), led.getCentreX(), led.getCentreY(), c, led.getRight(), led.getCentreY(), true));
                g.fillEllipse (led);
            }
            else { g.setColour (Colour (0xff18181b)); g.fillEllipse (led); g.setColour (Colour (0xff3c3c42)); g.drawEllipse (led, 1.0f); }
        }

        EffectBase& fx;
        Array<Rectangle<int>> sections;
        float peakHoldA = 0, peakHoldB = 0, peakHoldC = 0, peakHoldD = 0;

    private:
        void timerCallback() override
        {
            if (! isShowing()) return;   // finestra chiusa/ridotta: nessun lavoro (al ritorno visibile JUCE ridisegna tutto)
            if (! labelTipsDone)
            {
                // la nuvoletta di uno slider compare anche passando sulla sua etichetta
                for (auto& [s, l] : labelFor)
                    if (l != nullptr && l->getTooltip().isEmpty()) l->setTooltip (s->getTooltip());
                labelTipsDone = true;
            }
            refresh();
            repaintChanged();
        }

        /** Un fotogramma (sincronizzato con lo schermo): livelli morbidi, animazioni, ridisegni. */
        void onFrame()
        {
            if (! isShowing()) return;
            const double now = Time::getMillisecondCounterHiRes() * 0.001;
            // al massimo ~80 fotogrammi al secondo (60 su schermi a 60/120 Hz, 72-80 su 144/160 Hz): fluido senza pesare sull'audio
            if (lastFrame > 0.0 && now - lastFrame < 0.0115) return;
            const float dt = lastFrame > 0.0 ? jlimit (0.0005f, 0.1f, (float) (now - lastFrame)) : 1.0f / 60.0f;
            if (lastFrame > 0.0) { ++dbgFrames; dbgMaxGap = jmax (dbgMaxGap, now - lastFrame); }
            lastFrame = now;
            animPhase += dt;
            if (introStart < 0.0) introStart = now;
            const float it = (float) (now - introStart);
            const bool intro = it < 1.7f;
            if (intro) repaint();   // apertura: dissolvenza, lampo di luce, manopole che fanno il giro completo
            if (display.isVisible() && ! orbWaveDone && it > 0.22f)
            {
                orbWaveDone = true;
                const auto c = display.getBounds().toFloat().getCentre();
                const float rr = jmin (display.getWidth(), display.getHeight()) * 0.5f;
                shock (c, rr * 0.15f, rr * 1.15f, 0.8f, Palette::accentLight);
                burst (c, 40, 260.0f, Palette::accentLight, rr * 0.3f);
            }
            if (! glowFixed)
            {
                // picco con mantenimento (i blocchi audio possono arrivare piu' radi dei fotogrammi), poi salita veloce e discesa morbida
                auto lvl = [] (float p) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (p, -100.0f) + 54.0f) / 54.0f); };
                auto follow = [&] (std::atomic<float>& src, float& target, double& heldAt, float& v)
                {
                    const float pk = src.exchange (0.0f);
                    if (pk > 0.0f) { target = jmax (lvl (pk), now - heldAt < 0.06 ? target : 0.0f); heldAt = now; }
                    else if (now - heldAt > 0.08) target = 0.0f;
                    const float tau = target > v ? 0.025f : 0.32f;
                    v += (target - v) * (1.0f - std::exp (-dt / tau));
                    if (v < 0.002f) v = 0.0f;
                };
                follow (fx.visIn, tgtIn, heldIn, lvIn);
                follow (fx.visOut, tgtOut, heldOut, lvOut);
            }
            getProperties().set ("bq.glow", lvOut);
            getProperties().set ("bq.phase", animPhase);
            const bool audio = lvOut > 0.0f || lvIn > 0.0f || shownGlow > 0.0f;
            shownGlow = lvOut + lvIn;
            // sempre: targa animata e sfera
            repaint (getLocalBounds().withHeight (headerH));
            const bool specLive = wantSpectrum && spectrum.update (fx, dt);
            if (display.isVisible() && (display.kind == DisplayKind::orb || specLive || display.kind == DisplayKind::scope)) display.repaint();
            if (specLive && ! audio) audioChanged();
            int si = 0;
            for (auto* s : sliders)
            {
                if (! s->isVisible()) continue;
                // la manopola raggiunge il nuovo valore con un movimento morbido
                auto& pr = s->getProperties();
                const float target = (float) s->valueToProportionOfLength (s->getValue());
                float cur = pr.contains ("bq.pos") ? (float) (double) pr["bq.pos"] : target;
                bool moving = false;
                const bool rotary = s->isRotary();
                if (intro && rotary)
                {
                    // all'apertura: giro completo fino in fondo e ritorno al valore, una dopo l'altra
                    const float u = (it - 0.15f - 0.045f * (float) si) / 0.8f;
                    if (u < 0.0f) cur = 0.0f;
                    else if (u < 0.45f) { const float e = u / 0.45f; cur = 1.0f - (1.0f - e) * (1.0f - e) * (1.0f - e); }
                    else if (u < 1.0f) { const float e = (u - 0.45f) / 0.55f; cur = 1.0f + (target - 1.0f) * (e * e * (3.0f - 2.0f * e)); }
                    else cur = target;
                    if (u >= 0.45f && ! pr.contains ("bq.introPeak")) { pr.set ("bq.introPeak", true); burst (tipOf (*s, 1.0f), 7, 160.0f, Palette::accentLight); }
                    moving = true;
                }
                else if (s->isMouseButtonDown()) cur = target;
                else if (std::abs (target - cur) > 0.0005f) { cur += (target - cur) * (1.0f - std::exp (-dt / 0.07f)); moving = true; }
                else cur = target;
                pr.set ("bq.pos", cur);
                // scintille quando il valore cambia, onda d'urto quando si afferra
                const float lastT = pr.contains ("bq.lastT") ? (float) (double) pr["bq.lastT"] : target;
                if (! intro && std::abs (target - lastT) > 0.0015f)
                {
                    const int n = jlimit (1, 5, (int) (std::abs (target - lastT) * 240.0f));
                    burst (tipOf (*s, target), n, 150.0f, PluginLook::ledColour (target, 1.0f), 0.0f, centreOf (*s));
                }
                pr.set ("bq.lastT", target);
                const bool down = s->isMouseButtonDown();
                if (down && ! (bool) pr["bq.wasDown"])
                {
                    const auto c = centreOf (*s);
                    const float r = rotary ? radiusOf (*s) : 12.0f;
                    shock (c, r * 0.75f, r * 1.6f, 0.5f, Palette::accent);
                    if (rotary) burst (tipOf (*s, target), 12, 220.0f, Palette::accentLight, 0.0f, c);
                }
                pr.set ("bq.wasDown", down);
                if (moving || audio || down) s->repaint();
                ++si;
            }
            for (auto* t : toggles)
            {
                auto& pr = t->getProperties();
                const bool st = t->getToggleState();
                if (pr.contains ("bq.st2") && (bool) pr["bq.st2"] != st && ! intro)
                {
                    const auto c = t->getBounds().toFloat().getCentre();
                    if (st) { shock (c, 12.0f, 90.0f, 0.55f, Palette::accentLight); burst (c, 22, 240.0f, Palette::accentLight, 10.0f); }
                    else shock (c, 10.0f, 50.0f, 0.35f, Palette::textDim);
                }
                pr.set ("bq.st2", st);
                if (PluginLook::isFlashing (*t) || (audio && st)) t->repaint();
            }
            for (auto* c : getChildren())
                if (auto* tb = dynamic_cast<TextButton*> (c))
                {
                    auto& pr = tb->getProperties();
                    if (tb->isDown() && ! (bool) pr["bq.wasDown"]) { const auto cc = tb->getBounds().toFloat().getCentre(); shock (cc, 14.0f, 80.0f, 0.45f, Palette::accentLight); burst (cc, 14, 200.0f, Palette::accentLight, 8.0f); }
                    pr.set ("bq.wasDown", tb->isDown());
                    if (PluginLook::isFlashing (*tb)) tb->repaint();
                }
            updateParticles (dt);
            if (audio) audioChanged();
        }
        // ------------------------------------------------------------ scintille e onde d'urto (sopra a tutto)
        struct Spark { Point<float> p, v; float life, max, size; Colour c; };
        struct Wave { Point<float> c; float r0, r1, life, max; Colour col; };
        std::vector<Spark> sparks;
        std::vector<Wave> waves;
        Random rng;
        Rectangle<float> lastFxArea;
        double introStart = -1.0;
        bool orbWaveDone = false;

    public:
        float introT() const
        {
            if (introStart < 0.0) return getPeer() != nullptr ? 0.0f : 99.0f;   // fuori schermo (prove): apertura gia' finita
            return (float) (Time::getMillisecondCounterHiRes() * 0.001 - introStart);
        }
    private:
        Point<float> centreOf (Slider& s) const { return s.getBounds().toFloat().getCentre(); }
        float radiusOf (Slider& s) const
        {
            const auto b = s.getBounds().toFloat();
            return jmin (jmin (b.getWidth(), b.getHeight()) * 0.9f, s.getProperties().contains ("bq.big") ? 156.0f : 104.0f) * 0.5f;
        }
        /** Punta dell'anello (manopole) o posizione del cursore (barre) per la proporzione pos. */
        Point<float> tipOf (Slider& s, float pos) const
        {
            const auto b = s.getBounds().toFloat();
            if (! s.isRotary())
                return s.isVertical() ? Point<float> (b.getCentreX(), b.getBottom() - pos * b.getHeight()) : Point<float> (b.getX() + pos * b.getWidth(), b.getCentreY());
            const auto rp = s.getRotaryParameters();
            const float a = rp.startAngleRadians + pos * (rp.endAngleRadians - rp.startAngleRadians), rr = radiusOf (s) * 0.78f;
            const auto c = b.getCentre();
            return { c.x + rr * std::sin (a), c.y - rr * std::cos (a) };
        }
        void burst (Point<float> at, int n, float speed, Colour c, float spawnR = 0.0f, Point<float> from = {})
        {
            const bool directed = from != Point<float>();
            const auto dir0 = directed ? (at - from) / jmax (1.0f, at.getDistanceFrom (from)) : Point<float>();
            for (int i = 0; i < n && sparks.size() < 500; ++i)
            {
                const float a = rng.nextFloat() * MathConstants<float>::twoPi;
                Point<float> d (std::cos (a), std::sin (a));
                if (directed) d = (dir0 * 1.4f + d * 0.8f) / 1.6f;
                const float sp = speed * (0.35f + 0.65f * rng.nextFloat());
                const float life = 0.35f + 0.45f * rng.nextFloat();
                sparks.push_back ({ at + d * spawnR, d * sp, life, life, 1.2f + 1.6f * rng.nextFloat(), c.interpolatedWith (Palette::fireYellow, 0.5f * rng.nextFloat()) });
            }
        }
        void shock (Point<float> c, float r0, float r1, float life, Colour col) { if (waves.size() < 40) waves.push_back ({ c, r0, r1, life, life, col }); }
        void updateParticles (float dt)
        {
            Rectangle<float> area;
            auto add = [&area] (Rectangle<float> r) { area = area.isEmpty() ? r : area.getUnion (r); };
            for (auto& s : sparks)
            {
                s.p += s.v * dt;
                s.v *= std::pow (0.08f, dt);
                s.v.y += 90.0f * dt;
                s.life -= dt;
                add (Rectangle<float> (s.size * 6.0f, s.size * 6.0f).withCentre (s.p).getUnion (Rectangle<float> (4.0f, 4.0f).withCentre (s.p - s.v * 0.04f)));
            }
            for (auto& w : waves) { w.life -= dt; add (Rectangle<float> (w.r1 * 2.0f + 12.0f, w.r1 * 2.0f + 12.0f).withCentre (w.c)); }
            sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.life <= 0.0f; }), sparks.end());
            waves.erase (std::remove_if (waves.begin(), waves.end(), [] (const Wave& w) { return w.life <= 0.0f; }), waves.end());
            const auto dirty = lastFxArea.isEmpty() ? area : area.isEmpty() ? lastFxArea : area.getUnion (lastFxArea);
            if (! dirty.isEmpty()) repaint (dirty.expanded (4.0f).getSmallestIntegerContainer());
            lastFxArea = area;
        }
    public:
        void paintOverChildren (Graphics& g) override
        {
            using namespace Palette;
            const float t = introT();
            if (t < 1.2f)
            {
                // lampo di luce che attraversa la finestra in diagonale
                if (t > 0.12f && t < 1.0f)
                {
                    const float w = (float) getWidth(), h = (float) getHeight();
                    const float x = -w * 0.4f + (t - 0.12f) / 0.88f * w * 1.8f;
                    ColourGradient sweep (Colours::white.withAlpha (0.0f), x - 140.0f, 0.0f, Colours::white.withAlpha (0.0f), x + 140.0f, h * 0.3f, false);
                    sweep.addColour (0.5, accentLight.withAlpha (0.16f));
                    g.setGradientFill (sweep);
                    g.fillAll();
                }
                if (t < 0.45f)
                {
                    const float e = t / 0.45f;
                    g.setColour (Colours::black.withAlpha (1.0f - e * e * (3.0f - 2.0f * e)));
                    g.fillAll();
                }
            }
            for (auto& w : waves)
            {
                const float k = 1.0f - w.life / w.max, e = 1.0f - (1.0f - k) * (1.0f - k);
                const float r = w.r0 + (w.r1 - w.r0) * e;
                g.setColour (w.col.withAlpha (0.18f * (1.0f - k)));
                g.drawEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (w.c), 9.0f * (1.0f - k) + 1.0f);
                g.setColour (w.col.withAlpha (0.75f * (1.0f - k)));
                g.drawEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (w.c), 2.2f * (1.0f - k) + 0.6f);
            }
            for (auto& s : sparks)
            {
                const float a = jlimit (0.0f, 1.0f, s.life / s.max);
                // scintilla: scia arancio, alone caldo e nucleo bianco-giallo
                const auto tail = s.p - s.v * 0.045f;
                g.setGradientFill (ColourGradient (s.c.withAlpha (0.9f * a), s.p.x, s.p.y, accentDeep.withAlpha (0.0f), tail.x, tail.y, false));
                g.drawLine ({ s.p, tail }, s.size * 0.8f);
                ColourGradient glowG (Colour (0xffffe2a8).withAlpha (0.55f * a), s.p.x, s.p.y, accent.withAlpha (0.0f), s.p.x + s.size * 2.6f, s.p.y, true);
                g.setGradientFill (glowG);
                g.fillEllipse (Rectangle<float> (s.size * 5.2f, s.size * 5.2f).withCentre (s.p));
                g.setColour (Colour (0xfffff6dc).withAlpha (a));
                g.fillEllipse (Rectangle<float> (s.size * 0.9f, s.size * 0.9f).withCentre (s.p));
            }
        }
    private:
        struct Display : public Component
        {
            explicit Display (EditorBase& e) : ed (e) { setInterceptsMouseClicks (false, false); setOpaque (true); }
            void paint (Graphics& g) override
            {
                g.fillAll (Colour (0xff18181a));
                auto r = getLocalBounds().toFloat();
                const float it = ed.introT();
                if (kind == DisplayKind::orb)
                {
                    // all'apertura la sfera nasce dal centro con un piccolo rimbalzo
                    float s = 1.0f;
                    if (it < 1.0f)
                    {
                        const float u = jlimit (0.0f, 1.0f, (it - 0.1f) / 0.7f), c1 = 1.70158f, c3 = c1 + 1.0f;
                        s = jmax (0.001f, 1.0f + c3 * std::pow (u - 1.0f, 3.0f) + c1 * std::pow (u - 1.0f, 2.0f));
                    }
                    PluginLook::drawOrb (g, r.withSizeKeepingCentre (r.getWidth() * s, r.getHeight() * s), (float) ed.animPhase, jmax (ed.lvOut, it < 1.2f ? 0.8f * (1.0f - it / 1.2f) : 0.0f), ed.lvIn);
                    return;
                }
                r = r.reduced (6.0f, 10.0f);
                PluginLook::panelBox (g, r);
                if (kind == DisplayKind::scope) { paintScope (g, r); return; }
                auto plot = r.reduced (1.0f);
                const float lo = ed.spectrum.lo, hi = ed.spectrum.hi;
                auto xOf = [plot, lo, hi] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / lo) / std::log (hi / lo); };
                g.setFont (uiFont (10.5f, Font::bold));
                for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
                {
                    g.setColour (Palette::grid); g.drawVerticalLine ((int) xOf (hz), plot.getY(), plot.getBottom());
                    g.setColour (Palette::textDim.withAlpha (0.7f));
                    g.drawText (hz >= 1000 ? String ((int) (hz / 1000)) + "k" : String ((int) hz), Rectangle<float> (xOf (hz) - 16, plot.getBottom() - 15, 32, 12), Justification::centred);
                }
                for (float db = -12.0f; db > -90.0f; db -= 12.0f)
                {
                    g.setColour (Palette::grid);
                    g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * (-db) / 90.0f), plot.getX(), plot.getRight());
                }
                lastPlot = plot;
                if (ed.displayOverlay) ed.displayOverlay (g, plot, xOf);
                ed.drawSpectrum (g, plot, xOf);
                if (ed.displayOverlayTop) ed.displayOverlayTop (g, plot, xOf);
                g.setColour (Palette::textDim.withAlpha (0.8f));
                g.setFont (uiFont (10.5f));
                if (! ed.displayOverlayTop) g.drawText ("grigio = ingresso   arancio = uscita", plot.reduced (8.0f, 5.0f), Justification::topLeft);
                if (it < 1.1f && it > 0.1f)
                {
                    // linea di scansione all'apertura
                    const float u = (it - 0.1f) / 1.0f, x = plot.getX() + plot.getWidth() * (1.0f - (1.0f - u) * (1.0f - u));
                    g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.0f), x - 60.0f, 0, Palette::accent.withAlpha (0.35f * (1.0f - u)), x, 0, false));
                    g.fillRect (Rectangle<float>::leftTopRightBottom (jmax (plot.getX(), x - 60.0f), plot.getY(), x, plot.getBottom()));
                    g.setColour (Colours::white.withAlpha (0.9f * (1.0f - u)));
                    g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
                }
            }
            void paintScope (Graphics& g, Rectangle<float> r)
            {
                using namespace Palette;
                const auto c = r.getCentre();
                const float rad = jmin (r.getWidth(), r.getHeight()) * 0.44f;
                g.setColour (grid);
                g.drawEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c), 1.0f);
                g.drawEllipse (Rectangle<float> (rad, rad).withCentre (c), 1.0f);
                g.drawLine (c.x - rad, c.y, c.x + rad, c.y);
                g.drawLine (c.x, c.y - rad, c.x, c.y + rad);
                g.drawLine (c.x - rad * 0.707f, c.y - rad * 0.707f, c.x + rad * 0.707f, c.y + rad * 0.707f);
                g.drawLine (c.x + rad * 0.707f, c.y - rad * 0.707f, c.x - rad * 0.707f, c.y + rad * 0.707f);
                g.setColour (textDim.withAlpha (0.8f)); g.setFont (uiFont (10.5f, Font::bold));
                g.drawText ("M", Rectangle<float> (c.x - 10, c.y - rad - 2, 20, 12), Justification::centred);
                g.drawText ("L", Rectangle<float> (c.x - rad * 0.8f - 16, c.y - rad * 0.8f - 4, 14, 12), Justification::centred);
                g.drawText ("R", Rectangle<float> (c.x + rad * 0.8f + 2, c.y - rad * 0.8f - 4, 14, 12), Justification::centred);
                auto* an = ed.fx.analysis.load (std::memory_order_acquire);
                if (an == nullptr) return;
                // vettorscopio: punti degli ultimi campioni (mono = linea verticale, largo = nuvola che si apre)
                constexpr uint32 N = EffectBase::Analysis::N;
                const uint32 pos = an->pos.load (std::memory_order_acquire);
                const int n = 1536;
                float pk = 1.0e-4f;
                for (int i = 0; i < n; ++i) { const uint32 k = (pos - (uint32) n + (uint32) i) & (N - 1); pk = jmax (pk, std::abs (an->outL[k]), std::abs (an->outR[k])); }
                scale += ((0.9f / pk) - scale) * (pk * scale > 1.0f ? 1.0f : 0.05f);
                scale = jlimit (1.0f, 60.0f, scale);
                // nuvola di punti sfumati (alone largo e tenue + nucleo piccolo): morbida, senza linee spezzate
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (r.toNearestInt());
                const auto halo = accent.withAlpha (0.035f + 0.03f * ed.lvOut), core = accentLight.withAlpha (0.10f + 0.12f * ed.lvOut);
                for (int pass = 0; pass < 2; ++pass)
                {
                    g.setColour (pass == 0 ? halo : core);
                    const float d = pass == 0 ? 7.0f : 2.2f;
                    for (int i = 0; i < n; i += (pass == 0 ? 2 : 1))
                    {
                        const uint32 k = (pos - (uint32) n + (uint32) i) & (N - 1);
                        const float l = an->outL[k] * scale, rr = an->outR[k] * scale;
                        const float x = c.x + (rr - l) * 0.7071f * rad, y = c.y - (l + rr) * 0.7071f * rad;
                        g.fillEllipse (x - d * 0.5f, y - d * 0.5f, d, d);
                    }
                }
            }
            // interazione col mouse (per esempio bande e incroci del multibanda trascinabili sullo spettro)
            void send (int type, const MouseEvent& e, const MouseWheelDetails* w = nullptr)
            {
                if (! ed.displayMouse || lastPlot.isEmpty()) return;
                const float lo = ed.spectrum.lo, hi = ed.spectrum.hi;
                const auto plot = lastPlot;
                ed.displayMouse (type, e, plot, [plot, lo, hi] (float x) { return lo * std::pow (hi / lo, jlimit (0.0f, 1.0f, (x - plot.getX()) / plot.getWidth())); }, w);
                repaint();
            }
            void mouseMove (const MouseEvent& e) override        { send (0, e); }
            void mouseDown (const MouseEvent& e) override        { send (1, e); }
            void mouseDrag (const MouseEvent& e) override        { send (2, e); }
            void mouseUp (const MouseEvent& e) override          { send (3, e); }
            void mouseExit (const MouseEvent& e) override        { send (4, e); }
            void mouseDoubleClick (const MouseEvent& e) override { send (5, e); }
            void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { if (ed.displayMouse) send (6, e, &w); else Component::mouseWheelMove (e, w); }
            EditorBase& ed;
            DisplayKind kind = DisplayKind::orb;
            float scale = 1.0f;
            Rectangle<float> lastPlot;
        };
        Display display { *this };
    public:
        /** Disegni extra sullo spettro del display (bande, incroci): riceve la zona e la conversione Hz -> x. */
        std::function<void (Graphics&, Rectangle<float>, const std::function<float (float)>&)> displayOverlay, displayOverlayTop;
        /** Mouse sul display: tipo 0 movimento, 1 premuto, 2 trascinato, 3 rilasciato, 4 uscito, 5 doppio clic, 6 rotella. */
        std::function<void (int, const MouseEvent&, Rectangle<float>, const std::function<float (float)>&, const MouseWheelDetails*)> displayMouse;
    private:
        VBlankAttachment vblank { this, [this] { onFrame(); } };
        double lastFrame = 0.0, heldIn = 0.0, heldOut = 0.0;
    public:
        static inline int dbgFrames = 0;          // prove: fotogrammi disegnati e pausa piu' lunga tra due
        static inline double dbgMaxGap = 0.0;
    private:
        float tgtIn = 0.0f, tgtOut = 0.0f;
        float shownGlow = -1.0f, shownIn = -1.0f;

        OwnedArray<Slider> sliders;
        OwnedArray<Label> labels;
        OwnedArray<ToggleButton> toggles;
        OwnedArray<ComboBox> combos;
        OwnedArray<SliderParameterAttachment> attachments;
        OwnedArray<ButtonParameterAttachment> buttonAttachments;
        OwnedArray<ComboBoxParameterAttachment> comboAttachments;
        bool labelTipsDone = false;
        // le finestre degli effetti sono separate dalla finestra principale: serve una finestra delle nuvolette propria
        // (compare dopo mezzo secondo fermi sopra un comando)
        TooltipWindow tips { this, 500 };
    protected:
        std::map<Slider*, Label*> labelFor;
    };

    //==============================================================================
    class CompressorEditor : public EditorBase
    {
    public:
        explicit CompressorEditor (Compressor& c) : EditorBase (c, 840, 316), p (c)
        {
            rows = { &knob (*c.threshold, "Soglia"), &knob (*c.ratio, "Rapporto"), &knob (*c.attack, "Attacco"),
                     &knob (*c.release, "Rilascio"), &knob (*c.outGain, "Guadagno di output") };
            resized();
        }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight(), DisplayKind::spectrum);
            meter = r.removeFromBottom (34).reduced (20, 10).withHeight (12).toFloat();
            const int h = r.getHeight() / 2;
            placeKnobs ({ rows[0], rows[1], rows[2] }, r.removeFromTop (h), 130);
            placeKnobs ({ rows[3], rows[4] }, r, 130);
        }
        void paintExtra (Graphics& g) override { drawGrMeter (g, meter.withHeight (10), p.meterA.load()); }
        void repaintChanged() override
        {
            const float v = p.meterA.load();
            if (v != lastGr) { lastGr = v; repaint (grMeterArea (meter.withHeight (10))); }
        }
    private:
        Compressor& p;
        std::vector<Slider*> rows;
        Rectangle<float> meter;
        float lastGr = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class LimiterEditor : public EditorBase
    {
    public:
        explicit LimiterEditor (HardLimiter& l) : EditorBase (l, 860, 316), p (l)
        {
            peakBtn.setRadioGroupId (77); tpBtn.setRadioGroupId (77);
            for (auto* b : { &peakBtn, &tpBtn })
            {
                b->setColour (ToggleButton::tickColourId, Palette::text);
                addAndMakeVisible (b);
            }
            peakBtn.onClick = [this] { if (peakBtn.getToggleState()) *p.truePeak = false; };
            tpBtn.onClick   = [this] { if (tpBtn.getToggleState())   *p.truePeak = true; };
            rows = { &knob (*l.ceiling, "Ampiezza massima"), &knob (*l.boost, "Incrementa input"),
                     &knob (*l.lookahead, "Look-ahead"), &knob (*l.release, "Rilascio") };
            linkBtn = &toggle (*l.link, "Collega canali");
            zeroBtn = &toggle (*l.zeroLat, "Latenza zero");
            zeroBtn->setTooltip ("Senza look-ahead: nessun ritardo sulla voce.\nIl picco resta sotto il massimo, ma sui colpi molto forti il suono e' un po' piu' duro.");
            refresh();
            resized();
        }
        void refresh() override
        {
            const bool tp = p.truePeak->get();
            peakBtn.setToggleState (! tp, dontSendNotification);
            tpBtn.setToggleState (tp, dontSendNotification);
            if (rows.size() > 2) rows[2]->setEnabled (! p.zeroLat->get());   // il look-ahead non conta a latenza zero
        }
        void resized() override
        {
            auto r = splitDisplay (content(), content().getHeight(), DisplayKind::spectrum);
            auto top = r.removeFromTop (30).withSizeKeepingCentre (300, 30);
            peakBtn.setBounds (top.removeFromLeft (130));
            tpBtn.setBounds (top);
            r.removeFromTop (6);
            placeKnobs (rows, r.removeFromTop (130), 130);
            r.removeFromTop (6);
            auto opts = r.removeFromTop (30).withSizeKeepingCentre (360, 30);
            linkBtn->setBounds (opts.removeFromLeft (180));
            zeroBtn->setBounds (opts);
            meter = r.removeFromTop (34).reduced (20, 10).withHeight (12).toFloat();
        }
        void paintExtra (Graphics& g) override { drawGrMeter (g, meter.withHeight (10), p.meterA.load(), 20.0f); }
        void repaintChanged() override
        {
            const float v = p.meterA.load();
            if (v != lastGr) { lastGr = v; repaint (grMeterArea (meter.withHeight (10))); }
        }
    private:
        HardLimiter& p;
        float lastGr = std::numeric_limits<float>::quiet_NaN();
        ToggleButton peakBtn { "Picco" }, tpBtn { "Picco effettivo" };
        ToggleButton* linkBtn = nullptr;
        ToggleButton* zeroBtn = nullptr;
        std::vector<Slider*> rows;
        Rectangle<float> meter;
    };

    //==============================================================================
    class DynamicsEditor : public EditorBase
    {
    public:
        explicit DynamicsEditor (Dynamics& d) : EditorBase (d, 700, 610), p (d)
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
            auto r = body().reduced (10);
            r.removeFromBottom (18);
            showDisplay (r.removeFromTop (140), DisplayKind::spectrum);
            r.removeFromTop (4);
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
            g.setFont (uiFont (12.0f));
            g.drawText ("aperto  attacco  rilascio", leds.translated (0, 14).withHeight (12).expanded (20, 0), Justification::centred);
            drawGrMeter (g, compMeter, p.meterB.load());
            drawGrMeter (g, expMeter, p.meterC.load(), 60.0f);
            drawLed (g, limLed, p.limOn->get() && p.meterD.load() > 0.5f, Palette::fireRed);
        }

        void repaintChanged() override
        {
            const int st = (int) p.meterA.load();
            const int gateLit = p.gateOn->get() && st >= 1 && st <= 3 ? st : 0;   // quale LED del gate e' acceso
            if (gateLit != lastGateLit) { lastGateLit = gateLit; repaint (ledArea (leds)); }
            const float b = p.meterB.load(), c = p.meterC.load();
            if (b != lastB) { lastB = b; repaint (grMeterArea (compMeter)); }
            if (c != lastC) { lastC = c; repaint (grMeterArea (expMeter)); }
            const int lim = p.limOn->get() && p.meterD.load() > 0.5f ? 1 : 0;
            if (lim != lastLim) { lastLim = lim; repaint (ledArea (limLed)); }
        }

    private:
        Dynamics& p;
        int lastGateLit = -1, lastLim = -1;
        float lastB = std::numeric_limits<float>::quiet_NaN(), lastC = std::numeric_limits<float>::quiet_NaN();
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
            enableSpectrum();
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
            for (auto* b : { &qBtn, &wBtn }) { b->setColour (ToggleButton::tickColourId, Palette::text); addAndMakeVisible (b); }
            qBtn.onClick = [this] { if (qBtn.getToggleState()) *p.constQ = true; };
            wBtn.onClick = [this] { if (wBtn.getToggleState()) *p.constQ = false; };
            quiet = &toggle (*e.ultraQuiet, "Ultrasilenzioso");
            quiet->setTooltip ("Solo per compatibilita' con Adobe Audition: viene salvato nell'esportazione verso Audition, non cambia il suono qui");
            r30.setRadioGroupId (92); r96.setRadioGroupId (92);
            for (auto* b : { &r30, &r96 }) { b->setColour (ToggleButton::tickColourId, Palette::text); addAndMakeVisible (b); }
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
            auto r = body().reduced (10);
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
            PluginLook::panelBox (g, gr);

            const float range = p.range30->get() ? 15.0f : 48.0f;
            g.setFont (uiFont (12.0f));
            for (double f : { 30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
            {
                const float x = xFor (f);
                g.setColour (Palette::grid);
                g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
                g.setColour (Palette::textDim);
                if (x < gr.getRight() - 40)
                    g.drawText (f >= 1000 ? String (f / 1000.0) + "k" : String ((int) f), Rectangle<float> (x - 15, gr.getBottom() - 13, 30, 12), Justification::centred);
            }
            for (float d = -range; d <= range + 0.1f; d += (range > 20 ? 12.0f : 5.0f))
            {
                const float y = yFor (d, range);
                g.setColour (d == 0 ? Palette::textDim.withAlpha (0.45f) : Palette::grid);
                g.drawHorizontalLine ((int) y, gr.getX(), gr.getRight());
                g.setColour (Palette::textDim);
                const float ly = jlimit (gr.getY() + 1.0f, gr.getBottom() - 13.0f, y - 6.0f);
                g.drawText (String ((int) d), Rectangle<float> (gr.getRight() - 28, ly, 26, 12), Justification::centredRight);
            }

            // curva (ricalcolata solo quando cambia qualcosa; il vettore di confronto e' un membro riutilizzato)
            paintSnap.clear();
            for (auto* prm : p.getParameters()) paintSnap.push_back (prm->getValue());
            paintSnap.push_back ((float) p.getSampleRateForUi());   // anche il cambio di frequenza della scheda cambia la curva
            if (paintSnap != curveSnap || graph != curveArea)
            {
                curveSnap = paintSnap; curveArea = graph;
                const double sr = jmax (44100.0, p.getSampleRateForUi());
                auto filters = p.design (sr);
                const double masterDb = p.masterGain->get();
                curve.clear();
                for (float x = gr.getX(); x <= gr.getRight(); x += 1.0f)
                {
                    const double f = freqFor (x);
                    std::complex<double> h (1.0, 0.0);
                    const double w = MathConstants<double>::twoPi * jmin (f, sr * 0.499) / sr;
                    const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;   // una volta per frequenza
                    for (auto& q : filters) h *= q.response (z1, z2);
                    const float y = yFor ((float) (20.0 * std::log10 (jmax (1.0e-9, std::abs (h))) + masterDb), range);
                    const float yc = jlimit (gr.getY(), gr.getBottom(), y);
                    if (x == gr.getX()) curve.startNewSubPath (x, yc); else curve.lineTo (x, yc);
                }
                curveFill = curve;
                curveFill.lineTo (gr.getRight(), yFor (0.0f, range));
                curveFill.lineTo (gr.getX(), yFor (0.0f, range));
                curveFill.closeSubPath();
            }
            // spettro in tempo reale dietro la curva (scala propria: da 0 a -90 dB)
            drawSpectrum (g, gr.reduced (1.0f), [this] (float hz) { return xFor ((double) hz); }, 0.0f, -90.0f, false, true);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (graph.reduced (1));
                const float y0 = yFor (0.0f, range);
                g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.10f + 0.20f * glow()), 0, gr.getY(), Palette::accent.withAlpha (0.02f), 0, y0, false));
                g.fillPath (curveFill);
                PluginLook::glowCurve (g, curve, 2.2f, Palette::accent, glow());
            }

            // punti trascinabili
            g.setFont (uiFont (11.0f, Font::bold));
            usedLabels.clear();
            for (int i = 0; i < (int) columns.size(); ++i)
            {
                auto pt = nodePos (i, range);
                const bool on = columns[(size_t) i].on->getToggleState();
                if (on) { g.setColour (Palette::accent.withAlpha (0.35f + 0.3f * glow())); g.fillEllipse (Rectangle<float> (15, 15).withCentre (pt)); }
                g.setColour (on ? Colour (0xffffe0b0) : Palette::textDim.withAlpha (0.5f));
                g.fillEllipse (Rectangle<float> (8, 8).withCentre (pt));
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

        void repaintChanged() override
        {
            // il grafico dipende dai parametri, dallo stato dei pulsanti di banda (che seguono i parametri in modo asincrono) e dalla frequenza
            timerSnap.clear();
            for (auto* prm : p.getParameters()) timerSnap.push_back (prm->getValue());
            for (auto& c : columns) timerSnap.push_back (c.on->getToggleState() ? 1.0f : 0.0f);
            timerSnap.push_back ((float) p.getSampleRateForUi());   // cambio di frequenza della scheda: la curva cambia
            if (timerSnap == lastTimerSnap) return;
            std::swap (timerSnap, lastTimerSnap);
            // grafico + punti (quadrati 7x7) + etichette, che possono salire fino a ~54 px sopra il grafico
            repaint (Rectangle<int> (graph.getX() - 14, graph.getY() - 62, graph.getWidth() + 28, graph.getHeight() + 66)
                         .getIntersection (body()));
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

        void audioChanged() override { repaint (graph); }
        Slider* bar (AudioParameterFloat& prm)
        {
            auto& s = knob (prm, {}, false);
            s.setSliderStyle (Slider::LinearBar);
            s.setColour (Slider::trackColourId, Palette::fireRed.withAlpha (0.35f));
            s.setColour (Slider::textBoxTextColourId, Palette::text);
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
        std::vector<float> curveSnap, paintSnap, timerSnap, lastTimerSnap;
        std::vector<Rectangle<float>> usedLabels;
        Path curve, curveFill;
        int dragging = -1;
    };

    //==============================================================================
    /** Risposta in frequenza L/R di un programma Equalizer APO, con i tracciati gia' pronti.
        Si ricalcola solo quando cambiano programma (puntatore), guadagno aggiunto o area del grafico.
        Usata da ApoEditor e da ApoImportPanel. */
    struct ApoCurveCache
    {
        double lo = -12, hi = 12;   // estremi verticali del grafico (dB)
        Path paths[2];              // L, R

        /** Ricalcola se serve; restituisce true se ha ricalcolato. */
        bool update (const std::shared_ptr<ApoProgram>& prog, double extraDb, Rectangle<int> area)
        {
            if (valid && prog == program && extraDb == extra && area == bounds) return false;
            valid = true; program = prog; extra = extraDb; bounds = area;
            lo = -12; hi = 12;
            for (int c = 0; c < 2; ++c) { resp[c].clear(); paths[c].clear(); }
            if (program == nullptr) return true;
            const auto gr = area.toFloat();
            const double sr = program->sampleRate > 0.0 ? program->sampleRate : 48000.0;   // frequenza con cui sono stati progettati i filtri
            for (float x = gr.getX(); x <= gr.getRight(); x += 2.0f)
            {
                const double f = std::pow (10.0, jmap ((double) x, (double) gr.getX(), (double) gr.getRight(), std::log10 (20.0), std::log10 (20000.0)));
                const double w = MathConstants<double>::twoPi * jmin (f, sr * 0.499) / sr;
                const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;   // una volta per frequenza
                for (int c = 0; c < 2; ++c)
                {
                    std::complex<double> h (1.0, 0.0);
                    for (auto& q : program->ch[c].filters) h *= q.response (z1, z2);
                    const double d = 20.0 * std::log10 (jmax (1.0e-9, std::abs (h))) + program->graphicDb (c, f) + program->ch[c].gainDb + extra;
                    resp[c].push_back (d);
                    lo = jmin (lo, d - 3); hi = jmax (hi, d + 3);
                }
            }
            lo = jmax (lo, -60.0); hi = jmin (hi, 30.0);
            for (int c = 0; c < 2; ++c)
                for (size_t k = 0; k < resp[c].size(); ++k)
                {
                    const float x = gr.getX() + (float) k * 2.0f;
                    const float y = (float) jmap (resp[c][k], lo, hi, (double) gr.getBottom(), (double) gr.getY());
                    if (k == 0) paths[c].startNewSubPath (x, y); else paths[c].lineTo (x, y);
                }
            return true;
        }

        /** Disegna le curve (prima R, poi L sopra), come sempre: L arancio 2 px, R giallo 1.2 px. */
        void strokeCurves (Graphics& g, float glow = 0.0f) const
        {
            g.setColour (Palette::fireYellow.withAlpha (0.8f));
            g.strokePath (paths[1], PathStrokeType (1.2f));
            PluginLook::glowCurve (g, paths[0], 2.0f, Palette::accent, glow);
        }

        /** Zona che le curve tracciate occupano (spessore del tratto compreso). */
        Rectangle<int> drawBounds() const
        {
            Rectangle<int> r;   // (una curva piatta ha altezza zero: si allarga prima di unire)
            for (auto& path : paths)
                if (! path.isEmpty()) r = r.getUnion (path.getBounds().expanded (14.0f).getSmallestIntegerContainer());
            return r;
        }

    private:
        bool valid = false;
        std::shared_ptr<ApoProgram> program;   // tenuto vivo: il confronto per puntatore resta affidabile
        double extra = 0;
        Rectangle<int> bounds;
        std::vector<double> resp[2];
    };

    //==============================================================================
    class ApoEditor : public EditorBase
    {
    public:
        // la finestra di scelta file va chiusa per prima: il suo distruttore fa girare i messaggi (timer dell'editor)
        ~ApoEditor() override { chooser.reset(); }

        explicit ApoEditor (ApoEQ& e) : EditorBase (e, 820, 600), p (e)
        {
            enableSpectrum();
            gain = &knob (*e.outGain, "Guadagno di uscita:", false);
            text.setMultiLine (true, false);
            text.setReturnKeyStartsNewLine (true);
            text.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::plain));
            text.setColour (TextEditor::backgroundColourId, Colour (0xff070405));
            text.setColour (TextEditor::textColourId, Palette::text);
            shownConfig = p.getConfig();
            knownProg = p.getProgram();
            text.setText (shownConfig, false);
            text.onTextChange = [this] { userEdited = text.getText() != shownConfig; };
            addAndMakeVisible (text);
            for (auto* b : { &importBtn, &applyBtn, &exportBtn }) addAndMakeVisible (b);
            importBtn.onClick = [this]
            {
                chooser = std::make_unique<FileChooser> ("Importa preset Equalizer APO",
                    File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("EqualizerAPO").getChildFile ("config"), "*.txt;*.cfg;*.peace");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    auto f = fc.getResult();
                    if (f == File()) return;
                    p.importFile (f);
                    loadTextFromEffect();
                });
            };
            applyBtn.onClick = [this]
            {
                if (! externalPending) { applyText(); return; }
                // la configurazione e' cambiata da fuori mentre il testo era modificato: non sovrascrivere in silenzio
                AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                                                           .withTitle ("Equalizer APO")
                                                           .withMessage ("La configurazione e' stata cambiata da fuori (import o preset) mentre modificavi il testo.\n"
                                                                         "Applicare comunque il testo dell'editor?")
                                                           .withButton ("Applica il mio testo", 1)
                                                           .withButton ("Carica quella nuova", 2)
                                                           .withButton ("Annulla", 0),
                    [safe = Component::SafePointer<ApoEditor> (this)] (int r)
                    {
                        if (safe == nullptr || r == 0) return;
                        if (r == 1) safe->applyText();
                        else        safe->loadTextFromEffect();
                    });
            };
            exportBtn.onClick = [this]
            {
                chooser = std::make_unique<FileChooser> ("Esporta configurazione Equalizer APO", File::getSpecialLocation (File::userDocumentsDirectory), "*.txt");
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult() == File()) return;
                    const auto f = fc.getResult().withFileExtension ("txt");   // estensione prima del controllo di sovrascrittura
                    auto write = [safe = Component::SafePointer<ApoEditor> (this), f]
                    {
                        if (safe == nullptr) return;
                        // con modifiche non ancora applicate si esporta il testo che si vede nell'editor
                        if (! f.replaceWithText (safe->userEdited ? safe->text.getText() : safe->p.getConfig()))
                            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Esporta", "Impossibile scrivere il file:\n" + f.getFullPathName());
                    };
                    if (! f.existsAsFile()) { write(); return; }
                    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                                                               .withTitle ("Esporta")
                                                               .withMessage ("Il file " + f.getFileName() + " esiste gia'. Sostituirlo?")
                                                               .withButton ("Sostituisci", 1)
                                                               .withButton ("Annulla", 0),
                                            [write] (int r) { if (r == 1) write(); });
                });
            };
            info.setColour (Label::textColourId, Palette::textDim);
            addAndMakeVisible (info);
            showResult (p.getWarnings());
            resized();
        }

        void resized() override
        {
            auto r = body().reduced (10);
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

        void audioChanged() override { repaint (graph.expanded (2)); }
        void paintExtra (Graphics& g) override
        {
            auto gr = graph.toFloat();
            PluginLook::panelBox (g, gr);
            auto prog = p.getProgram();
            if (prog == nullptr) return;
            curves.update (prog, (double) p.outGain->get(), graph);
            paintedCurves = paintedCurves.getUnion (curves.drawBounds());
            const double lo = curves.lo, hi = curves.hi;
            g.setFont (uiFont (12.0f));
            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                const float x = (float) jmap (std::log10 (f), std::log10 (20.0), std::log10 (20000.0), (double) gr.getX(), (double) gr.getRight());
                g.setColour (Palette::grid); g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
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
            drawSpectrum (g, gr.reduced (1.0f), [gr] (float hz) { return (float) jmap (std::log10 ((double) hz), std::log10 (20.0), std::log10 (20000.0), (double) gr.getX(), (double) gr.getRight()); }, 0.0f, -90.0f, false, true);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (graph.reduced (1));
                curves.strokeCurves (g, glow());
            }
            g.setColour (Palette::textDim);
            g.drawText ("L arancio  -  R giallo", gr.reduced (6).removeFromTop (14), Justification::topLeft);
        }

        void repaintChanged() override
        {
            // il grafico cambia solo con programma, guadagno di uscita o dimensioni
            auto prog = p.getProgram();
            const float gainNow = p.outGain->get();
            if (prog == timerProg && gainNow == timerGain && graph == timerGraph) return;
            timerProg = prog; timerGain = gainNow; timerGraph = graph;
            // la curva non e' limitata al riquadro (sotto i -60 dB esce dal grafico): si ridisegna il grafico
            // (con le scritte dei dB che sporgono di 6 px) piu' tutte le zone dove sono state disegnate curve
            Rectangle<int> area = graph.expanded (2, 8).getUnion (paintedCurves);
            if (prog != nullptr)
            {
                curves.update (prog, (double) gainNow, graph);
                area = area.getUnion (curves.drawBounds());
            }
            paintedCurves = {};
            repaint (area.getIntersection (body()));
        }

        void refresh() override
        {
            // configurazione cambiata da fuori (pannello di import, preset, annulla)? Il programma cambia con lei
            auto prog = p.getProgram();
            if (prog == knownProg) return;
            knownProg = prog;
            if (p.getConfig() == shownConfig) return;   // stesso testo (es. solo cambio di frequenza)
            if (! userEdited) { loadTextFromEffect(); return; }
            externalPending = true;
            info.setText ("Attenzione: la configurazione e' cambiata da fuori. \"Applica\" la sostituirebbe con il testo qui sotto.", dontSendNotification);
        }

    private:
        void applyText()
        {
            shownConfig = text.getText();
            showResult (p.setConfig (shownConfig));
            knownProg = p.getProgram();
            userEdited = externalPending = false;
        }

        void loadTextFromEffect()
        {
            shownConfig = p.getConfig();
            knownProg = p.getProgram();
            text.setText (shownConfig, false);
            userEdited = externalPending = false;
            showResult (p.getWarnings());
        }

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
        ApoCurveCache curves;
        String shownConfig;                               // configurazione mostrata nell'editor di testo
        std::shared_ptr<ApoProgram> knownProg;            // programma corrispondente (cambia a ogni setConfig)
        bool userEdited = false, externalPending = false; // testo modificato a mano / configurazione cambiata da fuori nel frattempo
        std::shared_ptr<ApoProgram> timerProg;            // stato visto dall'ultimo controllo del timer
        float timerGain = std::numeric_limits<float>::quiet_NaN();
        Rectangle<int> timerGraph, paintedCurves;          // paintedCurves: zone dove paint ha disegnato curve finora
    };

    //==============================================================================
    inline AudioProcessorEditor* Compressor::createEditor()   { return new CompressorEditor (*this); }
    inline AudioProcessorEditor* HardLimiter::createEditor()  { return new LimiterEditor (*this); }
    inline AudioProcessorEditor* Dynamics::createEditor()     { return new DynamicsEditor (*this); }
    inline AudioProcessorEditor* ParametricEQ::createEditor() { return new EQEditor (*this); }
    inline AudioProcessorEditor* ApoEQ::createEditor()        { return new ApoEditor (*this); }
}
