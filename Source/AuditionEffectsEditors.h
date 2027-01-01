#pragma once
// Interfacce grafiche degli effetti compatibili Audition (incluso da AuditionEffects.h)
#include "WindowActivity.h"

namespace AuditionFx
{
    /** Fondo fermo di un grafico (riquadro, griglia, scritte dei bordi) in un'immagine opaca: si rifa' solo se cambia qualcosa. */
    struct StillImage
    {
        template <typename Paint>
        void draw (Graphics& g, Rectangle<int> area, double k1, double k2, const Image& backdrop, float scale, Paint&& paintStatic)
        {
            const float sc = scale > 0.0f ? scale : 1.0f;
            const int px = (int) std::floor ((float) area.getX() * sc), py = (int) std::floor ((float) area.getY() * sc);
            if (img.isNull() || cacheLost (img) || area != lastArea || k1 != key1 || k2 != key2 || sc != lastScale || ! (back == backdrop))
            {
                const int w = (int) std::ceil ((float) area.getRight() * sc) - px, h = (int) std::ceil ((float) area.getBottom() * sc) - py;
                if (img.isNull() || img.getWidth() != w || img.getHeight() != h) img = cachedImage (Image::RGB, w, h, false);
                lastArea = area; key1 = k1; key2 = k2; lastScale = sc; back = backdrop;
                Graphics ig (img);
                ig.addTransform (AffineTransform::scale (sc).translated ((float) -px, (float) -py));
                ig.drawImageTransformed (backdrop, AffineTransform::scale (1.0f / sc));
                paintStatic (ig);
            }
            g.setOpacity (1.0f);   // il disegno di un'immagine eredita la trasparenza dell'ultimo colore usato
            g.drawImageTransformed (img, AffineTransform::translation ((float) px, (float) py).scaled (1.0f / sc));
        }
    private:
        Image img, back;
        Rectangle<int> lastArea;
        double key1 = 0.0, key2 = 0.0;
        float lastScale = 0.0f;
    };

    /** Riquadro comune di tutti i grafici: legenda ferma in alto, frequenze in una striscia sotto, dB in una colonna a destra.
        La zona del disegno (plotOf) resta libera dalle scritte. Tutto fermo, in memoria. */
    struct GraphFace
    {
        struct Key { Colour c; const char* t; };
        struct Tick { float at; int db; };   // at: 0 = in cima al grafico, 1 = in fondo
        static constexpr int left = 14, right = 42, top = 30, bottom = 24;
        static Rectangle<int> plotOf (Rectangle<int> frame) { return frame.withTrimmedLeft (left).withTrimmedRight (right).withTrimmedTop (top).withTrimmedBottom (bottom); }
        void draw (Graphics& g, Rectangle<int> frame, const Image& backdrop, float scale, const std::vector<Key>& keys, const std::vector<Tick>& ticks,
                   const std::function<float (float)>& xOf, double key = 0.0);
        StillImage img;
    };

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
            // prove dell'interfaccia: BQ_UI_GLOW=0..1 simula l'audio che passa
            const auto forced = SystemStats::getEnvironmentVariable ("BQ_UI_GLOW", {});
            if (forced.isNotEmpty()) { lvIn = lvOut = jlimit (0.0f, 1.0f, forced.getFloatValue()); glowFixed = true; }
            litGlow = lvOut;
            getProperties().set ("bq.glow", lvOut);
            getProperties().set ("bq.phase", 0.0);
            addChildComponent (display);
            addAndMakeVisible (levels);
            setupHeader();
            setSpectrumScale (-12.0f, -84.0f);
            addMouseListener (&hover, true);
            followWindow();
        }
        // l'effetto deve sapere che l'editor non c'e' piu': altrimenti alla riapertura non ne crea uno nuovo (e si vedrebbero i controlli generici)
        ~EditorBase() override { removeMouseListener (&hover); watchAudio (false); fx.editorBeingDeleted (this); setLookAndFeel (nullptr); }

        /** Zona utile sotto la testata e sopra la barra in basso. */
        Rectangle<int> content() const { return getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (12); }

        /** Sfera animata (a sinistra) e lastra delle manopole (a destra): r viene diviso, restituisce la zona dei comandi. */
        enum class DisplayKind { orb, spectrum, scope };
        /** Display a sinistra (sfera, spettro o vettorscopio) e lastra delle manopole a destra: restituisce la zona dei comandi. */
        Rectangle<int> splitDisplay (Rectangle<int> r, int w, DisplayKind k)
        {
            orbArea = r.removeFromLeft (w);
            showDisplay (orbArea, k);
            slabArea = r.withTrimmedLeft (10);
            return slabArea.reduced (16, 10);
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

        // ------------------------------------------------------------ misure IN e OUT della testata
        /** Livello vero in ingresso e in uscita, sinistra e destra: barra = picco, trattino = picco tenuto, numero = picco
            piu' alto degli ultimi 2 secondi in dBFS. Oltre 0 dB il numero resta rosso finche' non si fa clic. */
        class LevelMeter : public Component, public SettableTooltipClient
        {
        public:
            static constexpr int width = 214;
            struct Row
            {
                float db[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
                double holdAt[2] {};
                float shown = -100.0f; double shownAt = 0.0;
                bool over = false;
            };
            Row in, out;

            LevelMeter()
            {
                setTooltip ("Livello che entra (IN) e che esce (OUT) dall'effetto, sinistra e destra, in dB.\n"
                            "Rosso: oltre 0 dB. Clic per azzerare il picco.");
            }
            /** Barra: proporzione per un livello in dB. Piu' spazio alla zona che conta, tra -24 e 0. */
            static float pos (float db) { return std::pow (jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f), 1.4f); }

            void update (EffectBase& fx, float dt, double now)
            {
                bool changed = false;
                auto row = [&] (Row& r, std::atomic<float>* src)
                {
                    float top = -100.0f;
                    for (int c = 0; c < 2; ++c)
                    {
                        const float pk = Decibels::gainToDecibels (src[c].exchange (0.0f), -100.0f), before = r.db[c], heldBefore = r.hold[c];
                        // salita immediata, discesa 26 dB al secondo (come un meter di picco)
                        r.db[c] = jmax (pk, r.db[c] - 26.0f * dt, -100.0f);
                        if (pk >= r.hold[c]) { r.hold[c] = pk; r.holdAt[c] = now; }
                        else if (now - r.holdAt[c] > 1.2) r.hold[c] = jmax (r.db[c], r.hold[c] - 40.0f * dt);
                        top = jmax (top, pk);
                        changed = changed || r.db[c] != before || r.hold[c] != heldBefore;
                    }
                    if (top >= r.shown) { changed = changed || top != r.shown; r.shown = top; r.shownAt = now; }
                    else if (! r.over && now - r.shownAt > 2.0) { r.shown = jmax (r.db[0], r.db[1]); r.shownAt = now; changed = true; }
                    if (top > 0.0f) r.over = true;
                };
                row (in, fx.chIn); row (out, fx.chOut);
                if (changed) repaint();
            }
            void mouseDown (const MouseEvent&) override { in = {}; out = {}; repaint(); }

            void paint (Graphics& g) override
            {
                using namespace Palette;
                const float x0 = 30.0f, w = 134.0f;
                auto row = [&] (const Row& r, const char* name, float y)
                {
                    g.setColour (text); g.setFont (uiFont (11.0f, Font::bold));
                    g.drawText (name, Rectangle<float> (0.0f, y - 2.0f, 28.0f, 14.0f), Justification::centredLeft);
                    for (int c = 0; c < 2; ++c)
                    {
                        const Rectangle<float> bar (x0, y + 6.0f * (float) c, w, 4.0f);
                        g.setColour (Colour (0xff060607)); g.fillRoundedRectangle (bar.expanded (1.0f), 2.0f);
                        g.setColour (Colour (0xff2d292a)); g.fillRoundedRectangle (bar, 1.5f);
                        const float p = pos (r.db[c]) * w, z = pos (0.0f) * w;
                        if (p > 0.5f)
                        {
                            ColourGradient grad (measureDeep, x0, 0, measureLight, x0 + z, 0, false);
                            grad.addColour (0.6, measure);
                            g.setGradientFill (grad);
                            g.fillRoundedRectangle (bar.withWidth (jmin (p, z)), 1.5f);
                            if (p > z) { g.setColour (Colour (0xfff13e5c)); g.fillRect (bar.withX (x0 + z).withWidth (p - z)); }
                        }
                        if (r.hold[c] > -59.0f)
                        {
                            g.setColour (r.hold[c] > 0.0f ? Colour (0xfff13e5c) : Colours::white.withAlpha (0.9f));
                            g.fillRect (Rectangle<float> (x0 + jmin (w - 1.5f, pos (r.hold[c]) * w - 0.75f), bar.getY(), 1.5f, 4.0f));
                        }
                    }
                    const Rectangle<float> num (x0 + w + 6.0f, y - 2.5f, 44.0f, 15.0f);
                    if (r.over) { g.setColour (Colour (0xffd9203f)); g.fillRoundedRectangle (num, 3.0f); }
                    g.setColour (r.over ? Colours::white : r.shown > -60.0f ? measureLight : textDim);
                    g.setFont (numberFont (14.0f, true));
                    g.drawText (r.shown <= -60.0f ? String ("-inf") : (r.shown > 0.04f ? "+" : "") + String (r.shown, 1), num, Justification::centred);
                };
                row (in, "IN", 9.0f);
                row (out, "OUT", 34.0f);
                // scala comune in mezzo
                g.setFont (numberFont (12.0f));
                for (int db : { -48, -24, -12, 0 })
                {
                    const float x = x0 + pos ((float) db) * w;
                    g.setColour (db == 0 ? text.withAlpha (0.85f) : textDim);
                    g.drawText (String (db), Rectangle<float> (x - 12.0f, 20.5f, 24.0f, 12.0f), Justification::centred);
                }
            }
        };
        LevelMeter levels;

        // ------------------------------------------------------------ comandi della testata
        /** Collegamento all'accensione dell'effetto nella finestra principale (stesso bypass, stesso annulla). Senza, il pulsante non c'e'. */
        struct PowerLink { std::function<bool()> isOn, allowed; std::function<void()> toggle; };
        void setPowerLink (PowerLink l)
        {
            power = std::move (l);
            powerBtn.setVisible (power.isOn != nullptr);
            updateHeader();
            offAmount = isOff() ? 1.0f : 0.0f;
            layoutHeader();
        }
        /** Impostazioni A/B conservate da chi apre la finestra. */
        void setCompareState (std::shared_ptr<CompareState> s) { if (s != nullptr) { compare = std::move (s); updateHeader(); } }

        std::vector<float> parameterValues() const
        {
            std::vector<float> v;
            for (auto* q : fx.getParameters()) v.push_back (q->getValue());
            extraValues (v, false);
            return v;
        }
        /** Porta i parametri ai valori dati, uno per uno e con inizio e fine del gesto: valgono le transizioni senza click di sempre. */
        void applyParameterValues (const std::vector<float>& v)
        {
            const auto& ps = fx.getParameters();
            for (int i = 0; i < ps.size() && i < (int) v.size(); ++i)
            {
                if (std::abs (ps[i]->getValue() - v[(size_t) i]) < 1.0e-7f) continue;
                ps[i]->beginChangeGesture();
                ps[i]->setValueNotifyingHost (v[(size_t) i]);
                ps[i]->endChangeGesture();
            }
            if (v.size() > (size_t) ps.size()) applyExtraValues (v, (size_t) ps.size());
        }
        /** Dati che non sono parametri (le scene di "Voce a scatti"): seguono A/B e Reset, in coda ai parametri. */
        virtual void extraValues (std::vector<float>&, bool /*defaults*/) const {}
        virtual void applyExtraValues (const std::vector<float>&, size_t /*from*/) {}
        void selectCompare (bool b)
        {
            if (compare->onB == b) return;
            finishTyping (nullptr);
            auto now = parameterValues();
            if (compare->other.empty()) compare->other = now;   // B parte uguale ad A
            applyParameterValues (compare->other);
            compare->other = std::move (now);
            compare->onB = b;
            updateHeader();
        }
        /** Copia l'impostazione che si sente sull'altra. */
        void copyCompare() { finishTyping (nullptr); compare->other = parameterValues(); }
        void resetParameters()
        {
            finishTyping (nullptr);
            std::vector<float> d;
            for (auto* q : fx.getParameters()) d.push_back (q->getDefaultValue());
            extraValues (d, true);
            auto now = parameterValues();
            if (sameValues (now, d)) return;
            compare->beforeReset = std::move (now);
            applyParameterValues (d);
            compare->afterReset = parameterValues();
            updateHeader();
        }
        void undoReset()
        {
            if (compare->beforeReset.empty()) return;
            finishTyping (nullptr);
            applyParameterValues (compare->beforeReset);
            compare->beforeReset.clear(); compare->afterReset.clear();
            updateHeader();
        }
        /** Vero subito dopo un ripristino, finche' non si tocca altro: il pulsante diventa "Annulla". */
        bool canUndoReset() const { return ! compare->beforeReset.empty() && sameValues (parameterValues(), compare->afterReset); }
        HeaderButton powerBtn { HeaderButton::Kind::power, "Acceso" }, aBtn { HeaderButton::Kind::segmentA, "A" }, bBtn { HeaderButton::Kind::segmentB, "B" },
                     resetBtn { HeaderButton::Kind::text, "Reset" };
        /** Chiude il campo del valore aperto (se c'e'), tenendo quello che e' stato scritto. */
        void finishTyping (const Component* except)
        {
            for (auto* s : sliders)
                if (auto* v = dynamic_cast<ValueSlider*> (s); v != nullptr && v->isEditing())
                    if (except == nullptr || v->getField() == nullptr || (except != v->getField() && ! v->getField()->isParentOf (except))) v->closeField (true, false);
        }

    private:
        static bool sameValues (const std::vector<float>& a, const std::vector<float>& b)
        {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i) if (std::abs (a[i] - b[i]) > 1.0e-5f) return false;
            return true;
        }
        bool isOff() const { return power.isOn != nullptr && ! power.isOn(); }
        void setupHeader()
        {
            addChildComponent (powerBtn);
            for (auto* b : { &aBtn, &bBtn, &resetBtn }) addAndMakeVisible (b);
            powerBtn.onClick = [this] { if (power.toggle) power.toggle(); updateHeader(); };
            aBtn.onClick = [this] { selectCompare (false); };
            bBtn.onClick = [this] { selectCompare (true); };
            aBtn.onMenu = bBtn.onMenu = [this]
            {
                PopupMenu m;
                m.setLookAndFeel (&PluginLook::get());
                m.addItem (1, compare->onB ? "Copia B su A" : "Copia A su B");
                m.showMenuAsync (PopupMenu::Options().withMousePosition().withDeletionCheck (*this),
                                 [safe = Component::SafePointer<EditorBase> (this)] (int r) { if (safe != nullptr && r == 1) safe->copyCompare(); });
            };
            resetBtn.onClick = [this] { if (canUndoReset()) undoReset(); else resetParameters(); };
            for (auto* b : { &aBtn, &bBtn })
                b->setTooltip ("Confronto tra due impostazioni dell'effetto: clic per passare dall'una all'altra.\n"
                               "Clic destro: copia quella che senti sull'altra. Non vengono salvate nella sessione.");
            updateHeader();
            layoutHeader();
        }
        void updateHeader()
        {
            const bool on = ! isOff();
            powerBtn.setToggleState (on, dontSendNotification);
            powerBtn.setEnabled (power.allowed == nullptr || power.allowed());
            powerBtn.setTitle (on ? "Acceso" : "Spento");
            powerBtn.setTooltip (on ? "Effetto acceso. Clic per spegnerlo (bypass), come nella finestra principale."
                                    : "Effetto spento: il suono passa senza modifiche. Clic per accenderlo.");
            aBtn.setToggleState (! compare->onB, dontSendNotification);
            bBtn.setToggleState (compare->onB, dontSendNotification);
            const bool undo = canUndoReset();
            if (undo != resetBtn.highlighted || resetBtn.getTooltip().isEmpty())
            {
                resetBtn.highlighted = undo;
                resetBtn.setButtonText (undo ? "Annulla" : "Reset");
                resetBtn.setTooltip (undo ? "Annulla il reset e torna ai valori di prima." : juce::String (u8"Riporta tutti i comandi ai valori predefiniti (si pu\u00f2 annullare)."));
            }
            if (const double ms = latencyMs(); ms != shownLatency) { shownLatency = ms; repaint (footArea()); }
        }
        int nameLeft() const { return powerBtn.isVisible() ? 98 : 64; }
        int nameRight() const { return aBtn.getX() - 12; }
        void layoutHeader()
        {
            const int mx = getWidth() - LevelMeter::width - 12;
            levels.setBounds (mx + 6, 2, LevelMeter::width, headerH - 5);
            powerBtn.setBounds (59, 13, 30, 30);
            auto r = Rectangle<int> (0, 15, mx - 10, 26);
            resetBtn.setBounds (r.removeFromRight (66));
            r.removeFromRight (8);
            bBtn.setBounds (r.removeFromRight (28));
            aBtn.setBounds (r.removeFromRight (28));
        }
        PowerLink power;
        std::shared_ptr<CompareState> compare = std::make_shared<CompareState>();
        float offAmount = 0.0f;   // 1 = spento: la finestra e' un po' piu' scura

        // ------------------------------------------------------------ puntatore sullo spettro
        /** Ascolta il mouse su tutta la finestra: croce sul grafico e chiusura del campo del valore con un clic altrove. */
        struct Hover : public MouseListener
        {
            explicit Hover (EditorBase& e) : ed (e) {}
            void mouseMove (const MouseEvent& e) override  { track (e, false); }
            void mouseEnter (const MouseEvent& e) override { track (e, false); }
            void mouseExit (const MouseEvent& e) override  { track (e, true); }
            void mouseDrag (const MouseEvent& e) override  { track (e, true); }
            void mouseUp (const MouseEvent& e) override    { track (e, false); }
            void mouseDown (const MouseEvent& e) override  { track (e, true); ed.finishTyping (e.originalComponent); }
            void track (const MouseEvent& e, bool hide)
            {
                const auto p = e.getEventRelativeTo (&ed).position;
                // solo sul grafico nudo: sopra un comando la croce sparisce
                const bool in = ! hide && ! area.isEmpty() && area.contains (p) && (e.originalComponent == &ed || e.originalComponent == &ed.display);
                if (! in && ! on) return;
                invalidate();
                on = in; pos = p;
                invalidate();
            }
            void invalidate()
            {
                if (! on) return;
                ed.repaint (Rectangle<float> (pos.x - 2.0f, area.getY(), 4.0f, area.getHeight()).getSmallestIntegerContainer());
                ed.repaint (Rectangle<float> (area.getX(), pos.y - 2.0f, area.getWidth(), 4.0f).getSmallestIntegerContainer());
                ed.repaint (tag().expanded (2.0f).getSmallestIntegerContainer());
            }
            Rectangle<float> tag() const
            {
                const float w = 124.0f, h = 22.0f;
                const float x = pos.x + 12.0f + w > area.getRight() - 4.0f ? pos.x - 12.0f - w : pos.x + 12.0f;
                const float y = pos.y - 10.0f - h < area.getY() + 4.0f ? pos.y + 12.0f : pos.y - 10.0f - h;
                return { jmax (area.getX() + 4.0f, x), y, w, h };
            }
            static String hzText (float hz) { return hz >= 1000.0f ? String (hz / 1000.0f, 1) + " kHz" : String (roundToInt (hz)) + " Hz"; }
            String dbText() const
            {
                const float db = top + (bottom - top) * (pos.y - area.getY()) / area.getHeight();
                if (! gain) return String (roundToInt (db)) + " dB";
                const float v = std::abs (db) < 0.05f ? 0.0f : db;
                return (v > 0.0f ? "+" : "") + String (v, 1) + " dB";
            }
            float hzAt (float x) const { return 100.0f * std::pow (100.0f, (x - x100) / jmax (1.0f, x10k - x100)); }
            void paint (Graphics& g) const
            {
                if (! on || ed.pointerHidden || ! g.clipRegionIntersects (area.getSmallestIntegerContainer())) return;
                g.setColour (Colours::white.withAlpha (0.28f));
                g.fillRect (pos.x - 0.5f, area.getY(), 1.0f, area.getHeight());
                g.fillRect (area.getX(), pos.y - 0.5f, area.getWidth(), 1.0f);
                const auto r = tag();
                g.setColour (Colour (0xf0151213)); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (Palette::outline.brighter (0.25f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                g.setFont (numberFont (14.0f, true));
                g.setColour (Palette::text);        g.drawText (hzText (hzAt (pos.x)), r.withTrimmedLeft (8.0f), Justification::centredLeft, false);
                g.setColour (Palette::measureLight); g.drawText (dbText(), r.withTrimmedRight (8.0f), Justification::centredRight, false);
            }
            EditorBase& ed;
            Rectangle<float> area;                       // ultimo spettro disegnato, in coordinate della finestra
            float x100 = 0.0f, x10k = 1.0f, top = 0.0f, bottom = -90.0f;
            bool on = false, gain = false;
            Point<float> pos;
        };
        Hover hover { *this };
        Point<float> drawOrigin;   // posizione del componente che sta disegnando lo spettro
    public:
        /** Prove: mette il puntatore sul grafico (proporzioni 0..1 della zona dello spettro). */
        bool testPointer (float px, float py)
        {
            if (hover.area.isEmpty()) return false;
            hover.pos = hover.area.getRelativePoint (px, py); hover.on = true;
            repaint();
            return true;
        }
        /** Grafici con una scala propria in dB (equalizzatori): la targhetta legge quella e non i -90..0 dello spettro. */
        void setPointerScale (float topDb, float bottomDb) { hover.gain = true; hover.top = topDb; hover.bottom = bottomDb; }
        bool pointerHidden = false;   // sopra una maniglia che mostra gia' i suoi valori la croce non serve

        // ------------------------------------------------------------ analizzatore di spettro
        struct Spectrum
        {
            static constexpr int order = 12, size = 1 << order, pts = 256;
            dsp::FFT fft { order };
            std::vector<float> win, buf;
            float in[pts], out[pts], peak[pts];   // peak: massimo dell'uscita, scende piano
            float peakTop = -120.0f;
            float lo = 20.0f, hi = 22000.0f;
            bool live = false;
            Spectrum()
            {
                win.resize (size); buf.resize (size * 2);
                for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) (size - 1));
                std::fill (std::begin (in), std::end (in), -120.0f);
                std::fill (std::begin (out), std::end (out), -120.0f);
                std::fill (std::begin (peak), std::end (peak), -120.0f);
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
                // solo silenzio in arrivo: vale come audio fermo (discesa svelta, poi niente calcoli ne' ridisegni)
                bool quiet = true;
                constexpr uint32 mask = EffectBase::Analysis::N - 1;
                for (uint32 k = pos - jmin (pos - lastPos, mask); k != pos && quiet; ++k)
                    quiet = jmax (std::abs (an->inM[k & mask]), std::abs (an->outL[k & mask]), std::abs (an->outR[k & mask])) < 1.0e-5f;
                lastPos = pos;
                if (quiet && ! live) return false;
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
                const float fall = (moving && ! quiet ? 8.0f : 45.0f) * dt;   // dB al secondo
                peakTop = -120.0f;
                for (int j = 0; j < pts; ++j) { peak[j] = jmax (out[j], peak[j] - fall, -120.0f); peakTop = jmax (peakTop, peak[j]); }
                shown = jmax (mx, peakTop) > -100.0f;
                live = ! quiet || shown;
                return true;
            }
            bool shown = false;   // c'e' qualcosa da vedere
            uint32 lastPos = 0;
        };
        Spectrum spectrum;
        bool wantSpectrum = false;

        // riquadro del grafico: legenda, estremi dello spettro in dB e tacche della scala a destra
        std::vector<GraphFace::Key> graphKeys { { Colour (0xffa7a3a4), "Ingresso" }, { Palette::measure, "Uscita" } };
        std::vector<GraphFace::Tick> graphTicks;
        float specTop = 0.0f, specBottom = -90.0f;
        /** Estremi dello spettro. La zona sopra i -12 dB resta quasi sempre vuota: di solito si parte da li'. */
        void setSpectrumScale (float topDb, float bottomDb)
        {
            specTop = topDb; specBottom = bottomDb;
            graphTicks.clear();
            for (float db = topDb - 12.0f; db > bottomDb + 6.0f; db -= 12.0f) graphTicks.push_back ({ (topDb - db) / (topDb - bottomDb), roundToInt (db) });
        }

        /** Disegna lo spettro (ingresso grigio pieno, uscita arancio luminosa) con le funzioni di posizione date. */
        void drawSpectrum (Graphics& g, Rectangle<float> area, const std::function<float (float)>& xOfHz, float dbTop, float dbBottom, bool showIn = true, bool subtle = false)
        {
            using namespace Palette;
            hover.area = area + drawOrigin;
            hover.x100 = xOfHz (100.0f) + drawOrigin.x; hover.x10k = xOfHz (10000.0f) + drawOrigin.x;
            if (! hover.gain) { hover.top = dbTop; hover.bottom = dbBottom; }
            auto yOf = [&] (float db) { return area.getY() + area.getHeight() * jlimit (0.0f, 1.0f + 8.0f / area.getHeight(), (dbTop - db) / (dbTop - dbBottom)); };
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
            if (! spectrum.shown)
            {
                g.setColour (textDim.withAlpha (0.8f)); g.setFont (uiFont (13.0f));
                // a meta' tra le ultime due righe della scala: la scritta non cade mai su una riga
                const auto n = graphTicks.size();
                const float at = n > 1 ? (graphTicks[n - 1].at + graphTicks[n - 2].at) * 0.5f : 0.85f;
                g.drawText ("Fai partire l'audio per vedere lo spettro", area.withTop (area.getY() + area.getHeight() * at - 10.0f).withHeight (20.0f), Justification::centred);
                return;
            }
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
            if (spectrum.peakTop > dbBottom)
            {
                // picchi degli ultimi secondi: linea sottile e tenue (un punto ogni due)
                Path top;
                for (int j = 0; j < Spectrum::pts; j += 2)
                {
                    const Point<float> q (xOfHz (spectrum.hzAt (j)), yOf (spectrum.peak[j]));
                    if (j == 0) top.startNewSubPath (q); else top.lineTo (q);
                }
                g.setColour (measure.withAlpha (subtle ? 0.45f : 0.6f));   // viola come l'uscita: grigio sembrava l'ingresso
                g.strokePath (top, PathStrokeType (1.0f));
            }
            if (subtle)
            {
                // sotto la curva di un equalizzatore: presente ma discreto
                g.setGradientFill (ColourGradient (measure.withAlpha (0.30f), 0, area.getY(), measure.withAlpha (0.03f), 0, area.getBottom(), false));
                g.fillPath (fill);
                g.setColour (measure.withAlpha (0.75f));
                g.strokePath (pout, PathStrokeType (1.1f));
                return;
            }
            g.setGradientFill (ColourGradient (measure.withAlpha (0.28f + 0.2f * lvOut), 0, area.getY(), measure.withAlpha (0.03f), 0, area.getBottom(), false));
            g.fillPath (fill);
            g.setColour (measure.withAlpha (0.08f + 0.16f * lvOut)); g.strokePath (pout, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (measureLight.withAlpha (0.95f)); g.strokePath (pout, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }

        void paint (Graphics& g) override
        {
            using namespace Palette;
            const auto b = getLocalBounds().toFloat();
            const float glow = litGlow;
            // fondo fermo (scie, testata, lastra, sezioni, barra in basso): disegnato una volta sola e tenuto in memoria
            ensureBackdrop (g);
            g.drawImageTransformed (backdrop, AffineTransform::scale (1.0f / backdropScale));
            paintHeader (g, glow);
            if (g.clipRegionIntersects (footArea())) paintFooter (g);
            paintExtra (g);
        }

        Image backdrop;
        float backdropScale = 0.0f, pendingScale = 0.0f;
        uint32 pendingAt = 0;
        Rectangle<int> backdropSlab, backdropSize;
        Array<Rectangle<int>> backdropSections;

        /** Prepara il fondo in cache alla scala dello schermo; si rifa' solo se cambiano misure, lastra o sezioni. */
        void ensureBackdrop (Graphics& g)
        {
            const auto b = getLocalBounds().toFloat();
            const float sc = jlimit (1.0f, 6.0f, jmin (g.getInternalContext().getPhysicalPixelScaleFactor(), std::sqrt (16.0e6f / jmax (1.0f, b.getWidth() * b.getHeight()))));
            // mentre si ridimensiona la scala cambia di continuo: si rifa' il fondo nitido solo quando si ferma
            const auto nowMs = Time::getMillisecondCounter();
            if (! backdrop.isNull() && ! cacheLost (backdrop) && backdropSlab == slabArea && backdropSections == sections && backdropSize == getLocalBounds() && sc != backdropScale)
            {
                if (sc != pendingScale) { pendingScale = sc; pendingAt = nowMs; }
                if (nowMs - pendingAt < 120) return;
            }
            pendingScale = 0.0f;
            if (backdrop.isNull() || cacheLost (backdrop) || sc != backdropScale || backdropSlab != slabArea || backdropSections != sections
                || backdropSize != getLocalBounds())
            {
                backdropScale = sc; backdropSlab = slabArea; backdropSections = sections; backdropSize = getLocalBounds();
                backdrop = cachedImage (Image::RGB, jmax (1, roundToInt (b.getWidth() * sc)), jmax (1, roundToInt (b.getHeight() * sc)), false);
                Graphics bg (backdrop);
                bg.addTransform (AffineTransform::scale (sc));
                paintBackdrop (bg, b);
            }
        }
        /** Il fondo della finestra visto da un componente figlio opaco (niente riquadri di colore diverso). */
        void drawBackdropFor (Graphics& g, const Component& child)
        {
            ensureBackdrop (g);
            const auto o = getLocalPoint (&child, Point<int>());
            g.setOpacity (1.0f);
            g.drawImageTransformed (backdrop, AffineTransform::scale (1.0f / backdropScale).translated ((float) -o.x, (float) -o.y));
        }

        void paintBackdrop (Graphics& g, Rectangle<float> b)
        {
            using namespace Palette;
            PluginLook::drawBackdrop (g, b);
            if (! slabArea.isEmpty()) { PluginLook::drawSlab (g, slabArea.toFloat()); Sangue::dried (g, slabArea.toFloat(), 4.6f, 16.0f, 0.95f, 3.8f); }
            const auto primary = primarySection();
            for (auto& r : sections)
            {
                const bool main = r == primary;
                const float rad = main ? 16.0f : 9.0f;
                g.setGradientFill (ColourGradient (Colour (0xb0211e1f), 0, (float) r.getY(), Colour (0xb0141212), 0, (float) r.getBottom(), false));
                g.fillRoundedRectangle (r.toFloat(), rad);
                if (main) PluginLook::primaryEdge (g, r.toFloat(), rad, 0.75f);
                else PluginLook::edge (g, r.toFloat(), rad, 0.55f);
                Sangue::dried (g, r.toFloat(), 3.6f, rad, 0.9f, 3.0f);
            }
            // testata
            const auto head = b.withHeight ((float) headerH);
            g.setGradientFill (ColourGradient (Colour (0xd01f1b1c), 0, 0, Colour (0xd0131111), 0, head.getBottom(), false));
            g.fillRect (head);
            g.setColour (outline);
            g.fillRect (head.withTop (head.getBottom() - 1.0f));
            Sangue::dried (g, head, 5.5f, 0.0f, 0.95f);
            // barra in basso
            const auto foot = b.withTop (b.getBottom() - (float) footerH);
            g.setColour (Colour (0xc00b0a0a)); g.fillRect (foot);
            g.setColour (outline.withAlpha (0.6f)); g.fillRect (foot.withHeight (1.0f));
            Sangue::dried (g, foot, 0.0f, 0.0f, 0.95f, 4.5f);
        }
        /** Barra in basso: la latenza (sempre qui, per tutti gli effetti) e i formati compatibili. */
        void paintFooter (Graphics& g) const;
        Rectangle<int> footArea() const { return getLocalBounds().withTop (getHeight() - footerH); }
        double latencyMs() const { return fx.getLatencySamples() * 1000.0 / (fx.getSampleRate() > 0.0 ? fx.getSampleRate() : 48000.0); }
        double shownLatency = -1.0;
        /** Il pannello principale, l'unico col bordo colorato: la sezione piu' grande, se non c'e' gia' la lastra delle manopole.
            Nessuno se sono tutte uguali o tutte piccole (per esempio quando il protagonista e' il grafico). */
        Rectangle<int> primarySection() const
        {
            if (! slabArea.isEmpty()) return {};
            Rectangle<int> best;
            auto size = [] (Rectangle<int> r) { return (float) r.getWidth() * (float) r.getHeight(); };
            for (auto& r : sections) if (size (r) > size (best)) best = r;
            if (size (best) < 0.15f * size (getLocalBounds())) return {};
            for (auto& r : sections) if (r != best && size (r) > 0.9f * size (best)) return {};
            return best;
        }

        void paintHeader (Graphics& g, float glow)
        {
            using namespace Palette;
            const auto head = getLocalBounds().toFloat().withHeight ((float) headerH);
            // logo con anello che si accende con l'audio
            const auto logoR = Rectangle<float> (40.0f, 40.0f).withPosition (10.0f, 8.0f);
            if (glow > 0.02f)
            {
                g.setGradientFill (ColourGradient (measure.withAlpha (0.55f * glow), logoR.getCentreX(), logoR.getCentreY(), measure.withAlpha (0.0f), logoR.getRight() + 8.0f, logoR.getCentreY(), true));
                g.fillEllipse (logoR.expanded (8.0f));
            }
            g.setColour (Colours::black); g.fillEllipse (logoR);
            static const Image logo = ImageCache::getFromMemory (BinaryData::cuore_png, BinaryData::cuore_pngSize);
            {
                Graphics::ScopedSaveState s (g);
                Path clip; clip.addEllipse (logoR.reduced (2.0f));
                g.reduceClipRegion (clip);
                g.drawImage (logo, logoR.reduced (2.5f), RectanglePlacement::centred);
            }
            g.setColour (outline.brighter (0.3f).interpolatedWith (measureLight, jmin (1.0f, glow * 1.5f))); g.drawEllipse (logoR.reduced (0.8f), 1.4f + glow);
            // nome dell'effetto accanto al logo
            const Font tf (FontOptions ("Segoe UI Semibold", 22.0f, Font::plain));
            const auto name = Rectangle<int>::leftTopRightBottom (nameLeft(), 0, nameRight(), headerH - 2).toFloat();
            g.setColour (Colours::white.interpolatedWith (textDim, offAmount));
            g.setFont (tf);
            g.drawFittedText (fx.info.name, name.toNearestInt(), Justification::centredLeft, 1, 0.75f);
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
        virtual bool scopeLive() { return true; }   // vettorscopio: c'e' ancora qualcosa da disegnare
        float glow() const { return lvOut; }
        float frameDt = 1.0f / 60.0f;   // durata dell'ultimo fotogramma: le discese dipendono dal tempo, non dai fotogrammi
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
            auto* s = sliders.add (new ValueSlider (rotary ? Slider::RotaryHorizontalVerticalDrag : Slider::LinearHorizontal,
                                                    rotary ? Slider::NoTextBox : Slider::TextBoxRight, p.getLabel()));
            s->setTextBoxStyle (rotary ? Slider::NoTextBox : Slider::TextBoxRight, false, rotary ? 76 : 84, 20);
            s->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
            s->setDoubleClickReturnValue (true, p.convertFrom0to1 (static_cast<AudioProcessorParameter&> (p).getDefaultValue()));
            s->setColour (Slider::textBoxTextColourId, Palette::text);
            s->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            attachments.add (new SliderParameterAttachment (p, *s));
            // anche nelle caselle di testo: "2k", "3,5 dB" (testo non valido = resta il valore di prima)
            s->valueFromTextFunction = [s, u = p.getLabel()] (const String& t) { double v = 0.0; return parseTypedValue (t, u, v) ? v : s->getValue(); };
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
            // il nome e' disegnato insieme alla manopola, sotto l'anello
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

        /** Valore che scivola verso quello nuovo a ogni fotogramma (barre fluide): r identifica la barra. */
        float glide (Rectangle<float> r, float target)
        {
            for (auto& q : glides) if (q.area.getPosition() == r.getPosition()) { q.area = r; q.target = target; return q.v; }
            glides.push_back ({ r, target, target });
            return target;
        }
        void drawGrMeter (Graphics& g, Rectangle<float> r, float grDb, float rangeDb = 30.0f)
        {
            const float frac = glide (r, jlimit (0.0f, 1.0f, -grDb / rangeDb));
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
            else { g.setColour (Colour (0xff1a1819)); g.fillEllipse (led); g.setColour (Colour (0xff413b3c)); g.drawEllipse (led, 1.0f); }
        }

        struct Glide { Rectangle<float> area; float target, v; };
        std::vector<Glide> glides;
        std::vector<float> stillSnap;   // vedi repaintStillDisplay
        int stillTicks = 0;
        EffectBase& fx;
        Array<Rectangle<int>> sections;
        float peakHoldA = 0, peakHoldB = 0, peakHoldC = 0, peakHoldD = 0;

    private:
        /** Finestra che si vede, in uso o no: fotogrammi dello schermo. Non si vede: tutto fermo,
            e l'effetto smette di copiare campioni e livelli per lei. */
        void followWindow()
        {
            const bool on = ! activity.hidden();
            watchAudio (on);
            if (! on) vblank = nullptr;
            else if (vblank == nullptr) vblank = std::make_unique<VBlankAttachment> (this, [this] { onFrame(); });
            if (! on) { stopTimer(); return; }
            if (isTimerRunning()) return;
            lastFrame = 0.0;
            startTimerHz (30);
            repaint();   // coperta non riceveva aggiornamenti
        }
        void watchAudio (bool on) { if (on != watching) { watching = on; fx.editorsOpen += on ? 1 : -1; } }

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
            if (pendingScale > 0.0f && Time::getMillisecondCounter() - pendingAt >= 120) repaint();   // finita la ridimensione: fondo di nuovo nitido
            updateHeader();
            refresh();
            repaintChanged();
            repaintStillDisplay();
            if (vblank == nullptr) onFrame();
        }
        /** In silenzio o senza blocchi audio in arrivo (effetto spento, scheda audio ferma) lo spettro non si ridisegna da solo:
            bande, soglie e curve disegnate sopra devono seguire comunque i parametri. */
        void repaintStillDisplay()
        {
            if (! wantSpectrum || ! display.isVisible()) return;
            const auto& ps = fx.getParameters();
            bool moved = stillSnap.size() != (size_t) ps.size();
            stillSnap.resize ((size_t) ps.size());
            for (int i = 0; i < ps.size(); ++i)
                if (const float v = ps[i]->getValue(); v != stillSnap[(size_t) i]) { stillSnap[(size_t) i] = v; moved = true; }
            if (moved) stillTicks = 25;   // qualche curva raggiunge il nuovo valore un po' alla volta: ~0,8 s
            if (stillTicks > 0) { --stillTicks; if (! spectrum.shown) display.repaint(); }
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
            frameDt = dt;
            // le animazioni avanzano con il suono: in silenzio sono ferme
            if (! reduceMotion) animPhase += dt * jmin (1.0f, jmax (lvIn, lvOut) * 3.0f);
            if (introStart < 0.0) { introStart = reduceMotion ? now - 100.0 : now; }
            const float it = (float) (now - introStart);
            if (const float want = isOff() ? 1.0f : 0.0f; want != offAmount)
            {
                offAmount = reduceMotion ? want : want > offAmount ? jmin (1.0f, offAmount + dt / 0.18f) : jmax (0.0f, offAmount - dt / 0.18f);
                repaint();
            }
            const bool intro = it < 1.7f;
            if (intro) repaint();   // apertura: dissolvenza, lampo di luce, manopole che fanno il giro completo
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
            levels.update (fx, dt, now);
            for (auto& q : glides)
                if (std::abs (q.target - q.v) > 0.0008f)
                {
                    q.v += (q.target - q.v) * (1.0f - std::exp (-dt / 0.07f));
                    if (std::abs (q.target - q.v) <= 0.0008f) q.v = q.target;
                    repaint (q.area.expanded (6.0f).getSmallestIntegerContainer());
                }
            // luce di manopole, pulsanti e testata: segue il livello a passi che non si distinguono, al massimo ~22 volte al secondo
            // (ridisegnarle tutte a ogni fotogramma era la spesa maggiore della finestra)
            const bool light = litGlow != lvOut && (lvOut <= 0.0f || std::abs (lvOut - litGlow) > 0.025f) && now - litAt > 0.045;
            if (light) { litGlow = lvOut; litAt = now; }
            getProperties().set ("bq.glow", litGlow);
            getProperties().set ("bq.phase", animPhase);
            const bool audio = lvOut > 0.0f || lvIn > 0.0f || shownGlow > 0.0f;
            shownGlow = lvOut + lvIn;
            if (light) repaint (getLocalBounds().withHeight (headerH));   // luce della testata
            const bool specLive = wantSpectrum && spectrum.update (fx, dt);
            if (display.isVisible() && ((display.kind == DisplayKind::orb && audio) || specLive || (display.kind == DisplayKind::scope && scopeLive()))) display.repaint();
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
                    moving = true;
                }
                else if (s->isMouseButtonDown() || reduceMotion) { moving = cur != target; cur = target; }
                else if (std::abs (target - cur) > 0.0005f) { cur += (target - cur) * (1.0f - std::exp (-dt / 0.07f)); moving = true; }
                else { moving = cur != target; cur = target; }   // l'ultimo passo va disegnato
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
                if (moving || light || down) s->repaint();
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
                if (PluginLook::isFlashing (*t) || (light && st)) t->repaint();
            }
            for (auto* c : getChildren())
                if (auto* tb = dynamic_cast<TextButton*> (c))
                {
                    auto& pr = tb->getProperties();
                    if (tb->isDown() && ! (bool) pr["bq.wasDown"]) { const auto cc = tb->getBounds().toFloat().getCentre(); shock (cc, 14.0f, 80.0f, 0.45f, Palette::accentLight); burst (cc, 14, 200.0f, Palette::accentLight, 8.0f); }
                    pr.set ("bq.wasDown", tb->isDown());
                    if (PluginLook::isFlashing (*tb)) tb->repaint();
                }
                else if (auto* rb = dynamic_cast<ToggleButton*> (c); rb != nullptr && rb->getRadioGroupId() != 0 && (PluginLook::isFlashing (*rb) || (light && rb->getToggleState())))
                    rb->repaint();   // scelte a due pulsanti (Q / Larghezza, 30 / 96 dB, Picco...): non stanno in toggles, il lampo restava acceso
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
        const bool reduceMotion = bqReduceMotion();   // impostazione di Windows "Effetti di animazione" spenta

    public:
        float introT() const
        {
            if (introStart < 0.0) return getPeer() != nullptr && ! activity.hidden() ? 0.0f : 99.0f;   // fuori schermo o coperta: apertura gia' finita, mai una finestra nera
            return (float) (Time::getMillisecondCounterHiRes() * 0.001 - introStart);
        }
    private:
        Point<float> centreOf (Slider& s) const { return s.isRotary() ? PluginLook::knobCircle (s.getBounds().toFloat(), s).getCentre() : s.getBounds().toFloat().getCentre(); }
        float radiusOf (Slider& s) const
        {
            return PluginLook::knobCircle (s.getBounds().toFloat(), s).getWidth() * 0.5f;
        }
        /** Punta dell'anello (manopole) o posizione del cursore (barre) per la proporzione pos. */
        Point<float> tipOf (Slider& s, float pos) const
        {
            const auto b = s.getBounds().toFloat();
            if (! s.isRotary())
                return s.isVertical() ? Point<float> (b.getCentreX(), b.getBottom() - pos * b.getHeight()) : Point<float> (b.getX() + pos * b.getWidth(), b.getCentreY());
            const auto rp = s.getRotaryParameters();
            const float a = rp.startAngleRadians + pos * (rp.endAngleRadians - rp.startAngleRadians), rr = PluginLook::ringRadius (radiusOf (s));
            const auto c = centreOf (s);
            return { c.x + rr * std::sin (a), c.y - rr * std::cos (a) };
        }
        void burst (Point<float> at, int n, float speed, Colour c, float spawnR = 0.0f, Point<float> from = {})
        {
            const bool directed = from != Point<float>();
            const auto dir0 = directed ? (at - from) / jmax (1.0f, at.getDistanceFrom (from)) : Point<float>();
            for (int i = 0; i < n && sparks.size() < 500 && ! reduceMotion; ++i)
            {
                const float a = rng.nextFloat() * MathConstants<float>::twoPi;
                Point<float> d (std::cos (a), std::sin (a));
                if (directed) d = (dir0 * 1.4f + d * 0.8f) / 1.6f;
                const float sp = speed * (0.35f + 0.65f * rng.nextFloat());
                const float life = 0.35f + 0.45f * rng.nextFloat();
                sparks.push_back ({ at + d * spawnR, d * sp, life, life, 1.2f + 1.6f * rng.nextFloat(), c.interpolatedWith (Palette::fireYellow, 0.5f * rng.nextFloat()) });
            }
        }
        void shock (Point<float> c, float r0, float r1, float life, Colour col) { if (waves.size() < 40 && ! reduceMotion) waves.push_back ({ c, r0, r1, life, life, col }); }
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
            if (offAmount > 0.0f)
            {
                g.setColour (background.withAlpha (0.45f * offAmount));   // effetto spento
                g.fillRect (getLocalBounds().withTrimmedTop (headerH));
            }
            hover.paint (g);
            const float t = introT();
            if (t < 1.2f)
            {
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
                ColourGradient glowG (Colour (0xfff9aebb).withAlpha (0.55f * a), s.p.x, s.p.y, accent.withAlpha (0.0f), s.p.x + s.size * 2.6f, s.p.y, true);
                g.setGradientFill (glowG);
                g.fillEllipse (Rectangle<float> (s.size * 5.2f, s.size * 5.2f).withCentre (s.p));
                g.setColour (Colour (0xfffff3ec).withAlpha (a));
                g.fillEllipse (Rectangle<float> (s.size * 0.9f, s.size * 0.9f).withCentre (s.p));
            }
        }
    private:
        struct Display : public Component
        {
            explicit Display (EditorBase& e) : ed (e) { setInterceptsMouseClicks (false, false); setOpaque (true); }
            void paint (Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                const float it = ed.introT();
                if (kind != DisplayKind::spectrum) ed.drawBackdropFor (g, *this);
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
                if (kind == DisplayKind::scope) { r = r.reduced (0.5f); PluginLook::panelBox (g, r); paintScope (g, r); return; }
                const auto plot = GraphFace::plotOf (getLocalBounds()).toFloat();
                const float lo = ed.spectrum.lo, hi = ed.spectrum.hi;
                auto xOf = [plot, lo, hi] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / lo) / std::log (hi / lo); };
                {
                    // nelle coordinate della finestra: il fondo in memoria cade sui pixel dello schermo
                    Graphics::ScopedSaveState s (g);
                    const auto at = getPosition();
                    g.addTransform (AffineTransform::translation ((float) -at.x, (float) -at.y));
                    ed.ensureBackdrop (g);
                    face.draw (g, getBounds(), ed.backdrop, ed.backdropScale, ed.graphKeys, ed.graphTicks, [&xOf, at] (float hz) { return xOf (hz) + (float) at.x; });
                }
                lastPlot = plot;
                Graphics::ScopedSaveState inside (g);
                g.reduceClipRegion (plot.toNearestInt());
                if (ed.displayOverlay) ed.displayOverlay (g, plot, xOf);
                ed.drawOrigin = getPosition().toFloat();
                ed.drawSpectrum (g, plot, xOf, ed.specTop, ed.specBottom);
                ed.drawOrigin = {};
                if (ed.displayOverlayTop) ed.displayOverlayTop (g, plot, xOf);
                if (it < 1.1f && it > 0.1f)
                {
                    // linea di scansione all'apertura
                    const float u = (it - 0.1f) / 1.0f, x = plot.getX() + plot.getWidth() * (1.0f - (1.0f - u) * (1.0f - u));
                    g.setGradientFill (ColourGradient (Palette::measure.withAlpha (0.0f), x - 60.0f, 0, Palette::measure.withAlpha (0.35f * (1.0f - u)), x, 0, false));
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
                const auto halo = measure.withAlpha (0.035f + 0.03f * ed.lvOut), core = measureLight.withAlpha (0.10f + 0.12f * ed.lvOut);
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
            GraphFace face;
        };
        Display display { *this };
    public:
        /** Disegni extra sullo spettro del display (bande, incroci): riceve la zona e la conversione Hz -> x. */
        std::function<void (Graphics&, Rectangle<float>, const std::function<float (float)>&)> displayOverlay, displayOverlayTop;
        /** Mouse sul display: tipo 0 movimento, 1 premuto, 2 trascinato, 3 rilasciato, 4 uscito, 5 doppio clic, 6 rotella. */
        std::function<void (int, const MouseEvent&, Rectangle<float>, const std::function<float (float)>&, const MouseWheelDetails*)> displayMouse;
    private:
        std::unique_ptr<VBlankAttachment> vblank;   // c'e' solo se la finestra si vede
        bool watching = false;
        WindowActivity::Watch activity { *this, [this] { followWindow(); } };
        double lastFrame = 0.0, heldIn = 0.0, heldOut = 0.0;
    public:
        static inline int dbgFrames = 0;          // prove: fotogrammi disegnati e pausa piu' lunga tra due
        static inline double dbgMaxGap = 0.0;
    private:
        float tgtIn = 0.0f, tgtOut = 0.0f;
        float litGlow = 0.0f;     // livello mostrato da manopole, pulsanti e testata
        double litAt = 0.0;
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
    /** Pezzi comuni alle finestre delle dinamiche e degli equalizzatori: misura della riduzione, legende, grafici col fondo in cache. */
    struct EditorArt
    {
        static constexpr int margin = 12, gap = 12;
        static Font titleFont (float h = 15.0f) { return Font (FontOptions ("Segoe UI Semibold", h, Font::plain)); }

        // ---- due colori, due compiti: arancio (Palette::accent) = quello che regola chi usa, viola = quello che misura il programma
        static Colour measure()      { return Palette::measure; }
        static Colour measureLight() { return Palette::measureLight; }
        /** Campione dello spettro d'ingresso nelle legende: deve restare uguale alla tinta usata da EditorBase::drawSpectrum. */
        static Colour inputKey()     { return Colour (0xffa7a3a4); }

        /** Riquadro secondario: solo un fondo piano, senza bordo ne' ombra. Il bordo colorato resta alla lastra principale (slabArea). */
        static void quiet (Graphics& g, Rectangle<int> r, float rad = 8.0f)
        {
            if (! g.clipRegionIntersects (r)) return;
            g.setColour (Colour (0xa81c191a)); g.fillRoundedRectangle (r.toFloat(), rad);
            if (r.getHeight() > 70) Sangue::dried (g, r.toFloat(), 3.6f, rad, 0.9f, 3.0f);
        }

        /** Barra di misura continua, viola: canale scuro, luce da lo a hi e punta chiara sull'estremo che si muove. Vuota non fa luce. */
        static void measureBar (Graphics& g, Rectangle<float> r, float lo, float hi, bool vertical = false)
        {
            PluginLook::solidBar (g, r, 0.0f, 0.0f, 0.0f, true, vertical);
            lo = jlimit (0.0f, 1.0f, lo); hi = jlimit (0.0f, 1.0f, hi);
            const float len = vertical ? r.getHeight() : r.getWidth(), part = hi - lo, rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
            if (part * len < 1.2f) return;   // sotto un pixel e' zero: niente luce
            const bool tipLow = (hi > 0.999f && lo > 1.0e-4f) || (std::abs (hi - 0.5f) < 1.0e-4f && lo < 0.5f);
            const auto fill = vertical ? r.withTop (r.getBottom() - hi * len).withBottom (r.getBottom() - lo * len)
                                       : r.withLeft (r.getX() + lo * len).withRight (r.getX() + hi * len);
            Graphics::ScopedSaveState save (g);
            g.setColour (measure().withAlpha (0.26f * jmin (1.0f, part * 4.0f))); g.fillRoundedRectangle (fill.expanded (2.5f), rad + 2.5f);
            Path clip; clip.addRoundedRectangle (r, rad);
            g.reduceClipRegion (clip);
            const float a = vertical ? (tipLow ? fill.getY() : fill.getBottom()) : (tipLow ? fill.getRight() : fill.getX());
            const float b = vertical ? (tipLow ? fill.getBottom() : fill.getY()) : (tipLow ? fill.getX() : fill.getRight());
            ColourGradient grad (Colour (0xff915861), vertical ? 0.0f : a, vertical ? a : 0.0f, measureLight(), vertical ? 0.0f : b, vertical ? b : 0.0f, false);
            grad.addColour (0.6, measure());
            g.setGradientFill (grad);
            g.fillRect (fill);
        }

        /** Riga con numeri (carattere dei numeri) e parole (Segoe UI) mescolati. */
        struct Piece { String t; bool number; Colour c; };
        static void mixedLine (Graphics& g, Rectangle<float> r, std::initializer_list<Piece> pieces, Justification j, float h = 13.0f)
        {
            auto fontOf = [h] (const Piece& p) { return p.number ? numberFont (h - 0.5f, true) : Font (uiFont (h)); };
            float w = 0.0f;
            for (auto& p : pieces) w += GlyphArrangement::getStringWidth (fontOf (p), p.t);
            float x = j.testFlags (Justification::right) ? r.getRight() - w : j.testFlags (Justification::horizontallyCentred) ? r.getCentreX() - w * 0.5f : r.getX();
            const Font words (uiFont (h));
            const int base = roundToInt (r.getCentreY() - words.getHeight() * 0.5f + words.getAscent());   // parole e numeri sulla stessa riga
            for (auto& p : pieces)
            {
                const auto f = fontOf (p);
                g.setColour (p.c); g.setFont (f);
                g.drawSingleLineText (p.t, roundToInt (x), base);
                x += GlyphArrangement::getStringWidth (f, p.t);
            }
        }

        /** Zona della manopola di diametro d, col nome appoggiato sulla riga "bottom": nomi allineati anche tra manopole di misura diversa.
            Se il nome ci sta, la zona e' larga quanto la manopola e lascia sopra e sotto lo spazio per l'alone della punta. */
        static Rectangle<int> knobCell (Slider& s, int centreX, int bottom, int d, int width)
        {
            const int label = PluginLook::captionH, tight = roundToInt ((float) d / 0.92f);
            const float name = GlyphArrangement::getStringWidth (PluginLook::captionFont (s.getProperties().contains ("bq.big")), s.getProperties()["bq.name"].toString());
            if (tight <= width && name * 0.95f <= (float) tight) width = tight;
            else d = jmin (d, (int) ((float) width * 0.92f));
            const int h = d + label + 12;
            return { centreX - width / 2, bottom + 6 - h, width, h };
        }
        static void setBig (Slider& s) { s.getProperties().set ("bq.big", true); }

        static String dbText (float db) { return String (std::abs (db) < 0.05f ? 0.0f : db, 1); }

        // ---- riduzione su una riga: nome, barra continua, valore
        static Rectangle<float> lineBar (Rectangle<float> r) { return r.withTrimmedLeft (64.0f).withTrimmedRight (60.0f).withSizeKeepingCentre (r.getWidth() - 124.0f, 10.0f); }
        static void reductionLine (Graphics& g, Rectangle<float> r, float grDb, float frac)
        {
            if (! g.clipRegionIntersects (r.expanded (6.0f).getSmallestIntegerContainer())) return;
            measureBar (g, lineBar (r), 1.0f - frac, 1.0f);
            g.setColour (Palette::textDim); g.setFont (uiFont (13.0f));
            g.drawText ("Riduzione", r, Justification::centredLeft);
            g.setColour (grDb < -0.05f ? measureLight() : Palette::textDim); g.setFont (numberFont (13.5f, true));
            g.drawText (dbText (grDb) + " dB", r, Justification::centredRight);
        }

        // ---- riduzione sotto allo spettro, senza riquadro: titolo, valore grande, barra e scala
        static constexpr int panelH = 88;
        static Rectangle<float> panelBar (Rectangle<int> r) { return r.toFloat().reduced (3.0f, 0.0f).withTop ((float) r.getY() + 42.0f).withHeight (12.0f); }
        static void reductionPanel (Graphics& g, Rectangle<int> r, float grDb, float frac, float rangeDb)
        {
            if (! g.clipRegionIntersects (r)) return;
            const auto bar = panelBar (r);
            measureBar (g, bar, 1.0f - frac, 1.0f);
            const auto head = Rectangle<float> (bar.getX(), (float) r.getY() + 9.0f, bar.getWidth(), 26.0f);
            g.setColour (Palette::text); g.setFont (titleFont());
            g.drawText ("Riduzione", head, Justification::centredLeft);
            g.setColour (grDb < -0.05f ? measureLight() : Palette::textDim); g.setFont (numberFont (22.0f, true));
            g.drawText (dbText (grDb) + " dB", head, Justification::centredRight);
            g.setColour (Palette::textDim); g.setFont (numberFont (12.0f));
            const auto low = Rectangle<float> (bar.getX(), bar.getBottom() + 6.0f, bar.getWidth(), 15.0f);
            for (int k = 0; k <= 4; ++k)
            {
                const float x = low.getX() + low.getWidth() * (float) k / 4.0f;
                const String t (roundToInt (-rangeDb * (1.0f - (float) k / 4.0f)));
                g.drawText (t, k == 0 ? low : k == 4 ? low : Rectangle<float> (x - 20.0f, low.getY(), 40.0f, low.getHeight()),
                            k == 0 ? Justification::centredLeft : k == 4 ? Justification::centredRight : Justification::centred);
            }
        }

        // ---- legenda dello spettro (campione di colore e nome)
        static void legendItem (Graphics& g, float& x, float y, Colour c, const char* name)
        {
            g.setColour (c); g.fillRoundedRectangle (x, y + 6.0f, 14.0f, 4.0f, 2.0f);
            g.setColour (Palette::textDim); g.setFont (uiFont (12.5f));
            const float w = GlyphArrangement::getStringWidth (Font (uiFont (12.5f)), name);
            g.drawText (name, Rectangle<float> (x + 19.0f, y, w + 4.0f, 16.0f), Justification::centredLeft);
            x += w + 37.0f;
        }

        using PlotCache = StillImage;
        static String hzText (double f) { return f >= 1000.0 ? String (roundToInt (f / 1000.0)) + "k" : String (roundToInt (f)); }
        /** Riga verticale con la frequenza sotto e riga orizzontale con i dB a destra, fuori dalla zona del disegno. */
        static void gridHz (Graphics& g, Rectangle<float> r, float x, double f)
        {
            g.setColour (Palette::grid); g.fillRect (std::floor (x), r.getY(), 1.0f, r.getHeight());
            g.setColour (Palette::textDim); g.setFont (numberFont (12.0f));
            g.drawText (hzText (f), Rectangle<float> (x - 20.0f, r.getBottom() + 4.0f, 40.0f, 15.0f), Justification::centred);
        }
        static void gridDb (Graphics& g, Rectangle<float> r, float y, int db)
        {
            g.setColour (db == 0 ? Palette::textDim.withAlpha (0.45f) : Palette::grid); g.fillRect (r.getX(), std::floor (y), r.getWidth(), 1.0f);
            g.setColour (Palette::textDim); g.setFont (numberFont (12.0f));
            g.drawText ((db > 0 ? "+" : "") + String (db), Rectangle<float> (r.getRight() + 4.0f, jlimit (r.getY() - 3.0f, r.getBottom() - 15.0f, y - 8.0f), 30.0f, 16.0f), Justification::centredRight);
        }
        /** Unita' delle due scale, nella colonna dei dB. */
        static void units (Graphics& g, Rectangle<float> r)
        {
            g.setColour (Palette::textDim.withAlpha (0.75f)); g.setFont (numberFont (12.0f));
            g.drawText ("dB", Rectangle<float> (r.getRight() + 4.0f, r.getY() - 22.0f, 30.0f, 16.0f), Justification::centredRight);
            g.drawText ("Hz", Rectangle<float> (r.getRight() + 4.0f, r.getBottom() + 5.0f, 30.0f, 15.0f), Justification::centredRight);
        }
    };

    inline void GraphFace::draw (Graphics& g, Rectangle<int> frame, const Image& backdrop, float scale, const std::vector<Key>& keys, const std::vector<Tick>& ticks,
                                 const std::function<float (float)>& xOf, double key)
    {
        const auto r = plotOf (frame).toFloat();
        img.draw (g, frame, key * 16.0 + (double) keys.size(), xOf (1000.0f), backdrop, scale, [&] (Graphics& ig)
        {
            PluginLook::panelBox (ig, frame.toFloat());
            float x = r.getX();
            for (auto& k : keys) EditorArt::legendItem (ig, x, r.getY() - 22.0f, k.c, k.t);
            float last = -1000.0f;
            for (float hz : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
            {
                const float gx = xOf (hz);
                if (gx < r.getX() + (hz < 30.0f ? -0.5f : 8.0f) || gx > r.getRight() + 0.5f || gx - last < 26.0f) continue;
                last = gx;
                EditorArt::gridHz (ig, r, gx, hz);
            }
            for (auto& t : ticks) EditorArt::gridDb (ig, r, r.getY() + r.getHeight() * t.at, t.db);
            EditorArt::units (ig, r);
        });
    }
    inline void EditorBase::paintFooter (Graphics& g) const
    {
        const auto r = footArea().toFloat().reduced (12.0f, 0.0f);
        const auto dim = Palette::textDim;
        const double ms = latencyMs();
        EditorArt::mixedLine (g, r, { { "Latenza ", false, dim }, { (ms > 0.0 ? String (ms, 1) : String ("0")) + " ms", true, dim } }, Justification::centredLeft, 12.5f);
        if (fx.info.audition || fx.info.kind == Kind::apoEQ)
        {
            g.setColour (dim); g.setFont (uiFont (12.0f));
            g.drawText (fx.info.audition ? "Compatibile con Adobe Audition" : "Compatibile con i file di Equalizer APO", r, Justification::centredRight);
        }
    }

    //==============================================================================
    class CompressorEditor : public EditorBase
    {
    public:
        explicit CompressorEditor (Compressor& c) : EditorBase (c, 920, 358), p (c)
        {
            rows = { &knob (*c.threshold, "Soglia"), &knob (*c.ratio, "Rapporto"), &knob (*c.attack, "Attacco"),
                     &knob (*c.release, "Rilascio"), &knob (*c.outGain, "Uscita") };
            rows[0]->setTooltip (juce::String (u8"Livello da cui inizia a comprimere. Abbassala per comprimere di pi\u00f9."));
            rows[1]->setTooltip (juce::String (u8"Quanto stringe sopra la soglia: con 4:1, 4 dB in pi\u00f9 all'ingresso diventano 1 dB in uscita."));
            rows[2]->setTooltip (juce::String (u8"Quanto in fretta abbassa quando il suono supera la soglia. Pi\u00f9 lungo = lascia passare i colpi e le consonanti."));
            rows[3]->setTooltip ("Quanto in fretta torna al volume normale. Se senti il volume pompare, allungalo.");
            rows[4]->setTooltip ("Volume dopo la compressione. Alzalo per recuperare quello che la compressione ha tolto.");
            for (int k : { 0, 1, 4 }) EditorArt::setBig (*rows[(size_t) k]);
            cleanBtn = &toggle (*c.cleanDet, "Rilevatore pulito");
            cleanBtn->setTooltip (juce::String (u8"Acceso: segue il volume e non la singola onda, niente distorsione sui bassi e riduzione esatta.\n"
                                  u8"Spento: rilevatore classico, comprime meno. I progetti salvati prima restano cos\u00ec."));
            resized();
        }
        void resized() override
        {
            sections.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            auto left = r.removeFromLeft (350);
            r.removeFromLeft (EditorArt::gap);
            meter = left.removeFromBottom (EditorArt::panelH);
            left.removeFromBottom (EditorArt::gap);
            showDisplay (left, DisplayKind::spectrum);
            slabArea = r;
            // griglia 3 x 2: sopra i comandi principali, sotto i tempi e il rilevatore
            auto in = r.reduced (14, 12);
            const int w = in.getWidth() / 3, low = in.getBottom(), high = low - 128;
            auto put = [&] (int i, int colN, int bottom, int d) { auto& s = *rows[(size_t) i]; placeKnob (s, EditorArt::knobCell (s, in.getX() + w * colN + w / 2, bottom, d, w - 12)); };
            put (0, 0, high, 132); put (1, 1, high, 132); put (4, 2, high, 132);
            put (2, 0, low, 92);   put (3, 1, low, 92);
            cleanBtn->setBounds (Rectangle<int> (w, 32).withCentre ({ in.getX() + w * 2 + w / 2, low - 64 }));
        }
        void paintExtra (Graphics& g) override
        {
            const float v = p.meterA.load();
            EditorArt::reductionPanel (g, meter, v, glide (EditorArt::panelBar (meter), jlimit (0.0f, 1.0f, -v / 32.0f)), 32.0f);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 20.0f);   // un ventesimo di dB: sotto non si vede
            if (v != lastGr) { lastGr = v; repaint (meter); }
        }
    private:
        Compressor& p;
        ToggleButton* cleanBtn = nullptr;
        std::vector<Slider*> rows;
        Rectangle<int> meter;
        float lastGr = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class LimiterEditor : public EditorBase
    {
    public:
        explicit LimiterEditor (HardLimiter& l) : EditorBase (l, 920, 358), p (l)
        {
            peakBtn.setRadioGroupId (77); tpBtn.setRadioGroupId (77);
            for (auto* b : { &peakBtn, &tpBtn })
            {
                b->setColour (ToggleButton::tickColourId, Palette::text);
                addAndMakeVisible (b);
            }
            peakBtn.onClick = [this] { if (peakBtn.getToggleState()) *p.truePeak = false; };
            tpBtn.onClick   = [this] { if (tpBtn.getToggleState())   *p.truePeak = true; };
            rows = { &knob (*l.ceiling, "Tetto (ceiling)"), &knob (*l.boost, "Ingresso"),
                     &knob (*l.lookahead, "Look-ahead"), &knob (*l.release, "Rilascio") };
            EditorArt::setBig (*rows[0]); EditorArt::setBig (*rows[1]);
            rows[0]->setTooltip ("Livello a cui si fermano i picchi in uscita. Di solito tra -1 e -0,1 dB.");
            rows[1]->setTooltip (juce::String (u8"Volume prima del limitatore. Alzalo per un suono pi\u00f9 forte: i picchi restano sotto il tetto."));
            rows[2]->setTooltip (juce::String (u8"Con quanto anticipo vede arrivare i picchi. Pi\u00f9 lungo = lavora pi\u00f9 morbido, ma ritarda l'audio dello stesso tempo. Con Latenza zero non conta."));
            rows[3]->setTooltip ("Quanto in fretta il volume torna su dopo un picco. Allungalo se senti distorsione o tremolio.");
            linkBtn = &toggle (*l.link, "Collega canali");
            linkBtn->setTooltip ("Acceso: sinistra e destra si abbassano insieme e il centro resta fermo. Spento: ogni canale per conto suo.");
            peakBtn.setTooltip ("Controlla i picchi del segnale digitale. Adatto al live.");
            tpBtn.setTooltip ("Controlla anche i picchi tra un campione e l'altro (true peak), che nascono nella conversione in analogico. Utile per registrazioni e streaming.");
            zeroBtn = &toggle (*l.zeroLat, "Latenza zero");
            zeroBtn->setTooltip (juce::String (u8"Senza look-ahead: nessun ritardo sulla voce.\nIl picco resta sotto il tetto, ma sui colpi molto forti il suono \u00e8 un po' pi\u00f9 duro."));
            for (auto* b : { &peakBtn, &tpBtn, linkBtn, zeroBtn }) b->getProperties().set ("bq.left", true);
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
            sections.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            auto left = r.removeFromLeft (350);
            r.removeFromLeft (EditorArt::gap);
            meter = left.removeFromBottom (EditorArt::panelH);
            left.removeFromBottom (EditorArt::gap);
            showDisplay (left, DisplayKind::spectrum);
            slabArea = r;
            auto in = r.reduced (14, 12);
            const int w = in.getWidth() / 3, low = in.getBottom(), high = low - 128;
            auto put = [&] (int i, int colN, int bottom, int d) { auto& s = *rows[(size_t) i]; placeKnob (s, EditorArt::knobCell (s, in.getX() + w * colN + w / 2, bottom, d, w - 12)); };
            put (0, 0, high, 132); put (1, 1, high, 132);
            put (2, 0, low, 92);   put (3, 1, low, 92);
            // terza colonna: tipo di picco e opzioni, incolonnati
            opts = in.withTrimmedLeft (w * 2 + 20);
            auto o = opts.withSizeKeepingCentre (opts.getWidth(), 220);
            auto group = [&o] (Rectangle<int>& cap, Component& a, Component& b)
            {
                cap = o.removeFromTop (24);
                a.setBounds (o.removeFromTop (34).translated (-3, 0));
                b.setBounds (o.removeFromTop (34).translated (-3, 0));
                o.removeFromTop (36);
            };
            group (capPeak, peakBtn, tpBtn);
            group (capOpt, *linkBtn, *zeroBtn);
        }
        void paintExtra (Graphics& g) override
        {
            const float v = p.meterA.load();
            EditorArt::reductionPanel (g, meter, v, glide (EditorArt::panelBar (meter), jlimit (0.0f, 1.0f, -v / 20.0f)), 20.0f);
            if (g.clipRegionIntersects (opts.expanded (22, 0)))
            {
                g.setColour (Palette::text); g.setFont (EditorArt::titleFont());
                g.drawText ("Rilevamento", capPeak, Justification::topLeft);
                g.drawText ("Opzioni", capOpt, Justification::topLeft);
            }
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 20.0f);   // un ventesimo di dB: sotto non si vede
            if (v != lastGr) { lastGr = v; repaint (meter); }
        }
    private:
        HardLimiter& p;
        float lastGr = std::numeric_limits<float>::quiet_NaN();
        ToggleButton peakBtn { "Picco" }, tpBtn { "Picco effettivo" };
        ToggleButton* linkBtn = nullptr;
        ToggleButton* zeroBtn = nullptr;
        std::vector<Slider*> rows;
        Rectangle<int> meter, opts, capPeak, capOpt;
    };

    //==============================================================================
    class DynamicsEditor : public EditorBase
    {
    public:
        explicit DynamicsEditor (Dynamics& d) : EditorBase (d, 1060, 546), p (d)
        {
            gateT = &toggle (*d.gateOn, "Gate");
            compT = &toggle (*d.compOn, "Compressore");
            expT  = &toggle (*d.expOn, "Espansore");
            limT  = &toggle (*d.limOn, "Limitatore");
            for (auto* t : { gateT, compT, expT, limT }) t->getProperties().set ("bq.left", true);
            gThr = &knob (*d.gateThr, "Soglia");   gAtk = &knob (*d.gateAtk, "Attacco");
            gRel = &knob (*d.gateRel, "Rilascio"); gHold = &knob (*d.gateHold, "Tenuta");
            cThr = &knob (*d.compThr, "Soglia");   cRat = &knob (*d.compRatio, "Rapporto");
            cAtk = &knob (*d.compAtk, "Attacco");  cRel = &knob (*d.compRel, "Rilascio");
            cMk  = &knob (*d.compMakeup, "Make-up");
            eThr = &knob (*d.expThr, "Soglia");    eRat = &knob (*d.expRatio, "Rapporto");
            lThr = &knob (*d.limThr, "Soglia");    lRel = &knob (*d.limRel, "Rilascio");
            for (auto* s : { gThr, cThr, eThr, lThr }) EditorArt::setBig (*s);
            gateT->setTooltip ("Chiude il microfono quando non canti o non parli: sotto la soglia non passa niente.");
            gThr->setTooltip (juce::String (u8"Sotto questo livello il gate si chiude. Alzala finch\u00e9 sparisce il rumore nelle pause, senza tagliare le parole."));
            gAtk->setTooltip ("Quanto ci mette ad aprirsi. Se taglia l'inizio delle parole, accorcialo.");
            gRel->setTooltip (juce::String (u8"Quanto ci mette a chiudersi. Pi\u00f9 lungo = le code delle parole sfumano invece di essere tagliate."));
            gHold->setTooltip ("Quanto resta aperto dopo che la voce scende sotto la soglia. Allungala se il gate si apre e chiude di continuo.");
            compT->setTooltip ("Riduce la differenza tra i momenti piano e quelli forti.");
            cThr->setTooltip (juce::String (u8"Livello da cui inizia a comprimere. Abbassala per comprimere di pi\u00f9."));
            cRat->setTooltip (juce::String (u8"Quanto stringe sopra la soglia: con 4:1, 4 dB in pi\u00f9 all'ingresso diventano 1 dB in uscita."));
            cAtk->setTooltip (juce::String (u8"Quanto in fretta abbassa quando il suono supera la soglia. Pi\u00f9 lungo = lascia passare i colpi."));
            cRel->setTooltip ("Quanto in fretta torna al volume normale. Se senti il volume pompare, allungalo.");
            cMk->setTooltip ("Volume aggiunto dopo la compressione, per recuperare quello che ha tolto.");
            expT->setTooltip (juce::String (u8"Abbassa quello che sta sotto la soglia, come il rumore di fondo, in modo pi\u00f9 graduale del gate."));
            eThr->setTooltip ("Sotto questo livello inizia ad abbassare. Mettila poco sopra il rumore di fondo.");
            eRat->setTooltip (juce::String (u8"Quanto abbassa sotto la soglia: con 2:1, 5 dB sotto diventano 10. Pi\u00f9 alto = pi\u00f9 simile a un gate."));
            limT->setTooltip ("Ferma all'istante i picchi che superano la soglia. Lavora per ultimo, dopo gli altri moduli.");
            lThr->setTooltip ("Livello che i picchi in uscita non superano.");
            lRel->setTooltip ("Quanto in fretta il volume torna su dopo un picco. Allungalo se senti distorsione.");
            resized();
        }

        void resized() override
        {
            // due righe della stessa altezza: spettro | gate, compressore | espansore | limitatore
            sections.clear(); side.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            auto top = r.removeFromTop ((r.getHeight() - EditorArt::gap) / 2);
            r.removeFromTop (EditorArt::gap);
            const int leftW = 540;
            showDisplay (top.removeFromLeft (leftW), DisplayKind::spectrum);
            top.removeFromLeft (EditorArt::gap);
            auto comp = r.removeFromLeft (leftW);
            r.removeFromLeft (EditorArt::gap);
            auto exp = r.removeFromLeft ((r.getWidth() - EditorArt::gap) / 2);
            r.removeFromLeft (EditorArt::gap);

            // ogni modulo: interruttore, riga di stato, manopole (la soglia piu' grande)
            auto module = [this] (Rectangle<int> area, ToggleButton& t, std::initializer_list<Slider*> ks)
            {
                if (&t == compT) slabArea = area; else side.add (area);   // il compressore e' il pezzo principale
                auto in = area.reduced (14, 12);
                t.setBounds (in.removeFromTop (32).translated (-3, -2));
                in.removeFromTop (6);
                const auto status = in.removeFromTop (24).toFloat();
                const int bigW = 122, w = (in.getWidth() - bigW) / jmax (1, (int) ks.size() - 1);
                int x = in.getX();
                for (auto* k : ks)
                {
                    const bool big = k->getProperties().contains ("bq.big");
                    const int cw = big ? bigW : w;
                    placeKnob (*k, EditorArt::knobCell (*k, x + cw / 2, in.getBottom(), big ? 112 : 78, cw - 2));
                    x += cw;
                }
                return status;
            };
            gateRow  = module (top,  *gateT, { gThr, gAtk, gRel, gHold });
            compLine = module (comp, *compT, { cThr, cRat, cAtk, cRel, cMk });
            expLine  = module (exp,  *expT,  { eThr, eRat });
            limRow   = module (r,    *limT,  { lThr, lRel });
        }

        void paintExtra (Graphics& g) override
        {
            for (auto& q : side) EditorArt::quiet (g, q);
            const int st = (int) p.meterA.load();
            const bool gOn = p.gateOn->get();
            const float w = 110.0f;
            lamp (g, gateRow.withWidth (w), "Aperto", gOn && st == 1);
            lamp (g, gateRow.withWidth (w).translated (w, 0.0f), "Attacco", gOn && st == 2);
            lamp (g, gateRow.withWidth (w).translated (w * 2.0f, 0.0f), "Rilascio", gOn && st == 3);
            const float b = p.meterB.load(), c = p.meterC.load();
            EditorArt::reductionLine (g, compLine, b, glide (EditorArt::lineBar (compLine), jlimit (0.0f, 1.0f, -b / 30.0f)));
            EditorArt::reductionLine (g, expLine, c, glide (EditorArt::lineBar (expLine), jlimit (0.0f, 1.0f, -c / 60.0f)));
            lamp (g, limRow, "In azione", p.limOn->get() && p.meterD.load() > 0.5f);
        }

        void repaintChanged() override
        {
            const int st = (int) p.meterA.load();
            const int gateLit = p.gateOn->get() && st >= 1 && st <= 3 ? st : 0;   // quale spia del gate e' accesa
            if (gateLit != lastGateLit) { lastGateLit = gateLit; repaint (areaOf (gateRow)); }
            const float b = std::round (p.meterB.load() * 20.0f), c = std::round (p.meterC.load() * 20.0f);   // un ventesimo di dB: sotto non si vede
            if (b != lastB) { lastB = b; repaint (areaOf (compLine)); }
            if (c != lastC) { lastC = c; repaint (areaOf (expLine)); }
            const int lim = p.limOn->get() && p.meterD.load() > 0.5f ? 1 : 0;
            if (lim != lastLim) { lastLim = lim; repaint (areaOf (limRow)); }
        }

    private:
        static Rectangle<int> areaOf (Rectangle<float> r) { return r.expanded (4.0f).getSmallestIntegerContainer(); }
        /** Stato misurato: un punto e la sua parola, viola quando e' in corso. Non e' un pulsante e non ne ha l'aspetto. */
        static void lamp (Graphics& g, Rectangle<float> r, const char* name, bool on)
        {
            if (! g.clipRegionIntersects (areaOf (r))) return;
            const auto dot = Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getX() + 5.0f, r.getCentreY() });
            if (on) { g.setColour (EditorArt::measure().withAlpha (0.35f)); g.fillEllipse (dot.expanded (3.0f)); }
            g.setColour (on ? EditorArt::measureLight() : Colour (0xff413b3c)); g.fillEllipse (dot);
            g.setColour (on ? Palette::text : Palette::textDim); g.setFont (uiFont (13.0f));
            g.drawText (name, r.withTrimmedLeft (18.0f), Justification::centredLeft);
        }

        Dynamics& p;
        Array<Rectangle<int>> side;   // riquadri secondari
        int lastGateLit = -1, lastLim = -1;
        float lastB = std::numeric_limits<float>::quiet_NaN(), lastC = std::numeric_limits<float>::quiet_NaN();
        ToggleButton *gateT, *compT, *expT, *limT;
        Slider *gThr, *gAtk, *gRel, *gHold, *cThr, *cRat, *cAtk, *cRel, *cMk, *eThr, *eRat, *lThr, *lRel;
        Rectangle<float> gateRow, compLine, expLine, limRow;
    };

    //==============================================================================
    class EQEditor : public EditorBase
    {
    public:
        explicit EQEditor (ParametricEQ& e) : EditorBase (e, 1040, 644), p (e)
        {
            enableSpectrum();
            graphKeys = { { Palette::accent, "Equalizzazione" }, { Palette::measure, "Uscita" } };
            master = &knob (*e.masterGain, "Uscita", false);
            master->setTooltip ("Volume dopo tutte le bande. Se alzando le frequenze il livello sale troppo, abbassalo qui.");
            master->setSliderStyle (Slider::LinearVertical);
            master->setTextBoxStyle (Slider::TextBoxBelow, false, 70, 20);
            for (auto* ch : master->getChildren()) if (auto* l = dynamic_cast<Label*> (ch)) l->setFont (numberFont (14.0f, true));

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
            col ("LP", e.lpOn, e.lpFreq, nullptr, nullptr, nullptr, e.lpSlope);

            auto explain = [] (Column& c, const String& what, const String& freq, const String& slope)
            {
                c.on->setTooltip (what);
                c.freq->setTooltip (freq);
                if (c.gain != nullptr)   c.gain->setTooltip ("Quanto alzare o abbassare questa zona, in dB. A 0 dB la banda non cambia niente.");
                if (c.q != nullptr)      c.q->setTooltip (juce::String (u8"Quanto \u00e8 stretta la zona: pi\u00f9 alto = tocca solo le frequenze vicine. Anche con la rotella sul punto del grafico."));
                if (c.width != nullptr)  c.width->setTooltip (juce::String (u8"Quanto \u00e8 larga la zona, in Hz: pi\u00f9 alta = tocca pi\u00f9 frequenze. Anche con la rotella sul punto del grafico."));
                if (c.choice != nullptr) c.choice->setTooltip (slope);
            };
            const String cut (juce::String (u8"Quanto \u00e8 ripido il taglio, in dB per ottava: 6 = dolce, 48 = netto."));
            const String shelf (juce::String (u8"Quanto \u00e8 ripido il passaggio verso la zona alzata o abbassata, in dB per ottava."));
            explain (columns.front(), "Passa-alto (HP): toglie i bassi sotto la frequenza scelta. Utile contro rimbombi e colpi sul microfono.",
                  "Sotto questa frequenza il suono viene tolto. Per la voce di solito 80-120 Hz.", cut);
            explain (columns[1], "Bassi (low shelf): alza o abbassa tutto quello che sta sotto la frequenza scelta.",
                  "Sotto questa frequenza agisce il guadagno dei bassi.", shelf);
            for (int b = 0; b < ParametricEQ::numBands; ++b)
                explain (columns[(size_t) b + 2], "Banda " + String (b + 1) + ": alza o abbassa la zona attorno alla frequenza scelta.",
                      "Centro della zona da alzare o abbassare. Puoi anche trascinare il punto sul grafico.", {});
            explain (columns[(size_t) ParametricEQ::numBands + 2], "Alti (high shelf): alza o abbassa tutto quello che sta sopra la frequenza scelta.",
                  "Sopra questa frequenza agisce il guadagno degli alti.", shelf);
            explain (columns.back(), "Passa-basso (LP): toglie gli alti sopra la frequenza scelta. Utile contro il fruscio.",
                  "Sopra questa frequenza il suono viene tolto.", cut);
            qBtn.setTooltip ("La larghezza segue la frequenza: spostando una banda la zona resta larga uguale all'orecchio.");
            wBtn.setTooltip (juce::String (u8"La larghezza \u00e8 fissa in Hz, anche quando sposti la banda."));
            r30.setTooltip ("Il grafico va da -15 a +15 dB: si vedono meglio le piccole correzioni. Il suono non cambia.");
            r96.setTooltip ("Il grafico va da -48 a +48 dB: per correzioni molto forti. Il suono non cambia.");

            qBtn.setRadioGroupId (91); wBtn.setRadioGroupId (91);
            for (auto* b : { &qBtn, &wBtn }) { b->setColour (ToggleButton::tickColourId, Palette::text); addAndMakeVisible (b); }
            qBtn.onClick = [this] { if (qBtn.getToggleState()) *p.constQ = true; };
            wBtn.onClick = [this] { if (wBtn.getToggleState()) *p.constQ = false; };
            quiet = &toggle (*e.ultraQuiet, "Ultrasilenzioso");
            quiet->setTooltip (juce::String (u8"Solo per compatibilit\u00e0 con Adobe Audition: viene salvato nell'esportazione verso Audition, non cambia il suono qui"));
            r30.setRadioGroupId (92); r96.setRadioGroupId (92);
            for (auto* b : { &r30, &r96 }) { b->setColour (ToggleButton::tickColourId, Palette::text); addAndMakeVisible (b); }
            r30.onClick = [this] { if (r30.getToggleState()) *p.range30 = true; };
            r96.onClick = [this] { if (r96.getToggleState()) *p.range30 = false; };
            for (auto* t : { &rowF, &rowG, &rowQ })
            {
                t->setColour (Label::textColourId, Palette::textDim);
                t->setJustificationType (Justification::centredLeft);
                t->setFont (uiFont (13.5f));
                t->setBorderSize ({ 0, 0, 0, 0 });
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
            sections.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            constexpr int gap = 10, cardGap = 6;
            const int n = (int) columns.size();
            const int cw = (r.getWidth() - 88 - gap - cardGap * (n - 1)) / n, headW = r.getWidth() - gap - cw * n - cardGap * (n - 1);

            // barra delle opzioni: a sinistra le bande, al centro l'opzione Audition, a destra la scala
            options = r.removeFromBottom (46);
            r.removeFromBottom (4);
            auto o = options.reduced (10, 7);
            capBand = o.removeFromLeft (108);
            qBtn.setBounds (o.removeFromLeft (64)); o.removeFromLeft (4); wBtn.setBounds (o.removeFromLeft (112));
            r96.setBounds (o.removeFromRight (90)); o.removeFromRight (4); r30.setBounds (o.removeFromRight (90));
            capScale = o.removeFromRight (100);
            quiet->setBounds (o.withSizeKeepingCentre (150, o.getHeight()));

            // una tabella sola: una colonna per banda, a sinistra i nomi delle righe
            auto table = r.removeFromBottom (150);
            tableArea = table;
            r.removeFromBottom (gap);
            auto head = table.removeFromLeft (headW);
            table.removeFromLeft (gap);
            auto hr = head.reduced (10, 8).withTrimmedTop (36);
            for (auto* l : { &rowF, &rowG, &rowQ }) l->setBounds (hr.removeFromTop (32));
            for (auto& c : columns)
            {
                auto cr = table.removeFromLeft (cw);
                table.removeFromLeft (cardGap);
                cr = cr.reduced (6, 8);
                c.on->setBounds (cr.removeFromTop (32));
                cr.removeFromTop (4);
                c.freq->setBounds (cr.removeFromTop (32).reduced (0, 2));
                auto gr = cr.removeFromTop (32).reduced (0, 2), qr = cr.removeFromTop (32).reduced (0, 2);
                if (c.gain != nullptr) c.gain->setBounds (gr);
                if (c.q != nullptr) c.q->setBounds (qr);
                if (c.width != nullptr) c.width->setBounds (qr);
                if (c.choice != nullptr) c.choice->setBounds (qr);
            }

            // guadagno generale accanto al grafico, largo come la colonna dei nomi
            auto left = r.removeFromLeft (headW);
            r.removeFromLeft (gap);
            placeKnob (*master, left);
            left = left.reduced (8, 10);
            if (auto* l = findLabelFor (master)) { l->setJustificationType (Justification::centred); l->setBounds (left.removeFromTop (20)); l->setVisible (true); }
            master->setBounds (left.withTrimmedTop (6));
            frame = r;
            graph = GraphFace::plotOf (frame);
        }

        void paintExtra (Graphics& g) override
        {
            const float range = p.range30->get() ? 15.0f : 48.0f;
            EditorArt::quiet (g, tableArea);
            if (g.clipRegionIntersects (frame)) paintGraph (g, range);
            if (g.clipRegionIntersects (options))
            {
                g.setColour (Palette::textDim); g.setFont (uiFont (13.0f));
                g.drawText ("Regola la banda", capBand, Justification::centredLeft);
                g.drawText ("Scala del grafico", capScale.withTrimmedRight (6), Justification::centredRight);
            }
        }

        void paintGraph (Graphics& g, float range)
        {
            const auto gr = graph.toFloat();
            if (range != gridRange)
            {
                gridRange = range; graphTicks.clear();
                for (float d = range; d >= -range - 0.1f; d -= (range > 20 ? 12.0f : 5.0f)) graphTicks.push_back ({ (range - d) / (2.0f * range), roundToInt (d) });
            }
            face.draw (g, frame, backdrop, backdropScale, graphKeys, graphTicks, [this] (float hz) { return xFor ((double) hz); }, range);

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
                    const float yc = jlimit (gr.getY() - 16.0f, gr.getBottom() + 16.0f, y);   // fuori scala esce dal grafico, non corre sul bordo
                    if (x == gr.getX()) curve.startNewSubPath (x, yc); else curve.lineTo (x, yc);
                }
                curveFill = curve;
                curveFill.lineTo (gr.getRight(), yFor (0.0f, range));
                curveFill.lineTo (gr.getX(), yFor (0.0f, range));
                curveFill.closeSubPath();
            }
            setPointerScale (range, -range);
            // spettro in tempo reale dietro la curva (scala propria)
            drawSpectrum (g, gr, [this] (float hz) { return xFor ((double) hz); }, specTop, specBottom, false, true);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (graph);
                const float a = 0.16f + 0.16f * glow(), mid = (yFor (0.0f, range) - gr.getY()) / gr.getHeight();
                ColourGradient fill (Palette::accent.withAlpha (a), 0, gr.getY(), Palette::accent.withAlpha (a), 0, gr.getBottom(), false);
                fill.addColour (mid, Palette::accent.withAlpha (0.03f));
                g.setGradientFill (fill);
                g.fillPath (curveFill);
                PluginLook::glowCurve (g, curve, 2.2f, Palette::accent, glow());
            }
            paintNodes (g, range);
        }

        /** Punti trascinabili. I punti vicini hanno una targhetta sola con tutti i nomi (accesi in bianco), cosi' le scritte non si coprono. */
        void paintNodes (Graphics& g, float range)
        {
            const int n = (int) columns.size();
            const Font f (uiFont (13.0f, Font::bold));
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < n; ++i)
                {
                    const auto pt = nodePos (i, range);
                    const bool on = columns[(size_t) i].on->getToggleState();
                    if (on != (pass == 1)) continue;
                    if (! on)
                    {
                        g.setColour (Colour (0xff181616)); g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (pt));
                        g.setColour (Palette::textDim.withAlpha (0.75f)); g.drawEllipse (Rectangle<float> (10.0f, 10.0f).withCentre (pt), 1.3f);
                        continue;
                    }
                    const float halo = i == dragging ? 30.0f : 22.0f;
                    g.setColour (Palette::accent.withAlpha (0.12f + 0.35f * glow() + (i == dragging ? 0.25f : 0.0f))); g.fillEllipse (Rectangle<float> (halo, halo).withCentre (pt));
                    g.setColour (Palette::accent); g.fillEllipse (Rectangle<float> (14.0f, 14.0f).withCentre (pt));
                    g.setColour (Colour (0xfffff3ec)); g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (pt));
                }
            usedLabels.clear();
            uint32 done = 0;
            for (int i = 0; i < n; ++i)
            {
                if ((done >> i) & 1u) continue;
                const auto pt = nodePos (i, range);
                uint32 group = 0;
                float w = 10.0f, top = pt.y;
                for (int j = i; j < n; ++j)
                {
                    if ((done >> j) & 1u) continue;
                    const auto q = nodePos (j, range);
                    if (std::abs (q.x - pt.x) > 13.0f || std::abs (q.y - pt.y) > 13.0f) continue;
                    group |= 1u << j;
                    auto& c = columns[(size_t) j];
                    if (c.nameW <= 0.0f) c.nameW = GlyphArrangement::getStringWidth (f, c.on->getButtonText());
                    w += c.nameW + 6.0f;
                    top = jmin (top, q.y);
                }
                done |= group;
                w -= 6.0f;
                // sopra il punto; se li' copre un altro punto o un'altra targhetta prova sotto, a destra e a sinistra
                const float cw = jmax (18.0f, w), ch = 17.0f;
                const Rectangle<float> spots[] = { Rectangle<float> (cw, ch).withCentre ({ pt.x, top - 23.0f }), Rectangle<float> (cw, ch).withCentre ({ pt.x, pt.y + 23.0f }),
                                                   { pt.x + 15.0f, pt.y - ch * 0.5f, cw, ch }, { pt.x - 15.0f - cw, pt.y - ch * 0.5f, cw, ch } };
                const auto room = graph.toFloat().expanded (8.0f, 2.0f);   // mai sopra la legenda o sopra le scale
                auto lr = spots[0].getY() < room.getY() ? spots[1] : spots[0];
                for (auto& s : spots)
                {
                    if (! room.contains (s)) continue;
                    bool hit = false;
                    for (auto& u : usedLabels) hit = hit || u.intersects (s);
                    for (int j = 0; j < n && ! hit; ++j)
                        hit = ((group >> j) & 1u) == 0 && Rectangle<float> (16.0f, 16.0f).withCentre (nodePos (j, range)).intersects (s);
                    if (! hit) { lr = s; break; }
                }
                lr.setX (jlimit ((float) frame.getX() + 4.0f, (float) frame.getRight() - 4.0f - lr.getWidth(), lr.getX()));
                usedLabels.push_back (lr);
                g.setColour (Colour (0xd80f0d0d)); g.fillRoundedRectangle (lr, 5.0f);
                g.setColour (Palette::outline); g.drawRoundedRectangle (lr.reduced (0.5f), 5.0f, 1.0f);
                g.setFont (f);
                float x = lr.getCentreX() - (w - 10.0f) * 0.5f;
                for (int j = i; j < n; ++j)
                {
                    if (((group >> j) & 1u) == 0) continue;
                    auto& c = columns[(size_t) j];
                    g.setColour (c.on->getToggleState() ? Colours::white : Palette::textDim.withAlpha (0.8f));
                    g.drawText (c.on->getButtonText(), Rectangle<float> (x - 3.0f, lr.getY(), c.nameW + 6.0f, lr.getHeight()), Justification::centred, false);
                    x += c.nameW + 6.0f;
                }
            }
        }

        void repaintChanged() override
        {
            // il grafico dipende dai parametri, dallo stato dei pulsanti di banda (che seguono i parametri in modo asincrono) e dalla frequenza
            timerSnap.clear();
            for (auto* prm : p.getParameters()) timerSnap.push_back (prm->getValue());
            for (auto& c : columns) timerSnap.push_back (c.on->getToggleState() ? 1.0f : 0.0f);
            timerSnap.push_back ((float) p.getSampleRateForUi());   // cambio di frequenza della scheda: la curva cambia
            timerSnap.push_back ((float) dragging);                 // il punto afferrato e' piu' luminoso
            if (timerSnap == lastTimerSnap) return;
            std::swap (timerSnap, lastTimerSnap);
            repaint (frame);   // curva, punti e targhette stanno tutti nel riquadro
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
                if (e.getNumberOfClicks() < 2) wasOn = c.on->getToggleState();   // per il doppio clic: il primo clic accende gia' la banda
                grabOffset = nodePos (dragging, range) - e.position;   // preso di lato: il punto non salta sotto il puntatore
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
            const auto at = e.position + grabOffset;
            EffectBase::setReal (*param (c.freq), (float) freqFor (jlimit ((float) graph.getX(), (float) graph.getRight(), at.x)));
            if (c.gain != nullptr)
            {
                const float db = jmap (at.y, (float) graph.getY(), (float) graph.getBottom(), range, -range);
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
                    c.on->setToggleState (! wasOn, sendNotification);   // doppio clic: attiva/disattiva banda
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
        struct Column { ToggleButton* on = nullptr; Slider *freq = nullptr, *gain = nullptr, *q = nullptr, *width = nullptr; ComboBox* choice = nullptr;
                        float nameW = 0.0f; };

        void audioChanged() override { repaint (frame); }
        Slider* bar (AudioParameterFloat& prm)
        {
            auto& s = knob (prm, {}, false);
            s.setSliderStyle (Slider::LinearBar);
            s.setColour (Slider::trackColourId, Palette::fireRed.withAlpha (0.35f));
            s.setColour (Slider::textBoxTextColourId, Palette::text);
            for (auto* ch : s.getChildren()) if (auto* l = dynamic_cast<Label*> (ch)) l->setFont (numberFont (13.5f));   // numeri della tabella leggibili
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
        Rectangle<int> frame, graph, curveArea, tableArea, options, capBand, capScale;   // frame: riquadro intero, graph: zona del disegno dentro la griglia
        GraphFace face;
        float gridRange = 0.0f;
        std::vector<float> curveSnap, paintSnap, timerSnap, lastTimerSnap;
        std::vector<Rectangle<float>> usedLabels;
        Path curve, curveFill;
        int dragging = -1;
        Point<float> grabOffset;
        bool wasOn = false;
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
            g.setColour (Colour (0xffebccd1));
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

        explicit ApoEditor (ApoEQ& e) : EditorBase (e, 920, 652), p (e)
        {
            enableSpectrum();
            gain = &knob (*e.outGain, "Uscita:", false);
            graphKeys = { { Palette::accent, "Sinistro" }, { rightCol(), "Destro" }, { Palette::measure, "Uscita" } };
            for (auto* ch : gain->getChildren()) if (auto* l = dynamic_cast<Label*> (ch)) l->setFont (numberFont (14.0f, true));
            gain->setTooltip ("Volume dopo i filtri (0 dB = invariato). Si somma al Preamp scritto nella configurazione.");
            importBtn.setTooltip ("Apre un file di Equalizer APO (.txt, .cfg, .peace) al posto dei filtri attuali.");
            applyBtn.setTooltip (juce::String (u8"Fa suonare il testo che hai scritto. Finch\u00e9 non lo premi, il suono resta quello di prima."));
            exportBtn.setTooltip ("Salva i filtri in un file .txt da usare in Equalizer APO.");
            text.setMultiLine (true, false);
            text.setReturnKeyStartsNewLine (true);
            text.setFont (FontOptions ("Consolas", 16.0f, Font::plain));
            for (auto id : { TextEditor::backgroundColourId, TextEditor::outlineColourId, TextEditor::focusedOutlineColourId })
                text.setColour (id, Colours::transparentBlack);   // il campo incassato e' disegnato sotto, in paintExtra
            text.setColour (TextEditor::textColourId, Colour (0xfffff3ec));
            text.setLineSpacing (1.2f);
            text.setTextToShowWhenEmpty ("Scrivi qui i filtri, oppure premi Importa per aprire un file di Equalizer APO.", Palette::textDim);
            shownConfig = p.getConfig();
            knownProg = p.getProgram();
            text.setText (shownConfig, false);
            text.onTextChange = [this] { userEdited = text.getText() != shownConfig; showPending(); };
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
                                                           .withMessage (juce::String (u8"La configurazione \u00e8 stata cambiata da fuori (import o preset) mentre modificavi il testo.\n"
                                                                         u8"Applicare comunque il testo dell'editor?"))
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
                                                               .withMessage ("Il file " + f.getFileName() + juce::String (u8" esiste gi\u00e0. Sostituirlo?"))
                                                               .withButton ("Sostituisci", 1)
                                                               .withButton ("Annulla", 0),
                                            [write] (int r) { if (r == 1) write(); });
                });
            };
            info.setColour (Label::textColourId, Palette::textDim);
            info.setFont (uiFont (13.5f));
            info.setJustificationType (Justification::centredLeft);
            info.setBorderSize ({ 0, 0, 0, 0 });
            addAndMakeVisible (info);
            showResult (p.getWarnings());
            resized();
        }

        void resized() override
        {
            sections.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            constexpr int gap = 10;
            frame = r.removeFromTop (300);
            graph = GraphFace::plotOf (frame);
            r.removeFromTop (gap);
            placeRow (*gain, r.removeFromTop (34), 130);
            if (auto* l = findLabelFor (gain)) l->setJustificationType (Justification::centredLeft);
            r.removeFromTop (gap - 2);
            // i pulsanti lavorano sul testo: stanno in testa al suo campo, "Applica" (il principale) per ultimo
            auto head = r.removeFromTop (34);
            for (auto* b : { &applyBtn, &exportBtn, &importBtn }) { b->setBounds (head.removeFromRight (112).translated (2, 0)); head.removeFromRight (6); }
            title = head.removeFromLeft (200).withTrimmedLeft (5);
            r.removeFromTop (6);
            info.setBounds (r.removeFromBottom (20).withTrimmedLeft (5));
            r.removeFromBottom (4);
            field = r;
            text.setBounds (field.reduced (8, 6));
        }

        void audioChanged() override { repaint (graph); }
        void paintExtra (Graphics& g) override
        {
            if (g.clipRegionIntersects (field) || g.clipRegionIntersects (title))
            {
                g.setColour (Palette::text); g.setFont (EditorArt::titleFont());
                g.drawText ("Configurazione", title, Justification::centredLeft);
                g.setColour (Colour (0xff0c0a0b)); g.fillRoundedRectangle (field.toFloat(), 6.0f);
                g.setColour (fieldLit ? Palette::accent.withAlpha (0.65f) : Palette::outline); g.drawRoundedRectangle (field.toFloat().reduced (0.6f), 6.0f, 1.0f);
            }
            if (! g.clipRegionIntersects (frame)) return;
            const auto gr = graph.toFloat();
            auto prog = p.getProgram();
            if (prog != nullptr) curves.update (prog, (double) p.outGain->get(), graph);
            const double lo = curves.lo, hi = curves.hi;
            auto xOf = [gr] (double hz) { return (float) jmap (std::log10 (hz), std::log10 (20.0), std::log10 (20000.0), (double) gr.getX(), (double) gr.getRight()); };
            if (lo != gridLo || hi != gridHi || graphTicks.empty())
            {
                gridLo = lo; gridHi = hi; ++gridKey; graphTicks.clear();
                const int step = hi - lo > 50.0 ? 12 : 6;   // scala ampia: meno righe, le scritte non si toccano
                for (int d = (int) std::ceil (lo / step) * step; d <= hi; d += step) graphTicks.push_back ({ (float) ((hi - d) / (hi - lo)), d });
            }
            face.draw (g, frame, backdrop, backdropScale, graphKeys, graphTicks, [xOf] (float hz) { return xOf ((double) hz); }, gridKey);
            if (prog == nullptr) return;
            setPointerScale ((float) hi, (float) lo);
            drawSpectrum (g, gr, [xOf] (float hz) { return xOf ((double) hz); }, specTop, specBottom, false, true);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (graph);   // la curva che esce dalla scala resta dentro il grafico
                // tutte e due le curve le decide chi scrive la configurazione: arancio, il destro piu' chiaro e sottile
                g.setColour (rightCol());
                g.strokePath (curves.paths[1], PathStrokeType (1.3f));
                PluginLook::glowCurve (g, curves.paths[0], 2.0f, Palette::accent, glow());
            }
        }

        void repaintChanged() override
        {
            const bool lit = text.hasKeyboardFocus (true);
            if (lit != fieldLit) { fieldLit = lit; repaint (field); }
            // il grafico cambia solo con programma, guadagno di uscita o dimensioni
            auto prog = p.getProgram();
            const float gainNow = p.outGain->get();
            if (prog == timerProg && gainNow == timerGain && graph == timerGraph) return;
            timerProg = prog; timerGain = gainNow; timerGraph = graph;
            repaint (frame);   // curve, griglia e scritte stanno tutte nel riquadro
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
            info.setText (juce::String (u8"Attenzione: la configurazione \u00e8 cambiata da fuori. \"Applica\" la sostituirebbe con il testo qui sotto."), dontSendNotification);
        }

    private:
        /** "Applica" si accende quando c'e' del testo non ancora applicato. */
        void showPending() { applyBtn.setToggleState (userEdited, dontSendNotification); }
        static Colour rightCol() { return Colour (0xffebccd1); }
        void applyText()
        {
            shownConfig = text.getText();
            showResult (p.setConfig (shownConfig));
            knownProg = p.getProgram();
            userEdited = externalPending = false;
            showPending();
        }

        void loadTextFromEffect()
        {
            shownConfig = p.getConfig();
            knownProg = p.getProgram();
            text.setText (shownConfig, false);
            userEdited = externalPending = false;
            showPending();
            showResult (p.getWarnings());
        }

        void showResult (const StringArray& warnings)
        {
            auto prog = p.getProgram();
            String s = (p.getSourceName().isNotEmpty() ? p.getSourceName() + ", " : String())
                     + String (prog != nullptr ? prog->numFilters : 0) + (prog != nullptr && prog->numFilters == 1 ? " filtro" : " filtri");
            if (! warnings.isEmpty()) s << ". " << warnings.joinIntoString ("; ");
            info.setText (s, dontSendNotification);
            repaint();
        }

        ApoEQ& p;
        Slider* gain = nullptr;
        TextEditor text;
        TextButton importBtn { "Importa..." }, applyBtn { "Applica" }, exportBtn { "Esporta..." };
        Label info;
        Rectangle<int> frame, graph, field, title;   // frame: riquadro intero, graph: zona del disegno, field: campo di testo
        GraphFace face;
        double gridLo = 0.0, gridHi = 0.0;
        int gridKey = 0;
        bool fieldLit = false;
        std::unique_ptr<FileChooser> chooser;
        ApoCurveCache curves;
        String shownConfig;                               // configurazione mostrata nell'editor di testo
        std::shared_ptr<ApoProgram> knownProg;            // programma corrispondente (cambia a ogni setConfig)
        bool userEdited = false, externalPending = false; // testo modificato a mano / configurazione cambiata da fuori nel frattempo
        std::shared_ptr<ApoProgram> timerProg;            // stato visto dall'ultimo controllo del timer
        float timerGain = std::numeric_limits<float>::quiet_NaN();
        Rectangle<int> timerGraph;
    };

    //==============================================================================
    inline AudioProcessorEditor* Compressor::createEditor()   { return new CompressorEditor (*this); }
    inline AudioProcessorEditor* HardLimiter::createEditor()  { return new LimiterEditor (*this); }
    inline AudioProcessorEditor* Dynamics::createEditor()     { return new DynamicsEditor (*this); }
    inline AudioProcessorEditor* ParametricEQ::createEditor() { return new EQEditor (*this); }
    inline AudioProcessorEditor* ApoEQ::createEditor()        { return new ApoEditor (*this); }
}
